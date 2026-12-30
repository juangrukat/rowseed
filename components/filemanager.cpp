/*
 *  Copyright (c) 2012 Giorgio Wicklein <giowckln@gmail.com>
 */

//-----------------------------------------------------------------------------
// Hearders
//-----------------------------------------------------------------------------

#include "filemanager.h"
#include "collectionpreferences.h"
#include <QSqlDriver>
#include "../components/metadataengine.h"
#include "../components/databasemanager.h"

#include <QtCore/QStringList>
#include <QtCore/QDir>
#include <QtCore/QFile>
#include <QImageReader>
#include <QPixmapCache>
#include <QUuid>
#include <QtCore/QThread>
#include <QtWidgets/QMessageBox>
#include <QtCore/QDateTime>
#include <QtGui/QDesktopServices>
#include <QtCore/QUrl>
#include <QtSql/QSqlQuery>
#include <QtCore/QVariant>


//-----------------------------------------------------------------------------
// FileTask
//-----------------------------------------------------------------------------

FileTask::FileTask(const QString &filesDir, QObject *parent)
    : QObject(parent), m_currentOp(CopyOp)
{
    m_filesDir = filesDir;
}

FileTask::~FileTask()
{
}

void FileTask::configureTask(const QString &srcfileName,
                             const QString &destFileName,
                             FileOp operation)
{
    m_srcFileName = srcfileName;
    m_destFileName = destFileName;
    m_currentOp = operation;
}

void FileTask::startFileOp()
{
    bool error = false;
    QString errMessage;
    QFile src(m_srcFileName);

    switch (m_currentOp) {
    case CopyOp:
        if (!src.copy(m_filesDir + m_destFileName)) {
            error = true;
            errMessage = tr("Failed to copy %1 to %2: %3")
                    .arg(m_srcFileName).arg(m_filesDir + m_destFileName)
                    .arg(src.errorString());
        }
        break;
    case RemoveOp:
        if (!QFile::remove(m_filesDir + m_srcFileName)) {
            error = true;
            errMessage = tr("Failed to remove %1: %2")
                    .arg(m_filesDir + m_srcFileName).arg(src.errorString());
        }
        break;
    default:
        break;
    }

    if (error) {
        emit errorSignal(errMessage);
        return;
    }

    emit finishedSignal(m_srcFileName, m_destFileName, m_currentOp);
}


//-----------------------------------------------------------------------------
// Public
//-----------------------------------------------------------------------------

FileManager::FileManager(QObject *parent) :
    QObject(parent), m_fileOpThread(nullptr)
{
    QString dataDir = QFileInfo(DatabaseManager::getInstance()
                                .getDatabasePath()).dir().path();
#ifdef Q_OS_WIN
    dataDir.replace("\\", "/");
#endif // Q_OS_WIN
    if (!QDir(dataDir).exists()) {
        QDir::current().mkpath(dataDir);
    }
    m_fileDirPath = dataDir + "/files/";

    //create file dir if not present
    QDir fileDir(m_fileDirPath);
    if (!fileDir.exists()) {
        QDir::current().mkpath(m_fileDirPath);
    }

    m_metadataEngine = &MetadataEngine::getInstance();
}

FileManager::~FileManager()
{
    stopFileOp();

    if (m_fileOpThread)
        delete m_fileOpThread;
}

QString FileManager::getFilesDirectory()
{
    return m_fileDirPath;
}

QPixmap FileManager::imagePreview(const QString &filePath, const QSize &maximum)
{
    const QFileInfo file(filePath);
    const QString cacheKey = QString("rowseed-image-%1-%2-%3-%4")
            .arg(filePath).arg(file.lastModified().toMSecsSinceEpoch()).arg(maximum.width()).arg(maximum.height());
    QPixmap pixmap;
    if (QPixmapCache::find(cacheKey, &pixmap))
        return pixmap;

    QImageReader reader(filePath);
    reader.setAutoTransform(true);
    const QSize size = reader.size();
    if (size.isValid())
        reader.setScaledSize(size.scaled(maximum, Qt::KeepAspectRatio));
    const QImage image = reader.read();
    if (!image.isNull()) {
        pixmap = QPixmap::fromImage(image.scaled(maximum, Qt::KeepAspectRatio, Qt::SmoothTransformation));
        QPixmapCache::insert(cacheKey, pixmap);
    }
    return pixmap;
}

QString FileManager::imageFilter()
{
    QStringList patterns;
    for (const auto &format : QImageReader::supportedImageFormats())
        patterns.append("*." + QString::fromLatin1(format));
    return tr("Images (%1)").arg(patterns.join(' '));
}

QString FileManager::importLibraryFiles(int collection, const QStringList &paths, QList<int> *recordIds,
                                       const std::function<bool(const QStringList &, const QStringList &)> &copyBatch)
{
    if (paths.isEmpty())
        return tr("Choose at least one local file.");
    const auto fields = CollectionPreferences::load(collection, "library", "fields");
    int title = 0, preview = 0, files = 0;
    const int count = m_metadataEngine->getFieldCount(collection);
    for (int col = 1; col < count; ++col) {
        const int id = m_metadataEngine->stableFieldId(collection, col);
        if (!id)
            continue;
        const auto type = m_metadataEngine->getFieldType(col, collection);
        if (type == MetadataEngine::TextType && id == fields.value("title").toInt())
            title = col;
        if (type == MetadataEngine::FilesType && id == fields.value("preview").toInt())
            preview = col;
        if (type == MetadataEngine::FilesType && id == fields.value("files").toInt())
            files = col;
    }
    if (!title || !preview || !files)
        return tr("The library needs its original title, preview and file fields.");

    auto db = DatabaseManager::getInstance().getDatabase();
    const auto table = db.driver()->escapeIdentifier(m_metadataEngine->getTableName(collection), QSqlDriver::TableName);
    QStringList copies;
    QList<int> added;
    bool started = false;
    auto fail = [&](QString reason) {
        if (started) db.rollback();
        for (const auto &path : copies) {
            if (QFile::exists(path) && !QFile::remove(path))
                reason += tr("\nCould not remove the temporary copy at %1").arg(path);
        }
        return reason;
    };
    for (const auto &path : paths) {
        const QFileInfo source(path);
        auto hash = QUuid::createUuid().toString(QUuid::Id128);
        if (!source.suffix().isEmpty())
            hash += "." + source.suffix();
        const auto dest = m_fileDirPath + hash;
        if (!source.isFile() || QFileInfo::exists(dest))
            return fail(tr("Could not import %1. No records were imported.").arg(path));
        copies.append(dest);
    }
    if (copyBatch) {
        if (!copyBatch(paths,copies)) return fail(tr("Import cancelled or copy failed. No records were imported."));
    } else {
        for (int i = 0; i < paths.size(); ++i)
            if (!QFile::copy(paths.at(i),copies.at(i)))
                return fail(tr("Could not copy %1. No records were imported.").arg(paths.at(i)));
    }
    if (!db.transaction()) return fail(tr("Could not start the import."));
    started = true;
    for (int i = 0; i < paths.size(); ++i) {
        const QFileInfo source(paths.at(i));
        const auto dest = copies.at(i);
        const auto hash = QFileInfo(dest).fileName();
        QSqlQuery q(db);
        q.prepare("INSERT INTO files (name,hash_name,date_added,original_dir_path) VALUES (?,?,?,?)");
        q.addBindValue(source.fileName());
        q.addBindValue(hash);
        q.addBindValue(QDateTime::currentDateTime());
        q.addBindValue(source.absolutePath());
        if (!q.exec() || q.lastInsertId().toLongLong() <= 0)
            return fail(tr("Could not register %1.").arg(source.fileName()));
        const auto fileId = q.lastInsertId().toString();
        const int target = QImageReader(dest).canRead() ? preview : files;
        q.prepare(QString(R"(INSERT INTO %1 ("%2","%3") VALUES (?,?))").arg(table).arg(title).arg(target));
        q.addBindValue(source.fileName());
        q.addBindValue(fileId + ",");
        if (!q.exec())
            return fail(tr("Could not create a record for %1.").arg(source.fileName()));
        added.append(q.lastInsertId().toInt());
    }
    if (!db.commit())
        return fail(tr("Could not save the import."));
    if (recordIds)
        *recordIds = added;
    return {};
}

int FileManager::copyLocalAttachment(int fileId)
{
    QString name, stored, original;
    QDateTime added;
    if (!m_metadataEngine->getContentFile(fileId, name, stored, added, original))
        return 0;

    const QString suffix = QFileInfo(stored).suffix();
    QString duplicate = QUuid::createUuid().toString(QUuid::Id128);
    if (!suffix.isEmpty())
        duplicate += "." + suffix;
    const QString path = m_fileDirPath + duplicate;
    if (!QFile::copy(m_fileDirPath + stored, path))
        return 0;

    QSqlQuery query(DatabaseManager::getInstance().getDatabase());
    query.prepare("INSERT INTO files (name, hash_name, date_added, original_dir_path) VALUES (?, ?, ?, ?)");
    query.addBindValue(name);
    query.addBindValue(duplicate);
    query.addBindValue(added);
    query.addBindValue(original);
    if (query.exec())
        return query.lastInsertId().toInt();

    QFile::remove(path);
    return 0;
}

void FileManager::discardLocalAttachment(int fileId)
{
    QString name, stored, original;
    QDateTime added;
    if (!m_metadataEngine->getContentFile(fileId, name, stored, added, original) ||
            !QFile::remove(m_fileDirPath + stored))
        return;
    QSqlQuery query(DatabaseManager::getInstance().getDatabase());
    query.prepare("DELETE FROM files WHERE _id=?");
    query.addBindValue(fileId);
    query.exec();
}

QStringList FileManager::unneededLocalFileList()
{
    QStringList unneededFileList;
    QStringList localFileList = getAllLocalFiles();
    QStringList databaseFileList =
            m_metadataEngine->getAllContentFiles().values();

    foreach (QString s, localFileList) {
        if (!databaseFileList.contains(s))
            unneededFileList.append(s);
    }

    return unneededFileList;
}

QStringList FileManager::orphanDatabaseFileList()
{
    QStringList orphans;
    QStringList filesInDatabase;

    //get all file ids in the database's file table
    QList<int> dbFileIdsInt = m_metadataEngine->getAllContentFiles().keys();
    foreach (int t, dbFileIdsInt) {
        filesInDatabase.append(QString::number(t));
    }

    //get all file ids that are actively used in records
    QSet<QString> filesInRecords;
    QStringList collectionIds = m_metadataEngine->getAllCollections();

    foreach(QString idString, collectionIds) {
        int collectionId = idString.toInt();
        int fieldCount = m_metadataEngine->getFieldCount(collectionId);
        for (int i = 1; i < fieldCount; i++) { //1 because _id is 0
            switch (m_metadataEngine->getFieldType(i, collectionId)) {
            case MetadataEngine::ImageType:
            {
                //extract all ids
                QSqlQuery query(DatabaseManager::getInstance().getDatabase());
                QString sql(QString("SELECT \"%1\" FROM \"%2\"")
                            .arg(QString::number(i))
                            .arg(m_metadataEngine->getTableName(collectionId)));
                if (!query.exec(sql)) return {};

                while(query.next()) {
                    QString s = query.value(0).toString();
                    if ((!s.isEmpty()) && (s != "0"))
                        filesInRecords.insert(s);
                }
            }
                break;
            case MetadataEngine::FilesType:
            {
                //extract all ids
                QSqlQuery query(DatabaseManager::getInstance().getDatabase());
                QString sql(QString("SELECT \"%1\" FROM \"%2\"")
                            .arg(QString::number(i))
                            .arg(m_metadataEngine->getTableName(collectionId)));
                if (!query.exec(sql)) return {};

                while(query.next()) {
                    QStringList ids = query.value(0).toString().split(",", Qt::SkipEmptyParts);
                    foreach (QString xs, ids) {
                        filesInRecords.insert(xs);
                    }
                }
            }
                break;
            default:
                //nothing
                break;
            }
        }
    }

    //spot orphans
    foreach (QString id, filesInDatabase) {
        if (!filesInRecords.contains(id))
            orphans.append(id);
    }

    return orphans;
}

void FileManager::startAddFile(const QString &file)
{
    //create file op thread
    m_fileOpThread = new QThread;
    FileTask *fileTask = new FileTask(m_fileDirPath); //parent is null because moved later to thread

    QString dest = QUuid::createUuid().toString(QUuid::Id128);
    const QString suffix = QFileInfo(file).suffix();
    if (!suffix.isEmpty())
        dest += "." + suffix;

    fileTask->configureTask(file, dest, FileTask::CopyOp);

    fileTask->moveToThread(m_fileOpThread);
    createFileThreadConnections(m_fileOpThread, fileTask);

    m_fileOpThread->start();
}

void FileManager::startRemoveFile(const QString &file)
{
    //create file op thread
    m_fileOpThread = new QThread;
    FileTask *fileTask = new FileTask(m_fileDirPath);

    //config task
    fileTask->configureTask(file);

    fileTask->moveToThread(m_fileOpThread);
    createFileThreadConnections(m_fileOpThread, fileTask);

    m_fileOpThread->start();
}

void FileManager::openContentFile(const QString &file)
{
    QFileInfo f(m_fileDirPath + file);
    QDesktopServices::openUrl(QUrl::fromLocalFile(f.absoluteFilePath()));
}

void FileManager::removeAllFiles()
{
    QStringList files = getAllLocalFiles();

    foreach (QString file, files) {
        QFile::remove(m_fileDirPath + file);
    }
}

QStringList FileManager::getAllLocalFiles()
{
    //get all files that are in the local files directory
    QDir filesDir(m_fileDirPath);
    return filesDir.entryList(QDir::AllEntries | QDir::NoDotAndDotDot);
}

void FileManager::removeFileMetadata(const int fileId)
{
    m_metadataEngine->removeContentFile(fileId);
}


//-----------------------------------------------------------------------------
// Public slots
//-----------------------------------------------------------------------------

void FileManager::stopFileOp()
{
    if (m_fileOpThread) {
        if (m_fileOpThread->isRunning()) {
            m_fileOpThread->terminate();
            m_fileOpThread->wait();
        }
    }
}


//-----------------------------------------------------------------------------
// Private slots
//-----------------------------------------------------------------------------

void FileManager::fileOperationErrorSlot(const QString &message)
{
    m_fileOpThread = nullptr;
    QMessageBox::critical(nullptr, tr("File Error"), message);

    emit fileOpFailed();
}

void FileManager::fileOperationFinishedSlot(const QString &srcFileName,
                                            const QString &destFileName,
                                            int op)
{
    m_fileOpThread = nullptr;

    switch (op) {
    case FileTask::CopyOp:
    {
        QString fileName;
        QFileInfo info(srcFileName);
        fileName = info.baseName();
        if (!info.suffix().isEmpty())
            fileName.append("." + info.completeSuffix());

        m_metadataEngine->addContentFile(fileName, destFileName,
                                         info.absoluteDir().absolutePath());
        emit addFileCompletedSignal(destFileName);
    }
        break;
    case FileTask::RemoveOp:
        m_metadataEngine->removeContentFile(
                    m_metadataEngine->getContentFileId(srcFileName));
        emit removeFileCompletedSignal(srcFileName);
        break;
    }
}


//-----------------------------------------------------------------------------
// Private
//-----------------------------------------------------------------------------

void FileManager::createFileThreadConnections(QThread *thread,
                                              FileTask *fileTask)
{

    //thread start and stop
    connect(thread, SIGNAL(started()),
            fileTask, SLOT(startFileOp()));
    connect(fileTask, SIGNAL(finishedSignal(QString,QString,int)),
            thread, SLOT(quit()));
    connect(fileTask, SIGNAL(errorSignal(QString)),
            thread, SLOT(quit()));

    //fileTask delete
    connect(fileTask, SIGNAL(finishedSignal(QString,QString,int)),
            fileTask, SLOT(deleteLater()));
    connect(fileTask, SIGNAL(errorSignal(QString)),
            fileTask, SLOT(deleteLater()));

    //thread delete
    connect(thread, SIGNAL(finished()),
            thread, SLOT(deleteLater()));

    //fileTask signals
    connect(fileTask, SIGNAL(errorSignal(QString)),
            this, SLOT(fileOperationErrorSlot(QString)));
    connect(fileTask, SIGNAL(finishedSignal(QString,QString,int)),
            this, SLOT(fileOperationFinishedSlot(QString,QString,int)));
}

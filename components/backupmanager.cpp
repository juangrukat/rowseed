/*
 *  Copyright (c) 2012 Giorgio Wicklein <giowckln@gmail.com>
 */

//-----------------------------------------------------------------------------
// Hearders
//-----------------------------------------------------------------------------

#include "backupmanager.h"
#include "filemanager.h"
#include "databasemanager.h"
#include <QSaveFile>
#include <QLockFile>
#include <QJsonDocument>
#include <QJsonObject>
#include "settingsmanager.h"
#include <QTemporaryDir>
#include <QCryptographicHash>
#include <QSqlDatabase>
#include <QSqlQuery>
#include <QSqlError>
#include <QUuid>
#include <QDir>
#include <QDateTime>
#include <QRegularExpression>
#include <QSet>
#include "../utils/definitionholder.h"

#include <QtCore/QCoreApplication>
#include <QtCore/QThread>
#include <QtCore/QDataStream>
#include <QtCore/QFile>
#include <QtCore/QMap>
#include <QtCore/QStringList>


//-----------------------------------------------------------------------------
// BackupTask
//-----------------------------------------------------------------------------

BackupTask::BackupTask(const QString &filesDir,
                       const QString &databasePath,
                       QObject *parent)
    : QObject(parent), m_currentOp(ExportOp)
{
    m_filesDir = filesDir;
    m_dbPath = databasePath;

    m_magicNumber = 0x53594D50; //SYMP

}

BackupTask::~BackupTask()
{
}

void BackupTask::configureTask(const QString &path, BackupOp operation)
{
    m_path = path;
    m_currentOp = operation;
}

void BackupTask::startBackupTask()
{
    bool error = false;
    QString errMessage;

    switch (m_currentOp) {
    case ExportOp:
        error = !fullExport(m_path, errMessage);
        break;
    case ImportOp:
        error = !fullImport(m_path, errMessage);
        break;
    default:
        break;
    }

    if (error) {
        emit errorSignal(errMessage);
        return;
    }

    emit finishedSignal(m_currentOp, m_restoredPath);
}

namespace {
constexpr quint32 LocalSnapshot = 0x52535732;
constexpr quint32 CheckedArchive = 0x52535731;

bool safeName(const QString &name)
{
    return !name.isEmpty() && name != "." && name != ".." && name != "database"
        && !name.contains('/') && !name.contains('\\') && !name.contains(':')
        && !name.contains(';') && !name.contains(QChar::Null);
}

struct Connection {
    QString id = QUuid::createUuid().toString();
    QSqlDatabase db = QSqlDatabase::addDatabase("QSQLITE", id);
    ~Connection() {
        db = QSqlDatabase();
        QSqlDatabase::removeDatabase(id);
    }
    bool open(const QString &path) {
        db.setConnectOptions("QSQLITE_OPEN_READONLY;QSQLITE_BUSY_TIMEOUT=5000");
        db.setDatabaseName(path);
        return db.open();
    }
};

bool inspect(const QString &path, QSet<QString> &names)
{
    Connection connection;
    if (!connection.open(path)) return false;
    QSqlQuery q(connection.db);
    if (!q.exec("PRAGMA trusted_schema=OFF") || !q.exec("PRAGMA integrity_check") || !q.next() || q.value(0) != "ok"
        || !q.exec("SELECT value FROM symphytum_info WHERE key='db_version'")
        || !q.next() || q.value(0).toInt() < 1
        || q.value(0).toInt() > DefinitionHolder::DATABASE_VERSION
        || !q.exec("SELECT _id,table_name,name,type FROM collections LIMIT 0")
        || !q.exec("SELECT hash_name FROM files")) return false;
    while (q.next()) {
        const QString name = q.value(0).toString();
        if (!safeName(name)) return false;
        names.insert(name);
    }
    return !q.lastError().isValid();
}

bool transfer(QFile &src, QIODevice &dst, qint64 remaining, QCryptographicHash &hash)
{
    while (remaining > 0) {
        if (QThread::currentThread()->isInterruptionRequested()) return false;
        const auto block = src.read(qMin<qint64>(remaining, 1024 * 1024));
        if (block.isEmpty() || dst.write(block) != block.size()) return false;
        hash.addData(block);
        remaining -= block.size();
    }
    return true;
}

// Rotation reads the small attachment manifest without decoding the inline DB.
// A malformed manifest freezes pruning. Full health checks also stream the bytes.
bool references(const QString &path, QSet<QByteArray> &objects, bool verify)
{
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) return false;
    QDataStream in(&file);
    quint32 magic = 0, count = 0;
    in >> magic >> count;
    if (magic != LocalSnapshot) return magic == CheckedArchive || magic == 0x53594D50;
    if (!count || count > file.size()/45) return false;
    QCryptographicHash manifest(QCryptographicHash::Sha256);
    for (quint32 i = 0; i < count; ++i) {
        quint32 length = 0;
        in >> length;
        if (!length || length > 4096) return false;
        const auto key = file.read(length);
        qint64 size = -1;
        in >> size;
        if (in.status() != QDataStream::Ok || size < 0) return false;
        QByteArray expected;
        if (!i) {
            if (key != "database" || size > file.size()-file.pos()) return false;
            if (verify) {
                QCryptographicHash db(QCryptographicHash::Sha256);
                db.addData(key);
                while (size) {
                    const auto block = file.read(qMin<qint64>(size,1024*1024));
                    if (block.isEmpty()) return false;
                    db.addData(block);
                    size -= block.size();
                }
                expected = db.result();
            } else if (!file.seek(file.pos()+size)) return false;
        }
        const auto digest = file.read(32);
        if (digest.size() != 32 || (!expected.isEmpty() && digest != expected)) return false;
        manifest.addData(key);
        manifest.addData(digest);
        if (!i || objects.contains(digest)) continue;
        if (verify) {
            QFile blob(QFileInfo(path).dir().filePath("objects/" + QString::fromLatin1(digest.toHex())));
            QCryptographicHash hash(QCryptographicHash::Sha256);
            if (QFileInfo(blob).isSymLink() || !blob.open(QIODevice::ReadOnly) || blob.size() != size
                || !hash.addData(&blob) || hash.result() != digest) return false;
        }
        objects.insert(digest);
    }
    return file.read(32) == manifest.result() && file.atEnd();
}

QString fileStamp(const QFileInfo &file)
{
    return QString::number(file.size()) + "/" + QString::number(file.lastModified().toMSecsSinceEpoch())
        + "/" + QString::number(file.metadataChangeTime().toMSecsSinceEpoch());
}

}

bool BackupTask::fullExport(const QString &destPath, QString &error, bool incremental)
{
    error = tr("Could not create a consistent snapshot.");
    QTemporaryDir temp;
    const QString snapshot = temp.filePath("data.db");
    const auto destInfo = QFileInfo(destPath);
    if (!temp.isValid() || destInfo.isSymLink() || destInfo == QFileInfo(m_dbPath)
        || destInfo.absoluteFilePath().startsWith(QFileInfo(m_dbPath).absoluteFilePath() + "-")
        || QFileInfo(destPath).absoluteDir() == QDir(m_filesDir)) return false;
    {
        Connection connection;
        if (!connection.open(m_dbPath)) return false;
        QSqlQuery q(connection.db);
        if (!q.prepare("VACUUM INTO ?")) return false;
        q.addBindValue(snapshot);
        if (!q.exec()) return false;
    }
    QSet<QString> names;
    if (!inspect(snapshot, names)) return false;
    QStringList entries = names.values();
    entries.prepend("database");
    QSaveFile dest(destPath);
    error = tr("Cannot write backup to %1").arg(destPath);
    if (!dest.open(QIODevice::WriteOnly)) return false;
    QDataStream out(&dest);
    const QDir blobs(QFileInfo(destPath).dir().filePath("objects"));
    if (incremental && (QFileInfo(blobs.path()).isSymLink() || !QDir().mkpath(blobs.path()))) return false;
    QFile inventory(blobs.filePath(".inventory"));
    QJsonObject previous, updated;
    if (incremental && !QFileInfo(inventory).isSymLink() && inventory.open(QIODevice::ReadOnly)) {
        const auto digest = inventory.read(32);
        const auto data = inventory.readAll();
        if (QCryptographicHash::hash(data,QCryptographicHash::Sha256) == digest)
            previous = QJsonDocument::fromJson(data).object();
        inventory.close();
    }
    out << (incremental ? LocalSnapshot : CheckedArchive) << quint32(entries.size());
    QCryptographicHash manifest(QCryptographicHash::Sha256);
    int done = 0;
    for (const QString &name : entries) {
        QFile file(done ? QDir(m_filesDir).filePath(name) : snapshot);
        error = tr("Could not back up %1").arg(name);
        if (QFileInfo(file).isSymLink() || !file.open(QIODevice::ReadOnly)) return false;
        const QByteArray key = name.toUtf8();
        const auto size = file.size();
        out << quint32(key.size());
        if (dest.write(key) != key.size()) return false;
        out << size;
        QCryptographicHash hash(QCryptographicHash::Sha256);
        if (!incremental || !done) hash.addData(key);
        QByteArray digest;
        if (incremental && done) {
            const auto stamp = fileStamp(QFileInfo(file));
            const auto cached = previous.value(name).toObject();
            if (cached.value("source").toString() == stamp)
                digest = QByteArray::fromHex(cached.value("digest").toString().toLatin1());
            if (digest.size() != 32) {
                if (!hash.addData(&file)) return false;
                digest = hash.result();
            }
            const QString object = blobs.filePath(QString::fromLatin1(digest.toHex()));
            const QFileInfo info(object);
            if (info.isSymLink()) return false;
            if (!info.exists()) {
                QSaveFile copy(object);
                QCryptographicHash check(QCryptographicHash::Sha256);
                if (!file.seek(0) || !copy.open(QIODevice::WriteOnly)
                    || !transfer(file, copy, size, check) || check.result() != digest
                    || !copy.commit()) return false;
            } else if (info.size() != size || cached.value("object").toString() != fileStamp(info)
                       || cached.value("digest").toString() != QString::fromLatin1(digest.toHex())) {
                QFile existing(object);
                QCryptographicHash check(QCryptographicHash::Sha256);
                if (!existing.open(QIODevice::ReadOnly) || !check.addData(&existing)
                    || check.result() != digest) return false;
            }
            if (fileStamp(QFileInfo(file)) != stamp) return false;
            updated.insert(name,QJsonObject{{"source",stamp},{"object",fileStamp(QFileInfo(object))},
                                           {"digest",QString::fromLatin1(digest.toHex())}});
        } else {
            if (!transfer(file, dest, size, hash)) return false;
            digest = hash.result();
        }
        if (dest.write(digest) != 32 || out.status() != QDataStream::Ok) return false;
        manifest.addData(key);
        manifest.addData(digest);
        emit progressSignal(++done, entries.size());
    }
    if (dest.write(manifest.result()) != 32) return false;
    error = tr("Could not finish writing %1.").arg(destPath);
    if (QThread::currentThread()->isInterruptionRequested() || !dest.commit()) return false;
    if (incremental && !QFileInfo(inventory).isSymLink()) {
        const auto data = QJsonDocument(updated).toJson(QJsonDocument::Compact);
        QSaveFile index(inventory.fileName());
        if (index.open(QIODevice::WriteOnly)
            && index.write(QCryptographicHash::hash(data,QCryptographicHash::Sha256)) == 32
            && index.write(data) == data.size()) index.commit();
    }
    return true;
}

bool BackupTask::fullImport(const QString &path, QString &error)
{
    error = tr("Incomplete or invalid backup. Your current workspace is unchanged.");
    QFile src(path);
    if (!src.open(QIODevice::ReadOnly)) return false;
    QDataStream in(&src);
    quint32 magic = 0, count = 0;
    in >> magic >> count;
    const bool incremental = magic == LocalSnapshot;
    const bool legacy = magic == quint32(m_magicNumber);
    QList<QPair<QString, qint64>> entries;
    if (legacy) {
        qint64 offset = 0;
        in >> offset;
        if (count > quint32(DefinitionHolder::DATABASE_VERSION) || offset <= 16 || offset > src.size()-4
            || src.size()-offset > 64*1024*1024 || !src.seek(offset)) return false;
        quint32 length = 0;
        in >> length;
        if (length != src.size()-src.pos() || !src.seek(offset)) return false;
        QString metadata;
        in >> metadata;
        qint64 previous = 16;
        for (const auto &entry : metadata.split(';', Qt::SkipEmptyParts)) {
            const auto pair = entry.split(':');
            if (pair.size() != 2) return false;
            const auto start = pair.first().toLongLong();
            if (start < previous || start > offset || (entries.isEmpty() && start != 16)) return false;
            if (!entries.isEmpty()) entries.last().second = start-previous;
            entries.append(qMakePair(pair.last(), offset-start));
            previous = start;
        }
        count = entries.size();
        if (!src.seek(16)) return false;
    } else if (!incremental && magic != CheckedArchive) return false;
    if (!count || in.status() != QDataStream::Ok) return false;

    // Publish a separate workspace only after every file and the database pass.
    QTemporaryDir stage(QFileInfo(m_dbPath).dir().filePath(".restore-XXXXXX"));
    if (!stage.isValid() || !QDir(stage.path()).mkdir("files")) return false;
    QSet<QString> expected;
    QCryptographicHash manifest(QCryptographicHash::Sha256);
    for (quint32 i = 0; i < count; ++i) {
        QString name;
        qint64 size = 0;
        if (legacy) {
            name = entries.at(i).first;
            size = entries.at(i).second;
        } else {
            quint32 length = 0;
            in >> length;
            if (!length || length > 4096) return false;
            name = QString::fromUtf8(src.read(length));
            in >> size;
        }
        if (in.status() != QDataStream::Ok || size < 0 || (!(incremental && i) && size > src.size()-src.pos())
            || (i ? !expected.remove(name) : name != "database")) return false;
        QFile file(stage.filePath(i ? "files/" + name : QString("data.db")));
        QCryptographicHash hash(QCryptographicHash::Sha256);
        if (!incremental || !i) hash.addData(name.toUtf8());
        if (!file.open(QIODevice::WriteOnly | QIODevice::NewOnly)) return false;
        if (incremental && i) {
            const auto digest = src.read(32);
            QFile blob(QFileInfo(path).dir().filePath("objects/" + QString::fromLatin1(digest.toHex())));
            if (!blob.open(QIODevice::ReadOnly) || blob.size() != size
                || !transfer(blob, file, size, hash) || hash.result() != digest) return false;
        } else if (!transfer(src, file, size, hash)
                   || (!legacy && src.read(32) != hash.result())) return false;
        manifest.addData(name.toUtf8());
        manifest.addData(hash.result());
        if (!file.flush()) return false;
        file.close();
        if (!i && !inspect(file.fileName(), expected)) return false;
        emit progressSignal(i+1, count);
    }
    if (!expected.isEmpty() || (!legacy && (src.read(32) != manifest.result() || !src.atEnd()))
        || QThread::currentThread()->isInterruptionRequested()) return false;
    const auto target = QFileInfo(m_dbPath).dir().filePath("Restored-" + QFileInfo(stage.path()).fileName().right(6));
    if (!QDir().rename(stage.path(), target)) return false;
    stage.setAutoRemove(false);
    m_restoredPath = target;
    return true;
}

//-----------------------------------------------------------------------------
// Public
//-----------------------------------------------------------------------------

QString BackupManager::recoveryPoint(const QString &reason)
{
    const auto path = DatabaseManager::getInstance().getDatabasePath();
    const auto root = QFileInfo(path).dir();
    QDir dir(root.filePath("backups"));
    if (!QDir().mkpath(dir.path())) return tr("Could not create the backup directory.");
    QLockFile lock(dir.filePath(".snapshot.lock"));
    if (!lock.tryLock(5000)) return tr("A backup is already running.");
    const auto name = QDateTime::currentDateTime().toString("yyyyMMdd-HHmmss-zzz");
    BackupTask task(root.filePath("files"), path);
    QString error;
    if (!task.saveAutomatic(dir.filePath(reason + "-" + name + ".syb"), error))
        return error;
    return {};
}

QString BackupManager::automaticSnapshot(const QString &database, const QString &folder, int keep)
{
    QDir dir(folder);
    if (!dir.mkpath(".")) return tr("Cannot create backup folder %1").arg(folder);
    QLockFile lock(dir.filePath(".snapshot.lock"));
    if (!lock.tryLock(5000)) return tr("A backup is already running.");
    const auto stamp = QDateTime::currentDateTime().toString("yyyyMMdd-HHmmss-zzz");
    const auto destination = dir.filePath("rowseed-" + stamp + ".syb");
    BackupTask task(QFileInfo(database).dir().filePath("files"), database);
    QString error;
    if (!task.saveAutomatic(destination,error)) return error;
    // Only collect objects proven to belong to expired automatic snapshots.
    const QRegularExpression pattern(R"(^rowseed-\d{8}-\d{6}-\d{3}\.syb$)");
    const auto candidates = dir.entryInfoList({"*.syb"},QDir::Files | QDir::Hidden,QDir::Name | QDir::Reversed);
    QSet<QByteArray> retained, expired;
    QStringList remove;
    int remaining = qMax(1,keep)-1;
    for (const auto &candidate : candidates) {
        const auto path = candidate.absoluteFilePath();
        QFile file(path);
        if (candidate.isSymLink() || !file.open(QIODevice::ReadOnly))
            return tr("Backup saved. Cannot safely rotate %1.").arg(path);
        QDataStream header(&file);
        quint32 magic = 0;
        header >> magic;
        file.close();
        if (magic == CheckedArchive || magic == 0x53594D50) continue;
        const bool retire = pattern.match(candidate.fileName()).hasMatch()
            && path != QFileInfo(destination).absoluteFilePath() && remaining-- <= 0;
        if (!references(path, retire ? expired : retained, false))
            return tr("Backup saved. Rotation stopped at invalid snapshot %1.").arg(path);
        if (retire) remove << path;
    }
    for (const auto &path : remove)
        if (!QFile::remove(path)) return tr("Could not rotate %1").arg(path);
    expired.subtract(retained);
    for (const auto &digest : std::as_const(expired)) {
        QFile file(dir.filePath("objects/" + QString::fromLatin1(digest.toHex())));
        if (file.exists() && !QFileInfo(file).isSymLink() && !file.remove())
            return tr("Could not remove expired object %1").arg(file.fileName());
    }
    return {};
}

QString BackupManager::verifySnapshots(const QString &folder)
{
    QSet<QByteArray> checked;
    const auto files = QDir(folder).entryInfoList({"*.syb"},QDir::Files | QDir::Hidden);
    for (const auto &file : files)
        if (!references(file.absoluteFilePath(),checked,true))
            return tr("Snapshot verification failed for %1").arg(file.absoluteFilePath());
    return {};
}

QString BackupManager::healthReport()
{
    const auto path = DatabaseManager::getInstance().getDatabasePath();
    QSet<QString> names;
    if (!inspect(path, names)) return tr("Database integrity or file catalog check failed.");
    QDir files(QFileInfo(path).dir().filePath("files"));
    QSet<QString> present;
    for (const auto &name : files.entryList(QDir::Files | QDir::NoSymLinks | QDir::Hidden))
        present.insert(name);
    const auto failure = verifySnapshots(QFileInfo(path).dir().filePath("backups"));
    if (!failure.isEmpty()) return failure;
    const auto location = SettingsManager().restoreProperty("destination","backup").toString();
    if (!location.isEmpty()) {
        const auto key = QCryptographicHash::hash(path.toUtf8(),QCryptographicHash::Sha256).toHex().left(16);
        const auto external = QDir(location).filePath("Rowseed-" + QString::fromLatin1(key));
        if (!QDir(external).exists()) return tr("Backup folder unavailable: %1").arg(external);
        const auto issue = verifySnapshots(external);
        if (!issue.isEmpty()) return issue;
    }
    const int detached = FileManager().orphanDatabaseFileList().size();
    const auto missing = names - present;
    const auto extra = present - names;
    return tr("Database integrity check passed.\n%1 catalogued files · %2 missing · %3 outside the catalog · %4 detached from active records\n%5")
        .arg(names.size()).arg(missing.size()).arg(extra.size()).arg(detached)
        .arg((missing.values() + extra.values()).mid(0, 15).join('\n'));
}

BackupManager::BackupManager(QObject *parent) :
    QObject(parent), m_backupTaskThread(nullptr)
{
    FileManager fm(this);
    m_fileDirPath = fm.getFilesDirectory();
    m_databasePath = DatabaseManager::getInstance().getDatabasePath();
}

BackupManager::~BackupManager()
{
    stopBackupTask();

    if (m_backupTaskThread)
        delete m_backupTaskThread;
}

void BackupManager::startExport(const QString &destFilePath)
{
    if (m_backupTaskThread) return;
    m_backupTaskThread = new QThread;
    BackupTask *backupTask = new BackupTask(m_fileDirPath, m_databasePath);

    backupTask->configureTask(destFilePath);

    backupTask->moveToThread(m_backupTaskThread);
    createBackupThreadConnections(m_backupTaskThread, backupTask);

    m_backupTaskThread->start();
}

void BackupManager::startImport(const QString &importFilePath)
{
    if (m_backupTaskThread) return;
    m_backupTaskThread = new QThread;
    BackupTask *backupTask = new BackupTask(m_fileDirPath, m_databasePath);

    //config task
    backupTask->configureTask(importFilePath, BackupTask::ImportOp);

    backupTask->moveToThread(m_backupTaskThread);
    createBackupThreadConnections(m_backupTaskThread, backupTask);

    m_backupTaskThread->start();
}


//-----------------------------------------------------------------------------
// Public slots
//-----------------------------------------------------------------------------

void BackupManager::stopBackupTask()
{
    if (m_backupTaskThread) {
        if (m_backupTaskThread->isRunning()) {
            m_backupTaskThread->requestInterruption();
            m_backupTaskThread->quit();
            m_backupTaskThread->wait();
        }
    }
}


//-----------------------------------------------------------------------------
// Private slots
//-----------------------------------------------------------------------------

void BackupManager::backupTaskErrorSlot(const QString &message)
{
    m_backupTaskThread = 0;
    emit backupTaskFailed(message);
}

void BackupManager::backupTaskFinishedSlot(int op, const QString &path)
{
    m_backupTaskThread = 0;

    switch (op) {
    case BackupTask::ExportOp:
        emit exportCompleted();
        break;
    case BackupTask::ImportOp:
        emit importCompleted(path);
        break;
    }
}


//-----------------------------------------------------------------------------
// Private
//-----------------------------------------------------------------------------

void BackupManager::createBackupThreadConnections(QThread *thread,
                                                  BackupTask *backupTask)
{
    //thread start and stop
    connect(thread, SIGNAL(started()),
            backupTask, SLOT(startBackupTask()));
    connect(backupTask, SIGNAL(finishedSignal(int,QString)),
            thread, SLOT(quit()));
    connect(backupTask, SIGNAL(errorSignal(QString)),
            thread, SLOT(quit()));

    //backupTask delete
    connect(backupTask, SIGNAL(finishedSignal(int,QString)),
            backupTask, SLOT(deleteLater()));
    connect(backupTask, SIGNAL(errorSignal(QString)),
            backupTask, SLOT(deleteLater()));

    //thread delete
    connect(thread, SIGNAL(finished()),
            thread, SLOT(deleteLater()));

    //backupTask signals
    connect(backupTask, SIGNAL(errorSignal(QString)),
            this, SLOT(backupTaskErrorSlot(QString)));
    connect(backupTask, SIGNAL(finishedSignal(int,QString)),
            this, SLOT(backupTaskFinishedSlot(int,QString)));
    connect(backupTask, SIGNAL(progressSignal(int,int)),
            this, SIGNAL(progressSignal(int,int)));
}

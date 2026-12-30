/**
  * \class FileManager
  * \brief This class handles all operation related to storage of files
  *        that belong to database content data. Files which are added
  *        as content data are not stored directly in the sqlite database
  *        instead there are just copied to a directory and linked to
  *        a database table. This class handles all operations such
  *        as adding and removing local attachments.
  * \author Giorgio Wicklein - GIOWISYS Software
  * \date 28/08/2012
  */

#ifndef FILEMANAGER_H
#define FILEMANAGER_H


//-----------------------------------------------------------------------------
// Headers
//-----------------------------------------------------------------------------

#include <QtCore/QObject>
#include <functional>


//-----------------------------------------------------------------------------
// Forward declarations
//-----------------------------------------------------------------------------

class FileTask : public QObject
{
    Q_OBJECT
public:
    enum FileOp {
        CopyOp,
        RemoveOp
    };
    FileTask(const QString &filesDir, QObject *parent = nullptr);
    ~FileTask();
    void configureTask(const QString &srcfileName,
                       const QString &destFileName = QString(),
                       FileOp operation = RemoveOp);
public slots:
    void startFileOp();
signals:
    void finishedSignal(const QString &srcFileName,
                        const QString &destFileName,
                        int operation);
    void errorSignal(const QString &message);
private:
    QString m_srcFileName;
    QString m_destFileName;
    FileOp m_currentOp;
    QString m_filesDir;
};

class MetadataEngine;
class QPixmap;
class QSize;


//-----------------------------------------------------------------------------
// FileManager
//-----------------------------------------------------------------------------

class FileManager : public QObject
{
    Q_OBJECT

public:
    explicit FileManager(QObject *parent = nullptr);
    ~FileManager();
    
    /** Return directory where db content files are saved */
    QString getFilesDirectory();
    static QPixmap imagePreview(const QString &filePath, const QSize &maximum);
    static QString imageFilter();
    // One record per local file. Empty result means the whole batch committed.
    QString importLibraryFiles(int collection, const QStringList &paths, QList<int> *recordIds = nullptr,
                               const std::function<bool(const QStringList &, const QStringList &)> &copyBatch = {});
    int copyLocalAttachment(int fileId);
    void discardLocalAttachment(int fileId);

    /** Return a list of files that are not in db but in local files dir */
    QStringList unneededLocalFileList();

    /** Return a list of files that are in database's file table but not used in records */
    QStringList orphanDatabaseFileList();

    /**
     * Start an async file add process.
     * This method is used to add external user files to the database
     * (saved in the files dir). When adding a file, the specified file
     * is copied (asnyc) and added to the database files table, where all
     * files are referenced. This method is async because big files may take
     * a while to be copied. Once completed, the addFileCompleted() signal is
     * emitted.
     */
    void startAddFile(const QString &file);

    /**
     * Start an async file remove process.
     * This method is used to remove user files from the database.
     * When removing a file, the specified file
     * is deleted (asnyc) and removed from the database files table, where all
     * files are referenced. This method is async because big files may take
     * a while to be deleted. Once completed, the removeFileCompleted() signal is
     * emitted.
     */
    void startRemoveFile(const QString &file);

    /** Open a local attachment with its default application. */
    void openContentFile(const QString &file);

    /** Delete all content files saved in the files directory */
    void removeAllFiles();

    /** Get all local files that are in the files directory (not from db) */
    QStringList getAllLocalFiles();

    /** Remove an attachment record from the files table. */
    void removeFileMetadata(const int fileId);

public slots:
    /** Stop the file operation thread if running */
    void stopFileOp();

signals:
    /** This signal is emitted when a startAddFile() request completes */
    void addFileCompletedSignal(const QString &file);

    /** This signal is emitted when a startRemoveFile() request completes */
    void removeFileCompletedSignal(const QString &file);

    /** Emitted when an error occurred during file op */
    void fileOpFailed();

private slots:
    void fileOperationErrorSlot(const QString &message);
    void fileOperationFinishedSlot(const QString &srcFileName,
                                   const QString &destFileName,
                                   int op);

private:
    void createFileThreadConnections(QThread *thread, FileTask *fileTask);

    QString m_fileDirPath; /**< The path where content data files are saved */
    QThread *m_fileOpThread;
    MetadataEngine *m_metadataEngine;
};

#endif // FILEMANAGER_H

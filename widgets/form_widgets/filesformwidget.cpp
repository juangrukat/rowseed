/*
 *  Copyright (c) 2012 Giorgio Wicklein <giowckln@gmail.com>
 */

//-----------------------------------------------------------------------------
// Hearders
//-----------------------------------------------------------------------------

#include "filesformwidget.h"
#include "../../components/metadataengine.h"
#include "../../components/filemanager.h"
#include "../../components/audiocapture.h"
#include "../../utils/metadatapropertiesparser.h"
#include "../../utils/formwidgetvalidator.h"
#include "../mainwindow.h"

#include <QtWidgets/QLabel>
#include <QtWidgets/QVBoxLayout>
#include <QtWidgets/QHBoxLayout>
#include <QtCore/QVariant>
#include <QtWidgets/QPushButton>
#include <QtWidgets/QFrame>
#include <QtWidgets/QFileDialog>
#include <QtCore/QDir>
#include <QtCore/QProcess>
#include <QtWidgets/QPushButton>
#include <QShortcut>
#include <QtCore/QFile>
#include <QtCore/QDateTime>
#include <QtWidgets/QProgressDialog>
#include <QtWidgets/QMenu>
#include <QAction>
#include <QtGui/QContextMenuEvent>
#include <QtGui/QMouseEvent>
#include <QtWidgets/QMessageBox>
#include <QtGui/QDesktopServices>
#include <QtCore/QUrl>
#include <QtCore/QMimeData>
#include <QtCore/QList>
#include <QtWidgets/QFileIconProvider>
#include <QtWidgets/QApplication>
#include <QtGui/QDragEnterEvent>
#include <QtGui/QDropEvent>
#include <QtWidgets/QToolButton>
#include <QtWidgets/QHeaderView>
#include <QtWidgets/QTableWidgetItem>
#include <QtCore/QEventLoop>
#include <QtWidgets/QApplication>
#include <QUndoStack>
#include <QtGui/QDrag>
#include <QDialog>
#include <QImageReader>
#include <QInputDialog>
#include <QLineEdit>
#include <QMediaPlayer>
#if QT_VERSION >= QT_VERSION_CHECK(6, 0, 0)
#include <QAudioOutput>
#endif
#include <QSoundEffect>
#include <QMimeDatabase>
#include <algorithm>


//-----------------------------------------------------------------------------
// FilesTableWidget
//-----------------------------------------------------------------------------

FilesTableWidget::FilesTableWidget(QWidget *parent) :
    QTableWidget(parent)
{

}

FilesTableWidget::~FilesTableWidget()
{
}

void FilesTableWidget::startDrag(Qt::DropActions supportedActions)
{
    Q_UNUSED(supportedActions);

    QModelIndexList rowIndexes = this->selectionModel()->selectedRows();
    QList<int> rowList;
    foreach(QModelIndex index, rowIndexes) {
        rowList.append(index.row());
    }

    //get files
    FileManager fm(this);
    QStringList fileList;
    foreach (int row, rowList) {
        bool ok;
        int id = this->item(row, 0)->text().toInt(&ok);
        if (!ok) continue;

        QString fileName, hashName, origDirPath;
        QDateTime dateAdded;
        MetadataEngine::getInstance().getContentFile(id, fileName, hashName,
                                                     dateAdded, origDirPath);

        QString filePath = fm.getFilesDirectory() + hashName;
        if (filePath.isEmpty()) continue;
        fileList.append(filePath);
    }

    //set drag pixmap
    QPixmap dragPixmap;
    if (fileList.size()) {
        dragPixmap = QFileIconProvider().
                icon(QFileInfo(fileList.at(0))).
                pixmap(64, 64);
    }
    QMimeData *mimeData = new QMimeData;
    QList<QUrl> urls;
    foreach (QString path, fileList) {
        urls.append(QUrl::fromLocalFile(path));
    }
    mimeData->setUrls(urls);

    QDrag *drag = new QDrag(this);
    drag->setMimeData(mimeData);
    drag->setPixmap(dragPixmap);
    drag->setHotSpot(QPoint(dragPixmap.width()/2, dragPixmap.height()/2));
    drag->exec(Qt::CopyAction, Qt::CopyAction);
}


//-----------------------------------------------------------------------------
// Public
//-----------------------------------------------------------------------------

FilesFormWidget::FilesFormWidget(QWidget *parent) :
    AbstractFormWidget(parent),
    m_showType(false), m_showDate(false), m_showOrigDirPath(false)
{
    m_fieldNameLabel = new QLabel("Invalid Name", this);

    //static styling
    m_fieldNameLabel->setStyleSheet("QLabel { color: palette(mid); font-size: 12px; font-weight: 600; }");

    //no files label
    m_noFilesLabel = new QLabel(this);
    m_noFilesLabel->setWordWrap(true);
    m_noFilesLabel->setText(tr("<i>No files present<br>Drag files here to import "
                               " them or click the add button</i>"));
    m_noFilesLabel->setStyleSheet("QLabel { color: palette(mid); }");
    m_noFilesLabel->setAlignment(Qt::AlignCenter);
    m_noFilesLabel->setSizePolicy(QSizePolicy::MinimumExpanding,
                                  QSizePolicy::MinimumExpanding);

    //toolbar frame
    QFrame *toolbarFrame = new QFrame(this);
    QHBoxLayout *toolbarLayout = new QHBoxLayout(toolbarFrame);
    m_addButton = new QToolButton(toolbarFrame);
    m_addButton->setIcon(QIcon(":/images/icons/add.png"));
    m_addButton->setToolTip(tr("Add file"));
    m_removeButton = new QToolButton(toolbarFrame);
    m_removeButton->setIcon(QIcon(":/images/icons/remove.png"));
    m_removeButton->setToolTip(tr("Remove file"));
    m_exportButton = new QToolButton(toolbarFrame);
    m_exportButton->setIcon(QIcon(":/images/icons/export.png"));
    m_exportButton->setToolTip(tr("Export file"));
    toolbarLayout->addWidget(m_addButton);
    toolbarLayout->addWidget(m_removeButton);
    toolbarLayout->addWidget(m_exportButton);
    m_moveUp = new QToolButton(toolbarFrame);
    m_moveDown = new QToolButton(toolbarFrame);
    m_moveUp->setIcon(QIcon(":/images/icons/up.png"));
    m_moveDown->setIcon(QIcon(":/images/icons/down.png"));
    m_moveUp->setToolTip(tr("Move image up"));
    m_moveDown->setToolTip(tr("Move image down"));
    m_moveUp->hide();
    m_moveDown->hide();
    toolbarLayout->addWidget(m_moveUp);
    toolbarLayout->addWidget(m_moveDown);
    m_recordButton = new QToolButton(toolbarFrame);
    m_recordButton->setText(tr("Record"));
    m_recordButton->setToolTip(tr("Record audio"));
    m_cancelCaptureButton = new QToolButton(toolbarFrame);
    m_cancelCaptureButton->setText(tr("Discard"));
    m_cancelCaptureButton->setToolTip(tr("Discard this recording"));
    m_stopPlaybackButton = new QToolButton(toolbarFrame);
    m_stopPlaybackButton->setText(tr("Stop playback"));
    for (auto *button : {m_recordButton, m_cancelCaptureButton, m_stopPlaybackButton}) {
        button->hide();
        toolbarLayout->addWidget(button);
    }
    connect(m_recordButton, &QToolButton::clicked, this, &FilesFormWidget::toggleRecording);
    connect(m_cancelCaptureButton, &QToolButton::clicked, this, [this] { stopRecording(false); });
    connect(m_stopPlaybackButton, &QToolButton::clicked, this, &FilesFormWidget::stopAudioPlayback);
    connect(m_moveUp, &QToolButton::clicked, this, [this] { moveImage(-1); });
    connect(m_moveDown, &QToolButton::clicked, this, [this] { moveImage(1); });
    toolbarLayout->addStretch();
    toolbarLayout->setSpacing(0);
    toolbarLayout->setContentsMargins(0, 0, 0, 0);

    //files table
    m_filesTable = new FilesTableWidget(this);
    m_filesTable->setObjectName("filesTable");
    m_filesTable->setStyleSheet("#filesTable {border: none;}");
    m_filesTable->horizontalHeader()->setVisible(false);
    m_filesTable->verticalHeader()->setVisible(false);
    m_filesTable->setEditTriggers(QAbstractItemView::NoEditTriggers);
    m_filesTable->setSelectionBehavior(QAbstractItemView::SelectRows);
    m_filesTable->setDragDropMode(QAbstractItemView::DragOnly);

    //layout
    m_mainLayout = new QVBoxLayout(this);
    m_mainLayout->addWidget(m_fieldNameLabel);
    m_mainLayout->addWidget(m_noFilesLabel);
    m_mainLayout->addWidget(m_filesTable);
    m_mainLayout->addWidget(toolbarFrame);

    //components
    m_metadataEngine = &MetadataEngine::getInstance();

    //contect menu actions
    m_addAction = new QAction(tr("Add files..."), this);
    m_deleteAction = new QAction(tr("Delete files"), this);
    m_exportAction = new QAction(tr("Export files to..."), this);
    m_openAction = new QAction(tr("Open file"), this);
    m_openOriginalDirAction = new QAction(tr("Open original directory path"), this);
    m_renameRecordingAction = new QAction(tr("Rename recording"), this);
    connect(m_renameRecordingAction, &QAction::triggered, this, &FilesFormWidget::renameRecording);

    //context menu connections
    connect(m_addAction, SIGNAL(triggered()),
            this, SLOT(addButtonClicked()));
    connect(m_exportAction, SIGNAL(triggered()),
            this, SLOT(exportButtonClicked()));
    connect(m_deleteAction, SIGNAL(triggered()),
            this, SLOT(removeButtonClicked()));
    connect(m_openAction, SIGNAL(triggered()),
            this, SLOT(fileItemDoubleClicked()));
    connect(m_openOriginalDirAction, &QAction::triggered,
            this, &FilesFormWidget::openOriginalDirContextClicked);

    //connections
    connect(m_filesTable, SIGNAL(itemSelectionChanged()),
            this, SLOT(updateToolActions()));
    connect(m_addButton, SIGNAL(clicked()),
            this, SLOT(addButtonClicked()));
    connect(m_removeButton, SIGNAL(clicked()),
            this, SLOT(removeButtonClicked()));
    connect(m_exportButton, SIGNAL(clicked()),
            this, SLOT(exportButtonClicked()));
    connect(m_filesTable, SIGNAL(cellActivated(int,int)),
            this, SLOT(fileItemDoubleClicked()));

    this->heightUnits = 2;
    this->widthUnits = 2;

    //accept drops
    setAcceptDrops(true);

    updateToolActions();
    setupFocusPolicy();
}

FilesFormWidget::~FilesFormWidget()
{
}

void FilesFormWidget::setFieldName(const QString &name)
{
    m_fieldNameLabel->setText(name);
}

QString FilesFormWidget::getFieldName() const
{
    return m_fieldNameLabel->text();
}

void FilesFormWidget::clearData()
{
    stopRecording(false);
    stopAudioPlayback();
    m_filesTable->setColumnCount(0);
    m_filesTable->setRowCount(0);
    m_filesTable->clear();

    updateFileStatusLabel();
}

void FilesFormWidget::setData(const QVariant &data)
{
    stopRecording(false);
    stopAudioPlayback();
    if (!data.isNull()) {
        QStringList idList = data.toString().split(',',
                                                   Qt::SkipEmptyParts);

        //table size
        int rows = idList.size();
        int columns = 2;
        if (m_showType) columns++;
        if (m_showDate) columns++;
        if (m_showOrigDirPath) columns++;
        if (m_audio) columns++;
        m_filesTable->setRowCount(rows);
        m_filesTable->setColumnCount(columns);
        m_filesTable->setColumnHidden(0, true); //hide ID column

        //strect first column and resize other to contents
        QHeaderView *header = m_filesTable->horizontalHeader();
        header->setSectionResizeMode(1, QHeaderView::Stretch);
        for (int i = 2; i < columns; i++) {
            header->setSectionResizeMode(i, QHeaderView::ResizeToContents);
        }

        for (int i = 0; i < rows; i++) {
            bool ok;
            int id = idList.at(i).toInt(&ok);
            if (!ok) continue;

            addFileToTable(id, i);
        }
    } else {
        clearData();
    }

    updateFileStatusLabel();
}

QVariant FilesFormWidget::getData() const
{
    QString idString;

    int rows = m_filesTable->rowCount();
    for (int i = 0; i < rows; i++) {
        QTableWidgetItem *item = m_filesTable->item(i, 0);
        if (item) {
            idString.append(item->text());
            idString.append(",");
        }
    }

    return idString;
}

void FilesFormWidget::loadMetadataDisplayProperties(const QString &metadata)
{
    MetadataPropertiesParser parser(metadata);
    if (metadata.size() == 0) return;

    m_gallery = parser.getValue("gallery") == "1";
    m_audio = parser.getValue("audio") == "1";
    m_video = parser.getValue("video") == "1";
    if (m_audio) {
        m_noFilesLabel->setText(tr("Record a clip or add an audio file."));
        m_addButton->setToolTip(tr("Add audio files"));
        m_openAction->setText(tr("Play recording"));
        m_recordButton->show();
    }
    if (m_gallery) {
        m_noFilesLabel->setText(tr("Drag images here or use the add button."));
        m_addButton->setToolTip(tr("Add images"));
        m_openAction->setText(tr("Preview image"));
        m_moveUp->show();
        m_moveDown->show();
        m_filesTable->setIconSize(QSize(80, 56));
        m_filesTable->verticalHeader()->setDefaultSectionSize(60);
    }
    if (m_video) {
        m_noFilesLabel->setText(tr("Drag videos here or use the add button."));
        m_addButton->setToolTip(tr("Add videos"));
        m_openAction->setText(tr("Play video"));
        m_moveUp->show();
        m_moveDown->show();
        m_filesTable->setIconSize(QSize(80, 56));
        m_filesTable->verticalHeader()->setDefaultSectionSize(60);
    }

    if (parser.getValue("showFileType") == "1")
        m_showType = true;
    if (m_audio || parser.getValue("showAddedDate") == "1")
        m_showDate = true;
    if (!m_audio && parser.getValue("showOrigDirPath") == "1")
        m_showOrigDirPath = true;
}


//-----------------------------------------------------------------------------
// Protected
//-----------------------------------------------------------------------------

void FilesFormWidget::contextMenuEvent(QContextMenuEvent *event)
{
    //handle event only if pos within image label or no img frame
    if (!isOnValidFilePos(event->pos())) {
        QWidget::contextMenuEvent(event);
        return;
    }

    QMenu menu(this);
    menu.addAction(m_addAction);
    if (m_filesTable->selectionModel()->selectedRows().size() > 0) {
        menu.addAction(m_openAction);
        if (m_audio)
            menu.addAction(m_renameRecordingAction);
        menu.addAction(m_exportAction);
        menu.addAction(m_deleteAction);
        if (m_showOrigDirPath) {
            menu.addSeparator();
            menu.addAction(m_openOriginalDirAction);
        }
    }
    menu.exec(event->globalPos());
}

void FilesFormWidget::dragEnterEvent(QDragEnterEvent *event)
{
    if (event->mimeData()->hasFormat("text/uri-list")) {
        QList<QUrl> urls = event->mimeData()->urls();
        FileManager fm(this);

        //check that files are not dragged from files dir
        foreach (QUrl url, urls) {
            if (url.path().contains(fm.getFilesDirectory()))
                return;
        }

        event->acceptProposedAction();
    }
}

void FilesFormWidget::dropEvent(QDropEvent *event)
{
    if (event->mimeData()->hasUrls()) {
        QList<QUrl> urls = event->mimeData()->urls();
        QStringList fileList;

        foreach (QUrl url, urls) {
            if (url.isLocalFile())
                fileList.append(url.toLocalFile());
        }

        importFiles(fileList);
    }

    event->acceptProposedAction();
}


//-----------------------------------------------------------------------------
// Protected slots
//-----------------------------------------------------------------------------

void FilesFormWidget::validateData()
{
    bool valid;

    QString editMetadata = MetadataEngine::getInstance().getFieldProperties(
                MetadataEngine::EditProperty, getFieldId());
    FormWidgetValidator validator(editMetadata, MetadataEngine::FilesType);
    QString errorMessage;

    valid = validator.validate(getData(), errorMessage);

    if (valid) {
        emit dataEdited();
    } else {
        //inform FormView that the widget needs attention
        //by animating the widget
        emit requiresAttention(errorMessage);
    }
}


//-----------------------------------------------------------------------------
// Private slots
//-----------------------------------------------------------------------------

void FilesFormWidget::updateToolActions()
{
    bool selection = !m_filesTable->selectedItems().isEmpty();

    m_removeButton->setEnabled(selection);
    m_exportButton->setEnabled(selection);
    const auto rows = m_filesTable->selectionModel()->selectedRows();
    const int row = rows.size() == 1 ? rows.first().row() : -1;
    m_moveUp->setEnabled(row > 0);
    m_moveDown->setEnabled(row >= 0 && row + 1 < m_filesTable->rowCount());
}

void FilesFormWidget::addButtonClicked()
{
    QStringList files = QFileDialog::getOpenFileNames(this,
                                                      m_gallery ? tr("Import Images")
                                                                : m_video ? tr("Import Videos")
                                                                          : m_audio ? tr("Import Audio")
                                                                                    : tr("Import Files"),
                                                      QDir::homePath(),
                                                      m_gallery ? FileManager::imageFilter()
                                                                : m_video ? tr("Videos (*.mp4 *.mov *.m4v *.mkv *.avi *.webm);;All Files (*)")
                                                                          : m_audio ? tr("Audio (*.wav *.m4a *.mp3 *.ogg *.flac *.aac *.aiff)") : QString());
    if (files.isEmpty())
        return;

    importFiles(files);
}

void FilesFormWidget::removeButtonClicked()
{
    //ask for confirmation
    QMessageBox box(QMessageBox::Warning, tr("Delete Files"),
                    tr("Are you sure you want to delete the selected files?"
                       "<br><br><b>Warning:</b> This cannot be undone!"),
                    QMessageBox::Yes | QMessageBox::No,
                    this);
    box.setDefaultButton(QMessageBox::Yes);
    box.setWindowModality(Qt::WindowModal);
    int r = box.exec();
    if (r == QMessageBox::No) return;

    QModelIndexList rowIndexes = m_filesTable->selectionModel()->selectedRows();
    int size = rowIndexes.size();

    QList<int> rowList;
    foreach(QModelIndex index, rowIndexes) {
        rowList.append(index.row());
    }

    //sort list so that removing from bottom to top works
    std::sort(rowList.begin(), rowList.end());

    FileManager fm(this);
    QEventLoop waitLoop(this);
    bool removed = false;
    connect(&fm, &FileManager::removeFileCompletedSignal, this, [&removed] { removed = true; });
    connect(&fm, SIGNAL(removeFileCompletedSignal(QString)),
            &waitLoop, SLOT(quit()));
    connect(&fm, SIGNAL(fileOpFailed()),
            &waitLoop, SLOT(quit()));

    //init progress dialog
    QProgressDialog progressDialog(tr("Removing file 0 of %1")
                                   .arg(size),
                                   tr("Cancel"), 1,
                                   size, this);
    progressDialog.setWindowModality(Qt::WindowModal);
    progressDialog.setWindowTitle(tr("Progress"));
    progressDialog.setMinimumDuration(0);
    progressDialog.show();
    int progress = 0;

    for (int i = size - 1; i >= 0; i--) {
#ifdef Q_OS_WIN
        //workaroung for windows bug where dialog remains hidden sometimes
        qApp->processEvents();
#endif // Q_OS_WIN
        if (progressDialog.wasCanceled())
            break;
        progressDialog.setValue(++progress);
        progressDialog.setLabelText(tr("Removing file %1 of %2")
                                    .arg(progress)
                                    .arg(size));

        int row = rowList.at(i);
        bool ok;
        int id = m_filesTable->item(row, 0)->text().toInt(&ok);
        if (!ok) continue;

        QString fileName, hashName, origDirPath;
        QDateTime dateAdded;
        m_metadataEngine->getContentFile(id, fileName, hashName, dateAdded, origDirPath);

        //remove file
        removed = false;
        fm.startRemoveFile(hashName);
        waitLoop.exec(); //wait until fm completes

        if (removed)
            m_filesTable->removeRow(row);
    }

    validateData();

    //clear undo stack
    QUndoStack *stack = MainWindow::getUndoStack();
    if (stack) {
        stack->clear();
    }

}

void FilesFormWidget::exportButtonClicked()
{
    QString destDirPath =
            QFileDialog::getExistingDirectory(this,
                                              tr("Export selected files to"),
                                              QDir::homePath());

    if (destDirPath.isEmpty())
        return;

    QModelIndexList rowIndexes = m_filesTable->selectionModel()->selectedRows();

    QList<int> rowList;
    foreach(QModelIndex index, rowIndexes) {
        rowList.append(index.row());
    }

    int size = rowList.size();
    FileManager fm(this);

    //init progress dialog
    QProgressDialog progressDialog(tr("Copying file 0 of %1")
                                   .arg(size),
                                   tr("Cancel"), 1,
                                   size, this);
    progressDialog.setWindowModality(Qt::WindowModal);
    progressDialog.setWindowTitle(tr("Progress"));
    progressDialog.setMinimumDuration(0);
    progressDialog.show();
    int progress = 0;

    for (int i = 0; i < size; i++) {
#ifdef Q_OS_WIN
        //workaroung for windows bug where dialog remains hidden sometimes
        qApp->processEvents();
#endif // Q_OS_WIN
        if (progressDialog.wasCanceled())
            break;
        progressDialog.setValue(++progress);
        progressDialog.setLabelText(tr("Copying file %1 of %2")
                                    .arg(progress)
                                    .arg(size));

        int row = rowList.at(i);
        bool ok;
        int id = m_filesTable->item(row, 0)->text().toInt(&ok);
        if (!ok) continue;

        QString fileName, hashName, origDirPath;
        QDateTime dateAdded;
        m_metadataEngine->getContentFile(id, fileName, hashName, dateAdded, origDirPath);

        //copy file
        QString outputFile = destDirPath + "/" + fileName;
        if (outputFile.isEmpty())
            return;

        QFile::copy(fm.getFilesDirectory() + hashName, outputFile);
    }
}

void FilesFormWidget::fileItemDoubleClicked()
{
    //open file
    int row = m_filesTable->currentRow();
    if (row >= 0) {
        bool ok;
        int id = m_filesTable->item(row, 0)->text().toInt(&ok);
        if (!ok) return;
        QString fileName, hashName, origDirPath;
        QDateTime dateAdded;
        m_metadataEngine->getContentFile(id,
                                         fileName,
                                         hashName,
                                         dateAdded,
                                         origDirPath);
        FileManager fm(this);
        if (m_audio) {
            stopAudioPlayback();
            const auto path = fm.getFilesDirectory() + hashName;
            const auto source = QUrl::fromLocalFile(path);
            if (path.endsWith(".wav", Qt::CaseInsensitive)) {
                if (!m_wave) {
                    m_wave = new QSoundEffect(this);
                    connect(m_wave, &QSoundEffect::playingChanged, this, [this] {
                        m_stopPlaybackButton->setVisible(m_wave->isPlaying());
                    });
                    connect(m_wave, &QSoundEffect::statusChanged, this, [this] {
                        if (m_wave->status() == QSoundEffect::Error)
                            QMessageBox::warning(this, tr("Playback"), tr("This audio clip could not be played."));
                    });
                }
                m_wave->setSource(source);
                m_wave->play();
                return;
            }
            if (!m_player) {
                m_player = new QMediaPlayer(this);
#if QT_VERSION >= QT_VERSION_CHECK(6, 0, 0)
                m_player->setAudioOutput(new QAudioOutput(m_player));
                connect(m_player, &QMediaPlayer::playbackStateChanged, this, [this](QMediaPlayer::PlaybackState state) {
                    m_stopPlaybackButton->setVisible(state == QMediaPlayer::PlayingState);
                });
                connect(m_player, &QMediaPlayer::errorOccurred, this,
#else
                connect(m_player, &QMediaPlayer::stateChanged, this, [this](QMediaPlayer::State state) {
                    m_stopPlaybackButton->setVisible(state == QMediaPlayer::PlayingState);
                });
                connect(m_player, QOverload<QMediaPlayer::Error>::of(&QMediaPlayer::error), this,
#endif
                        [this](QMediaPlayer::Error error) {
                    if (error != QMediaPlayer::NoError)
                        QMessageBox::warning(this, tr("Playback"), tr("This audio clip could not be played."));
                });
            }
#if QT_VERSION >= QT_VERSION_CHECK(6, 0, 0)
            m_player->setSource(source);
#else
            m_player->setMedia(source);
#endif
            m_player->play();
        } else if (m_gallery) {
            struct PhotoItem { QString name; QString path; };
            QVector<PhotoItem> photos;
            for (int r = 0; r < m_filesTable->rowCount(); ++r) {
                bool rowOk = false;
                int rid = m_filesTable->item(r, 0) ? m_filesTable->item(r, 0)->text().toInt(&rowOk) : 0;
                if (!rowOk) continue;
                QString fn, hn, od;
                QDateTime da;
                if (m_metadataEngine->getContentFile(rid, fn, hn, da, od))
                    photos.append({fn, fm.getFilesDirectory() + hn});
            }
            if (photos.isEmpty())
                return;
            int currentIdx = qBound(0, row, photos.size() - 1);

            QDialog preview(this);
            preview.resize(900, 680);
            auto *layout = new QVBoxLayout(&preview);
            auto *label = new QLabel(&preview);
            label->setAlignment(Qt::AlignCenter);
            layout->addWidget(label, 1);

            auto *nav = new QHBoxLayout;
            auto *prevBtn = new QPushButton(tr("← Previous"), &preview);
            auto *caption = new QLabel(&preview);
            caption->setAlignment(Qt::AlignCenter);
            auto *nextBtn = new QPushButton(tr("Next →"), &preview);
            nav->addWidget(prevBtn);
            nav->addWidget(caption, 1);
            nav->addWidget(nextBtn);
            layout->addLayout(nav);

            auto showAt = [&](int idx) {
                currentIdx = qBound(0, idx, photos.size() - 1);
                const auto &item = photos.at(currentIdx);
                const QPixmap img = FileManager::imagePreview(item.path, QSize(860, 580));
                if (img.isNull())
                    label->setText(tr("This image could not be opened."));
                else
                    label->setPixmap(img);
                preview.setWindowTitle(item.name);
                caption->setText(tr("%1 of %2 — %3").arg(currentIdx + 1).arg(photos.size()).arg(item.name));
                prevBtn->setEnabled(currentIdx > 0);
                nextBtn->setEnabled(currentIdx + 1 < photos.size());
            };
            connect(prevBtn, &QPushButton::clicked, &preview, [&] { showAt(currentIdx - 1); });
            connect(nextBtn, &QPushButton::clicked, &preview, [&] { showAt(currentIdx + 1); });
            auto *leftKey = new QShortcut(QKeySequence(Qt::Key_Left), &preview);
            auto *rightKey = new QShortcut(QKeySequence(Qt::Key_Right), &preview);
            connect(leftKey, &QShortcut::activated, &preview, [&] { if (currentIdx > 0) showAt(currentIdx - 1); });
            connect(rightKey, &QShortcut::activated, &preview, [&] { if (currentIdx + 1 < photos.size()) showAt(currentIdx + 1); });

            showAt(currentIdx);
            preview.exec();
        } else {
            fm.openContentFile(hashName);
        }
    }
}

void FilesFormWidget::openOriginalDirContextClicked()
{
    //open original dir path
    int row = m_filesTable->currentRow();
    if (row >= 0) {
        bool ok;
        int id = m_filesTable->item(row, 0)->text().toInt(&ok);
        if (!ok) return;
        QString fileName, hashName, origDirPath;
        QDateTime dateAdded;
        m_metadataEngine->getContentFile(id,
                                         fileName,
                                         hashName,
                                         dateAdded,
                                         origDirPath);
        QDesktopServices::openUrl(QUrl::fromLocalFile(origDirPath));
    }
}

void FilesFormWidget::addHashNameToTable(const QString &hashName)
{
    int id = m_metadataEngine->getContentFileId(hashName);

    int rows = m_filesTable->rowCount();
    if (!rows) {
        //call setData() because columns are not configured
        //and list is empty
        setData(QString::number(id) +  ",");
    } else {
        m_filesTable->setRowCount(++rows);
        addFileToTable(id, rows - 1);
    }
}


//-----------------------------------------------------------------------------
// Private
//-----------------------------------------------------------------------------

void FilesFormWidget::setupFocusPolicy()
{
    m_addButton->setFocusPolicy(Qt::StrongFocus);
    m_removeButton->setFocusPolicy(Qt::ClickFocus);
    m_exportButton->setFocusPolicy(Qt::ClickFocus);

    setFocusProxy(m_addButton);
    setFocusPolicy(Qt::StrongFocus);
}

void FilesFormWidget::updateFileStatusLabel()
{
    bool empty = m_filesTable->rowCount() == 0;

    m_noFilesLabel->setVisible(empty);
    m_filesTable->setVisible(!empty);
}

void FilesFormWidget::importFiles(const QStringList &list)
{
    QStringList fileList = list;

    FileManager fm(this);
    QEventLoop waitLoop(this);
    connect(&fm, SIGNAL(addFileCompletedSignal(QString)),
            this, SLOT(addHashNameToTable(QString)));
    connect(&fm, SIGNAL(addFileCompletedSignal(QString)),
            &waitLoop, SLOT(quit()));
    connect(&fm, SIGNAL(fileOpFailed()),
            &waitLoop, SLOT(quit()));

    //check for directories, if found add recusively all files
    foreach (QString path, fileList) {
        QFileInfo info(path);
        if (info.isDir()) {
            //add recursively
            fileList.append(getAllFilesFromDir(path));

            //remove dir from list
            fileList.removeAll(path);
        }
    }

    if (m_gallery) {
        const int imported = fileList.size();
        fileList.erase(std::remove_if(fileList.begin(), fileList.end(), [](const QString &file) {
            return !QImageReader(file).canRead();
        }), fileList.end());
        if (fileList.size() != imported)
            QMessageBox::information(this, tr("Import images"), tr("Unreadable or unsupported files were skipped."));
    }
    if (m_audio) {
        const QMimeDatabase mime;
        fileList.erase(std::remove_if(fileList.begin(), fileList.end(), [&mime](const QString &file) {
            return !mime.mimeTypeForFile(file, QMimeDatabase::MatchContent).name().startsWith("audio/");
        }), fileList.end());
        if (fileList.isEmpty())
            QMessageBox::information(this, tr("Import audio"), tr("Choose a supported audio file."));
    }
    if (fileList.isEmpty())
        return;

    int count = fileList.size();

    //init progress dialog
    QProgressDialog progressDialog(tr("Importing file 0 of %1")
                                   .arg(count),
                                   tr("Cancel"), 1,
                                   count, this);
    progressDialog.setWindowModality(Qt::WindowModal);
    progressDialog.setWindowTitle(tr("Progress"));
    progressDialog.setMinimumDuration(0);
    progressDialog.show();
    int progress = 0;

    for (int i = 0; i < count; i++) {
#ifdef Q_OS_WIN
        //workaroung for windows bug where dialog remains hidden sometimes
        qApp->processEvents();
#endif // Q_OS_WIN
        if (progressDialog.wasCanceled())
            break;
        progressDialog.setValue(++progress);
        progressDialog.setLabelText(tr("Importing file %1 of %2")
                                    .arg(progress)
                                    .arg(count));

        //import file
        fm.startAddFile(fileList.at(i));
        waitLoop.exec(); //wait until fm completes
    }

    validateData();
}

void FilesFormWidget::addFileToTable(int id, int row)
{
    FileManager fm;
    QString filesDir = fm.getFilesDirectory();
    QFileIconProvider iconProvider;

    //get file
    QString fileName, hashName, origDirPath;
    QDateTime dateAdded;
    m_metadataEngine->getContentFile(id, fileName, hashName, dateAdded, origDirPath);

    QFileInfo info(filesDir + hashName);
    QIcon icon = iconProvider.icon(info);
    if (m_gallery) {
        const auto thumbnail = FileManager::imagePreview(info.filePath(), QSize(80, 56));
        if (!thumbnail.isNull())
            icon = QIcon(thumbnail);
    }
#ifdef Q_OS_MACOS
    else if (m_video && info.exists()) {
        const QString thumbDir = QDir::tempPath() + "/rowseed-vthumbs";
        QDir().mkpath(thumbDir);
        const QString expectedPng = thumbDir + "/" + info.fileName() + ".png";
        if (!QFileInfo::exists(expectedPng)) {
            QProcess::execute("/usr/bin/qlmanage", {"-t", "-s", "160", "-o", thumbDir, info.filePath()});
        }
        const auto thumbnail = FileManager::imagePreview(expectedPng, QSize(80, 56));
        if (!thumbnail.isNull())
            icon = QIcon(thumbnail);
    }
#endif
    QTableWidgetItem *idItem = new QTableWidgetItem(icon,
                                                    QString::number(id));
    m_filesTable->setItem(row, 0, idItem);
    QTableWidgetItem *nameItem = new QTableWidgetItem(fileName);
    nameItem->setIcon(icon);
    m_filesTable->setItem(row, 1, nameItem);
    if (m_showType) {
        QString suffix = info.suffix().toUpper();
        QTableWidgetItem *typeItem = new QTableWidgetItem(suffix);
        m_filesTable->setItem(row, 2, typeItem);
    }
    if (m_showDate) {
        QTableWidgetItem *dateItem = new QTableWidgetItem(dateAdded.toString());
        int pos;
        if (m_showType) pos = 3;
        else pos = 2;
        m_filesTable->setItem(row, pos, dateItem);
    }
    if (m_audio) {
        const qint64 seconds = AudioCapture::durationMs(info.filePath()) / 1000;
        const QString duration = seconds > 0 ? QString("%1:%2").arg(seconds / 60).arg(seconds % 60, 2, 10, QChar('0'))
                                             : tr("—");
        m_filesTable->setItem(row, m_filesTable->columnCount() - 1, new QTableWidgetItem(duration));
    }
    if (m_showOrigDirPath) {
        QTableWidgetItem *origDirItem = new QTableWidgetItem(origDirPath);
        int pos = 2;
        if (m_showType) pos++;
        if (m_showDate) pos++;
        m_filesTable->setItem(row, pos, origDirItem);
    }
}

void FilesFormWidget::stopAudioPlayback()
{
    if (m_player)
        m_player->stop();
    if (m_wave)
        m_wave->stop();
}

void FilesFormWidget::toggleRecording()
{
    if (!m_audio)
        return;
    if (m_capture) {
        stopRecording(true);
        return;
    }
    stopAudioPlayback();
    auto *capture = new AudioCapture(this);
    if (!capture->start()) {
        const auto message = capture->errorText();
        delete capture;
        QMessageBox::warning(this, tr("Recording"), message);
        return;
    }
    m_capture = capture;
    m_recordButton->setText(tr("Save clip"));
    m_cancelCaptureButton->show();
    connect(capture, &AudioCapture::captureFailed, this, [this, capture](const QString &message) {
        if (m_capture == capture) {
            stopRecording(false);
            QMessageBox::warning(this, tr("Recording"), message);
        }
    });
}

void FilesFormWidget::stopRecording(bool save)
{
    auto *capture = m_capture;
    if (!capture)
        return;
    m_capture = nullptr;
    m_recordButton->setText(tr("Record"));
    m_cancelCaptureButton->hide();
    if (save) {
        const auto file = capture->finish();
        if (file.isEmpty())
            QMessageBox::warning(this, tr("Recording"), capture->errorText());
        else
            importFiles({file});
    } else {
        capture->cancel();
    }
    capture->deleteLater();
}

void FilesFormWidget::renameRecording()
{
    const int row = m_filesTable->currentRow();
    if (!m_audio || row < 0 || !m_filesTable->item(row, 0))
        return;
    const int id = m_filesTable->item(row, 0)->text().toInt();
    QString name, hash, origin;
    QDateTime date;
    if (!m_metadataEngine->getContentFile(id, name, hash, date, origin))
        return;
    bool accepted;
    const QString edited = QInputDialog::getText(this, tr("Rename recording"), tr("Name"),
                                                  QLineEdit::Normal, name, &accepted).trimmed();
    if (accepted && !edited.isEmpty() && QFileInfo(edited).fileName() == edited) {
        m_metadataEngine->updateContentFile(id, edited, hash, date);
        m_filesTable->item(row, 1)->setText(edited);
    }
}

void FilesFormWidget::moveImage(int direction)
{
    const auto rows = m_filesTable->selectionModel()->selectedRows();
    if (!m_gallery || rows.size() != 1)
        return;
    const int row = rows.first().row();
    const int target = row + direction;
    if (target < 0 || target >= m_filesTable->rowCount())
        return;
    for (int column = 0; column < m_filesTable->columnCount(); ++column) {
        auto *first = m_filesTable->takeItem(row, column);
        auto *second = m_filesTable->takeItem(target, column);
        m_filesTable->setItem(row, column, second);
        m_filesTable->setItem(target, column, first);
    }
    m_filesTable->selectRow(target);
    validateData();
}

QStringList FilesFormWidget::getAllFilesFromDir(const QString &dirPath)
{
    QStringList files;

    QDir dir(dirPath);
    QStringList entries = dir.entryList(QDir::AllEntries |
                                        QDir::NoDotAndDotDot);

    foreach (QString entry, entries) {
        QString entryPath = dir.absoluteFilePath(entry);
        QFileInfo info(entryPath);
        if (info.isDir())
            files.append(getAllFilesFromDir(entryPath));
        else
            files.append(entryPath);
    }

    return files;
}

bool FilesFormWidget::isOnValidFilePos(const QPoint &pos)
{
    if (m_noFilesLabel->isVisible())
        return m_noFilesLabel->geometry().contains(pos);
    else
        return m_filesTable->geometry().contains(pos);
}

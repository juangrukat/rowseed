/*
 *  Copyright (c) 2012 Giorgio Wicklein <giowckln@gmail.com>
 */

//-----------------------------------------------------------------------------
// Hearders
//-----------------------------------------------------------------------------

#include "mainwindow.h"
#include "exploredialog.h"
#include "workspaceicons.h"
#include "../components/collectionpreferences.h"
#include <QDialogButtonBox>
#include <QInputDialog>
#include <QListWidget>
#include <QTextBrowser>
#include <QSqlQuery>
#include <QSqlDriver>
#include <QtConcurrent>
#include <QFutureWatcher>
#include <atomic>
#include <QCryptographicHash>
#include "../utils/metadatapropertiesparser.h"
#include "../utils/cascadechoices.h"
#include <QLineEdit>
#include <QLabel>
#include <QHeaderView>
#include <QShortcut>
#include <QActionGroup>
#include <QSlider>
#include <QDragEnterEvent>
#include <QMimeData>
#include <QToolButton>
#include "../views/formview/emptyformwidget.h"
#include <QSignalBlocker>
#include <climits>
#include <QScopedValueRollback>
#include <QPushButton>
#include "../views/formview/formview.h"
#include "../views/tableview/tableview.h"
#include "../views/cardview/cardview.h"
#include "tablesummarybar.h"
#include "filterbuilderdialog.h"
#include "templatedialog.h"
#include "viewtoolbarwidget.h"
#include "dockwidget.h"
#include "../utils/definitionholder.h"
#include "../components/settingsmanager.h"
#include "../components/metadataengine.h"
#include "../components/databasemanager.h"
#include "../components/filemanager.h"
#include "../components/undocommands.h"
#include "../models/standardmodel.h"
#include "../views/collectionlistview/collectionlistview.h"
#include "field_widgets/addfielddialog.h"
#include "preferencesdialog.h"
#include "backupdialog.h"
#include "../components/backupmanager.h"
#include "printdialog.h"
#include "exportdialog.h"
#include "importdialog.h"
#include "alarmlistdialog.h"
#include "aboutdialog.h"
#include "upgradesuccessdialog.h"
#include "../components/updatemanager.h"
#include "../components/alarmmanager.h"
#include "../utils/collectionfieldcleaner.h"

#include <QApplication>
#include <QClipboard>
#include <QJsonArray>
#include "../components/workspaceapi.h"
#include "../components/recordreferences.h"
#include <QtWidgets/QFileDialog>
#include <QtCore/QDateTime>
#include <QtCore/QDir>
#include <QtCore/QFile>
#include <QtCore/QFileInfo>
#include <QtWidgets/QToolBar>
#include <QtWidgets/QDockWidget>
#include <QtWidgets/QMenu>
#include <QtWidgets/QMenuBar>
#include <QtWidgets/QStatusBar>
#include <QtWidgets/QStackedWidget>
#include <QtWidgets/QSplitter>
#include <QtWidgets/QListView>
#include <QtGui/QCloseEvent>
#include <QVBoxLayout>
#include <QtCore/QString>
#include <QtCore/QAbstractItemModel>
#include <QtCore/QTimer>
#include <QtWidgets/QMessageBox>
#include <QtWidgets/QProgressDialog>
#include <QUndoStack>
#include <QtGui/QDesktopServices>
#include <QtCore/QUrl>


//-----------------------------------------------------------------------------
// Static init
//-----------------------------------------------------------------------------

MainWindow::ViewMode MainWindow::m_currentViewMode = MainWindow::FormViewMode;
QAbstractItemModel* MainWindow::m_currentModel = nullptr;
QStatusBar* MainWindow::m_statusBar = nullptr;
QUndoStack* MainWindow::m_undoStack = nullptr;


//-----------------------------------------------------------------------------
// Public
//-----------------------------------------------------------------------------

MainWindow::MainWindow(QWidget *parent)
    : QMainWindow(parent),
      m_addFieldDialog(nullptr),
      m_updateManager(nullptr),
      m_alarmListDialog(nullptr),
      m_lastUsedCollectionId(0)
{
    //init GUI elements
    createComponents();
    createActions();
    createToolBar();
    createDockWidget();
    createMenu();
    createStatusBar();
    createCentralWidget();
    createConnections();

    //set up views with an appropriate model for the last used collection
    attachModelToViews(m_metadataEngine->getCurrentCollectionId());

    restoreSettings();
    init();
    checkAlarmTriggers();
    checkForUpdatesSlot();

    setWindowTitle(tr("%1").arg(DefinitionHolder::NAME));
    setMinimumHeight(500);

    checkDonationSuggestion();
    auto *daily = new QTimer(this);
    connect(daily,&QTimer::timeout,this,[this] { performAutoBackup(true); });
    daily->start(24 * 60 * 60 * 1000);
}

MainWindow::~MainWindow()
{
    m_snapshot.waitForFinished();
    detachModelFromViews();
    detachCollectionModelView();
    delete m_settingsManager;

    m_currentModel = nullptr;
    m_statusBar = nullptr;
    m_undoStack = nullptr;

    m_metadataEngine->destroy();
    DatabaseManager::destroy();
}

MainWindow::ViewMode MainWindow::getCurrentViewMode()
{
    return m_currentViewMode;
}

QAbstractItemModel* MainWindow::getCurrentModel()
{
    return m_currentModel;
}

QStatusBar* MainWindow::getStatusBar()
{
    return m_statusBar;
}

QUndoStack* MainWindow::getUndoStack()
{
    return m_undoStack;
}


//-----------------------------------------------------------------------------
// Protected
//-----------------------------------------------------------------------------

void MainWindow::dragEnterEvent(QDragEnterEvent *event)
{
    if (!m_addFilesAction->isVisible() || !m_addFilesAction->isEnabled()
            || event->source() || !(event->possibleActions() & Qt::CopyAction))
        return;
    const auto urls = event->mimeData()->urls();
    if (urls.isEmpty())
        return;
    for (const auto &url : urls)
        if (!url.isLocalFile() || !QFileInfo(url.toLocalFile()).isFile())
            return;
    event->setDropAction(Qt::CopyAction);
    event->accept();
}

void MainWindow::dropEvent(QDropEvent *event)
{
    if (!m_addFilesAction->isVisible() || !m_addFilesAction->isEnabled() || event->source())
        return;
    QStringList paths;
    for (const auto &url : event->mimeData()->urls()) {
        if (!url.isLocalFile())
            return;
        paths.append(url.toLocalFile());
    }
    event->setDropAction(Qt::CopyAction);
    event->accept();
    importLibraryFiles(paths);
}

void MainWindow::importLibraryFiles(const QStringList &paths)
{
    if (paths.isEmpty() || !m_addFilesAction->isEnabled() || !m_addFilesAction->isVisible())
        return;
    const int id = m_metadataEngine->getCurrentCollectionId();
    setFocus();
    auto copy = [this](const QStringList &sources, const QStringList &destinations) {
        QProgressDialog progress(tr("Copying attachments…"),tr("Cancel"),0,sources.size(),this);
        progress.setWindowModality(Qt::ApplicationModal);
        progress.setAutoClose(false);
        progress.setAutoReset(false);
        std::atomic_bool cancelled{false};
        QFutureWatcher<bool> watcher;
        connect(&progress,&QProgressDialog::canceled,&watcher,[&cancelled]{ cancelled = true; });
        connect(&watcher,&QFutureWatcher<bool>::finished,&progress,&QDialog::accept);
        watcher.setFuture(QtConcurrent::run([&] {
            for (int i = 0; i < sources.size(); ++i) {
                if (cancelled || !QFile::copy(sources.at(i),destinations.at(i))) return false;
                QMetaObject::invokeMethod(&progress, [i,&progress]{ progress.setValue(i+1); },Qt::QueuedConnection);
            }
            return true;
        }));
        progress.exec();
        watcher.waitForFinished();
        return !cancelled && watcher.result();
    };
    const auto error = FileManager().importLibraryFiles(id, paths, nullptr, copy);
    if (!error.isEmpty()) {
        QMessageBox::warning(this, tr("Import files"), error);
        return;
    }
    m_undoStack->clear();
    reattachModelToViews(id);
    m_tableView->sortByColumn(0, Qt::DescendingOrder);
    cardViewModeTriggered();
    m_cardView->setCurrentIndex(m_currentModel->index(0, 1));
    m_cardView->scrollToTop();
    statusBar()->showMessage(tr("Imported %1 file(s). Originals kept in place.").arg(paths.size()), 6000);
}

void MainWindow::closeEvent(QCloseEvent *event)
{
    //set focus, to save form view
    setFocus();

    //actions before shutting down
    saveSettings();
    if (!m_switchingWorkspace) performAutoBackup();

    event->accept();
}


//-----------------------------------------------------------------------------
// Private slots
//-----------------------------------------------------------------------------

void MainWindow::aboutActionTriggered()
{
    AboutDialog d(this);
    d.exec();
}

void MainWindow::aboutQtActionTriggered()
{
    qApp->aboutQt();
}

void MainWindow::onlineDocActionTriggered()
{
    QUrl helpUrl(DefinitionHolder::HELP_URL);
    QDesktopServices::openUrl(helpUrl);
}

void MainWindow::donateActionTriggered()
{
    QUrl url(DefinitionHolder::DONATE_URL);
    QDesktopServices::openUrl(url);
}

void MainWindow::preferenceActionTriggered()
{
    PreferencesDialog dialog(this);
    dialog.exec();

    //handle changes that requires triggers
    if (dialog.appearanceChanged()) {
        if (m_formView) {
            m_formView->reloadAppearanceSettings();
            //reload because some settings like pruneUnusedSpace
            //require components like FormView (and FormLayoutMatrix) to be reloaded
            //to read new settings
            this->currentCollectionChanged();
        }
        if (m_tableView) {
            m_tableView->reloadRowSize();
            m_tableView->viewport()->update();
        }
    }
    if (dialog.softwareResetActivated()) {
        //ask for confirmation
        QMessageBox box(QMessageBox::Warning, tr("Software Reset"),
                        tr("Are you sure you want to delete all data "
                           "from the database including all files and settings?"
                           "<br><br><b>Warning:</b> This cannot be undone!"),
                        QMessageBox::Yes | QMessageBox::No,
                        this);
        box.setDefaultButton(QMessageBox::Yes);
        box.setWindowModality(Qt::WindowModal);
        int r = box.exec();
        if (r == QMessageBox::No) return;

        QProgressDialog *pd = new QProgressDialog(this);
        pd->setWindowModality(Qt::WindowModal);
        pd->setWindowTitle(tr("Progress"));
        pd->setLabelText(tr("Deleting files... Please wait!"));
        pd->setRange(0, 6);
        pd->setValue(1);
        pd->show();
        qApp->processEvents();

        QString fullDbPath = DatabaseManager::getInstance().getDatabasePath();

        //detach views
        detachModelFromViews();
        detachCollectionModelView();
        pd->setValue(2);
        qApp->processEvents();

        //delete all files
        FileManager fm(this);
        fm.removeAllFiles();
        pd->setValue(3);
        qApp->processEvents();

        //close database
        DatabaseManager::getInstance().destroy();
        pd->setValue(4);
        qApp->processEvents();

        //delete db
        QFile::remove(fullDbPath);
        pd->setValue(5);
        qApp->processEvents();

        //delete all settings
        m_settingsManager->removeAllSettings();
        pd->setValue(6);
        qApp->processEvents();

        //close app
        QMessageBox box2(QMessageBox::Information, tr("Software Reset"),
                        tr("Software successfully resetted. "
                           "Terminating now."),
                        QMessageBox::NoButton,
                        this);
        box2.setWindowModality(Qt::WindowModal);
        box2.exec();
        qApp->quit();
    }
    if (dialog.databasePathChanged()) {
        QMessageBox::information(this, tr("Database Directory Change"),
                                 tr("The database directory change will not take effect"
                                    " until software restart."
                                    "<br />Use the backup function to export and import your "
                                    "data to the new location."
                                    "<br />If the selected directory is empty,"
                                    " a new database file will be created."));
    }
}

void MainWindow::formViewModeTriggered()
{
    //set focus to form view and not on its
    //form widgets, to avoid random input
    m_formView->setFocus();

    if (m_viewStackedWidget->currentWidget() != m_noResults)
        m_viewStackedWidget->setCurrentIndex(0);
    m_formViewModeAction->setChecked(true);

    //update view toolbar buttons
    m_viewToolBar->setViewModeState(ViewToolBarWidget::FormViewMode);

    m_currentViewMode = FormViewMode;
}

void MainWindow::tableViewModeTriggered()
{
    if (m_viewStackedWidget->currentWidget() != m_noResults)
        m_viewStackedWidget->setCurrentIndex(1);
    m_tableViewModeAction->setChecked(true);

    //update view toolbar buttons
    m_viewToolBar->setViewModeState(ViewToolBarWidget::TableViewMode);

    m_currentViewMode = TableViewMode;

    //set current row (record) from FormView
    //this is needed because when editing in form
    //view mode the selection (current) is lost
    int row = m_formView->getCurrentRow();
    if (row != -1) {
        m_tableView->clearSelection();
        m_tableView->setCurrentIndex(m_currentModel->index(row, 1));
    }
    refreshSummaryBar();
}

void MainWindow::cardViewModeTriggered()
{
    if (m_viewStackedWidget->currentWidget() != m_noResults)
        m_viewStackedWidget->setCurrentIndex(2);
    m_cardViewModeAction->setChecked(true);
    m_viewToolBar->setViewModeState(ViewToolBarWidget::CardViewMode);
    m_currentViewMode = CardViewMode;
}

void MainWindow::openFilterBuilder()
{
    const int collectionId = m_metadataEngine->getCurrentCollectionId();
    if (!collectionId)
        return;
    FilterBuilderDialog dialog(collectionId, m_viewToolBar->searchText(), this);
    if (dialog.exec() == QDialog::Accepted) {
        m_viewToolBar->setSearchText(dialog.filterQuery());
    }
}

void MainWindow::newCollectionFromTemplate()
{
    TemplateDialog dialog(this);
    if (dialog.exec() == QDialog::Accepted && dialog.createdCollectionId() > 0) {
        refreshWorkspace(dialog.createdCollectionId(), true);
        m_metadataEngine->setCurrentCollectionId(dialog.createdCollectionId());
    }
}

void MainWindow::refreshSummaryBar()
{
    if (!m_summaryBar || m_applyingSearch)
        return;
    const int collectionId = m_metadataEngine ? m_metadataEngine->getCurrentCollectionId() : 0;
    const auto *records = qobject_cast<StandardModel *>(m_currentModel);
    m_summaryBar->refresh(collectionId, records ? records->filter() : QString());
}

void MainWindow::openWorkspaceFolder()
{
    const QString currentDir = QFileInfo(DatabaseManager::getInstance().getDatabasePath()).dir().path();
    const QString picked = QFileDialog::getExistingDirectory(
                this, tr("Open or Create Rowseed Workspace Folder"), currentDir,
                QFileDialog::ShowDirsOnly | QFileDialog::DontResolveSymlinks);
    if (!picked.isEmpty())
        switchWorkspace(picked);
}

void MainWindow::switchWorkspace(const QString &dirPath)
{
    const QString clean = QDir::cleanPath(dirPath);
    const QString currentDir = QDir::cleanPath(QFileInfo(DatabaseManager::getInstance().getDatabasePath()).dir().path());
    if (clean.isEmpty() || clean == currentDir)
        return;

    QStringList recents = m_settingsManager->restoreProperty("recentWorkspaces", "general").toStringList();
    recents.removeAll(currentDir);
    recents.prepend(currentDir);
    recents.removeAll(clean);
    recents.prepend(clean);
    while (recents.size() > 8)
        recents.removeLast();
    m_settingsManager->saveProperty("recentWorkspaces", "general", recents);
    setFocus();
    saveSettings();
    performAutoBackup();
    m_settingsManager->saveCustomDatabaseDir(clean);
    if (QDir(m_settingsManager->restoreCustomDatabaseDir()) != QDir(clean)) {
        QMessageBox::warning(this,tr("Switch Workspace"),tr("Could not save workspace selection."));
        return;
    }
    m_switchingWorkspace = true;
    emit workspaceSwitchRequested();
}

void MainWindow::populateWorkspaceMenu()
{
    if (!m_workspaceMenu)
        return;
    m_workspaceMenu->clear();
    m_workspaceMenu->addAction(tr("Open Workspace Folder..."), this, &MainWindow::openWorkspaceFolder);
    m_workspaceMenu->addSeparator();

    const QString currentDir = QDir::cleanPath(QFileInfo(DatabaseManager::getInstance().getDatabasePath()).dir().path());
    QStringList recents = m_settingsManager->restoreProperty("recentWorkspaces", "general").toStringList();
    if (!recents.contains(currentDir))
        recents.prepend(currentDir);

    for (const QString &dir : recents) {
        QString label = QFileInfo(dir).fileName();
        if (label.isEmpty()) label = dir;
        QAction *act = m_workspaceMenu->addAction(label + "  (" + dir + ")");
        act->setCheckable(true);
        act->setChecked(QDir::cleanPath(dir) == currentDir);
        connect(act, &QAction::triggered, this, [this, dir] { switchWorkspace(dir); });
    }
}

void MainWindow::performAutoBackup(bool scheduled)
{
    if (scheduled && m_snapshot.isRunning()) return;
    const QVariant pref = m_settingsManager->restoreProperty("autoBackupOnQuit", "backup");
    if (pref.isValid() && !pref.toBool())
        return;
    const QString dbPath = DatabaseManager::getInstance().getDatabasePath();
    if (!QFileInfo::exists(dbPath))
        return;
    const QString location = m_settingsManager->restoreProperty("destination","backup").toString();
    const auto key = QCryptographicHash::hash(dbPath.toUtf8(),QCryptographicHash::Sha256).toHex().left(16);
    const QString backupDir = location.isEmpty() ? QFileInfo(dbPath).dir().filePath("backups")
        : QDir(location).filePath("Rowseed-" + QString::fromLatin1(key));
    const int retention = m_settingsManager->restoreProperty("retention","backup").toInt();
    auto run = [dbPath,backupDir,location,retention] {
        if (!location.isEmpty() && !QDir(location).exists())
            return tr("Backup destination unavailable. Check %1").arg(backupDir);
        return BackupManager::automaticSnapshot(dbPath,backupDir,retention > 0 ? retention : 5);
    };
    if (scheduled) {
        m_backupStatus->setText(tr("Backing up…"));
        m_snapshot.setFuture(QtConcurrent::run(run));
        return;
    }
    QFutureWatcher<QString> pending;
    QProgressDialog progress(tr("Saving workspace backup…"),QString(),0,0,this);
    progress.setWindowModality(Qt::ApplicationModal);
    progress.setCancelButton(nullptr);
    progress.setMinimumDuration(300);
    auto waitForBackup = [](QFutureWatcher<QString> &watcher) {
        QEventLoop wait;
        connect(&watcher,&QFutureWatcher<QString>::finished,&wait,&QEventLoop::quit);
        if (!watcher.isFinished()) wait.exec(QEventLoop::ExcludeUserInputEvents);
    };
    progress.setValue(0);
    if (m_snapshot.isRunning()) waitForBackup(m_snapshot);
    pending.setFuture(QtConcurrent::run(run));
    waitForBackup(pending);
    progress.close();
    const auto error = pending.result();
    if (!error.isEmpty()) QMessageBox::warning(this,tr("Automatic backup failed"),error);
    else m_settingsManager->saveProperty("last-" + QString::fromLatin1(key),"backup",QDateTime::currentDateTime());
}

void MainWindow::fullscreenActionTriggered()
{
/*#ifdef Q_OS_MACOS
    {
        MacLionFullscreenProvider::toggleFullscreen(this); //mac lion fullscreen API
    } else {
        if (isFullScreen()) {
            showNormal();
            setUnifiedTitleAndToolBarOnMac(true); //workaround for QTBUG-16274
        } else {
            setUnifiedTitleAndToolBarOnMac(false); //workaround for QTBUG-16274
            showFullScreen();
        }
    }
#else*/
    if (isFullScreen()) {
        showNormal();
    } else {
        showFullScreen();
    }
//#endif // Q_OS_MACOS
}

void MainWindow::toggleDockActionTriggered()
{
    m_dockContainerWidget->setHidden(m_toggleDockAction->isChecked());
}

void MainWindow::currentCollectionIdChanged(int collectionId)
{
    //save last active record id (row) to restore it on changeback
    if (m_formView && m_currentModel) {
        QModelIndex index = m_formView->currentIndex();
        if (index.isValid()) {
            int recordId = index.row();
            m_collectionSessionIndexMap[m_lastUsedCollectionId] = recordId;
        }
    }

    reattachModelToViews(collectionId);

    //restore last active record id (row) if previously saved
    if (m_formView && m_currentModel) {
        int recordId = m_collectionSessionIndexMap[collectionId];
        if (recordId != 0) {
            StandardModel::fetchThrough(m_currentModel, recordId);
            QModelIndex index = m_formView->model()->index(recordId, 1);
            if (index.isValid())
                m_tableView->setCurrentIndex(index);
        }
    }
}

void MainWindow::refreshWorkspace(int collection, bool collectionListChanged)
{
    if (collectionListChanged) {
        detachCollectionModelView();
        attachCollectionModelView();
    }
    if (collection == m_metadataEngine->getCurrentCollectionId()) {
        m_undoStack->clear();
        currentCollectionChanged();
    }
}

void MainWindow::currentCollectionChanged()
{
    int currentRow = m_formView->getCurrentRow();

    //for now only StandardCollection as CollectionType
    //is supprted, if new types are added this method needs
    //some adjustments

    const QString query = m_viewToolBar->searchText();
    reattachModelToViews(m_metadataEngine->getCurrentCollectionId());
    auto *sModel = qobject_cast<StandardModel *>(m_currentModel);
    if (!sModel)
        return;
    if (!query.isEmpty()) {
        const QSignalBlocker block(m_viewToolBar);
        m_viewToolBar->setSearchText(query);
        applySearch(query);
    }

    //restore current row
    StandardModel::fetchThrough(m_currentModel, currentRow);
    QModelIndex index = sModel->index(currentRow, 1);
    if (index.isValid())
        m_tableView->setCurrentIndex(index);
}

void MainWindow::newRecordActionTriggered()
{
    if (!m_currentModel) return;

    if (m_metadataEngine->getFieldCount() <= 1) { //1 cause of _id
        QMessageBox box(QMessageBox::Critical, tr("No Fields"),
                        tr("Failed to create new record!<br>"
                           "Add some fields first."),
                        QMessageBox::NoButton,
                        this);
        box.setWindowModality(Qt::WindowModal);
        box.exec();
        return;
    }

    //for now only StandardCollection as CollectionType
    //is supprted, if new types are added this method needs
    //some adjustments

    StandardModel *sModel = qobject_cast<StandardModel*>(m_currentModel);
    if (sModel) {
        m_formView->setFocus(); //clear focus from form widgets to avoid edit events

        //clear search filter, if any
        if (!sModel->filter().isEmpty())
            sModel->setFilter(""); //clear filter

        const int created = sModel->addRecord();
        if (!created) {
            QMessageBox::warning(this,tr("New record"),tr("Could not create the record."));
            return;
        }
        int realRowCount = sModel->realRowCount();

        //create undo action
        QUndoCommand *cmd = new NewRecordCommand(m_metadataEngine->getCurrentCollectionId(),created);
        m_undoStack->push(cmd);

        statusBar()->showMessage(tr("New record created"));

        //FIXME: temporary workaround for Qt5
        //views should atomatically update but don't
        //needs investigation
        //update views (hard way)
        reattachModelToViews(m_metadataEngine->getCurrentCollectionId());

        //select newly created record
        StandardModel::fetchThrough(m_currentModel, realRowCount - 1);
        m_formView->selectionModel()->setCurrentIndex(
                    m_currentModel->index(realRowCount - 1, 1),
                    QItemSelectionModel::SelectCurrent);
    }
}

void MainWindow::duplicateRecordActionTriggered()
{
    if (!m_currentModel) return;
    if (!m_currentModel->rowCount()) {
        QMessageBox box(QMessageBox::Critical, tr("Duplication Failed"),
                        tr("Failed to duplicate record!<br>"
                           "Add some records first."),
                        QMessageBox::NoButton,
                        this);
        box.setWindowModality(Qt::WindowModal);
        box.exec();
        return;
    }

    //for now only StandardCollection as CollectionType
    //is supprted, if new types are added this method needs
    //some adjustments

    StandardModel *sModel = qobject_cast<StandardModel*>(m_currentModel);
    if (!sModel) return;

    if (m_currentViewMode == FormViewMode) {
        int row = m_formView->getCurrentRow();
        QModelIndex index = m_currentModel->index(row, 0);
        if (index.isValid()) {
            m_formView->setFocus(); //clear focus from form widgets to avoid edit events

            const int created = sModel->duplicateRecord(row);
            if (!created) {
                QMessageBox::warning(this,tr("Duplicate record"),tr("Could not duplicate the record."));
                return;
            }
            auto *cmd = new NewRecordCommand(m_metadataEngine->getCurrentCollectionId(),created);
            cmd->setText(tr("record duplication"));
            m_undoStack->push(cmd);
            int realRowCount = sModel->realRowCount();
            statusBar()->showMessage(tr("Record %1 duplicated").arg(row+1));

            //FIXME: temporary workaround for Qt5
            //views should atomatically update but don't
            //needs investigation
            //update views (hard way)
            reattachModelToViews(m_metadataEngine->getCurrentCollectionId());

            StandardModel::fetchThrough(m_currentModel, realRowCount - 1);
            m_formView->selectionModel()->setCurrentIndex(
                        m_currentModel->index(realRowCount - 1, 1),
                        QItemSelectionModel::SelectCurrent);
        }
    } else { //table view
        QModelIndexList indexes = m_tableView->selectionModel()->selectedIndexes();
        QSet<int> rows;
        int indexesSize = indexes.size();
        for (int i = 0; i < indexesSize; i++) {
            rows.insert(indexes.at(i).row());
        }
        int rowsSize = rows.size();

        bool canUndo = rowsSize <= 100;
        if (!canUndo) {
            //ask for confirmation
            QMessageBox box(QMessageBox::Question, tr("Duplicate Record"),
                            tr("Are you sure you want to duplicate all selected records?"
                               "<br><br><b>Warning:</b> This cannot be undone!"),
                            QMessageBox::Yes | QMessageBox::No,
                            this);
            box.setDefaultButton(QMessageBox::Yes);
            box.setWindowModality(Qt::WindowModal);
            int r = box.exec();
            if (r == QMessageBox::No) return;
        }

        //create main undo action
        QUndoCommand *mainUndoCommand = canUndo ? new QUndoCommand(tr("record duplication")) : nullptr;

        //init progress dialog
        QProgressDialog progressDialog(tr("Duplicating record 0 of %1")
                                       .arg(rows.size()),
                                       tr("Cancel"), 1,
                                       rowsSize, this);
        progressDialog.setWindowModality(Qt::WindowModal);
        progressDialog.setWindowTitle(tr("Progress"));
        //workaroung bug where dialog remains hidden sometimes
        progressDialog.setMinimumDuration(0);
        progressDialog.show();
        int progress = 0;

        //duplicate selected rows
        m_currentModel->blockSignals(true); //speed up
        DatabaseManager::getInstance().beginTransaction(); //speed up writes

        foreach (const int &row, rows) {
            qApp->processEvents();
            if (progressDialog.wasCanceled())
                break;
            progressDialog.setValue(++progress);
            progressDialog.setLabelText(tr("Duplicating record %1 of %2")
                                        .arg(progress)
                                        .arg(rowsSize));

            const int created = sModel->duplicateRecord(row);
            if (!created) {
                --progress;
                break;
            }
            if (canUndo)
                new NewRecordCommand(m_metadataEngine->getCurrentCollectionId(),created,mainUndoCommand);
        }
        DatabaseManager::getInstance().endTransaction();
        m_currentModel->blockSignals(false);

        if (canUndo) {
            //setup main undo command
            m_undoStack->push(mainUndoCommand);
        } else {
            m_undoStack->clear();
        }

        int realRowCount = sModel->realRowCount(); //call before reattach because Smodel gets deleted
        //update views (hard way)
        reattachModelToViews(m_metadataEngine->getCurrentCollectionId());

        statusBar()->showMessage(tr("%1 record(s) duplicated").arg(progress));

        //select first duplicate
        StandardModel::fetchThrough(m_currentModel, realRowCount - progress);
        m_formView->selectionModel()->setCurrentIndex(
                    m_currentModel->index(realRowCount - progress, 1),
                    QItemSelectionModel::SelectCurrent);
    }

    //set focus back (workaround)
    this->activateWindow();
}

void MainWindow::deleteRecordActionTriggered()
{
    if (!m_currentModel) return;
    if (!m_currentModel->rowCount()) {
        QMessageBox box(QMessageBox::Critical, tr("Deletion Failed"),
                        tr("Failed to delete record!<br>"
                           "The collection is empty."),
                        QMessageBox::NoButton,
                        this);
        box.setWindowModality(Qt::WindowModal);
        box.exec();
        return;
    }

    if (m_currentViewMode == FormViewMode) {
        //ask for confirmation
        QMessageBox box(QMessageBox::Question, tr("Delete Record"),
                        tr("Delete current record?"),
                        QMessageBox::Yes | QMessageBox::No,
                        this);
        box.setDefaultButton(QMessageBox::Yes);
        box.setWindowModality(Qt::WindowModal);
        int r = box.exec();
        if (r == QMessageBox::No) return;

        int currentRow = m_formView->getCurrentRow();
        QModelIndex index = m_currentModel->index(currentRow, 0);
        if (index.isValid()) {
            m_formView->setFocus(); //clear focus from form widgets to avoid edit events

            const int cid = m_metadataEngine->getCurrentCollectionId();
            const int id = index.data().toInt();
            int entry = 0;
            if (!DatabaseManager::getInstance().moveToTrash(cid,id,&entry)) {
                QMessageBox::warning(this,tr("Record Trash"),tr("Could not move this record to Trash."));
                return;
            }
            m_undoStack->push(new DeleteRecordCommand(cid,id,entry));
            reattachModelToViews(cid);
            statusBar()->showMessage(tr("Record %1 moved to Trash").arg(id));
        }
    } else { //table view
        QModelIndexList indexes = m_tableView->selectionModel()->selectedIndexes();
        QSet<int> rows;
        int indexesSize = indexes.size();
        for (int i = 0; i < indexesSize; i++) {
            rows.insert(indexes.at(i).row());
        }

        //select entire records
        m_tableView->selectionModel()->select(m_tableView->selectionModel()->selection(),
                                              QItemSelectionModel::ClearAndSelect |
                                              QItemSelectionModel::Rows);

        bool canUndo = rows.size() <= 100;
        if (canUndo) {
            //ask for confirmation
            QMessageBox box(QMessageBox::Question, tr("Delete Record"),
                            tr("Delete selected records?"),
                            QMessageBox::Yes | QMessageBox::No,
                            this);
            box.setDefaultButton(QMessageBox::Yes);
            box.setWindowModality(Qt::WindowModal);
            int r = box.exec();
            if (r == QMessageBox::No) return;
        } else {
            //ask for confirmation
            QMessageBox box(QMessageBox::Question, tr("Delete Record"),
                            tr("Move selected records to Record Trash? Restore individual records from the File menu."),
                            QMessageBox::Yes | QMessageBox::No,
                            this);
            box.setDefaultButton(QMessageBox::Yes);
            box.setWindowModality(Qt::WindowModal);
            int r = box.exec();
            if (r == QMessageBox::No) return;
        }

        //create main undo action
        QUndoCommand *mainUndoCommand = canUndo ? new QUndoCommand(tr("record deletion")) : nullptr;

        //init progress dialog
        QProgressDialog progressDialog(tr("Deleting record 0 of %1")
                                       .arg(rows.size()),
                                       tr("Cancel"), 1,
                                       rows.size(), this);
        progressDialog.setWindowModality(Qt::WindowModal);
        progressDialog.setWindowTitle(tr("Progress"));
#ifdef Q_OS_WIN
        //workaroung for windows bug where dialog remains hidden sometimes
        progressDialog.setMinimumDuration(0);
        progressDialog.show();
#endif // Q_OS_WIN
        int progress = 0;

        //remove selected rows
        m_currentModel->blockSignals(true); //speed up
        auto &manager = DatabaseManager::getInstance();
        auto db = manager.getDatabase();
        const int cid = m_metadataEngine->getCurrentCollectionId();
        if (!db.transaction()) {
            delete mainUndoCommand;
            m_currentModel->blockSignals(false);
            QMessageBox::warning(this,tr("Record Trash"),tr("Could not start a transaction."));
            return;
        }
        bool ok = true;

        //sort rows in a list so that removing from bottom to top works
        QList<int> rowList = rows.values();
        std::sort(rowList.begin(), rowList.end());
        int rowListSize = rowList.size();
        for (int i = rowListSize - 1; i >= 0; i--) {
#ifdef Q_OS_WIN
            //workaroung for windows bug where dialog remains hidden sometimes
            qApp->processEvents();
#endif // Q_OS_WIN
            if (progressDialog.wasCanceled())
                break;
            progressDialog.setValue(++progress);
            progressDialog.setLabelText(tr("Deleting record %1 of %2")
                                        .arg(progress)
                                        .arg(rowListSize));
            int r = rowList.at(i);

            const int record = m_currentModel->index(r,0).data().toInt();
            int entry = 0;
            if (!manager.moveToTrash(cid,record,&entry)) {
                ok = false;
                break;
            }
            if (canUndo) new DeleteRecordCommand(cid,record,entry,mainUndoCommand);
        }
        m_currentModel->blockSignals(false);
        if (!ok || progressDialog.wasCanceled() || !db.commit()) {
            db.rollback();
            delete mainUndoCommand;
            QMessageBox::information(this,tr("Record Trash"),tr("Deletion stopped. No records were removed."));
            return;
        }

        if (canUndo) {
            //setup main undo command
            m_undoStack->push(mainUndoCommand);
        } else {
            m_undoStack->clear();
        }

        //update views (hard way)
        reattachModelToViews(m_metadataEngine->getCurrentCollectionId());

        //status message
        statusBar()->showMessage(tr("%1 record(s) deleted").arg(progress));

        //select record before deleted items
        int previousRecord = 0;
        if (indexes.count() > 0 )
            previousRecord = indexes.at(0).row() - 1;

        StandardModel::fetchThrough(m_currentModel, previousRecord);
        m_formView->selectionModel()->setCurrentIndex(
                    m_currentModel->index(previousRecord, 1),
                    QItemSelectionModel::SelectCurrent);
    }

    //set focus back (workaround)
    this->activateWindow();
}

void MainWindow::newCollectionActionTriggered()
{
    m_dockWidget->createNewCollection();
}

void MainWindow::duplicateCollectionActionTriggered()
{
    m_dockWidget->duplicateCollection();
}

void MainWindow::deleteCollectionActionTriggered()
{
    m_dockWidget->deleteCollection();
}

void MainWindow::deleteAllRecordsActionTriggered()
{
    //ask for confirmation
    QMessageBox box(QMessageBox::Question, tr("Delete All Records"),
                    tr("Are you sure you want to delete all records from the "
                       "current collection?"
                       "<br><br><b>Warning:</b> This cannot be undone!"),
                    QMessageBox::Yes | QMessageBox::No,
                    this);
    box.setDefaultButton(QMessageBox::Yes);
    box.setWindowModality(Qt::WindowModal);
    int r = box.exec();
    if (r == QMessageBox::No) return;

    int id = m_metadataEngine->getCurrentCollectionId();
    const auto failure = BackupManager::recoveryPoint("before-clear");
    if (!failure.isEmpty()) {
        QMessageBox::warning(this, tr("Cannot create recovery point"), failure);
        return;
    }
    m_metadataEngine->deleteAllRecords(id);

    //update views (hard way)
    reattachModelToViews(m_metadataEngine->getCurrentCollectionId());

    statusBar()->showMessage(tr("All records successfully deleted"));

    //set focus back (workaround)
    this->activateWindow();

    //clear undo stack since this action is not undoable
    m_undoStack->clear();
}

void MainWindow::optimizeDbSizeActionTriggered()
{
    double bytesBefore = DatabaseManager::getInstance().getDatabaseFileSize();

    FileManager fm(this);

    QSqlQuery trash(DatabaseManager::getInstance().getDatabase());
    if (trash.exec("SELECT 1 FROM rowseed_trash LIMIT 1") && trash.next()) {
        QMessageBox::information(this, tr("Record Trash"), tr("File cleanup is unavailable while deleted records may need attachments."));
        return;
    }
    const auto failure = BackupManager::recoveryPoint("before-cleanup");
    if (!failure.isEmpty()) {
        QMessageBox::warning(this, tr("Cannot create recovery point"), failure);
        return;
    }
    //remove orphan file ids from database
    //(orphans are files that are in database but not used in any records)
    QStringList orphanFileIds = fm.orphanDatabaseFileList();
    foreach (QString orphanId, orphanFileIds) {
        fm.removeFileMetadata(orphanId.toInt());
    }

    //get unneeded local files (local files that are not in database)
    //this includes orphan files because they just got removed from database
    QStringList files = fm.unneededLocalFileList();

    QString filesDir = fm.getFilesDirectory();
    int steps = 1 + files.size();
    qint64 removedFileBytes = 0;

    //init progress dialog
    QProgressDialog progressDialog(tr("Removing obsolete data..."),
                                   tr("Cancel"), 0,
                                   steps, this);
    progressDialog.setWindowModality(Qt::WindowModal);
    progressDialog.setWindowTitle(tr("Progress"));
#ifdef Q_OS_WIN
    //workaroung for windows bug where dialog remains hidden sometimes
    progressDialog.setMinimumDuration(0);
    progressDialog.show();
#endif // Q_OS_WIN
    int progress = 0;

    //clean db
    DatabaseManager::getInstance().optimizeDatabaseSize();
    progress++;

    foreach (QString s, files) {
#ifdef Q_OS_WIN
        //workaroung for windows bug where dialog remains hidden sometimes
        qApp->processEvents();
#endif // Q_OS_WIN
        if (progressDialog.wasCanceled())
            break;

        //remove file
        removedFileBytes += QFile(filesDir + s).size();
        QFile::remove(filesDir + s);

        progressDialog.setValue(++progress);
    }

    //finished progress dialog should auto close
    //but steps don't match maximum() somehow
    //so force close
    progressDialog.close();

    double bytesAfter = DatabaseManager::getInstance().getDatabaseFileSize();
    double kib = (bytesBefore - bytesAfter) / (1024.0); //B -> KiB
    qint64 mib = removedFileBytes / (1024 * 1024); //b -> MiB

    QMessageBox box(QMessageBox::Information, tr("Database Size"),
                    tr("Database size reduced by %1 KiB\n"
                       "Files archive reduced by %2 MiB").arg(kib).arg(mib),
                    QMessageBox::NoButton,
                    this);
    box.setWindowModality(Qt::WindowModal);
    box.exec();

    //clear undo stack (deleted files/images are not undoable)
    m_undoStack->clear();
}

void MainWindow::newFieldActionTriggered()
{
    if (!m_metadataEngine->getCurrentCollectionId()) return;

    if (!m_addFieldDialog) {
        m_addFieldDialog = new AddFieldDialog(this);
        m_addFieldDialog->setWindowModality(Qt::WindowModal);
    }

    m_addFieldDialog->setCreationMode(AbstractFieldWizard::NewEditMode);
    m_addFieldDialog->show();
}

void MainWindow::duplicateFieldActionTriggered()
{
    if (!m_metadataEngine->getCurrentCollectionId()) return;

    int fieldId;
    if (m_currentViewMode == FormViewMode) {
        fieldId = m_formView->getSelectedField();
    } else {
        if (m_tableView->selectionModel()->hasSelection())
            fieldId = m_tableView->currentIndex().column();
        else
            fieldId = -1;
    }

    if (fieldId == -1) { //if no selection
        QMessageBox box(QMessageBox::Information, tr("Missing Field Selection"),
                        tr("Select a field to duplicate first!"),
                        QMessageBox::NoButton,
                        this);
        box.setWindowModality(Qt::WindowModal);
        box.exec();
        return;
    }

    if (!m_addFieldDialog) {
        m_addFieldDialog = new AddFieldDialog(this);
        m_addFieldDialog->setWindowModality(Qt::WindowModal);
    }

    m_addFieldDialog->setCreationMode(AbstractFieldWizard::DuplicateEditMode,
                                      fieldId,
                                      m_metadataEngine->getCurrentCollectionId());
    m_addFieldDialog->show();
}

void MainWindow::deleteFieldActionTriggered()
{
    if (!m_metadataEngine->getCurrentCollectionId()) return;

    int fieldId;
    if (m_currentViewMode == FormViewMode) {
        m_formView->setFocus(); //clear focus from form widgets to avoid edit events
        fieldId = m_formView->getSelectedField();
    } else {
        if (m_tableView->selectionModel()->hasSelection()) {
            fieldId = m_tableView->currentIndex().column();

            //select entire column
            QModelIndex currentIndex = m_tableView->currentIndex();
            m_tableView->selectionModel()->select(currentIndex,
                                                  QItemSelectionModel::ClearAndSelect |
                                                  QItemSelectionModel::Columns);
        } else {
            fieldId = -1;
        }
    }

    if (fieldId == -1) { //if no selection
        QMessageBox box(QMessageBox::Information, tr("Missing Field Selection"),
                        tr("Select a field to delete first!"),
                        QMessageBox::NoButton,
                        this);
        box.setWindowModality(Qt::WindowModal);
        box.exec();
        return;
    } else {
        //ask for confirmation
        QMessageBox box(QMessageBox::Question, tr("Field Deletion"),
                        tr("Are you sure you want to delete the selected "
                           "collection field with all data related?"
                           "<br><br><b>Warning:</b> This cannot be undone!"),
                        QMessageBox::Yes | QMessageBox::No,
                        this);
        box.setDefaultButton(QMessageBox::Yes);
        box.setWindowModality(Qt::WindowModal);
        int r = box.exec();
        if (r == QMessageBox::No) return;
    }

    const auto error = BackupManager::recoveryPoint("before-field-delete");
    if (!error.isEmpty()) {
        QMessageBox::warning(this, tr("Cannot create recovery point"), error);
        return;
    }
    const int collection = m_metadataEngine->getCurrentCollectionId();
    const auto type = m_metadataEngine->getFieldType(fieldId);
    if (!m_metadataEngine->deleteField(fieldId)) {
        QMessageBox::warning(this, tr("Delete field"), tr("Could not delete the field."));
        return;
    }
    if (type == MetadataEngine::DateType)
        AlarmManager(this).removeAllAlarms(collection, fieldId);

    //clear undo stack since this action is not undoable
    m_undoStack->clear();
}

void MainWindow::modifyFieldActionTriggered()
{
    int fieldId;
    if (m_currentViewMode == FormViewMode) {
        fieldId = m_formView->getSelectedField();
    } else {
        if (m_tableView->selectionModel()->hasSelection())
            fieldId = m_tableView->currentIndex().column();
        else
            fieldId = -1;
    }

    if (fieldId == -1) { //if no selection
        return;
    }

    if (!m_addFieldDialog) {
        m_addFieldDialog = new AddFieldDialog(this);
        m_addFieldDialog->setWindowModality(Qt::WindowModal);
    }

    m_addFieldDialog->setCreationMode(AbstractFieldWizard::ModifyEditMode,
                                      fieldId,
                                      m_metadataEngine->getCurrentCollectionId());
    m_addFieldDialog->show();
}

void MainWindow::chooseFormIcon()
{
    const int collection = m_metadataEngine->getCurrentCollectionId();
    if (!collection)
        return;
    const auto current = CollectionPreferences::load(collection, "form", "icon");
    bool accepted;
    const auto icon = WorkspaceIcons::choose(this, current, accepted);
    if (accepted) {
        if (!CollectionPreferences::save(collection, "form", "icon", icon))
            QMessageBox::warning(this, tr("Form icon"), tr("Could not save the icon."));
        m_dockWidget->getCollectionListView()->viewport()->update();
    }
}

void MainWindow::manageSavedSearches()
{
    const int collection = m_metadataEngine->getCurrentCollectionId();
    if (!collection)
        return;
    const QString category = "search";
    const auto current = m_viewToolBar->searchText();
    QDialog dialog(this);
    dialog.setWindowTitle(tr("Saved views"));
    dialog.resize(440, 320);
    auto *layout = new QVBoxLayout(&dialog);
    auto *searches = new QListWidget(&dialog);
    layout->addWidget(searches, 1);

    auto *tools = new QHBoxLayout;
    auto *save = new QPushButton(tr("Save current view"), &dialog);
    auto *rename = new QPushButton(tr("Rename"), &dialog);
    auto *icon = new QPushButton(tr("Choose icon"), &dialog);
    auto *remove = new QPushButton(tr("Delete"), &dialog);
    for (auto *button : {save, rename, icon, remove})
        tools->addWidget(button);
    layout->addLayout(tools);
    auto *replace = new QPushButton(tr("Update view"), &dialog);
    tools->insertWidget(1, replace);
    auto snapshot = [&](QJsonObject details) {
        auto *header = m_tableView->horizontalHeader();
        details.insert("query", current);
        details.insert("literal", !m_legacyPattern);
        details.insert("mode", int(m_currentViewMode));
        details.insert("cardWidth", m_cardView->cardWidth());
        details.insert("sort", qMax(0, header->sortIndicatorSection()));
        details.insert("descending", header->sortIndicatorOrder() == Qt::DescendingOrder);
        return details;
    };

    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Open | QDialogButtonBox::Cancel, &dialog);
    auto *apply = buttons->button(QDialogButtonBox::Open);
    apply->setText(tr("Apply"));
    layout->addWidget(buttons);

    const auto selected = [&] {
        return searches->currentItem() ? searches->currentItem()->text() : QString();
    };
    const auto reload = [&](const QString &selection) {
        searches->clear();
        for (const auto &name : CollectionPreferences::names(collection, category)) {
            const auto saved = CollectionPreferences::load(collection, category, name);
            auto *item = new QListWidgetItem(WorkspaceIcons::icon(saved.value("icon").toObject()), name, searches);
            item->setToolTip(saved.value("query").toString().startsWith("smart:") ? tr("Rule-based view") : saved.value("query").toString());
            if (name == selection)
                searches->setCurrentItem(item);
        }
        if (!searches->currentItem() && searches->count())
            searches->setCurrentRow(0);
    };
    const auto updateButtons = [&] {
        for (auto *button : {replace, rename, icon, remove, apply})
            button->setEnabled(!selected().isEmpty());
    };
    const auto saveNamed = [&](const QString &name, const QJsonObject &details) {
        if (CollectionPreferences::save(collection, category, name, details))
            return true;
        QMessageBox::warning(&dialog, tr("Saved views"), tr("Could not save the search."));
        return false;
    };
    connect(searches, &QListWidget::itemSelectionChanged, &dialog, updateButtons);
    connect(searches, &QListWidget::itemDoubleClicked, &dialog, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::accepted, &dialog, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
    connect(save, &QPushButton::clicked, &dialog, [&] {
        const auto name = QInputDialog::getText(&dialog, tr("Save view"), tr("Name")).trimmed();
        if (name.isEmpty())
            return;
        if (CollectionPreferences::names(collection, category).contains(name)) {
            QMessageBox::information(&dialog, tr("Save view"), tr("Choose a different name."));
            return;
        }
        if (saveNamed(name, snapshot({})))
            reload(name);
    });
    connect(replace, &QPushButton::clicked, &dialog, [&] {
        const auto name = selected();
        if (QMessageBox::question(&dialog, tr("Update view"),
                tr("Replace the filter, layout and sort for “%1” with the current settings?").arg(name),
                QMessageBox::Yes | QMessageBox::No, QMessageBox::No) == QMessageBox::Yes)
            saveNamed(name, snapshot(CollectionPreferences::load(collection, category, name)));
    });
    connect(rename, &QPushButton::clicked, &dialog, [&] {
        const auto old = selected();
        const auto name = QInputDialog::getText(&dialog, tr("Rename view"), tr("Name"),
                                                QLineEdit::Normal, old).trimmed();
        if (name.isEmpty() || name == old)
            return;
        if (CollectionPreferences::names(collection, category).contains(name)) {
            QMessageBox::information(&dialog, tr("Rename view"), tr("Choose a different name."));
            return;
        }
        if (CollectionPreferences::rename(collection, category, old, name))
            reload(name);
        else
            QMessageBox::warning(&dialog, tr("Rename view"), tr("Could not rename the view."));
    });
    connect(icon, &QPushButton::clicked, &dialog, [&] {
        const auto name = selected();
        auto details = CollectionPreferences::load(collection, category, name);
        bool accepted;
        const auto choice = WorkspaceIcons::choose(&dialog, details.value("icon").toObject(), accepted);
        if (accepted) {
            details.insert("icon", choice);
            if (saveNamed(name, details))
                reload(name);
        }
    });
    connect(remove, &QPushButton::clicked, &dialog, [&] {
        if (QMessageBox::question(&dialog, tr("Delete view"), tr("Delete “%1”? All records will remain.").arg(selected()),
                                  QMessageBox::Yes | QMessageBox::No, QMessageBox::No) != QMessageBox::Yes)
            return;
        if (!CollectionPreferences::remove(collection, category, selected()))
            QMessageBox::warning(&dialog, tr("Delete view"), tr("Could not delete the view."));
        reload({});
    });
    reload({});
    updateButtons();
    const bool open = dialog.exec() == QDialog::Accepted;
    refreshSavedViews();
    if (open && !selected().isEmpty())
        openSavedView(selected());
}

void MainWindow::refreshSavedViews()
{
    auto *list = m_dockWidget->views();
    list->clear();
    const int id = m_metadataEngine->getCurrentCollectionId();
    if (!id)
        return;
    for (const auto &name : CollectionPreferences::names(id, "search")) {
        const auto data = CollectionPreferences::load(id, "search", name);
        auto icon = WorkspaceIcons::icon(data.value("icon").toObject());
        if (icon.isNull())
            icon = WorkspaceIcons::material("bookmark_border");
        auto *item = new QListWidgetItem(icon, name, list);
        item->setToolTip(name);
    }
    if (!list->count()) {
        auto *item = new QListWidgetItem(tr("+ Save current view"), list);
        item->setData(Qt::UserRole, true);
    }
}

void MainWindow::openSavedView(const QString &name)
{
    const int id = m_metadataEngine->getCurrentCollectionId();
    const auto saved = CollectionPreferences::load(id, "search", name);
    const auto query = saved.value("query").toString();
    const int sort = saved.value("sort").toInt(-1);
    if (!m_currentModel || !saved.value("query").isString() || sort >= m_currentModel->columnCount()
            || (query.startsWith("smart:") && StandardModel::searchFilter(id, query) == "0")) {
        m_dockWidget->views()->clearSelection();
        QMessageBox::warning(this, tr("View needs attention"),
            tr("A field or rule is unavailable. Set a new filter, then choose Saved → Update view."));
        return;
    }
    m_legacyPattern = !saved.value("literal").toBool() && !query.startsWith("smart:")
                      && (query.contains('%') || query.contains('_'));
    {
        const QSignalBlocker block(m_viewToolBar);
        m_viewToolBar->setSearchText(query);
    }
    if (sort >= 0)
        m_tableView->sortByColumn(sort, saved.value("descending").toBool() ? Qt::DescendingOrder : Qt::AscendingOrder);
    applySearch(query);
    m_undoStack->clear();
    switch (saved.value("mode").toInt(-1)) {
    case FormViewMode: formViewModeTriggered(); break;
    case TableViewMode: tableViewModeTriggered(); break;
    case CardViewMode:
        if (saved.contains("cardWidth"))
            findChild<QSlider *>("cardSize")->setValue(saved.value("cardWidth").toInt(232));
        cardViewModeTriggered();
        break;
    }
    statusBar()->showMessage(m_legacyPattern ? tr("%1 · Legacy wildcard search").arg(name) : name, 5000);
}

void MainWindow::updateSearchResults()
{
    const auto *records = qobject_cast<StandardModel *>(m_currentModel);
    if (records && !records->filter().isEmpty() && !records->rowCount())
        m_viewStackedWidget->setCurrentWidget(m_noResults);
    else
        m_viewStackedWidget->setCurrentIndex(m_currentViewMode);
}

void MainWindow::searchSlot(const QString &s)
{
    if (!m_currentModel)
        return;
    m_legacyPattern = false;
    m_dockWidget->views()->clearSelection();
    applySearch(s);
    // Search changes the row numbers referenced by undo commands.
    m_undoStack->clear();
}

void MainWindow::applySearch(const QString &s)
{
    if (!m_metadataEngine->getCurrentCollectionId()) return;

    auto *records = qobject_cast<StandardModel *>(m_currentModel);
    if (!records)
        return;
    {
        // Avoid repeated summaries while the model and selection reset.
        QScopedValueRollback<bool> applyingSearch(m_applyingSearch, true);
        m_formView->setSearchTerm(s.startsWith("smart:") ? QString() : s);
        records->setFilter(StandardModel::searchFilter(m_metadataEngine->getCurrentCollectionId(), s, !m_legacyPattern));
        updateSearchResults();
        m_formView->selectionModel()->setCurrentIndex(records->index(0, 1),
                                                      QItemSelectionModel::ClearAndSelect);
    }
    refreshSummaryBar();
}

void MainWindow::selectAllActionTriggered()
{
    if (!m_currentModel) return;

    //set form view
    tableViewModeTriggered();

    StandardModel::fetchThrough(m_currentModel, INT_MAX);
    //select all
    QModelIndex p;
    QModelIndex topLeft = m_currentModel->index(0, 1, p);
    QModelIndex bottomRight = m_currentModel->index(
                m_currentModel->rowCount(p)-1,
                m_currentModel->columnCount(p)-1,
                p);
    QItemSelection selection(topLeft, bottomRight);
    m_formView->selectionModel()->select(selection, QItemSelectionModel::ClearAndSelect);
}

void MainWindow::backupActionTriggered()
{
    setFocus();
    BackupDialog dialog(this);
    if (dialog.exec() == QDialog::Accepted && !dialog.backupRestored().isEmpty())
        switchWorkspace(dialog.backupRestored());
}

void MainWindow::printActionTriggered()
{
    if ((!m_currentModel) || (!m_currentModel->rowCount())) {
        QMessageBox box(QMessageBox::Information, tr("Printing aborted"),
                        tr("There are no records to print!"),
                        QMessageBox::NoButton,
                        this);
        box.setWindowModality(Qt::WindowModal);
        box.exec();
        return;
    }

    QList<int> recordIdList; //ids of records to print

    if (m_currentViewMode == FormViewMode) {
        //get current record id
        int currentRow = m_formView->getCurrentRow();
        QModelIndex index = m_currentModel->index(currentRow, 0);
        if (index.isValid()) {
            bool ok;
            int recordId = index.data().toInt(&ok);
            if (ok)
                recordIdList.append(recordId);
        }

    } else { //table view
        QModelIndexList indexes = m_tableView->selectionModel()->selectedIndexes();
        QSet<int> rows;
        int indexesSize = indexes.size();
        for (int i = 0; i < indexesSize; i++) {
            rows.insert(indexes.at(i).row());
        }

        QList<int> rowList = rows.values();
        int size = rowList.size();
        QModelIndex index;
        //extract record ids
        for (int i = 0; i < size; i++) {
            index = m_currentModel->index(rowList.at(i), 0);
            if (index.isValid()) {
                bool ok;
                int recordId = index.data().toInt(&ok);
                if (ok)
                    recordIdList.append(recordId);
            }
        }
    }

    StandardModel::fetchThrough(m_currentModel, INT_MAX);
    QList<int> filtered;
    for (int row = 0; row < m_currentModel->rowCount(); ++row)
        filtered.append(m_currentModel->index(row, 0).data().toInt());
    PrintDialog d(m_metadataEngine->getCurrentCollectionId(), recordIdList, filtered, this);
    d.exec();

    //set focus back (workaround)
    this->activateWindow();
}

void MainWindow::exportActionTriggered()
{
    if ((!m_currentModel) || (!m_currentModel->rowCount())) {
        QMessageBox box(QMessageBox::Information, tr("Export aborted"),
                        tr("There are no records to export!"),
                        QMessageBox::NoButton,
                        this);
        box.setWindowModality(Qt::WindowModal);
        box.exec();
        return;
    }

    QList<int> recordIdList; //ids of records to export

    if (m_currentViewMode == FormViewMode) {
        //get current record id
        int currentRow = m_formView->getCurrentRow();
        QModelIndex index = m_currentModel->index(currentRow, 0);
        if (index.isValid()) {
            bool ok;
            int recordId = index.data().toInt(&ok);
            if (ok)
                recordIdList.append(recordId);
        }

    } else { //table view
        QModelIndexList indexes = m_tableView->selectionModel()->selectedIndexes();
        QSet<int> rows;
        int indexesSize = indexes.size();
        for (int i = 0; i < indexesSize; i++) {
            rows.insert(indexes.at(i).row());
        }

        QList<int> rowList = rows.values();
        int size = rowList.size();
        QModelIndex index;
        //extract record ids
        for (int i = 0; i < size; i++) {
            index = m_currentModel->index(rowList.at(i), 0);
            if (index.isValid()) {
                bool ok;
                int recordId = index.data().toInt(&ok);
                if (ok)
                    recordIdList.append(recordId);
            }
        }
    }

    //export dialog
    ExportDialog d(m_metadataEngine->getCurrentCollectionId(),
                  recordIdList,
                  this);
    d.exec();

    //set focus back (workaround)
    this->activateWindow();
}

void MainWindow::importActionTriggered()
{
    //import dialog
    ImportDialog d(this);
    d.exec();

    //refresh collection list view
    m_dockWidget->getCollectionListView()->detachModel();
    m_dockWidget->getCollectionListView()->attachModel();

    //set focus back (workaround)
    this->activateWindow();
}

void MainWindow::lockFormViewActionToggled(const bool locked)
{
    m_formView->setLockFormLayout(locked);
}

void MainWindow::safeEditModeActionToggled(const bool locked)
{
    m_safeEditModeAction->setChecked(locked);

    lockFormViewActionToggled(locked);
    m_lockFormViewAction->setDisabled(locked);
    m_lockFormViewAction->setChecked(locked);

    m_newFieldAction->setDisabled(locked);
    m_deleteAllRecordsAction->setDisabled(locked);
    m_deleteCollectionAction->setDisabled(locked);
    m_newCollectionAction->setDisabled(locked);
    m_newTemplateCollectionAction->setDisabled(locked);
    m_duplicateCollectionAction->setDisabled(locked);
    m_importAction->setDisabled(locked);
    m_addFilesAction->setDisabled(locked);

    m_dockWidget->getCollectionListView()->setSafeEditMode(locked);
    m_formView->setSafeEditMode(locked);
    m_viewToolBar->setSafeEditMode(locked);
    m_tableView->setSafeEditMode(locked);
}

void MainWindow::showAlarmListDialog()
{
    if (!m_alarmListDialog) {
        m_alarmListDialog = new AlarmListDialog(this);
        connect(m_alarmListDialog, SIGNAL(showRecord(int,int,int)),
                this, SLOT(showRecordfromAlarm(int,int,int)));
    } else {
        //check again
        m_alarmListDialog->reloadAlarmList();
    }
    m_alarmListDialog->show();
    m_alarmListDialog->activateWindow();
}

void MainWindow::showRecordfromAlarm(int collectionId,
                                     int fieldId,
                                     int recordId)
{
    if (!m_currentModel) return;

    //set collection
    if (collectionId != m_metadataEngine->getCurrentCollectionId()) {
        m_metadataEngine->setCurrentCollectionId(collectionId);
    }

    StandardModel::fetchThrough(m_currentModel, INT_MAX);
    //get row
    int row = -1;
    Qt::MatchFlags flags = Qt::MatchFlags( Qt::MatchExactly | Qt::MatchWrap );
    QModelIndexList indexList = m_currentModel->match(m_currentModel->index(0,0), Qt::DisplayRole,
                                                      recordId, flags);
    if (!indexList.isEmpty()) {
        row = indexList.at(0).row();
    }


    if (row != -1) {
        m_formView->selectionModel()->setCurrentIndex(
                    m_currentModel->index(row, fieldId),
                    QItemSelectionModel::SelectCurrent);
    }

    this->activateWindow();
}

void MainWindow::checkForUpdatesSlot()
{
    //check if current version has been just updated and inform user if so
    if (m_settingsManager->restoreSoftwareBuild() < DefinitionHolder::SOFTWARE_BUILD) {
        UpgradeSuccessDialog *ud = new UpgradeSuccessDialog(this);
        ud->exec();
    }

    //ask user on auto update checking on 2nd start
    if ((!m_settingsManager->isFirstTimeStart()) && (!DefinitionHolder::APP_STORE)) {
        if (!m_settingsManager->restoreUserConfirmedAutoUpdateChecks()) {
            int r = QMessageBox::question(this, tr("Software Updates"),
                                          tr("Should %1 <b>check automatically</b> for software updates?<br />"
                                             "This option can be changes later at any time in the software preferences.<br /><br />"
                                             "The information about the latest release is downloaded from GitHub, "
                                             "their <a href=\"https://help.github.com/en/articles/github-privacy-statement\">"
                                             "privacy policy</a> may apply.").arg(DefinitionHolder::NAME),
                                          QMessageBox::Yes | QMessageBox::No, QMessageBox::Yes);
            if ((r == QMessageBox::Yes) || (r == QMessageBox::No)) {
                m_settingsManager->saveUserConfirmedAutoUpdateChecks(true);
                m_settingsManager->saveCheckUpdates(r == QMessageBox::Yes);
            }
        }
    }

    if (!(DefinitionHolder::APP_STORE || (!m_settingsManager->restoreCheckUpdates()))) {
        if (!m_updateManager) {
            m_updateManager = new UpdateManager(this);
            connect(m_updateManager, SIGNAL(noUpdateSignal()),
                    this, SLOT(noUpdateFoundSlot()));
            connect(m_updateManager, SIGNAL(updateErrorSignal()),
                    this, SLOT(updateErrorSlot()));
            connect(m_updateManager, SIGNAL(updatesAccepted()),
                    this, SLOT(close()));
        }

        //start async update check
        statusBar()->showMessage(tr("Checking for updates..."));
        m_updateManager->checkForUpdates();
    }
}

void MainWindow::noUpdateFoundSlot()
{
    statusBar()->showMessage(tr("Your software version is up to date"));
}

void MainWindow::updateErrorSlot()
{
    statusBar()->showMessage(tr("Error while checking for software updates"));
}

void MainWindow::reattachModelToViewsSlot()
{
    //reattach model with current collection id
    reattachModelToViews(m_metadataEngine->getCurrentCollectionId());
}


//-----------------------------------------------------------------------------
// Private
//-----------------------------------------------------------------------------

void MainWindow::createActions()
{
    m_quitAction = new QAction(tr("&Quit"), this);
    m_quitAction->setStatusTip(tr("Exit from this application"));
    m_quitAction->setShortcut(QKeySequence::Quit);
    m_quitAction->setMenuRole(QAction::QuitRole);

    m_aboutAction = new QAction(tr("About %1").arg(DefinitionHolder::NAME), this);
    m_aboutAction->setMenuRole(QAction::AboutRole);

    m_aboutQtAction = new QAction(tr("About Qt"), this);
    m_aboutQtAction->setMenuRole(QAction::AboutQtRole);

    m_onlineDocAction = new QAction(tr("Online documentation"), this);
    m_onlineDocAction->setStatusTip(tr("View the project wiki on GitHub"));

    m_donateAction = new QAction(tr("Donate!"), this);
    m_donateAction->setStatusTip(tr("Say thanks by donating any amount"));

    m_newCollectionAction = new QAction(tr("New Collection..."), this);
    m_newCollectionAction->setIcon(WorkspaceIcons::material("create_new_folder"));
    m_newCollectionAction->setStatusTip(tr("Create a new collection"));

    m_addFilesAction = new QAction(WorkspaceIcons::material("file_upload"), tr("Add files…"), this);
    m_addFilesAction->setToolTip(tr("Copy files into this library, one record per file"));
    connect(m_addFilesAction, &QAction::triggered, this, [this] {
        const int id = m_metadataEngine->getCurrentCollectionId();
        const auto paths = QFileDialog::getOpenFileNames(this, tr("Add files to the library"));
        if (id == m_metadataEngine->getCurrentCollectionId())
            importLibraryFiles(paths);
    });
    m_newTemplateCollectionAction = new QAction(tr("New from Template..."), this);
    m_newTemplateCollectionAction->setIcon(WorkspaceIcons::material("dashboard_customize"));
    m_newTemplateCollectionAction->setStatusTip(tr("Create a collection from a built-in template"));

    m_duplicateCollectionAction = new QAction(tr("Duplicate Collection"), this);
    m_duplicateCollectionAction->setIcon(WorkspaceIcons::material("folder_copy"));
    m_duplicateCollectionAction->setStatusTip(tr("Duplicate current collection"));

    m_deleteCollectionAction = new QAction(tr("Delete Collection"), this);
    m_deleteCollectionAction->setIcon(WorkspaceIcons::material("folder_delete"));
    m_deleteCollectionAction->setStatusTip(tr("Delete current collection"));

    m_newRecordAction = new QAction(tr("New Record"), this);
    m_newRecordAction->setShortcut(QKeySequence::New);
    m_newRecordAction->setIcon(WorkspaceIcons::material("note_add"));

    m_newFieldAction = new QAction(tr("New Field..."), this);
    m_newFieldAction->setIcon(WorkspaceIcons::material("add_box"));

    m_backupAction = new QAction(tr("Backup..."), this);
    m_backupAction->setStatusTip(tr("Backup or restore a database file"));

    m_settingsAction = new QAction(tr("Preferences"), this);
    m_settingsAction->setMenuRole(QAction::PreferencesRole);
    m_settingsAction->setShortcut(QKeySequence::Preferences);
    m_settingsAction->setStatusTip(tr("Change application settings"));

    m_undoAction = m_undoStack->createUndoAction(this, tr("Undo"));
    m_undoAction->setShortcut(QKeySequence::Undo);

    m_redoAction = m_undoStack->createRedoAction(this, tr("Redo"));
    m_redoAction->setShortcut(QKeySequence::Redo);

    m_selectAllAction = new QAction(tr("Select all records"), this);

    m_formIconAction = new QAction(tr("Choose form icon…"), this);
    connect(m_formIconAction, &QAction::triggered, this, &MainWindow::chooseFormIcon);
    m_findAction = new QAction(tr("Find"), this);
    m_findAction->setShortcut(QKeySequence::Find);

    m_formViewModeAction = new QAction(tr("Form View"), this);
    m_formViewModeAction->setShortcut(QString("CTRL+G"));
    m_formViewModeAction->setStatusTip(tr("Change current view mode to a form-like view"));
    m_formViewModeAction->setCheckable(true);
    m_formViewModeAction->setChecked(true);

    m_tableViewModeAction = new QAction(tr("Table View"), this);
    m_tableViewModeAction->setShortcut(QString("CTRL+T"));
    m_tableViewModeAction->setStatusTip(tr("Change current view mode to a table-like view"));
    m_tableViewModeAction->setCheckable(true);

    m_cardViewModeAction = new QAction(tr("Card View"), this);
    m_cardViewModeAction->setShortcut(QString("CTRL+K"));
    m_cardViewModeAction->setStatusTip(tr("Change current view mode to a visual card grid"));
    m_cardViewModeAction->setCheckable(true);

    m_toggleRecordListAction = new QAction(tr("Show Record List"), this);
    m_toggleRecordListAction->setIcon(WorkspaceIcons::material("view_sidebar"));
    m_toggleRecordListAction->setCheckable(true);
    m_toggleRecordListAction->setChecked(true);
    m_toggleRecordListAction->setStatusTip(tr("Show or hide the record list beside Form View"));

    m_viewModeActionSeparator = new QAction(tr("View Mode"), this);
    m_viewModeActionSeparator->setSeparator(true);

    m_viewModeActionGroup = new QActionGroup(this);
    m_viewModeActionGroup->addAction(m_formViewModeAction);
    m_viewModeActionGroup->addAction(m_tableViewModeAction);
    m_viewModeActionGroup->addAction(m_cardViewModeAction);

#ifdef Q_OS_MACOS
    m_minimizeAction = new QAction(tr("Minimize"), this);
    m_minimizeAction->setShortcut(QString("CTRL+M"));

    m_closeWindowAction = new QAction(tr("Close"), this);
    m_closeWindowAction->setShortcut(QString("CTRL+W"));
#endif //Q_OS_MACOS

    m_fullscreenAction = new QAction(tr("Fullscreen"), this);
#ifndef Q_OS_MACOS
    m_fullscreenAction->setShortcut(QString("F11"));
#endif

    m_toggleDockAction = new QAction(tr("Hide collection sidebar"), this);
    m_toggleDockAction->setCheckable(true);
    m_toggleDockAction->setShortcut(QString("CTRL+B"));

    m_deleteAllRecordsAction = new QAction(tr("Delete all records"), this);
    m_deleteAllRecordsAction->setStatusTip(
                tr("Remove all records from current collection"));

    m_optimizeDbSizeAction = new QAction(tr("Free unused space"), this);
    m_optimizeDbSizeAction->setStatusTip(tr("Optimize size of database file "
                                            "by freeing unused resources"));

    m_checkUpdatesAction = new QAction(tr("Check for updates"), this);
    m_checkUpdatesAction->setStatusTip(tr("Check for %1 updates")
                                     .arg(DefinitionHolder::NAME));
    m_checkUpdatesAction->setMenuRole(QAction::ApplicationSpecificRole);

    m_showAlarmDialogAction = new QAction(tr("Date reminder list..."), this);

    m_printAction = new QAction(tr("Report..."), this);
    m_printAction->setStatusTip(tr("Design, preview, print, and export reports"));
    m_printAction->setShortcut(QKeySequence::Print);

    m_importAction = new QAction(tr("Import..."), this);
    m_importAction->setStatusTip(tr("Import existing records to the database"));

    m_exportAction = new QAction(tr("Export..."), this);
    m_exportAction->setStatusTip(tr("Export all or only selected records"));

    m_lockFormViewAction = new QAction(tr("Lock form view"), this);
    m_lockFormViewAction->setCheckable(true);
    m_lockFormViewAction->setShortcut(QString("CTRL+L"));
    m_lockFormViewAction->setIcon(WorkspaceIcons::material("lock_outline"));
    m_lockFormViewAction->setStatusTip(tr("Lock the form view design to prevent "
                                          "unwanted field movements"));

    m_safeEditModeAction = new QAction(tr("Simple edit mode (safe mode)"), this);
    m_safeEditModeAction->setCheckable(true);
    m_safeEditModeAction->setStatusTip(tr("Lock all destructive actions to prevent "
                                          "changes to collections. Only editing of records is allowed."));
}

void MainWindow::createToolBar()
{
    m_toolBar = new QToolBar(tr("Toolbar"), this);

    //set object name to allow saveState()
    m_toolBar->setObjectName("mainToolBar");

    m_toolBar->setIconSize(QSize(20, 20));
    m_toolBar->setMovable(false);

    m_toolBar->addAction(m_newCollectionAction);
    m_toolBar->addAction(m_newTemplateCollectionAction);
    m_toolBar->addAction(m_duplicateCollectionAction);
    m_toolBar->addAction(m_deleteCollectionAction);
    auto *explore = m_toolBar->addAction(WorkspaceIcons::material("search"), tr("Explore"));
    explore->setObjectName("exploreWorkspace");
    explore->setShortcut(QKeySequence("Ctrl+Shift+F"));
    connect(explore, &QAction::triggered, this, [this] {
        if (auto *editor = QApplication::focusWidget())
            editor->clearFocus();
        ExploreDialog dialog(this);
        dialog.exec();
        if (dialog.changed)
            refreshWorkspace(m_metadataEngine->getCurrentCollectionId(), false);
        if (dialog.record) {
            m_viewToolBar->setSearchText({});
            m_metadataEngine->setCurrentCollectionId(dialog.collection);
            formViewModeTriggered();
            showRecordfromAlarm(dialog.collection, 1, dialog.record);
        }
    });
    auto *space = new QWidget(m_toolBar);
    space->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Preferred);
    m_toolBar->addWidget(space);
    m_toolBar->addAction(m_addFilesAction);
    m_toolBar->addAction(m_toggleRecordListAction);
    m_toolBar->addAction(m_lockFormViewAction);

    for (auto *action : {m_newCollectionAction, m_newTemplateCollectionAction, explore,
                         m_addFilesAction, m_toggleRecordListAction, m_lockFormViewAction}) {
        if (auto *button = qobject_cast<QToolButton *>(m_toolBar->widgetForAction(action)))
            button->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
    }
    this->addToolBar(m_toolBar);
}

void MainWindow::createDockWidget()
{
    m_dockWidget = new DockWidget(this);
    m_dockContainerWidget = new QDockWidget(tr("Collections"), this);

    //set object name to allow saveState()
    m_dockContainerWidget->setObjectName("collectionDock");

    m_dockContainerWidget->setFeatures(QDockWidget::NoDockWidgetFeatures);
    m_dockContainerWidget->setWidget(m_dockWidget);

    addDockWidget(Qt::LeftDockWidgetArea, m_dockContainerWidget);
    m_inspector = new QDockWidget(tr("Inspector"), this);
    m_inspector->setObjectName("recordInspector");
    auto *details = new QTextBrowser(m_inspector);
    details->setFrameShape(QFrame::NoFrame);
    details->document()->setDocumentMargin(18);
    details->setMinimumWidth(245);
    details->setOpenLinks(false);
    connect(details, &QTextBrowser::anchorClicked, this, [this](const QUrl &url) {
        if (url.scheme() != "record") return;
        const int cid = url.path().section('/',0,0).toInt();
        const int row = url.path().section('/',1,1).toInt();
        if (cid < 1 || row < 1) return;
        m_viewToolBar->setSearchText({});
        showRecordfromAlarm(cid,1,row);
    });
    m_inspector->setWidget(details);
    addDockWidget(Qt::RightDockWidgetArea, m_inspector);
    m_inspector->hide();
    connect(m_inspector, &QDockWidget::visibilityChanged, this, &MainWindow::refreshInspector);
}

void MainWindow::refreshInspector()
{
    if (!m_inspector || !m_inspector->isVisible()) return;
    auto *details = static_cast<QTextBrowser *>(m_inspector->widget());
    const auto current = m_tableView->currentIndex();
    if (!current.isValid() || current.model() != m_currentModel) {
        details->setPlainText(tr("Select a record to see its details."));
        return;
    }
    const int cid = m_metadataEngine->getCurrentCollectionId();
    const int rowId = current.sibling(current.row(),0).data().toInt();
    const auto derived = WorkspaceApi::derivedValues(cid,rowId);
    QString html = QString("<h3>%1</h3>").arg(m_metadataEngine->getCurrentCollectionName().toHtmlEscaped());
    for (int col = 1; col < m_currentModel->columnCount(); ++col) {
        const auto display = m_metadataEngine->getFieldProperties(MetadataEngine::DisplayProperty, col);
        const MetadataPropertiesParser props(display);
        if (props.getValue("secret") == "1") continue;
        const auto type = m_metadataEngine->getFieldType(col);
        QString value = derived.value(col,current.sibling(current.row(), col).data()).toString();
        if (value.isEmpty()) continue;
        if (type == MetadataEngine::ImageType || type == MetadataEngine::FilesType) {
            QStringList names;
            for (const auto &id : value.split(',', Qt::SkipEmptyParts)) {
                QString name, stored, dir;
                QDateTime date;
                if (m_metadataEngine->getContentFile(id.toInt(), name, stored, date, dir))
                    names << name;
            }
            value = names.join(", ");
        } else if (type == MetadataEngine::ComboboxType) {
            const auto labels = CascadeChoices::labels(display);
            QStringList text;
            for (const auto &id : value.split(',', Qt::SkipEmptyParts))
                text << labels.value(id, id);
            value = text.join(", ");
        } else if (type == MetadataEngine::CheckboxType) {
            value = value.toInt() ? tr("Yes") : tr("No");
        }
        html += QString("<p><small><b>%1</b></small><br>%2</p>")
            .arg(m_metadataEngine->getFieldName(col).toHtmlEscaped(),
                 value.left(2000).toHtmlEscaped().replace('\n', "<br>"));
    }
    const auto db = DatabaseManager::getInstance().getDatabase();
    QStringList links;
    QSqlQuery schema(db);
    const int version = schema.exec("PRAGMA schema_version") && schema.next() ? schema.value(0).toInt() : -1;
    if ((version < 0 || version != m_linkSchema) && schema.exec("SELECT _id,name,table_name FROM collections")) {
        m_backlinks.clear();
        m_linkSchema = version;
        while (schema.next()) {
            const auto table = schema.value(2).toString();
            QSqlQuery fields(db);
            if (!fields.exec("SELECT key,value FROM " + db.driver()->escapeIdentifier(table + "_metadata",QSqlDriver::TableName)
                             + " WHERE key GLOB 'col[0-9]*_display' AND value LIKE '%linkCollection:%'")) continue;
            while (fields.next()) {
                const MetadataPropertiesParser props(fields.value(1).toString());
                const int target = props.getValue("linkCollection").toInt();
                const int col = fields.value(0).toString().section('_',0,0).mid(3).toInt();
                if (target && col && props.getValue("link") == "1")
                    m_backlinks.insert(target,Backlink{schema.value(0).toInt(),col,
                        db.driver()->escapeIdentifier(table,QSqlDriver::TableName),schema.value(1).toString()});
            }
        }
    }
    for (const auto &edge : m_backlinks.values(cid)) {
        QSqlQuery refs(db);
        refs.prepare(QString("SELECT _id FROM %1 WHERE CAST(\"%2\" AS INTEGER)=? ORDER BY _id LIMIT 20")
                         .arg(edge.table).arg(edge.column));
        refs.addBindValue(rowId);
        if (refs.exec()) while (refs.next())
            links << QString("<a href='record:%1/%2'>%3 · #%2</a>")
                        .arg(edge.collection).arg(refs.value(0).toInt()).arg(edge.name.toHtmlEscaped());
    }
    if (!links.isEmpty()) html += "<h4>" + tr("Linked from") + "</h4>" + links.join("<br>");
    details->setHtml(html);
}

void MainWindow::pasteRows(bool fill)
{
    if (!m_currentModel || m_safeEditModeAction->isChecked()) return;
    setFocus();
    const int cid = m_metadataEngine->getCurrentCollectionId();
    int first = qMax(1, m_tableView->currentIndex().column());
    if (fill) {
        first = m_currentModel->columnCount();
        for (const auto &cell : m_tableView->selectionModel()->selectedIndexes())
            if (cell.column() > 0) first = qMin(first,cell.column());
        if (first == m_currentModel->columnCount()) return;
    }
    auto lines = QApplication::clipboard()->text().replace("\r\n", "\n").split('\n');
    if (!lines.isEmpty() && lines.last().isEmpty()) lines.removeLast();
    if (lines.isEmpty() || lines.size() > 1000 || (fill && lines.size() != 1)) {
        QMessageBox::warning(this, tr("Paste"), tr("Copy up to 1,000 tab-separated rows, or one row to fill a selection."));
        return;
    }
    QJsonArray rows;
    const int width = lines.first().count('\t')+1;
    for (const auto &line : lines) {
        const auto cells = line.split('\t');
        if (cells.size() != width || first + width > m_currentModel->columnCount()) {
            QMessageBox::warning(this, tr("Paste"), tr("Each row must have the same width and fit from the current column."));
            return;
        }
        QJsonObject values;
        for (int i = 0; i < width; ++i)
            values.insert(QString::number(m_metadataEngine->stableFieldId(cid, first+i)), cells.at(i));
        if (fill) {
            QSet<int> ids;
            for (const auto &idx : m_tableView->selectionModel()->selectedIndexes())
                ids.insert(idx.sibling(idx.row(), 0).data().toInt());
            for (int id : ids) rows.append(QJsonObject{{"record_id", id},{"values", values}});
        } else rows.append(QJsonObject{{"values", values}});
    }
    QJsonObject params{{"collection_id", cid},{"rows", rows}};
    const auto call = [&](const QString &method) {
        return WorkspaceApi::execute({{"version",1},{"method",method},{"params",params}}).body;
    };
    const auto preview = call("preview_batch");
    if (!preview.contains("result")) {
        QMessageBox::warning(this, tr("Paste"), preview.value("error").toObject().value("message").toString());
        return;
    }
    if (QMessageBox::question(this, tr("Review paste"),
            (fill ? tr("Update %1 selected records in %2 starting at %3?") :
                    tr("Add %1 records to %2 starting at %3?"))
                .arg(rows.size()).arg(m_metadataEngine->getCurrentCollectionName(),
                                      m_metadataEngine->getFieldName(first)),
            QMessageBox::Yes | QMessageBox::Cancel, QMessageBox::Cancel) != QMessageBox::Yes) return;
    if (fill) {
        const auto failure = BackupManager::recoveryPoint("before-fill");
        if (!failure.isEmpty()) {
            QMessageBox::warning(this, tr("Cannot create recovery point"), failure);
            return;
        }
    }
    params.insert("preview_token", preview.value("result").toObject().value("preview_token"));
    const auto applied = call("apply_batch");
    if (applied.contains("error")) {
        QMessageBox::warning(this, tr("Paste"), applied.value("error").toObject().value("message").toString());
        return;
    }
    refreshWorkspace(cid, false);
    statusBar()->showMessage(tr("%1 records saved").arg(rows.size()), 5000);
}

void MainWindow::createMenu()
{
    m_newMenu = new QMenu(tr("New"), this);
    m_newMenu->addAction(m_newCollectionAction);
    m_newMenu->addAction(m_newTemplateCollectionAction);
    m_newMenu->addAction(m_newRecordAction);
    m_newMenu->addAction(m_newFieldAction);

    m_fileMenu = menuBar()->addMenu(tr("&File"));
    m_fileMenu->addMenu(m_newMenu);
    m_fileMenu->addAction(m_addFilesAction);
    m_workspaceMenu = m_fileMenu->addMenu(tr("Switch Workspace"));
    connect(m_workspaceMenu, &QMenu::aboutToShow, this, &MainWindow::populateWorkspaceMenu);
    m_fileMenu->addSeparator();
    m_fileMenu->addAction(m_backupAction);
    m_fileMenu->addAction(tr("Record Trash…"), this, [this] {
        auto &manager = DatabaseManager::getInstance();
        QSqlQuery q(manager.getDatabase());
        QStringList choices;
        QList<int> entries;
        if (q.exec("SELECT t.id,c.name,t.record_id,t.removed FROM rowseed_trash t LEFT JOIN collections c "
                   "ON c._id=t.collection_id AND c.table_name=t.source ORDER BY t.id DESC")) {
            while (q.next()) {
                choices << tr("%1 · %2 · record %3 · %4 UTC").arg(q.value(0).toString(), q.value(1).toString(),
                                                                  q.value(2).toString(),q.value(3).toString());
                entries << q.value(0).toInt();
            }
        }
        if (entries.isEmpty()) {
            QMessageBox::information(this, tr("Record Trash"), tr("No deleted records."));
            return;
        }
        const auto selected = QInputDialog::getItem(this, tr("Record Trash"), tr("Restore a deleted record"),
                                                     choices, 0, false);
        const int index = choices.indexOf(selected);
        if (index < 0) return;
        if (!manager.restoreFromTrash(entries.at(index))) {
            QMessageBox::warning(this, tr("Restore failed"), tr("The schema may have changed or the record ID is in use. No data was overwritten."));
            return;
        }
        m_undoStack->clear();
        refreshWorkspace(m_metadataEngine->getCurrentCollectionId(), false);
    });
    m_fileMenu->addAction(tr("Empty Record Trash…"), this, [this] {
        if (m_safeEditModeAction->isChecked()) return;
        auto db = DatabaseManager::getInstance().getDatabase();
        QSqlQuery q(db);
        if (!q.exec("SELECT COUNT(*) FROM rowseed_trash") || !q.next() || !q.value(0).toInt()) {
            QMessageBox::information(this,tr("Record Trash"),tr("No deleted records."));
            return;
        }
        const int count = q.value(0).toInt();
        q.finish();
        if (QMessageBox::question(this,tr("Empty Record Trash"),
                tr("Remove %1 deleted records from Trash? A recovery point will be kept. Attachments stay in place.").arg(count),
                QMessageBox::Yes | QMessageBox::Cancel,QMessageBox::Cancel) != QMessageBox::Yes) return;
        const auto failure = BackupManager::recoveryPoint("before-empty-trash");
        if (!failure.isEmpty() || !q.exec("DELETE FROM rowseed_trash")) {
            QMessageBox::warning(this,tr("Record Trash"),failure.isEmpty() ? tr("Cannot empty Trash.") : failure);
            return;
        }
        m_undoStack->clear();
    });
    m_fileMenu->addAction(tr("Check Workspace Health…"), this, [this] {
        QMessageBox::information(this, tr("Workspace Health"), BackupManager::healthReport());
    });
    m_fileMenu->addAction(tr("Show Recovery Points"), this, [] {
        const auto root = QFileInfo(DatabaseManager::getInstance().getDatabasePath()).dir();
        if (root.mkpath("backups"))
            QDesktopServices::openUrl(QUrl::fromLocalFile(root.filePath("backups")));
    });
    m_fileMenu->addSeparator();
    m_fileMenu->addAction(m_printAction);
    m_fileMenu->addSeparator();
    m_fileMenu->addAction(m_importAction);
    m_fileMenu->addAction(m_exportAction);
    m_fileMenu->addSeparator();
    m_fileMenu->addAction(m_quitAction);

    m_editMenu = menuBar()->addMenu(tr("&Edit"));
    m_editMenu->addAction(m_undoAction);
    m_editMenu->addAction(m_redoAction);
    m_editMenu->addAction(tr("Paste as New Records…"), this, [this] { pasteRows(false); });
    m_editMenu->addAction(tr("Fill Selected Records from Clipboard…"), this, [this] { pasteRows(true); });
    m_editMenu->addSeparator();
    auto *references = m_editMenu->addAction(tr("Copy Record References"));
    references->setObjectName("copyRecordReferences");
    references->setShortcut(QKeySequence("Ctrl+Shift+C"));
    references->setStatusTip(tr("Copy selected records as exact references for an AI assistant"));
    connect(references, &QAction::triggered, this, [this] {
        if (!m_currentModel || !m_tableView->selectionModel())
            return;
        auto *selection = m_tableView->selectionModel();
        QSet<int> rows;
        if (m_currentViewMode != FormViewMode) {
            for (const auto &index : selection->selectedIndexes())
                rows.insert(index.row());
        }
        if (rows.isEmpty() && selection->currentIndex().isValid())
            rows.insert(selection->currentIndex().row());
        if (rows.isEmpty() || rows.size() > 50) {
            statusBar()->showMessage(tr("Select 1 to 50 saved records first."), 5000);
            return;
        }
        auto ordered = rows.values();
        std::sort(ordered.begin(), ordered.end());
        QList<int> ids;
        for (int row : ordered)
            ids << m_currentModel->index(row, 0).data().toInt();
        setFocus();
        const auto lines = RecordReferences::copy(m_metadataEngine->getCurrentCollectionId(), ids);
        if (lines.isEmpty()) {
            statusBar()->showMessage(tr("Could not copy the selection. Save the records and try again."), 5000);
            return;
        }
        QApplication::clipboard()->setText(lines.join('\n'));
        statusBar()->showMessage(tr("Copied %1 record reference(s). Paste into your AI chat.").arg(lines.size()), 5000);
    });
    m_editMenu->addAction(m_selectAllAction);
    m_editMenu->addSeparator();
    m_editMenu->addAction(m_lockFormViewAction);
    m_editMenu->addAction(m_safeEditModeAction);
    m_editMenu->addSeparator();
    m_editMenu->addAction(m_findAction);
    m_editMenu->addAction(m_formIconAction);

    m_viewMenu = menuBar()->addMenu(tr("&View"));
    m_viewMenu->addAction(m_inspector->toggleViewAction());
    m_viewMenu->addAction(findChild<QAction *>("exploreWorkspace"));
    m_viewMenu->addAction(m_fullscreenAction);
    m_viewMenu->addAction(m_toggleDockAction);
    m_viewMenu->addAction(m_viewModeActionSeparator);
    m_viewMenu->addAction(m_formViewModeAction);
    m_viewMenu->addAction(m_tableViewModeAction);
    m_viewMenu->addAction(m_cardViewModeAction);
    m_viewMenu->addSeparator();
    m_viewMenu->addAction(m_toggleRecordListAction);
    m_viewMenu->addSeparator();
    m_viewMenu->addAction(m_showAlarmDialogAction);

    m_recordsMenu = new QMenu(tr("Records"), this);
    m_recordsMenu->addAction(m_deleteAllRecordsAction);

    m_databaseMenu = new QMenu(tr("Database"), this);
    m_databaseMenu->addAction(m_optimizeDbSizeAction);

    m_toolsMenu = menuBar()->addMenu(tr("&Tools"));
    m_toolsMenu->addMenu(m_recordsMenu);
    m_toolsMenu->addMenu(m_databaseMenu);
    m_toolsMenu->addSeparator();
    auto *browserCaptureAction = m_toolsMenu->addAction(QIcon(":/images/icons/browser.png"),
                                                        tr("Browser Capture Setup…"));
    connect(browserCaptureAction, &QAction::triggered, this, [this] {
        PreferencesDialog dialog(this);
        dialog.selectCategory(tr("Browser Capture"));
        dialog.exec();
    });
    auto *aiMcpAction = m_toolsMenu->addAction(QIcon(":/images/icons/rowseed.png"),
                                               tr("AI & MCP Setup…"));
    connect(aiMcpAction, &QAction::triggered, this, [this] {
        PreferencesDialog dialog(this);
        dialog.selectCategory(tr("AI & MCP"));
        dialog.exec();
    });
    m_toolsMenu->addSeparator();
    m_toolsMenu->addAction(m_settingsAction);

#ifdef Q_OS_MACOS
    m_windowMenu = menuBar()->addMenu(tr("&Window"));
    m_windowMenu->addAction(m_minimizeAction);
    m_windowMenu->addAction(m_closeWindowAction);
#endif //Q_OS_MACOS

    m_helpMenu = menuBar()->addMenu(tr("&Help"));
    m_helpMenu->addAction(m_aboutAction);
    m_helpMenu->addAction(m_aboutQtAction);
    m_helpMenu->addSeparator();
    m_helpMenu->addAction(m_onlineDocAction);
    m_helpMenu->addAction(m_donateAction);
    m_helpMenu->addSeparator();
    if (!DefinitionHolder::APP_STORE)
        m_helpMenu->addAction(m_checkUpdatesAction);
}

void MainWindow::createStatusBar()
{
    m_statusBar = statusBar();
    m_statusBar->showMessage(tr(" Ready "));
    m_backupStatus = new QLabel(this);
    m_statusBar->addPermanentWidget(m_backupStatus);
    const auto path = DatabaseManager::getInstance().getDatabasePath();
    const auto key = "last-" + QString::fromLatin1(QCryptographicHash::hash(path.toUtf8(),
        QCryptographicHash::Sha256).toHex().left(16));
    auto showDate = [this,key] {
        const auto last = m_settingsManager->restoreProperty(key,"backup").toDateTime();
        m_backupStatus->setText(last.isValid() ? tr("Last automatic backup · %1").arg(
            QLocale().toString(last,QLocale::ShortFormat)) : tr("No automatic backup recorded"));
    };
    showDate();
    connect(&m_snapshot,&QFutureWatcher<QString>::finished,this,[this,key,showDate] {
        const auto error = m_snapshot.result();
        if (!error.isEmpty()) {
            m_backupStatus->setText(tr("Backup failed"));
            m_backupStatus->setToolTip(error);
            return;
        }
        m_backupStatus->setToolTip({});
        m_settingsManager->saveProperty(key,"backup",QDateTime::currentDateTime());
        showDate();
    });
}

void MainWindow::createComponents()
{
    m_settingsManager = new SettingsManager;
    m_metadataEngine = &MetadataEngine::getInstance();
    m_undoStack = new QUndoStack(this);
}

void MainWindow::createCentralWidget()
{
    //create widgets
    m_viewToolBar = new ViewToolBarWidget(this);
    m_formView = new FormView(this);
    m_formView->emptyForm()->setActions(
        m_newTemplateCollectionAction, m_newCollectionAction, m_importAction,
        m_newFieldAction, m_newRecordAction);
    m_recordListView = new QListView(this);
    m_recordListView->setObjectName("recordListSidebar");
    m_recordListView->setEditTriggers(QAbstractItemView::NoEditTriggers);
    m_recordListView->setSelectionMode(QAbstractItemView::SingleSelection);
    m_recordListView->setAccessibleName(tr("Records"));
    m_recordListView->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    m_recordListView->setTextElideMode(Qt::ElideRight);
    m_recordListView->setMinimumWidth(160);
    m_recordListView->setMaximumWidth(280);
    m_formSplitter = new QSplitter(Qt::Horizontal, this);
    m_formSplitter->setChildrenCollapsible(false);
    m_formSplitter->addWidget(m_recordListView);
    m_formSplitter->addWidget(m_formView);
    m_formSplitter->setStretchFactor(0, 0);
    m_formSplitter->setStretchFactor(1, 1);
    m_formSplitter->setSizes({200, 800});

    m_tableView = new TableView(this);
    m_summaryBar = new TableSummaryBar(this);
    m_cardView = new CardView(this);
    auto *zoom = new QSlider(Qt::Horizontal, this);
    zoom->setObjectName("cardSize");
    zoom->setAccessibleName(tr("Card size"));
    zoom->setToolTip(tr("Card size"));
    zoom->setRange(168, 360);
    zoom->setValue(m_cardView->cardWidth());
    zoom->setFixedWidth(142);
    auto *sizeLabel = new QLabel(tr("Card size"), this);
    sizeLabel->setBuddy(zoom);
    statusBar()->addPermanentWidget(sizeLabel);
    statusBar()->addPermanentWidget(zoom);
    connect(zoom, &QSlider::valueChanged, m_cardView, &CardView::setCardWidth);
    m_centralStackedWidget = new QStackedWidget(this);
    m_viewStackedWidget = new QStackedWidget(this);
    connect(m_viewStackedWidget, &QStackedWidget::currentChanged, this, [sizeLabel, zoom](int index) {
        sizeLabel->setVisible(index == CardViewMode);
        zoom->setVisible(index == CardViewMode);
    });

    auto *tableContainer = new QWidget(this);
    auto *tableLayout = new QVBoxLayout(tableContainer);
    tableLayout->setContentsMargins(0, 0, 0, 0);
    tableLayout->setSpacing(0);
    tableLayout->addWidget(m_tableView, 1);
    tableLayout->addWidget(m_summaryBar);

    //setup ViewStackedWidget
    m_viewStackedWidget->addWidget(m_formSplitter);
    m_viewStackedWidget->addWidget(tableContainer);
    m_viewStackedWidget->addWidget(m_cardView);

    m_noResults = new QWidget(this);
    auto *results = new QVBoxLayout(m_noResults);
    auto *title = new QLabel(tr("No matching records"), m_noResults);
    title->setObjectName("emptyTitle");
    auto *hint = new QLabel(tr("Try a different search or change your filter."), m_noResults);
    auto *clear = new QPushButton(tr("Show all records"), m_noResults);
    clear->setObjectName("clearSearch");
    connect(clear, &QPushButton::clicked, this, [this] {
        m_viewToolBar->setSearchText({});
        m_viewToolBar->setSearchLineFocus();
    });
    results->addStretch();
    results->addWidget(title, 0, Qt::AlignCenter);
    results->addWidget(hint, 0, Qt::AlignCenter);
    results->addSpacing(10);
    results->addWidget(clear, 0, Qt::AlignCenter);
    results->addStretch();
    m_viewStackedWidget->addWidget(m_noResults);

    //build ViewWidget
    QWidget *viewWidget = new QWidget(this);
    QVBoxLayout *viewMainLayout = new QVBoxLayout(viewWidget);
    viewWidget->setLayout(viewMainLayout);
    viewMainLayout->addWidget(m_viewToolBar);
    viewMainLayout->addWidget(m_viewStackedWidget);
    viewMainLayout->setSpacing(0);
    viewMainLayout->setContentsMargins(0,0,0,0);

    //setup central widget
    m_centralStackedWidget->addWidget(viewWidget);
    setCentralWidget(m_centralStackedWidget);

    m_formView->setFocus();
}

void MainWindow::createConnections()
{
    auto open = [this](QListWidgetItem *item) {
        if (item->data(Qt::UserRole).toBool())
            manageSavedSearches();
        else
            openSavedView(item->text());
    };
    connect(m_dockWidget->views(), &QListWidget::itemClicked, this, open);
    auto *activate = new QShortcut(QKeySequence(Qt::Key_Return), m_dockWidget->views());
    activate->setContext(Qt::WidgetShortcut);
    connect(activate, &QShortcut::activated, this, [this, open] {
        if (auto *item = m_dockWidget->views()->currentItem())
            open(item);
    });

    //main window
    connect(m_quitAction, SIGNAL(triggered()),
            this, SLOT(close()));
    connect(m_aboutAction, SIGNAL(triggered()),
            this, SLOT(aboutActionTriggered()));
    connect(m_aboutQtAction, SIGNAL(triggered()),
            this, SLOT(aboutQtActionTriggered()));
    connect(m_onlineDocAction, &QAction::triggered,
            this, &MainWindow::onlineDocActionTriggered);
    connect(m_donateAction, &QAction::triggered,
            this, &MainWindow::donateActionTriggered);
    connect(m_settingsAction, SIGNAL(triggered()),
            this, SLOT(preferenceActionTriggered()));
    connect(m_findAction, SIGNAL(triggered()),
            m_viewToolBar, SLOT(setSearchLineFocus()));
    connect(m_formViewModeAction, SIGNAL(triggered()),
            this, SLOT(formViewModeTriggered()));
    connect(m_tableViewModeAction, SIGNAL(triggered()),
            this, SLOT(tableViewModeTriggered()));
    connect(m_cardViewModeAction, &QAction::triggered,
            this, &MainWindow::cardViewModeTriggered);
    connect(m_toggleRecordListAction, &QAction::toggled,
            m_recordListView, &QWidget::setVisible);
    connect(m_recordListView, &QListView::clicked, this, [this](const QModelIndex &idx) {
        if (m_currentModel && idx.isValid()) {
            m_formView->selectionModel()->setCurrentIndex(
                        m_currentModel->index(idx.row(), 1), QItemSelectionModel::ClearAndSelect);
        }
    });
    connect(m_newTemplateCollectionAction, &QAction::triggered,
            this, &MainWindow::newCollectionFromTemplate);
    connect(m_viewToolBar, &ViewToolBarWidget::cardViewModeSignal,
            this, &MainWindow::cardViewModeTriggered);
    connect(m_viewToolBar, &ViewToolBarWidget::filterBuilderRequested,
            this, &MainWindow::openFilterBuilder);
    connect(m_cardView, &CardView::favoriteRequested, this, [this](const QModelIndex &field) {
        if (!field.isValid() || field.model() != m_currentModel)
            return;
        const auto old = field.data();
        const int value = old.toBool() ? 0 : 1;
        if (!m_currentModel->setData(field, value)) {
            statusBar()->showMessage(tr("Could not update favorite."), 5000);
            return;
        }
        m_undoStack->push(new ModRecordCommand(m_metadataEngine->getCurrentCollectionId(),
                                               field.row(), field.column(), old, value));
        m_formView->updateLastModified(field.row(), field.row());
        m_cardView->viewport()->update();
    });
    connect(m_cardView, &CardView::recordActivated, this, [this](int row) {
        if (m_currentModel && row >= 0 && row < m_currentModel->rowCount()) {
            m_formView->selectionModel()->setCurrentIndex(
                        m_currentModel->index(row, 1), QItemSelectionModel::ClearAndSelect);
            formViewModeTriggered();
        }
    });
    connect(m_fullscreenAction, SIGNAL(triggered()),
            this, SLOT(fullscreenActionTriggered()));
    connect(m_toggleDockAction, SIGNAL(triggered()),
            this, SLOT(toggleDockActionTriggered()));
    connect(m_selectAllAction, SIGNAL(triggered()),
            this, SLOT(selectAllActionTriggered()));
    connect(m_backupAction, SIGNAL(triggered()),
            this, SLOT(backupActionTriggered()));
    connect(m_checkUpdatesAction, SIGNAL(triggered()),
            this, SLOT(checkForUpdatesSlot()));
    connect(m_showAlarmDialogAction, SIGNAL(triggered()),
            this, SLOT(showAlarmListDialog()));
    connect(m_printAction, SIGNAL(triggered()),
            this, SLOT(printActionTriggered()));
    connect(m_exportAction, SIGNAL(triggered()),
            this, SLOT(exportActionTriggered()));
    connect(m_importAction, SIGNAL(triggered()),
            this, SLOT(importActionTriggered()));
    connect(m_lockFormViewAction, &QAction::toggled,
            this, &MainWindow::lockFormViewActionToggled);
    connect(m_safeEditModeAction, &QAction::toggled,
            this, &MainWindow::safeEditModeActionToggled);

    //record actions
    connect(m_newRecordAction, SIGNAL(triggered()),
            this, SLOT(newRecordActionTriggered()));
    connect(m_viewToolBar, SIGNAL(newRecordSignal()),
            this, SLOT(newRecordActionTriggered()));
    connect(m_viewToolBar, SIGNAL(duplicateRecordSignal()),
            this, SLOT(duplicateRecordActionTriggered()));
    connect(m_viewToolBar, SIGNAL(deleteRecordSignal()),
            this, SLOT(deleteRecordActionTriggered()));

    //field actions
    connect(m_newFieldAction, SIGNAL(triggered()),
            this, SLOT(newFieldActionTriggered()));
    connect(m_viewToolBar, SIGNAL(newFieldSignal()),
            this, SLOT(newFieldActionTriggered()));
    connect(m_viewToolBar, SIGNAL(duplicateFieldSignal()),
            this, SLOT(duplicateFieldActionTriggered()));
    connect(m_viewToolBar, SIGNAL(deleteFieldSignal()),
            this, SLOT(deleteFieldActionTriggered()));

    //form view context menu actions
    connect(m_formView, SIGNAL(newFieldSignal()),
           this, SLOT(newFieldActionTriggered()));
    connect(m_formView, SIGNAL(duplicateFieldSignal()),
           this, SLOT(duplicateFieldActionTriggered()));
    connect(m_formView, SIGNAL(deleteFieldSignal()),
           this, SLOT(deleteFieldActionTriggered()));
    connect(m_formView, SIGNAL(modifyFieldSignal()),
           this, SLOT(modifyFieldActionTriggered()));
    connect(m_formView, SIGNAL(newRecordSignal()),
           this, SLOT(newRecordActionTriggered()));
    connect(m_formView, SIGNAL(duplicateRecordSignal()),
           this, SLOT(duplicateRecordActionTriggered()));
    connect(m_formView, SIGNAL(deleteRecordSignal()),
           this, SLOT(deleteRecordActionTriggered()));

    //table view context menu actions
    connect(m_tableView, SIGNAL(newFieldSignal()),
           this, SLOT(newFieldActionTriggered()));
    connect(m_tableView, SIGNAL(duplicateFieldSignal()),
           this, SLOT(duplicateFieldActionTriggered()));
    connect(m_tableView, SIGNAL(deleteFieldSignal()),
           this, SLOT(deleteFieldActionTriggered()));
    connect(m_tableView, SIGNAL(modifyFieldSignal()),
           this, SLOT(modifyFieldActionTriggered()));
    connect(m_tableView, SIGNAL(newRecordSignal()),
           this, SLOT(newRecordActionTriggered()));
    connect(m_tableView, SIGNAL(duplicateRecordSignal()),
           this, SLOT(duplicateRecordActionTriggered()));
    connect(m_tableView, SIGNAL(deleteRecordSignal()),
           this, SLOT(deleteRecordActionTriggered()));

    //collection actions
    connect(m_newCollectionAction, SIGNAL(triggered()),
            this, SLOT(newCollectionActionTriggered()));
    connect(m_duplicateCollectionAction, SIGNAL(triggered()),
            this, SLOT(duplicateCollectionActionTriggered()));
    connect(m_deleteCollectionAction, SIGNAL(triggered()),
            this, SLOT(deleteCollectionActionTriggered()));

    //tools action
    connect(m_deleteAllRecordsAction, SIGNAL(triggered()),
            this, SLOT(deleteAllRecordsActionTriggered()));
    connect(m_optimizeDbSizeAction, SIGNAL(triggered()),
            this, SLOT(optimizeDbSizeActionTriggered()));

#ifdef Q_OS_MACOS
    //minimize action
    connect(m_minimizeAction, SIGNAL(triggered()),
            this, SLOT(showMinimized()));
    connect(m_closeWindowAction, SIGNAL(triggered()),
            this, SLOT(close()));
#endif //Q_OS_MACOS

    //view toolbar
    connect(m_viewToolBar, SIGNAL(formViewModeSignal()),
            this, SLOT(formViewModeTriggered()));
    connect(m_viewToolBar, SIGNAL(tableViewModeSignal()),
            this, SLOT(tableViewModeTriggered()));
    connect(m_viewToolBar, SIGNAL(nextRecordSignal()),
            m_formView, SLOT(navigateNextRecord()));
    connect(m_viewToolBar, SIGNAL(previousRecordSignal()),
            m_formView, SLOT(navigatePreviousRecord()));
    connect(m_viewToolBar, SIGNAL(searchSignal(QString)),
            this, SLOT(searchSlot(QString)));
    connect(m_viewToolBar, &ViewToolBarWidget::savedSearchesRequested,
            this, &MainWindow::manageSavedSearches);

    //collection changing
    connect(m_metadataEngine, &MetadataEngine::fieldDeleted, this, [this](int col) {
        const QSignalBlocker block(m_viewToolBar);
        m_viewToolBar->setSearchText(CollectionPreferences::adjustQueryForDeletion(m_viewToolBar->searchText(), col));
    });
    connect(m_metadataEngine, SIGNAL(currentCollectionIdChanged(int)),
            this, SLOT(currentCollectionIdChanged(int)));
    connect(m_metadataEngine, SIGNAL(currentCollectionChanged()),
            this, SLOT(currentCollectionChanged()));

    //table view -> form view
    connect(m_tableView, SIGNAL(recordEditFinished(int,int)),
            m_formView, SLOT(updateLastModified(int,int)));
}

void MainWindow::restoreSettings()
{
    restoreGeometry(m_settingsManager->restoreGeometry("mainWindow"));
    restoreState(m_settingsManager->restoreState("mainWindow"));

    //restore view mode
    m_currentViewMode = static_cast<ViewMode>(m_settingsManager->restoreViewMode());
    if (!m_currentModel || !m_currentModel->rowCount())
        formViewModeTriggered();
    else if (m_currentViewMode == TableViewMode)
        tableViewModeTriggered();
    else if (m_currentViewMode == CardViewMode)
        cardViewModeTriggered();
    else
        formViewModeTriggered();

    //restore last used record
    int last = m_settingsManager->restoreLastUsedRecord();
    if ((last != -1) && m_currentModel) { //if valid
        StandardModel::fetchThrough(m_currentModel, last);
        QModelIndex index = m_formView->model()->index(last, 1);
        if (index.isValid())
            m_tableView->setCurrentIndex(index);
    }

#ifdef Q_OS_MACOS
    {
        bool f = m_settingsManager->restoreProperty("macLionFullscreen", "mainWindow")
                .toBool();
        if (f) {
            //this is a workaround to activate fullsreen on mac without crashing on start
            QTimer::singleShot(100, this, SLOT(fullscreenActionTriggered()));
        }
    }
#endif //Q_OS_MACOS

    //update dock widget status (hidden/visisble) and toggleDockAction
    //dock status is saved as part of geometry, so update only the menu
    if (m_dockContainerWidget->isHidden()){
        m_toggleDockAction->setChecked(true);
    }

    //restore safe edit mode status
    bool safeEditMode = m_settingsManager->restoreProperty("safeEditMode", "mainWindow").toBool();
    if (safeEditMode) {
        //enable safe editing
        safeEditModeActionToggled(true);
    } else {
        //restore layout locked status of formView
        bool fwLock = m_settingsManager->restoreProperty("lockFormView", "mainWindow").toBool();
        m_lockFormViewAction->setChecked(fwLock);
        m_formView->setLockFormLayout(fwLock);
    }
}

void MainWindow::saveSettings()
{
    m_settingsManager->saveGeometry("mainWindow", saveGeometry());
    m_settingsManager->saveState("mainWindow", saveState());
    m_settingsManager->saveSoftwareBuild();
    m_settingsManager->saveViewMode(m_currentViewMode);
    m_settingsManager->saveLastUsedRecord(m_formView->getCurrentRow());

    //save safe editing mode status
    bool safeEditingEnabled = m_safeEditModeAction->isChecked();
    m_settingsManager->saveProperty("safeEditMode", "mainWindow",
                                    safeEditingEnabled);

    if (!safeEditingEnabled) {
        //save layout locked status of formView
        m_settingsManager->saveProperty("lockFormView", "mainWindow",
                                        m_lockFormViewAction->isChecked());
    }
}

void MainWindow::init()
{
#ifdef Q_OS_MACOS
    setUnifiedTitleAndToolBarOnMac(true);
#endif // Q_OS_MACOS
}

void MainWindow::attachModelToViews(const int collectionId)
{
    m_linkSchema = -1;
    refreshSavedViews();
    const bool library = collectionId && !CollectionPreferences::load(collectionId, "library", "fields").isEmpty();
    m_addFilesAction->setVisible(library);
    setAcceptDrops(library);
    m_viewToolBar->setVisible(collectionId != 0);
    if (library && !m_safeEditModeAction->isChecked())
        statusBar()->showMessage(tr("Drop files here to copy them into the library, one record per file."), 8000);
    if (!collectionId) { //0 stands for invalid
        formViewModeTriggered();
        m_formView->setModel(nullptr);
        m_recordListView->setModel(nullptr);
        m_tableView->setModel(nullptr);
        m_cardView->setModel(nullptr);
        m_recordListView->setVisible(false);
        refreshSummaryBar();
        return;
    }

    //if there are other collection type supported
    //add the code here to find the correct collection type
    //for now only standard type is supported
    MetadataEngine::CollectionType type = MetadataEngine::StandardCollection;

    //create model
    m_currentModel = m_metadataEngine->createModel(type, collectionId);
    if (!m_currentModel) return;

    //create connections
    StandardModel *sModel = qobject_cast<StandardModel*>(m_currentModel);
    connect(sModel, &StandardModel::rowsDeleted, //needed to detect undo of record deletions
            this, &MainWindow::reattachModelToViewsSlot);

    //set model on views
    m_formView->setModel(m_currentModel);
    m_recordListView->setModel(m_currentModel);
    if (m_currentModel->columnCount() > 1)
        m_recordListView->setModelColumn(1);
    m_recordListView->setVisible(m_toggleRecordListAction->isChecked() && m_currentModel->rowCount() > 0);
    m_tableView->setModel(m_currentModel);
    m_cardView->setModel(m_currentModel);
    //share selection model between the views
    QItemSelectionModel *old = m_tableView->selectionModel();
    m_tableView->setSelectionModel(m_formView->selectionModel());
    delete old;
    QItemSelectionModel *oldCard = m_cardView->selectionModel();
    m_cardView->setSelectionModel(m_formView->selectionModel());
    delete oldCard;
    QItemSelectionModel *oldRec = m_recordListView->selectionModel();
    m_recordListView->setSelectionModel(m_formView->selectionModel());
    delete oldRec;
    connect(m_tableView->selectionModel(), &QItemSelectionModel::currentChanged,
            this, &MainWindow::refreshInspector);
    connect(m_currentModel, &QAbstractItemModel::dataChanged, this, &MainWindow::refreshInspector);
    refreshInspector();

    connect(m_currentModel, &QAbstractItemModel::dataChanged, this, &MainWindow::refreshSummaryBar);
    // rowsInserted is also emitted when paging through existing SQL results.
    // New records and imports already refresh the summary when reattaching.
    connect(m_currentModel, &QAbstractItemModel::rowsRemoved, this, &MainWindow::refreshSummaryBar);
    refreshSummaryBar();

    //if collection is empty
    //set form view as default
    //to show help messages
    if (!m_currentModel->rowCount())
        formViewModeTriggered();

    m_lastUsedCollectionId = collectionId;
}

void MainWindow::detachModelFromViews()
{
    //save form view if form widget has focus
    setFocus();

    //content data views
    static_cast<QTextBrowser *>(m_inspector->widget())->clear();
    m_formView->setModel(nullptr);
    m_recordListView->setModel(nullptr);
    m_tableView->setModel(nullptr);
    m_cardView->setModel(nullptr);
    if (m_currentModel) {
        //connected signals are deleted too with the object
        delete m_currentModel;
        m_currentModel = nullptr;
    }
}

void MainWindow::reattachModelToViews(const int collectionId)
{
    // A replacement model starts unfiltered. Avoid querying the outgoing model.
    if (!m_viewToolBar->searchText().isEmpty()) {
        const QSignalBlocker block(m_viewToolBar);
        m_viewToolBar->setSearchText({});
    }
    m_formView->setSearchTerm({});
    m_viewStackedWidget->setCurrentIndex(m_currentViewMode);
    detachModelFromViews();
    attachModelToViews(collectionId);
}

void MainWindow::attachCollectionModelView()
{
    //collection list view
    CollectionListView *cv = m_dockWidget->getCollectionListView();
    QAbstractItemModel *cm = cv->model();
    if (!cm) {
        cv->attachModel();
    }
}

void MainWindow::detachCollectionModelView()
{
    //collection list view
    CollectionListView *cv = m_dockWidget->getCollectionListView();
    QAbstractItemModel *cm = cv->model();
    if (cm) {
        cv->detachModel();
    }
}

void MainWindow::checkAlarmTriggers()
{
    AlarmManager alarmManager(this);
    if (alarmManager.checkAlarms()) {
        //this is a workaround to activate focus on the dialog
        QTimer::singleShot(100, this, SLOT(showAlarmListDialog()));
    }
}

void MainWindow::checkDonationSuggestion()
{
    bool skipDonate = m_settingsManager->restoreProperty("skipDonate", "mainWindow").toBool();
    if (!skipDonate) {
        QDate lastUsageDate = m_settingsManager->restoreProperty("lastUsageDate", "mainWindow").toDate();
        int daysUsed = m_settingsManager->restoreProperty("donationDaysCount", "mainWindow").toInt();
        if (daysUsed >= 30) {
            int r = QMessageBox::question(this, tr("Support %1").arg(DefinitionHolder::NAME),
                                          tr("Dear user, you have been using %1 for a while. If you enjoy using this software, "
                                             "please consider supporting our development effort by making a small donation, thanks!<br />"
                                             "Would you like to donate now?").arg(DefinitionHolder::NAME),
                                          QMessageBox::Yes | QMessageBox::No, QMessageBox::Yes);
            if (r == QMessageBox::Yes) {
                donateActionTriggered();
            }
            m_settingsManager->saveProperty("skipDonate", "mainWindow", true);
        }
        else if (lastUsageDate != QDate::currentDate()) {
            daysUsed++;
            m_settingsManager->saveProperty("donationDaysCount", "mainWindow", daysUsed);
            m_settingsManager->saveProperty("lastUsageDate", "mainWindow", QDate::currentDate());
        }
    }
}

/**
  * \class MainWindow
  * \brief The main window of Symphytum application
  * \author Giorgio Wicklein - GIOWISYS Software
  * \date 22/03/2012
  */

#ifndef MAINWINDOW_H
#define MAINWINDOW_H


//-----------------------------------------------------------------------------
// Headers
//-----------------------------------------------------------------------------

#include <QtWidgets/QMainWindow>
#include <QtCore/QMap>
#include <QFutureWatcher>
class QLabel;


//-----------------------------------------------------------------------------
// Forward declarations
//-----------------------------------------------------------------------------

class QToolBar;
class QDockWidget;
class QMenu;
class QAction;
class QActionGroup;
class QStackedWidget;
class QSplitter;
class QListView;
class FormView;
class TableView;
class CardView;
class TableSummaryBar;
class ViewToolBarWidget;
class DockWidget;
class SettingsManager;
class QAbstractItemModel;
class MetadataEngine;
class AddFieldDialog;
class QUndoStack;
class UpdateManager;
class AlarmListDialog;


//-----------------------------------------------------------------------------
// MainWindow
//-----------------------------------------------------------------------------

class MainWindow : public QMainWindow
{
    Q_OBJECT

public:
    void refreshWorkspace(int collection, bool collectionListChanged);

    MainWindow(QWidget *parent = nullptr);
    ~MainWindow();

    /**
     * ViewModes lists the supported view modes. The values of this enum
     * are used in settings or in main window to point to the current view mode
     */
    enum ViewMode {
        FormViewMode = 0,
        TableViewMode = 1,
        CardViewMode = 2
    };

    /**
     * Return the current active view mode,
     * static to allow access from everywhere
     */
    static ViewMode getCurrentViewMode();

    /**
     * Return the current active data model,
     * static to allow access from everywhere
     */
    static QAbstractItemModel* getCurrentModel();

    /** Get status bar */
    static QStatusBar* getStatusBar();

    /** Get undo stack */
    static QUndoStack* getUndoStack();

signals:
    void workspaceSwitchRequested();

protected:
    void dragEnterEvent(QDragEnterEvent *event) override;
    void dropEvent(QDropEvent *event) override;
    void closeEvent(QCloseEvent *event) override;

private slots:
    void aboutActionTriggered();
    void aboutQtActionTriggered();
    void onlineDocActionTriggered();
    void donateActionTriggered();
    void preferenceActionTriggered();
    void formViewModeTriggered();
    void tableViewModeTriggered();
    void cardViewModeTriggered();
    void openFilterBuilder();
    void newCollectionFromTemplate();
    void refreshSummaryBar();
    void openWorkspaceFolder();
    void switchWorkspace(const QString &dirPath);
    void populateWorkspaceMenu();
    void performAutoBackup(bool scheduled = false);
    void fullscreenActionTriggered();
    void toggleDockActionTriggered();
    void currentCollectionIdChanged(int collectionId);
    void currentCollectionChanged();
    void newRecordActionTriggered();
    void duplicateRecordActionTriggered();
    void deleteRecordActionTriggered();
    void newCollectionActionTriggered();
    void duplicateCollectionActionTriggered();
    void deleteCollectionActionTriggered();
    void deleteAllRecordsActionTriggered();
    void optimizeDbSizeActionTriggered();
    void newFieldActionTriggered();
    void duplicateFieldActionTriggered();
    void deleteFieldActionTriggered();
    void modifyFieldActionTriggered();
    void searchSlot(const QString &s);
    void importLibraryFiles(const QStringList &paths);
    void manageSavedSearches();
    void openSavedView(const QString &name);
    void chooseFormIcon();
    void selectAllActionTriggered();
    void backupActionTriggered();
    void printActionTriggered();
    void exportActionTriggered();
    void importActionTriggered();
    void lockFormViewActionToggled(const bool locked);
    void safeEditModeActionToggled(const bool locked);

    /** Create and show alarm list dialog */
    void showAlarmListDialog();

    /** Show record alarm */
    void showRecordfromAlarm(int collectionId,
                             int fieldId,
                             int recordId);

    //updates
    void checkForUpdatesSlot();
    void noUpdateFoundSlot();
    void updateErrorSlot();

    //model
    void reattachModelToViewsSlot();

private:
    QFutureWatcher<QString> m_snapshot;
    QLabel *m_backupStatus = nullptr;
    bool m_switchingWorkspace = false;
    bool m_legacyPattern = false;
    void refreshSavedViews();
    void applySearch(const QString &query);
    void updateSearchResults();
    void createActions();
    void createToolBar();
    void createDockWidget();
    void refreshInspector();
    void pasteRows(bool fill);
    QDockWidget *m_inspector = nullptr;
    struct Backlink { int collection, column; QString table, name; };
    QMultiMap<int, Backlink> m_backlinks;
    int m_linkSchema = -1;
    void createMenu();
    void createStatusBar();
    void createComponents();
    void createCentralWidget();
    void createConnections();
    void restoreSettings();
    void saveSettings();
    void init();

    /**
     * This method creates an appropriate model for the specified collection id
     * and sets up the views
     */
    void attachModelToViews(const int collectionId);

    /**
     * This methods detaches the model for the currently active
     * collection from the views. Then the model is deleted.
     */
    void detachModelFromViews();

    /** Detach and attach model to views, convenience function
     * @param collectionId - the collection id to attach
     */
    void reattachModelToViews(const int collectionId);

    /** Set model on collection list view */
    void attachCollectionModelView();

    /** Detach model from collection list view */
    void detachCollectionModelView();

    /** Check if there are any alarm triggers to show in the AlarmListDialog */
    void checkAlarmTriggers();

    /** Check if 30 days of usage have passed from first start and suggest to donate */
    void checkDonationSuggestion();

    QToolBar *m_toolBar;
    QDockWidget *m_dockContainerWidget;
    DockWidget *m_dockWidget;
    QMenu *m_fileMenu;
    QMenu *m_workspaceMenu;
    QMenu *m_newMenu;
    QMenu *m_editMenu;
    QMenu *m_toolsMenu;
    QMenu *m_recordsMenu;
    QMenu *m_databaseMenu;
    QMenu *m_viewMenu;
#ifdef Q_OS_MACOS
    QMenu *m_windowMenu;
#endif //Q_OS_MACOS
    QMenu *m_helpMenu;
    QAction *m_quitAction;
    QAction *m_aboutAction;
    QAction *m_aboutQtAction;
    QAction *m_onlineDocAction;
    QAction *m_donateAction;
    QAction *m_newCollectionAction;
    QAction *m_newTemplateCollectionAction;
    QAction *m_addFilesAction;
    QAction *m_duplicateCollectionAction;
    QAction *m_deleteCollectionAction;
    QAction *m_newRecordAction;
    QAction *m_newFieldAction;
    QAction *m_backupAction;
    QAction *m_settingsAction;
    QAction *m_undoAction;
    QAction *m_redoAction;
    QAction *m_findAction;
    QAction *m_formIconAction;
    QAction *m_viewModeActionSeparator;
    QAction *m_formViewModeAction;
    QAction *m_tableViewModeAction;
    QAction *m_cardViewModeAction;
    QAction *m_toggleRecordListAction;
    QAction *m_fullscreenAction;
    QAction *m_toggleDockAction;
    QAction *m_deleteAllRecordsAction;
    QAction *m_optimizeDbSizeAction;
    QAction *m_selectAllAction;
    QAction *m_checkUpdatesAction;
    QAction *m_showAlarmDialogAction;
    QAction *m_printAction;
    QAction *m_exportAction;
    QAction *m_importAction;
    QAction *m_lockFormViewAction;
    QAction *m_safeEditModeAction;
#ifdef Q_OS_MACOS
    QAction *m_minimizeAction;
    QAction *m_closeWindowAction;
#endif //Q_OS_MACOS
    QActionGroup *m_viewModeActionGroup;
    QStackedWidget *m_centralStackedWidget; /**< The central stackable widget of MainWindow */
    bool m_applyingSearch = false;
    QWidget *m_noResults = nullptr;
    QStackedWidget *m_viewStackedWidget; /**< This stacked widget is used to change
                                              between form/table view mode */
    FormView *m_formView;
    QListView *m_recordListView;
    QSplitter *m_formSplitter;
    TableView *m_tableView;
    CardView *m_cardView;
    TableSummaryBar *m_summaryBar;
    ViewToolBarWidget *m_viewToolBar;
    SettingsManager *m_settingsManager;
    MetadataEngine *m_metadataEngine;
    AddFieldDialog *m_addFieldDialog;
    UpdateManager *m_updateManager;
    AlarmListDialog *m_alarmListDialog;

    int m_lastUsedCollectionId;
    QMap<int, int> m_collectionSessionIndexMap; /**< save collection id, row id pairs during session */

    //static
    static ViewMode m_currentViewMode; /**< This holds the current view mode */
    static QAbstractItemModel *m_currentModel; /** The current active data model */
    static QStatusBar *m_statusBar; /** The status bar */
    static QUndoStack *m_undoStack;
};

#endif // MAINWINDOW_H

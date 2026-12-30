#include <QStandardPaths>
#include "../../widgets/printdialog.h"
#include <QClipboard>
#include "../testworkspace.h"
#include "../../components/organizer.h"
#include "../../components/workspaceapi.h"
#include "../../components/workspacesocket.h"
#include "../../widgets/exploredialog.h"
#include "../../utils/csvreader.h"
#include <QCalendarWidget>
#include <QJsonDocument>
#include <QJsonArray>
#include <QProcess>
#include <QTabBar>
#include <QStackedWidget>
#include <QTextCodec>
#include <QTimer>
#include <QDockWidget>
#include <QTextBrowser>
#include <QMessageBox>
#include <QUndoStack>
#include <QTreeWidget>

#include "../../components/databasemanager.h"
#include "../../components/metadataengine.h"
#include "../../models/standardmodel.h"
#include "../../utils/cascadechoices.h"
#include "../../utils/formulaevaluator.h"
#include "../../views/cardview/cardview.h"
#include "../../views/formview/formview.h"
#include "../../views/tableview/tableview.h"
#include "../../views/tableview/tableviewdelegate.h"
#include "../../widgets/aboutdialog.h"
#include "../../widgets/alarmlistdialog.h"
#include "../../widgets/backupdialog.h"
#include "../../widgets/exportdialog.h"
#include "../../widgets/field_widgets/addfielddialog.h"
#include "../../widgets/filterbuilderdialog.h"
#include "../../widgets/form_widgets/checkboxformwidget.h"
#include "../../widgets/form_widgets/comboboxformwidget.h"
#include "../../widgets/form_widgets/creationdateformwidget.h"
#include "../../widgets/form_widgets/dateformwidget.h"
#include "../../widgets/form_widgets/emailformwidget.h"
#include "../../widgets/form_widgets/filesformwidget.h"
#include "../../widgets/form_widgets/imageformwidget.h"
#include "../../widgets/form_widgets/moddateformwidget.h"
#include "../../widgets/form_widgets/numberformwidget.h"
#include "../../widgets/form_widgets/progressformwidget.h"
#include "../../widgets/form_widgets/textformwidget.h"
#include "../../widgets/form_widgets/urlformwidget.h"
#include "../../widgets/importdialog.h"
#include "../../widgets/mainwindow.h"
#include "../../widgets/preferencesdialog.h"
#include "../../widgets/mcpsetuppage.h"
#include <QClipboard>
#include <QVBoxLayout>
#include "../../widgets/templatedialog.h"

#include "../../widgets/viewtoolbarwidget.h"
#include "../../utils/materialtheme.h"
#include "../../widgets/tablesummarybar.h"
#include "../../components/collectionpreferences.h"
#include <QAction>
#include <QHeaderView>
#include <QMimeData>
#include <QDropEvent>
#include <QUndoStack>
#include "../../components/filemanager.h"
#include <QToolButton>
#include "../../views/formview/emptyformwidget.h"
#include <QLabel>
#include <QApplication>
#include <QCheckBox>
#include <QComboBox>
#include <QDateTime>
#include <QDateTimeEdit>
#include <QDialogButtonBox>
#include <QDoubleSpinBox>
#include <QElapsedTimer>
#include <QLineEdit>
#include <QListWidget>
#include <QPainter>
#include <QPixmap>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QSlider>
#include <QSpinBox>
#include <QSqlQuery>
#include <QSqlRecord>
#include <QStyleOptionViewItem>
#include <QtTest/QtTest>
#include <memory>
#include <cmath>

class GuiSmokeTest : public QObject
{
    Q_OBJECT

private slots:
    void testAllFormWidgetsEdgeCases();
    void testEveryFieldTypeWithEmptyMetadata();
    void testTableViewDelegateAllTypes();
    void testAllTemplatesInMainWindow();
    void testFormulaAndCascadeEdgeCases();
    void testFilteredSummary();
    void testLargeDelete();
    void testMcp();
    void testCsv();
    void testExplore();
    void testRecordRecoveryAndInspector();
    void testDerivedEditsAndFolders();
    void testSwitchWorkspace();
    void testLibrary();
    void testSavedViewFields();
    void testThemeContrast();
    void testDialogsConstructAndDestroy();
    void testFormWidgetInputAndPersistenceStress();
    void testBulkRecordCreationSortFilterDeleteStress();
};

static void exerciseFormWidget(AbstractFormWidget *w)
{
    QVERIFY(w != nullptr);
    w->setFieldId(1);
    w->setFieldName("Smoke Field");
    QCOMPARE(w->getFieldName(), QString("Smoke Field"));

    // Before loadMetadataDisplayProperties is ever called
    w->clearData();
    w->setData(QVariant());
    w->setData(QVariant(QString()));
    w->setData(QVariant(0));
    (void)w->getData();

    // With empty metadata (the exact case that crashed DateFormWidget)
    w->loadMetadataDisplayProperties(QString());
    w->clearData();
    w->setData(QVariant());
    w->setData(QVariant(QDateTime(QDate(100, 1, 1), QTime(0, 0))));
    w->setData(QVariant(QDateTime::currentDateTime()));
    (void)w->getData();

    // With malformed / unusual metadata
    w->loadMetadataDisplayProperties("unknown:1;dateFormat:999;items:;;precision:-3;max:0;min:10;formula:1/0");
    w->clearData();
    w->setData(QVariant("sample"));
    w->setData(QVariant(42.5));
    w->setData(QVariant(true));
    (void)w->getData();
}

void GuiSmokeTest::testAllFormWidgetsEdgeCases()
{
    TestWorkspace workspace;
    QVERIFY(workspace.initialize());
    (void)DatabaseManager::getInstance();

    std::vector<std::unique_ptr<AbstractFormWidget>> widgets;
    widgets.emplace_back(new TextFormWidget());
    widgets.emplace_back(new NumberFormWidget());
    widgets.emplace_back(new DateFormWidget());
    widgets.emplace_back(new CreationDateFormWidget());
    widgets.emplace_back(new ModDateFormWidget());
    widgets.emplace_back(new CheckboxFormWidget());
    widgets.emplace_back(new ComboboxFormWidget());
    widgets.emplace_back(new ProgressFormWidget());
    widgets.emplace_back(new ImageFormWidget());
    widgets.emplace_back(new FilesFormWidget());
    widgets.emplace_back(new URLFormWidget());
    widgets.emplace_back(new EmailFormWidget());

    for (auto &w : widgets) {
        exerciseFormWidget(w.get());
    }
}

void GuiSmokeTest::testEveryFieldTypeWithEmptyMetadata()
{
    TestWorkspace workspace;
    QVERIFY(workspace.initialize());
    (void)DatabaseManager::getInstance();

    MetadataEngine &meta = MetadataEngine::getInstance();
    QSqlQuery q(DatabaseManager::getInstance().getDatabase());
    QVERIFY(q.exec("INSERT INTO \"collections\" (\"name\") VALUES ('AllTypesEmptyMeta')"));
    const int collectionId = meta.createNewCollection();
    QVERIFY(collectionId > 0);
    meta.setCurrentCollectionId(collectionId);

    const QList<MetadataEngine::FieldType> types = {
        MetadataEngine::TextType,
        MetadataEngine::NumericType,
        MetadataEngine::DateType,
        MetadataEngine::CreationDateType,
        MetadataEngine::ModDateType,
        MetadataEngine::CheckboxType,
        MetadataEngine::ComboboxType,
        MetadataEngine::ProgressType,
        MetadataEngine::ImageType,
        MetadataEngine::FilesType,
        MetadataEngine::URLTextType,
        MetadataEngine::EmailTextType
    };

    for (int i = 0; i < types.size(); ++i) {
        const QString name = QString("Field_%1").arg(i);
        QVERIFY(meta.createField(name, types.at(i),
                                 QString(), QString(), QString(),
                                 collectionId) > 0);
    }

    std::unique_ptr<StandardModel> model(
        qobject_cast<StandardModel *>(meta.createModel(MetadataEngine::StandardCollection, collectionId)));
    QVERIFY(model != nullptr);

    FormView formView;
    TableView tableView;
    CardView cardView;

    // Empty collection (0 rows) -> triggers clearFields() on every widget
    formView.setModel(model.get());
    tableView.setModel(model.get());
    cardView.setModel(model.get());
    QCoreApplication::processEvents();

    // Insert a record, select it, edit, and clear
    model->addRecord();
    model->select();
    formView.setModel(model.get());
    tableView.setModel(model.get());
    cardView.setModel(model.get());
    QCoreApplication::processEvents();

    // Detach models cleanly
    formView.setModel(nullptr);
    tableView.setModel(nullptr);
    cardView.setModel(nullptr);
    QCoreApplication::processEvents();
}

void GuiSmokeTest::testTableViewDelegateAllTypes()
{
    TestWorkspace workspace;
    QVERIFY(workspace.initialize());
    (void)DatabaseManager::getInstance();

    MetadataEngine &meta = MetadataEngine::getInstance();
    QSqlQuery q(DatabaseManager::getInstance().getDatabase());
    QVERIFY(q.exec("INSERT INTO \"collections\" (\"name\") VALUES ('DelegateSmoke')"));
    const int cid = meta.createNewCollection();
    QVERIFY(cid > 0);
    meta.setCurrentCollectionId(cid);

    const QList<MetadataEngine::FieldType> types = {
        MetadataEngine::TextType,
        MetadataEngine::NumericType,
        MetadataEngine::DateType,
        MetadataEngine::CreationDateType,
        MetadataEngine::ModDateType,
        MetadataEngine::CheckboxType,
        MetadataEngine::ComboboxType,
        MetadataEngine::ProgressType,
        MetadataEngine::ImageType,
        MetadataEngine::FilesType,
        MetadataEngine::URLTextType,
        MetadataEngine::EmailTextType
    };
    for (int i = 0; i < types.size(); ++i) {
        QVERIFY(meta.createField(QString("Col_%1").arg(i), types.at(i),
                                 QString(), QString(), QString(), cid) > 0);
    }

    std::unique_ptr<StandardModel> model(
        qobject_cast<StandardModel *>(meta.createModel(MetadataEngine::StandardCollection, cid)));
    QVERIFY(model != nullptr);
    model->addRecord();
    model->select();

    TableView view;
    view.setModel(model.get());
    TableViewDelegate delegate(&view);

    QPixmap pm(240, 40);
    QPainter painter(&pm);
    QStyleOptionViewItem opt;
    opt.rect = QRect(0, 0, 240, 40);

    for (int col = 1; col < model->columnCount(); ++col) {
        const QModelIndex idx = model->index(0, col);
        delegate.paint(&painter, opt, idx);
        (void)delegate.sizeHint(opt, idx);
        QWidget *editor = delegate.createEditor(view.viewport(), opt, idx);
        if (editor) {
            delegate.setEditorData(editor, idx);
            delegate.setModelData(editor, model.get(), idx);
            delete editor;
        }
    }
    painter.end();
}

void GuiSmokeTest::testFormulaAndCascadeEdgeCases()
{
    QHash<QString, QVariant> vars{{"price", 10.0}, {"zero", 0.0}};
    QCOMPARE(FormulaEvaluator::evaluate("[Price] * 2 + 5", vars), QString("25"));
    (void)FormulaEvaluator::evaluate("[Price] / [Zero]", vars);
    (void)FormulaEvaluator::evaluate("", vars);
    (void)FormulaEvaluator::evaluate("(((", vars);
    (void)FormulaEvaluator::evaluate("[UnknownField] + 1", vars);

    // CascadeChoices edge cases
    QVERIFY(!CascadeChoices::enabled(QString()));
    QVERIFY(CascadeChoices::tree(QString()).isEmpty());
    QVERIFY(CascadeChoices::tree("cascade:1;cascadeChoices:not-valid-base64!!!").isEmpty());
    QVERIFY(CascadeChoices::paths(QJsonArray()).isEmpty());
}

void GuiSmokeTest::testAllTemplatesInMainWindow()
{
    TestWorkspace workspace;
    QVERIFY(workspace.initialize());
    (void)DatabaseManager::getInstance();

    MainWindow mainWindow;
    mainWindow.show();
    QCoreApplication::processEvents();

    auto *empty = mainWindow.findChild<EmptyFormWidget *>();
    QVERIFY(empty);
    auto &engine = MetadataEngine::getInstance();
    const int initial = engine.getCurrentCollectionId();
    engine.setCurrentCollectionId(0);
    QCoreApplication::processEvents();
    QVERIFY(empty->isVisible());
    auto visibleButtons = [empty] {
        int count = 0;
        for (auto *button : empty->findChildren<QToolButton *>())
            count += button->isVisible() && button->isEnabled();
        return count;
    };
    QCOMPARE(visibleButtons(), 3);
    QVERIFY(QMetaObject::invokeMethod(&mainWindow, "safeEditModeActionToggled", Q_ARG(bool, true)));
    QCOMPARE(visibleButtons(), 0);
    QVERIFY(QMetaObject::invokeMethod(&mainWindow, "safeEditModeActionToggled", Q_ARG(bool, false)));
    engine.setCurrentCollectionId(initial);

    // Discover how many templates exist in TemplateDialog
    int templateCount = 0;
    {
        TemplateDialog probe(&mainWindow);
        auto *list = probe.findChild<QListWidget *>();
        QVERIFY(list != nullptr);
        templateCount = list->count();
        QVERIFY(templateCount > 0);
    }

    MetadataEngine &meta = MetadataEngine::getInstance();
    QList<int> createdIds;

    // Create a collection from every single template and switch MainWindow to it
    for (int i = 0; i < templateCount; ++i) {
        TemplateDialog dlg(&mainWindow);
        auto *list = dlg.findChild<QListWidget *>();
        auto *buttons = dlg.findChild<QDialogButtonBox *>();
        QVERIFY(list != nullptr);
        QVERIFY(buttons != nullptr);

        list->setCurrentRow(i);
        QPushButton *okBtn = buttons->button(QDialogButtonBox::Ok);
        QVERIFY(okBtn != nullptr);
        okBtn->click();
        QCoreApplication::processEvents();

        const int cid = dlg.createdCollectionId();
        QVERIFY2(cid > 0, qPrintable(QString("Template index %1 failed to create collection").arg(i)));
        createdIds.append(cid);

        // Switch to the empty template collection (reproduces the exact crash path)
        meta.setCurrentCollectionId(cid);
        QCoreApplication::processEvents();

        QCOMPARE(visibleButtons(), 1);

        // Add a record to the collection and re-select it
        std::unique_ptr<StandardModel> m(
            qobject_cast<StandardModel *>(meta.createModel(MetadataEngine::StandardCollection, cid)));
        QVERIFY(m != nullptr);
        m->addRecord();
        QCoreApplication::processEvents();
    }

    // Switch back and forth across all created template collections
    for (int cid : createdIds) {
        meta.setCurrentCollectionId(cid);
        QCoreApplication::processEvents();
    }

    auto *toolbar = mainWindow.findChild<ViewToolBarWidget *>();
    QVERIFY(toolbar);
    auto *summary = mainWindow.findChild<TableSummaryBar *>();
    QVERIFY(summary);
    auto *count = summary->findChild<QLabel *>("recordCount");
    QVERIFY(count);
    auto *search = toolbar->findChild<QLineEdit *>();
    QVERIFY(search);
    meta.setCurrentCollectionId(createdIds.first());
    auto *records = qobject_cast<StandardModel *>(MainWindow::getCurrentModel());
    QVERIFY(records);
    QCOMPARE(records->rowCount(), 1);
    QVERIFY(records->setData(records->index(0, 1), "Espresso"));
    QVERIFY(records->submitAll());
    QVERIFY(QMetaObject::invokeMethod(&mainWindow, "cardViewModeTriggered"));
    QSignalSpy changes(toolbar, &ViewToolBarWidget::searchSignal);
    const QString rule = R"(smart:{"match":"AND","rules":[{"col":1,"op":"eq","val":"Coffee"}]})";
    toolbar->setSearchText(rule);
    QCOMPARE(changes.count(), 1);
    QCOMPARE(count->text(), QString("0 records"));
    QCOMPARE(records->rowCount(), 0);
    QCOMPARE(MainWindow::getCurrentViewMode(), MainWindow::CardViewMode);
    auto *clear = mainWindow.findChild<QPushButton *>("clearSearch");
    QVERIFY(clear && clear->isVisible());
    clear->click();
    QCOMPARE(changes.count(), 2);
    QCOMPARE(count->text(), QString("1 record"));
    QCOMPARE(records->rowCount(), 1);
    QVERIFY(mainWindow.findChild<CardView *>()->isVisible());
    toolbar->setSearchText(QString(rule).replace("Coffee", "Espresso"));
    QCOMPARE(records->rowCount(), 1);
    QVERIFY(!records->filter().isEmpty());
    toolbar->setSearchText("missing");
    QCOMPARE(records->rowCount(), 0);
    QCOMPARE(changes.count(), 4);
    QVERIFY(QMetaObject::invokeMethod(&mainWindow, "formViewModeTriggered"));
    QVERIFY(clear->isVisible());
    meta.setCurrentCollectionId(createdIds.last());
    QVERIFY(toolbar->searchText().isEmpty());
    QVERIFY(mainWindow.findChild<FormView *>()->isEnabled());
    QVERIFY(!clear->isVisible());
    meta.setCurrentCollectionId(createdIds.first());
    search->setText("press");
    records = qobject_cast<StandardModel *>(MainWindow::getCurrentModel());
    QVERIFY(records);
    QCOMPARE(records->rowCount(), 1);
    QCOMPARE(MainWindow::getCurrentViewMode(), MainWindow::FormViewMode);
    search->setText("missing");
    QCOMPARE(records->rowCount(), 0);
    QVERIFY(QMetaObject::invokeMethod(&mainWindow, "newRecordActionTriggered"));
    QVERIFY(toolbar->searchText().isEmpty());
    QCOMPARE(MainWindow::getCurrentModel()->rowCount(), 2);
    QVERIFY(!clear->isVisible());

    QVERIFY(QMetaObject::invokeMethod(&mainWindow, "safeEditModeActionToggled", Q_ARG(bool, true)));
    QCOMPARE(toolbar->actions().size(), 3);
    for (auto *action : toolbar->actions())
        QVERIFY(!action->isEnabled());
    QVERIFY(QMetaObject::invokeMethod(&mainWindow, "safeEditModeActionToggled", Q_ARG(bool, false)));
    for (auto *action : toolbar->actions())
        QVERIFY(action->isEnabled());
    mainWindow.close();
    QCoreApplication::processEvents();
}

void GuiSmokeTest::testDialogsConstructAndDestroy()
{
    TestWorkspace workspace;
    QVERIFY(workspace.initialize());
    (void)DatabaseManager::getInstance();

    MetadataEngine &meta = MetadataEngine::getInstance();
    QSqlQuery q(DatabaseManager::getInstance().getDatabase());
    QVERIFY(q.exec("INSERT INTO \"collections\" (\"name\") VALUES ('DialogTest')"));
    const int cid = meta.createNewCollection();
    QVERIFY(cid > 0);
    meta.setCurrentCollectionId(cid);
    QVERIFY(meta.createField("Title", MetadataEngine::TextType,
                             QString(), QString(), QString(), cid) > 0);

    {
        AboutDialog d;
        QCoreApplication::processEvents();
    }
    {
        PreferencesDialog d;
        auto *categories = d.findChild<QListWidget *>("listWidget");
        QVERIFY(categories);
        const auto items = categories->findItems("MCP", Qt::MatchContains);
        QCOMPARE(items.size(), 1);
        categories->setCurrentItem(items.first());
        auto *page = d.findChild<QStackedWidget *>("stackedWidget")->currentWidget();
        QVERIFY(page->findChild<QPushButton *>("prepareMcp"));
        QVERIFY(!page->findChild<QPushButton *>("copyMcp")->isEnabled());
        QCoreApplication::processEvents();
    }
    {
        BackupDialog d;
        QCoreApplication::processEvents();
    }
    {
        AlarmListDialog d;
        QCoreApplication::processEvents();
    }
    {
        ImportDialog d;
        QCoreApplication::processEvents();
    }
    {
        QList<int> selectedIds;
        ExportDialog d(cid, selectedIds);
        QCoreApplication::processEvents();
    }
    {
        AddFieldDialog d;
        QCoreApplication::processEvents();
    }
    {
        FilterBuilderDialog d(cid);
        QCoreApplication::processEvents();
    }
}

void GuiSmokeTest::testFormWidgetInputAndPersistenceStress()
{
    TestWorkspace workspace;
    QVERIFY(workspace.initialize());
    (void)DatabaseManager::getInstance();

    MetadataEngine &meta = MetadataEngine::getInstance();
    QSqlQuery q(DatabaseManager::getInstance().getDatabase());
    QVERIFY(q.exec("INSERT INTO \"collections\" (\"name\") VALUES ('InputStress')"));
    const int cid = meta.createNewCollection();
    QVERIFY(cid > 0);
    meta.setCurrentCollectionId(cid);

    const int colTitle = meta.createField("Title", MetadataEngine::TextType,
                                          QString(), QString(), QString(), cid);
    const int colNotes = meta.createField("Notes", MetadataEngine::TextType,
                                          "textArea:1;", QString(), QString(), cid);
    const int colQty = meta.createField("Qty", MetadataEngine::NumericType,
                                        "precision:2;", QString(), QString(), cid);
    const int colPrice = meta.createField("Price", MetadataEngine::NumericType,
                                          "precision:2;markNegative:1;", QString(), QString(), cid);
    const int colTotal = meta.createField("Total", MetadataEngine::TextType,
                                          "calc:1;formula:[Qty] * [Price];", QString(), QString(), cid);
    const int colDate = meta.createField("Due Date", MetadataEngine::DateType,
                                         "dateFormat:6;", QString(), "alarmOnDate:1;", cid);
    const int colCreated = meta.createField("Created", MetadataEngine::CreationDateType,
                                            "dateFormat:5;", QString(), QString(), cid);
    const int colModified = meta.createField("Modified", MetadataEngine::ModDateType,
                                             "dateFormat:5;", QString(), QString(), cid);
    const int colDone = meta.createField("Done", MetadataEngine::CheckboxType,
                                         QString(), QString(), QString(), cid);
    const int colStatus = meta.createField("Status", MetadataEngine::ComboboxType,
                                           "items:Open,In Progress\\comma QA,Done\\colon Verified;",
                                           QString(), QString(), cid);
    const int colProgress = meta.createField("Progress", MetadataEngine::ProgressType,
                                             "max:100;", QString(), QString(), cid);
    const int colUrl = meta.createField("Website", MetadataEngine::URLTextType,
                                        QString(), QString(), QString(), cid);
    const int colEmail = meta.createField("Email", MetadataEngine::EmailTextType,
                                          QString(), QString(), QString(), cid);

    QVERIFY(colTitle > 0 && colNotes > 0 && colQty > 0 && colPrice > 0 && colTotal > 0);
    QVERIFY(colDate > 0 && colCreated > 0 && colModified > 0 && colDone > 0);
    QVERIFY(colStatus > 0 && colProgress > 0 && colUrl > 0 && colEmail > 0);

    std::unique_ptr<StandardModel> model(
        qobject_cast<StandardModel *>(meta.createModel(MetadataEngine::StandardCollection, cid)));
    QVERIFY(model != nullptr);

    FormView formView;
    TableView tableView;
    CardView cardView;
    formView.show();
    tableView.show();
    cardView.show();

    formView.setModel(model.get());
    tableView.setModel(model.get());
    cardView.setModel(model.get());
    tableView.setSelectionModel(formView.selectionModel());
    QCoreApplication::processEvents();

    // Add 5 records and input tricky data through real widgets + delegate + model
    const QStringList trickyStrings = {
        "Normal Title",
        "'; DROP TABLE collections; --",
        "Quotes \"double\" and 'single' and \\backslash\\",
        QString::fromUtf8("Unicode 日本語 🚀 café naïve"),
        QString(10000, QChar('A'))
    };

    for (int i = 0; i < trickyStrings.size(); ++i) {
        model->addRecord();
        model->select();
        const int row = model->realRowCount() - 1;
        QCOMPARE(row, i);

        // Select this row in FormView so all form widgets bind to it
        formView.selectionModel()->setCurrentIndex(
            model->index(row, colTitle),
            QItemSelectionModel::ClearAndSelect | QItemSelectionModel::Current);
        QCoreApplication::processEvents();

        // Drive live FormWidget child controls
        const auto formWidgets = formView.viewport()->findChildren<AbstractFormWidget *>();
        QVERIFY(formWidgets.size() >= 10);

        for (AbstractFormWidget *fw : formWidgets) {
            const int fid = fw->getFieldId();
            if (fid == colTitle) {
                auto *le = fw->findChild<QLineEdit *>();
                QVERIFY(le != nullptr);
                le->setText(trickyStrings.at(i));
                QMetaObject::invokeMethod(le, "editingFinished");
            } else if (fid == colNotes) {
                if (auto *pte = fw->findChild<QPlainTextEdit *>()) {
                    pte->setPlainText(trickyStrings.at(i) + "\nLine 2");
                    QFocusEvent focusOut(QEvent::FocusOut);
                    QCoreApplication::sendEvent(pte, &focusOut);
                }
            } else if (fid == colQty) {
                if (auto *sb = fw->findChild<QDoubleSpinBox *>()) {
                    sb->setValue(i + 2.5);
                    QMetaObject::invokeMethod(sb, "editingFinished");
                } else if (auto *le = fw->findChild<QLineEdit *>()) {
                    le->setText(QString::number(i + 2.5));
                    QMetaObject::invokeMethod(le, "editingFinished");
                }
            } else if (fid == colPrice) {
                if (auto *sb = fw->findChild<QDoubleSpinBox *>()) {
                    sb->setValue(i == 1 ? -19.95 : (i + 1) * 10.0);
                    QMetaObject::invokeMethod(sb, "editingFinished");
                } else if (auto *le = fw->findChild<QLineEdit *>()) {
                    le->setText(QString::number(i == 1 ? -19.95 : (i + 1) * 10.0));
                    QMetaObject::invokeMethod(le, "editingFinished");
                }
            } else if (fid == colDate) {
                auto *dte = fw->findChild<QDateTimeEdit *>();
                QVERIFY(dte != nullptr);
                QVERIFY(dte->calendarWidget() != nullptr);
                dte->setDate(i == 0 ? QDate(2024, 2, 29) : QDate(2026, 12, 1 + i));
                QMetaObject::invokeMethod(dte, "editingFinished");
            } else if (fid == colDone) {
                auto *cb = fw->findChild<QCheckBox *>();
                QVERIFY(cb != nullptr);
                cb->setChecked((i % 2) == 0);
            } else if (fid == colStatus) {
                auto *combo = fw->findChild<QComboBox *>();
                QVERIFY(combo != nullptr);
                if (combo->count() > 0) {
                    combo->setCurrentIndex(i % combo->count());
                }
            } else if (fid == colProgress) {
                if (auto *slider = fw->findChild<QSlider *>()) {
                    slider->setValue((i * 25) % 101);
                } else if (auto *sb = fw->findChild<QSpinBox *>()) {
                    sb->setValue((i * 25) % 101);
                }
            } else if (fid == colUrl) {
                if (auto *le = fw->findChild<QLineEdit *>()) {
                    le->setText(QString("https://example.com/item/%1?q=a&b=2").arg(i));
                    QMetaObject::invokeMethod(le, "editingFinished");
                }
            } else if (fid == colEmail) {
                if (auto *le = fw->findChild<QLineEdit *>()) {
                    le->setText(QString("user+%1@example.com").arg(i));
                    QMetaObject::invokeMethod(le, "editingFinished");
                }
            }
        }
        QCoreApplication::processEvents();
    }

    // Verify persistence by opening a fresh StandardModel and checking all 5 rows
    std::unique_ptr<StandardModel> verifyModel(
        qobject_cast<StandardModel *>(meta.createModel(MetadataEngine::StandardCollection, cid)));
    QVERIFY(verifyModel != nullptr);
    QCOMPARE(verifyModel->realRowCount(), trickyStrings.size());
    for (int i = 0; i < trickyStrings.size(); ++i) {
        QCOMPARE(verifyModel->data(verifyModel->index(i, colTitle)).toString(), trickyStrings.at(i));
    }

    // Also stress TableViewDelegate editing round-trip on row 0
    TableViewDelegate delegate(&tableView);
    QStyleOptionViewItem opt;
    opt.widget = &tableView;
    opt.rect = QRect(0, 0, 200, 32);
    for (int col = 1; col < model->columnCount(); ++col) {
        const QModelIndex idx = model->index(0, col);
        QWidget *editor = delegate.createEditor(tableView.viewport(), opt, idx);
        if (!editor)
            continue;
        delegate.setEditorData(editor, idx);
        if (auto *le = qobject_cast<QLineEdit *>(editor)) {
            if (col == colTitle)
                le->setText("Edited via TableViewDelegate");
        } else if (auto *dte = qobject_cast<QDateTimeEdit *>(editor)) {
            dte->setDate(QDate(2025, 6, 15));
        } else if (auto *cb = qobject_cast<QCheckBox *>(editor)) {
            cb->setChecked(!cb->isChecked());
        } else if (auto *combo = qobject_cast<QComboBox *>(editor)) {
            if (combo->count() > 1)
                combo->setCurrentIndex(1);
        } else if (auto *sb = qobject_cast<QSpinBox *>(editor)) {
            sb->setValue(75);
        }
        delegate.setModelData(editor, model.get(), idx);
        delete editor;
    }
    QCoreApplication::processEvents();
    QCOMPARE(model->data(model->index(0, colTitle)).toString(), QString("Edited via TableViewDelegate"));

    formView.setModel(nullptr);
    tableView.setModel(nullptr);
    cardView.setModel(nullptr);
}

void GuiSmokeTest::testThemeContrast()
{
    const auto original = qApp->palette();
    const auto style = qApp->styleSheet();
    auto luminance = [](QColor color) {
        auto linear = [](double c) {
            return c <= 0.04045 ? c / 12.92 : std::pow((c + 0.055) / 1.055, 2.4);
        };
        return 0.2126 * linear(color.redF()) + 0.7152 * linear(color.greenF())
               + 0.0722 * linear(color.blueF());
    };
    for (const auto &mode : {"light", "dark"}) {
        applyMaterialTheme(*qApp, mode);
        const auto palette = qApp->palette();
        auto contrast = [&](QPalette::ColorRole a, QPalette::ColorRole b) {
            double x = luminance(palette.color(a)), y = luminance(palette.color(b));
            return (qMax(x, y) + 0.05) / (qMin(x, y) + 0.05);
        };
        QVERIFY(contrast(QPalette::Mid, QPalette::Base) >= 4.5);
        QVERIFY(contrast(QPalette::Highlight, QPalette::HighlightedText) >= 4.5);
    }
    qApp->setStyleSheet(style);
    qApp->setPalette(original);
}

void GuiSmokeTest::testSavedViewFields()
{
    TestWorkspace workspace;
    QVERIFY(workspace.initialize());
    auto &meta = MetadataEngine::getInstance();
    const int cid = meta.createCollection("Items", {
        {"First", MetadataEngine::TextType, {}, {}, {}, {}},
        {"Second", MetadataEngine::TextType, {}, {}, {}, {}},
        {"Third", MetadataEngine::TextType, {}, {}, {}, {}}
    });
    QVERIFY(cid > 0);
    meta.setCurrentCollectionId(cid);
    const QString rule = R"(smart:{"match":"AND","rules":[{"col":2,"op":"eq","val":"Blue"}]})";
    QVERIFY(CollectionPreferences::save(cid, "search", "Blue", {{"query", rule}, {"sort", 3}}));
    QVERIFY(CollectionPreferences::rename(cid, "search", "Blue", "Ocean"));
    QVERIFY(CollectionPreferences::save(cid, "search", "Existing", {{"query", "hi"}}));
    QVERIFY(!CollectionPreferences::rename(cid, "search", "Ocean", "Existing"));
    QVERIFY(CollectionPreferences::rename(cid, "search", "Ocean", "Blue"));
    QSqlQuery block(DatabaseManager::getInstance().getDatabase());
    QVERIFY(block.exec("CREATE TEMPORARY TABLE t_backup (id INTEGER)"));
    QVERIFY(!meta.deleteField(1));
    QCOMPARE(meta.getFieldCount(cid), 4);
    QCOMPARE(CollectionPreferences::load(cid, "search", "Blue").value("sort").toInt(), 3);
    QVERIFY(block.exec("DROP TABLE t_backup"));
    QVERIFY(meta.deleteField(1));
    auto view = CollectionPreferences::load(cid, "search", "Blue");
    QCOMPARE(view.value("sort").toInt(), 2);
    QVERIFY(view.value("query").toString().contains(R"("col":1)"));
    meta.deleteField(1);
    view = CollectionPreferences::load(cid, "search", "Blue");
    QCOMPARE(StandardModel::searchFilter(cid, view.value("query").toString()), QString("0"));
    QCOMPARE(StandardModel::searchFilter(cid, "smart:bad"), QString("0"));
    QCOMPARE(StandardModel::searchFilter(cid, R"(smart:{"rules":[{"col":1,"op":"empty"},{"col":5,"op":"eq","val":"x"}]})"), QString("0"));
}

void GuiSmokeTest::testLargeDelete()
{
    TestWorkspace workspace;
    QVERIFY(workspace.initialize());
    (void)DatabaseManager::getInstance();
    MainWindow window;
    window.show();
    auto &meta = MetadataEngine::getInstance();
    int cid = meta.createCollection("Large",{{"Title",MetadataEngine::TextType,{},{},{},{}}});
    QVERIFY(cid);
    QSqlQuery q(DatabaseManager::getInstance().getDatabase());
    const auto table = meta.getTableName(cid);
    QVERIFY(q.exec("WITH RECURSIVE n(i) AS (VALUES(1) UNION ALL SELECT i+1 FROM n WHERE i<2641) INSERT INTO "
                   + table + " SELECT i,'Paper '||i FROM n"));
    meta.setCurrentCollectionId(cid);
    QCoreApplication::processEvents();
    QVERIFY(MainWindow::getCurrentModel()->canFetchMore({}));
    auto *model = MainWindow::getCurrentModel();
    const auto loaded = model->rowCount();
    QSignalSpy finishing(&meta, &MetadataEngine::finishingReadsForSchemaChange);
    QJsonObject spec{{"name","Draft"},{"fields",QJsonArray{QJsonObject{{"name","Title"},{"type","text"}}}}};
    const auto preview = WorkspaceApi::execute({{"version",1},{"method","preview_spec"},{"params",spec}});
    QVERIFY2(preview.body.contains("result"),QJsonDocument(preview.body).toJson().constData());
    QCOMPARE(finishing.count(),0);
    QCOMPARE(MainWindow::getCurrentModel(),model);
    QCOMPARE(meta.getCurrentCollectionId(),cid);
    QCOMPARE(model->rowCount(),loaded);
    QVERIFY(model->canFetchMore({}));
    for (const auto &invalid : {QJsonObject{{"mode",-1}}, QJsonObject{{"mode",3}},
                                QJsonObject{{"cardWidth",139}}, QJsonObject{{"cardWidth",481}}}) {
        auto view = invalid;
        view.insert("query","");
        const QJsonObject params{{"collection_id",cid},{"name","Bad"},{"view",view}};
        const auto reply = WorkspaceApi::execute({{"version",1},{"method","save_view"},{"params",params}});
        QCOMPARE(reply.body.value("error").toObject().value("code").toString(),"invalid_view");
    }
    auto remove = [cid] {
        return WorkspaceApi::execute({{"method","delete_collection"},{"version",1},
            {"params",QJsonObject{{"collection_id",cid}}}});
    };
    QVERIFY(q.exec(QString("CREATE TEMP TRIGGER block_delete BEFORE DELETE ON collections WHEN OLD._id=%1 "
                           "BEGIN SELECT RAISE(ABORT,'test rollback'); END").arg(cid)));
    QVERIFY(remove().body.contains("error"));
    QVERIFY(q.exec("SELECT COUNT(*) FROM "+table) && q.next());
    QCOMPARE(q.value(0).toInt(),2641);
    QVERIFY(q.exec("SELECT COUNT(*) FROM "+table+"_metadata") && q.next());
    QVERIFY(q.value(0).toInt()>0);
    QVERIFY(q.exec("DROP TRIGGER block_delete"));
    auto reply = remove();
    QVERIFY2(reply.body.contains("result"),QJsonDocument(reply.body).toJson().constData());
    QVERIFY(!q.exec("SELECT * FROM "+table));
    QVERIFY(!q.exec("SELECT * FROM "+table+"_metadata"));
    QVERIFY(meta.getCurrentCollectionId()!=cid);
}

void GuiSmokeTest::testMcp()
{
    if (qEnvironmentVariableIsEmpty("ROWSEED_TEST_MCP"))
        QSKIP("Run tools/test_mcp.sh for isolated stdio integration.");
    QVERIFY(QFileInfo(QDir::homePath()).fileName().startsWith("rowseed-mcp-"));
    TestWorkspace workspace;
    QVERIFY(workspace.initialize());
    (void)DatabaseManager::getInstance();
    MainWindow window;
    window.show();
    WorkspaceSocket server;
    QVERIFY(server.isListening());
    connect(&server, &WorkspaceSocket::workspaceChanged, &window, &MainWindow::refreshWorkspace);
    connect(&server, &WorkspaceSocket::preparingWrite, &window, [&window] { window.setFocus(); });
    QDialog dialog;
    auto *layout = new QVBoxLayout(&dialog);
    auto *setup = new McpSetupPage(qEnvironmentVariable("ROWSEED_TEST_MCP"), &dialog);
    layout->addWidget(setup);
    dialog.setModal(true);
    dialog.show();
    auto *prepare = setup->findChild<QPushButton *>("prepareMcp");
    auto *copy = setup->findChild<QPushButton *>("copyMcp");
    auto *client = setup->findChild<QComboBox *>("mcpClient");
    auto *preview = setup->findChild<QPlainTextEdit *>("mcpConfig");
    QVERIFY(prepare && copy && client && preview);
    prepare->click();
    QTRY_VERIFY_WITH_TIMEOUT(prepare->isEnabled(), 125000);
    QVERIFY2(copy->isEnabled(), qPrintable(setup->findChild<QLabel *>("mcpStatus")->text()));
    QVERIFY(preview->toPlainText().startsWith("codex mcp add rowseed -- "));
    auto *add = setup->findChild<QPushButton *>("addToCodex");
    QVERIFY(add);
    if (add->isVisible()) {
        const auto dir = QDir::homePath() + "/codex";
        QCOMPARE(qEnvironmentVariable("CODEX_HOME"), dir);
        QFile file(dir + "/config.toml");
        QVERIFY(file.open(QIODevice::WriteOnly));
        file.write("# Keep my other settings\n");
        file.close();
        add->click();
        QTRY_VERIFY_WITH_TIMEOUT(prepare->isEnabled(), 35000);
        QVERIFY(file.open(QIODevice::ReadOnly));
        auto contents = file.readAll();
        QVERIFY(contents.contains("[mcp_servers.rowseed]"));
        QVERIFY(contents.contains("Keep my other settings"));
        file.close();
        add->click();
        QTRY_VERIFY_WITH_TIMEOUT(prepare->isEnabled(), 35000);
        QVERIFY(setup->findChild<QLabel *>("mcpStatus")->text().contains("already exists"));
        QVERIFY(file.open(QIODevice::ReadOnly));
        QCOMPARE(file.readAll(), contents);
    }
    client->setCurrentIndex(1);
    QVERIFY(preview->toPlainText().startsWith("[mcp_servers.rowseed]"));
    client->setCurrentIndex(2);
    copy->click();
    QCOMPARE(QApplication::clipboard()->text(), preview->toPlainText());
    const auto config = QJsonDocument::fromJson(preview->toPlainText().toUtf8()).object();
    const auto entry = config.value("mcpServers").toObject().value("rowseed").toObject();
    QVERIFY(!entry.isEmpty());
    auto binary = qEnvironmentVariable("ROWSEED_TEST_MCP");
    if (binary.endsWith(".app"))
        binary += "/Contents/MacOS/Rowseed";
    QProcess blocked;
    blocked.start(binary, QStringList{"--workspace-request"});
    QVERIFY(blocked.waitForStarted());
    blocked.write(R"({"version":1,"method":"list_collections","params":{}})");
    blocked.closeWriteChannel();
    QTRY_COMPARE_WITH_TIMEOUT(blocked.state(), QProcess::NotRunning, 20000);
    QVERIFY(blocked.readAllStandardOutput().contains("workspace_busy"));
    dialog.close();
    PreferencesDialog preferences;
    preferences.setModal(true);
    preferences.show();
    for (bool modal : {true, false}) {
        if (!modal) preferences.close();
        QProcess process;
        auto env = QProcessEnvironment::systemEnvironment();
        env.insert("ROWSEED_TEST_CONFIG", QString::fromUtf8(QJsonDocument(entry).toJson(QJsonDocument::Compact)));
        if (modal) env.insert("ROWSEED_TEST_PREFERENCES","1");
        process.setProcessEnvironment(env);
        process.setProcessChannelMode(QProcess::ForwardedChannels);
        process.start(qEnvironmentVariable("ROWSEED_TEST_PYTHON", "python3"),
                      {"-B", QFINDTESTDATA("../../tools/test_mcp.py")});
        QVERIFY(process.waitForStarted());
        // Use a live event loop so polling sleeps do not dominate local socket timings.
        QEventLoop loop;
        connect(&process,&QProcess::finished,&loop,&QEventLoop::quit);
        QTimer::singleShot(qEnvironmentVariableIsSet("ROWSEED_MILLION_TEST") ? 600000 : 120000,&loop,&QEventLoop::quit);
        if (process.state()!=QProcess::NotRunning) loop.exec();
        QCOMPARE(process.state(),QProcess::NotRunning);
        QCOMPARE(process.exitCode(), 0);
    }
    window.close();
}

void GuiSmokeTest::testCsv()
{
    QString text = "a,\"\",\"x,y\",\"he said \"\"yes\"\"\",\"line\ntwo\"\r\n\"unclosed";
    QTextStream stream(&text, QIODevice::ReadOnly);
    QCOMPARE(CsvReader::row(stream, ','), QStringList({"a", "", "x,y", "he said \"yes\"", "line\ntwo"}));
    QVERIFY(CsvReader::row(stream, ',').isEmpty());
    QVERIFY(stream.atEnd());
    const auto codec = QTextCodec::codecForName("ISO-8859-15");
    QVERIFY(codec);
    const auto euro = QString::fromUtf8("Café €");
    QCOMPARE(codec->toUnicode(codec->fromUnicode(euro)), euro);
}

void GuiSmokeTest::testSwitchWorkspace()
{
    TestWorkspace workspace;
    QVERIFY(workspace.initialize());
    SettingsManager settings;
    settings.saveCheckUpdates(false);
    settings.saveUserConfirmedAutoUpdateChecks(true);
    QTemporaryDir next;
    QVERIFY(next.isValid());
    QString original;
    {
        MainWindow window;
        original = DatabaseManager::getInstance().getDatabasePath();
        QSignalSpy requested(&window, &MainWindow::workspaceSwitchRequested);
        QVERIFY(QMetaObject::invokeMethod(&window,"switchWorkspace",Q_ARG(QString,next.path())));
        QCOMPARE(requested.count(),1);
    }
    {
        MainWindow window;
        QCOMPARE(QFileInfo(DatabaseManager::getInstance().getDatabasePath()).canonicalFilePath(),
                 QFileInfo(next.filePath("data.db")).canonicalFilePath());
        QVERIFY(QFile::exists(original));
        QVERIFY(MainWindow::getCurrentModel());
    }
}

void GuiSmokeTest::testDerivedEditsAndFolders()
{
    TestWorkspace workspace;
    QVERIFY(workspace.initialize());
    (void)DatabaseManager::getInstance();
    MainWindow window;
    window.show();
    auto &meta = MetadataEngine::getInstance();
    const int prices = meta.createCollection("Prices", {
        {"Price",MetadataEngine::TextType,{},{},{},{}},
        {"Parent",MetadataEngine::TextType,{},{},{},{}}
    });
    QVERIFY(prices);
    QSqlQuery q(DatabaseManager::getInstance().getDatabase());
    QVERIFY(q.exec("INSERT INTO " + meta.getTableName(prices) + " VALUES(1,'10',5),(2,'25',5)"));
    const int orders = meta.createCollection("Orders",{
        {"Product",MetadataEngine::TextType,QString("link:1;linkCollection:%1;").arg(prices),{},{},{}},
        {"Unit",MetadataEngine::TextType,"lookup:1;",{},{},{}},
        {"Count",MetadataEngine::TextType,QString("rollup:1;rollupCollection:%1;rollupLinkCol:2;rollupOp:count;").arg(prices),{},{},{}},
        {"Total",MetadataEngine::TextType,"calc:1;formula:[Unit] * [Count];",{},{},{}},
        {"Note",MetadataEngine::TextType,"visibleField:1;",{},{},{}}
    });
    QVERIFY(orders);
    const auto table = meta.getTableName(orders);
    const auto link = meta.stableFieldId(orders,1);
    QVERIFY(q.exec(QString("UPDATE %1_metadata SET value='lookup:1;lookupLinkField:%2;lookupTargetCol:1;' WHERE key='col2_display'").arg(table).arg(link)));
    QVERIFY(q.exec(QString("UPDATE %1_metadata SET value='visibleField:%2;visibleValue:32;' WHERE key='col5_display'").arg(table).arg(link)));
    QVERIFY(q.exec("INSERT INTO " + table + " VALUES(5,1,NULL,NULL,NULL,'Extra')"));
    QVERIFY(CollectionPreferences::save(orders,"sidebar","folder",{{"path","Studio/Clients"}}));
    window.findChild<QToolButton *>("toggleFolders")->click();
    auto *tree = window.findChild<QTreeWidget *>("collectionFolders");
    const auto leaves = tree->findItems("Orders",Qt::MatchExactly | Qt::MatchRecursive);
    QCOMPARE(leaves.size(),1);
    QVERIFY(leaves.first()->parent());
    QCOMPARE(leaves.first()->parent()->text(0),QString("Clients"));
    tree->setCurrentItem(leaves.first());
    QCOMPARE(meta.getCurrentCollectionId(),orders);
    QVERIFY(QMetaObject::invokeMethod(&window,"formViewModeTriggered"));
    auto *model = MainWindow::getCurrentModel();
    auto *form = window.findChild<FormView *>();
    form->setCurrentIndex(model->index(0,1));
    TextFormWidget *note = nullptr;
    for (auto *widget : form->findChildren<TextFormWidget *>())
        if (widget->getFieldName() == "Note") note = widget;
    QVERIFY(note);
    QVERIFY(note->isHidden());
    QVERIFY(model->setData(model->index(0,1),"2"));
    QCOMPARE(model->index(0,2).data().toString(),QString("25"));
    QCOMPARE(model->index(0,3).data().toString(),QString("2"));
    QCOMPARE(model->index(0,4).data().toString(),QString("50"));
    QVERIFY(!note->isHidden());
    QVERIFY(model->setData(model->index(0,1),"1"));
    QCOMPARE(model->index(0,4).data().toString(),QString("20"));
    QVERIFY(note->isHidden());
}

void GuiSmokeTest::testRecordRecoveryAndInspector()
{
    TestWorkspace workspace;
    QVERIFY(workspace.initialize());
    (void)DatabaseManager::getInstance();
    MainWindow window;
    window.show();
    QCoreApplication::processEvents();
    auto &meta = MetadataEngine::getInstance();
    const int cid = meta.createCollection("Recovery", {
        {"Title",MetadataEngine::TextType,{},{},{},{}},
        {"Key",MetadataEngine::TextType,"secret:1;",{},{},{}},
        {"State",MetadataEngine::ComboboxType,"items:Open,Done;",{},{},{}},
        {"Colors",MetadataEngine::ComboboxType,"items:Red,Blue;multiSelect:1;",{},{},{}}
    });
    QVERIFY(cid);
    QSqlQuery q(DatabaseManager::getInstance().getDatabase());
    const auto table = meta.getTableName(cid);
    QVERIFY(q.exec("INSERT INTO " + table + " VALUES(42,'Keep me','never show this',1,'0,1'),(99,'Other',NULL,0,'0')"));
    const int source = meta.createCollection("Referrer", {
        {"Link",MetadataEngine::TextType,QString("link:1;linkCollection:%1;").arg(cid),{},{},{}}
    });
    QVERIFY(source);
    QVERIFY(q.exec("INSERT INTO " + meta.getTableName(source) + " VALUES(7,42)"));
    meta.setCurrentCollectionId(cid);
    QVERIFY(QMetaObject::invokeMethod(&window,"tableViewModeTriggered"));
    auto *view = window.findChild<TableView *>();
    auto *inspector = window.findChild<QDockWidget *>("recordInspector");
    QVERIFY(view && inspector);
    inspector->show();
    auto *model = MainWindow::getCurrentModel();
    const auto hits = model->match(model->index(0,0),Qt::DisplayRole,42,1,Qt::MatchExactly);
    QCOMPARE(hits.size(),1);
    view->setCurrentIndex(model->index(hits.first().row(),1));
    QCoreApplication::processEvents();
    const auto text = inspector->findChild<QTextBrowser *>()->toPlainText();
    QVERIFY(text.contains("Keep me"));
    QVERIFY(!text.contains("never show this"));
    QVERIFY2(text.contains("Done") && text.contains("Red, Blue"),qPrintable(text));
    QVERIFY2(text.contains("Referrer · #7"),qPrintable(text));
    for (const auto term : {"Blue","Done"}) {
        QVERIFY(q.exec("SELECT _id FROM " + table + " WHERE " + StandardModel::searchFilter(cid,term)));
        QVERIFY(q.next());
        QCOMPARE(q.value(0).toInt(),42);
        QVERIFY(!q.next());
    }
    PrintDialog report(cid,{42},{42});
    const auto html = report.renderReport();
    QVERIFY(html.contains("Keep me"));
    QVERIFY(!html.contains("never show this"));
    QTemporaryDir output;
    QVERIFY(output.isValid());
    const auto pdf = output.filePath("report.pdf");
    report.print(true,pdf);
    QVERIFY(QFileInfo(pdf).size() > 0);
    const auto extractor = QStandardPaths::findExecutable("pdftotext");
    if (!extractor.isEmpty()) {
        QProcess reader;
        reader.start(extractor,{pdf,"-"});
        QVERIFY(reader.waitForFinished(10000));
        QCOMPARE(reader.exitCode(),0);
        const auto printed = QString::fromUtf8(reader.readAllStandardOutput()).simplified();
        QVERIFY2(printed.contains("Keep me"),qPrintable(printed));
        QVERIFY(!printed.contains("never show this"));
    }
    QTimer::singleShot(0,&window,[] {
        if (auto *box = qobject_cast<QMessageBox *>(QApplication::activeModalWidget()))
            box->button(QMessageBox::Yes)->click();
    });
    QVERIFY(QMetaObject::invokeMethod(&window,"deleteRecordActionTriggered"));
    auto ids = [&] {
        QStringList result;
        if (q.exec("SELECT _id FROM " + table + " ORDER BY _id"))
            while (q.next()) result << q.value(0).toString();
        return result.join(",");
    };
    QCOMPARE(ids(),QString("99"));
    MainWindow::getUndoStack()->undo();
    QCOMPARE(ids(),QString("42,99"));
    MainWindow::getUndoStack()->redo();
    QCOMPARE(ids(),QString("99"));
    MainWindow::getUndoStack()->undo();
    QCOMPARE(ids(),QString("42,99"));
    model = MainWindow::getCurrentModel();
    auto *selection = view->selectionModel();
    selection->setCurrentIndex(model->index(0,2),QItemSelectionModel::NoUpdate);
    selection->select(QItemSelection(model->index(0,1),model->index(1,2)),QItemSelectionModel::ClearAndSelect);
    QApplication::clipboard()->setText("Filled");
    QTimer::singleShot(0,&window,[] {
        if (auto *box = qobject_cast<QMessageBox *>(QApplication::activeModalWidget()))
            box->button(QMessageBox::Yes)->click();
    });
    for (auto *action : window.findChildren<QAction *>())
        if (action->text().startsWith("Fill Selected Records")) { action->trigger(); break; }
    QVERIFY(q.exec("SELECT COUNT(*) FROM " + table + " WHERE \"1\"='Filled'"));
    QVERIFY(q.next());
    QCOMPARE(q.value(0).toInt(),2);
    q.finish();
    QVERIFY(QMetaObject::invokeMethod(&window,"newRecordActionTriggered"));
    const auto created = ids();
    QCOMPARE(created.split(',').size(),3);
    MainWindow::getCurrentModel()->sort(0,Qt::DescendingOrder);
    MainWindow::getUndoStack()->undo();
    QCOMPARE(ids(),QString("42,99"));
    MainWindow::getUndoStack()->redo();
    QCOMPARE(ids(),created);
    MainWindow::getUndoStack()->undo();
    QCOMPARE(ids(),QString("42,99"));
    QVERIFY(QMetaObject::invokeMethod(&window,"formViewModeTriggered"));
    window.findChild<FormView *>()->setCurrentIndex(MainWindow::getCurrentModel()->index(0,1));
    QVERIFY(QMetaObject::invokeMethod(&window,"duplicateRecordActionTriggered"));
    const auto duplicate = ids();
    QCOMPARE(duplicate.split(',').size(),3);
    MainWindow::getCurrentModel()->sort(0,Qt::DescendingOrder);
    MainWindow::getUndoStack()->undo();
    QCOMPARE(ids(),QString("42,99"));
    MainWindow::getUndoStack()->redo();
    QCOMPARE(ids(),duplicate);
}

void GuiSmokeTest::testExplore()
{
    TestWorkspace workspace;
    QVERIFY(workspace.initialize());
    auto &meta = MetadataEngine::getInstance();
    QSqlQuery q(DatabaseManager::getInstance().getDatabase());
    for (const auto &name : {"Work", "Home"}) {
        const int id = meta.createCollection(name, {
            {"Title", MetadataEngine::TextType, {}, {}, {}, {}},
            {"Tags", MetadataEngine::TextType, {}, {}, {}, {}},
            {"Status", MetadataEngine::ComboboxType, "items:Open,Done;", {}, {}, {}},
            {"Due", MetadataEngine::DateType, {}, {}, {}, {}}
        });
        QVERIFY(id > 0);
        QVERIFY(q.exec(QString("INSERT INTO %1 (\"1\",\"2\",\"3\",\"4\") VALUES ('50%','Blue',1,'2026-12-19')").arg(meta.getTableName(id))));
    }
    QString error;
    auto readPair = [&]() {
        QList<Organizer::Record> pair;
        for (const auto &row : Organizer::read(error))
            if (row.name == "Home" || row.name == "Work")
                pair << row;
        return pair;
    };
    auto rows = readPair();
    QVERIFY2(error.isEmpty(), qPrintable(error));
    QCOMPARE(rows.size(), 2);
    QCOMPARE(rows.first().id, rows.last().id);
    QCOMPARE(rows.first().date, QDate(2026,12,19));
    QCOMPARE(rows.first().group, QString("Done"));
    QVERIFY(rows.last().search.contains("50%"));
    QVERIFY(Organizer::editTags({rows.last()}, "", "Sky").isEmpty());
    QVERIFY(!Organizer::editTags(rows, "Blue", "Ocean").isEmpty());
    rows = readPair();
    QCOMPARE(rows.first().tags, QString("Blue"));
    QCOMPARE(rows.last().tags, QString("Blue, Sky"));
    QList<Organizer::Record> undo;
    QVERIFY(Organizer::editTags(rows, "blue", "Temporary", &undo).isEmpty());
    QCOMPARE(readPair().last().tags, QString("Temporary, Sky"));
    QVERIFY(Organizer::undoTags(undo).isEmpty());
    QCOMPARE(readPair().last().tags, QString("Blue, Sky"));
    QVERIFY(Organizer::editTags(rows, "blue", "Ocean").isEmpty());
    QVERIFY(!Organizer::undoTags(undo).isEmpty());
    QCOMPARE(readPair().last().tags, QString("Ocean, Sky"));

    QVERIFY(Organizer::move(rows.first(), "0").isEmpty());
    QCOMPARE(readPair().first().group, QString("Open"));
    QVERIFY(!Organizer::move(rows.first(), "1").isEmpty());

    ExploreDialog explorer;
    explorer.show();
    auto *search = explorer.findChild<QLineEdit *>("workspaceSearch");
    auto *results = explorer.findChild<QTreeWidget *>("workspaceResults");
    auto *tabs = explorer.findChild<QTabBar *>();
    QVERIFY(search && results && tabs);
    search->setText("50%");
    QTRY_COMPARE(results->topLevelItemCount(), 2);
    tabs->setCurrentIndex(2);
    explorer.findChild<QCalendarWidget *>()->setSelectedDate(QDate(2026,12,19));
    QCOMPARE(results->topLevelItemCount(), 2);
    tabs->setCurrentIndex(3);
    QCOMPARE(explorer.findChildren<QListWidget *>().size(), 2);
    tabs->setCurrentIndex(4);
    QCOMPARE(results->topLevelItem(0)->text(0), QString("2026-12-19"));
    explorer.close();
#ifdef Q_OS_MACOS
    const auto flower = QFINDTESTDATA("../../resources/images/sample/calendula.jpg");
    QVERIFY(!flower.isEmpty());
    const auto preview = Organizer::inspect(flower).preview;
    QVERIFY(!preview.isNull());
    if (qEnvironmentVariableIsSet("ROWSEED_TEST_VISION")) {
        const auto labels = Organizer::classify(preview, error);
        QVERIFY2(error.isEmpty(), qPrintable(error));
        qInfo() << "Local image suggestions" << labels;
        QVERIFY(!labels.isEmpty());
    }
#endif

    QTemporaryDir dir;
    QImage sample(80, 60, QImage::Format_RGB32);
    sample.fill(Qt::red);
    const auto path = dir.filePath("sample.png");
    QVERIFY(sample.save(path));
    bool advanced = false;
    QTimer::singleShot(0,[&advanced] {
        auto *dialog = qobject_cast<QDialog *>(QApplication::activeModalWidget());
        if (!dialog) return;
        QTimer::singleShot(0,[&advanced] {
            if (auto *next = qobject_cast<QDialog *>(QApplication::activeModalWidget())) {
                advanced = next->windowTitle().contains("2 of 2");
                next->accept();
            }
        });
        for (auto *button : dialog->findChildren<QPushButton *>())
            if (button->text() == "Next") { button->click(); return; }
        dialog->reject();
    });
    QVERIFY(CardView::previewUrls(nullptr,{QUrl::fromLocalFile(path),QUrl::fromLocalFile(path)}));
    QVERIFY(advanced);
    auto original = Organizer::inspect(path);
    QCOMPARE(original.size, sample.size());
    QCOMPARE(original.digest.size(), 32);
    QCOMPARE(Organizer::inspect(path).digest, original.digest);
    sample.fill(QColor(245, 10, 10));
    QVERIFY(sample.save(path));
    QVERIFY(original.similar(Organizer::inspect(path)));
    sample.fill(Qt::blue);
    QVERIFY(sample.save(path));
    QVERIFY(!original.similar(Organizer::inspect(path)));
    QVERIFY(Organizer::inspect(dir.filePath("missing")).digest.isEmpty());
}

void GuiSmokeTest::testLibrary()
{
    TestWorkspace workspace;
    QVERIFY(workspace.initialize());
    (void)DatabaseManager::getInstance();
    MainWindow window;
    window.show();
    TemplateDialog dialog;
    auto *list = dialog.findChild<QListWidget *>();
    const auto matches = list->findItems("Visual Library", Qt::MatchExactly);
    QCOMPARE(matches.size(), 1);
    list->setCurrentItem(matches.first());
    dialog.findChild<QDialogButtonBox *>()->button(QDialogButtonBox::Ok)->click();
    const int cid = dialog.createdCollectionId();
    QVERIFY(cid > 0);
    auto &meta = MetadataEngine::getInstance();
    meta.setCurrentCollectionId(cid);
    auto *views = window.findChild<QListWidget *>("savedViews");
    QVERIFY(views);
    QVERIFY(views->count() >= 3);
    auto *model = qobject_cast<StandardModel *>(MainWindow::getCurrentModel());
    QVERIFY(model);
    for (const auto &name : {"50% blue", "500 black", "A_B", "AxB"}) {
        model->addRecord();
        model->select();
        QVERIFY(model->setData(model->index(model->realRowCount()-1, 1), name));
        QVERIFY(model->submitAll());
    }
    auto *copyRefs = window.findChild<QAction *>("copyRecordReferences");
    QVERIFY(copyRefs);
    QVERIFY(QMetaObject::invokeMethod(&window, "tableViewModeTriggered"));
    auto *table = window.findChild<TableView *>();
    QVERIFY(table && table->selectionModel());
    table->selectionModel()->select(QItemSelection(model->index(0, 1), model->index(1, 2)),
                                    QItemSelectionModel::ClearAndSelect);
    copyRefs->trigger();
    const auto copied = QApplication::clipboard()->text();
    QCOMPARE(copied.count("rowseed://"), 2);
    const auto lookedUp = WorkspaceApi::execute({{"version", 1}, {"method", "resolve_records"},
            {"params", QJsonObject{{"references", copied}}}}).body.value("result").toObject().value("results").toArray();
    QCOMPARE(lookedUp.size(), 2);
    for (int row = 0; row < 2; ++row) {
        QCOMPARE(lookedUp.at(row).toObject().value("status").toString(), QString("resolved"));
        QCOMPARE(lookedUp.at(row).toObject().value("record_id").toInt(), model->index(row, 0).data().toInt());
    }
    auto *toolbar = window.findChild<ViewToolBarWidget *>();
    toolbar->setSearchText("50%");
    QCOMPARE(model->rowCount(), 1);
    toolbar->setSearchText("_");
    QCOMPARE(model->rowCount(), 1);
    toolbar->setSearchText({});
    QCOMPARE(model->rowCount(), 4);
    QVERIFY(model->setData(model->index(0, 2), 1));
    QVERIFY(model->setData(model->index(1, 4), 5));
    QVERIFY(model->submitAll());
    auto open = [&](QString name) {
        return QMetaObject::invokeMethod(&window, "openSavedView", Q_ARG(QString, name));
    };
    QVERIFY(open("Favorites"));
    QCOMPARE(MainWindow::getCurrentViewMode(), MainWindow::CardViewMode);
    QCOMPARE(model->rowCount(), 1);
    QCOMPARE(model->index(0, 2).data().toInt(), 1);
    QVERIFY(open("Top rated"));
    QCOMPARE(model->rowCount(), 1);
    QCOMPARE(model->index(0, 4).data().toInt(), 5);
    QVERIFY(open("All items"));
    QCOMPARE(model->rowCount(), 4);
    QVERIFY(model->index(0, 0).data().toInt() > model->index(1, 0).data().toInt());

    QTemporaryDir source;
    const auto photo = source.filePath("Sample.png");
    const auto note = source.filePath("Note.txt");
    QImage image(640, 480, QImage::Format_RGB32);
    image.fill(Qt::blue);
    QVERIFY(image.save(photo));
    QFile text(note);
    QVERIFY(text.open(QIODevice::WriteOnly));
    text.write("original");
    text.close();
    FileManager storage;
    QDir copies(storage.getFilesDirectory());
    const auto before = copies.entryList(QDir::Files);
    QVERIFY(!storage.importLibraryFiles(cid, {photo, source.filePath("missing")}).isEmpty());
    QCOMPARE(copies.entryList(QDir::Files), before);
    QVERIFY(model->select());
    QCOMPARE(model->rowCount(), 4);
    const QStringList paths{photo, note};
    QMimeData mime;
    mime.setUrls({QUrl::fromLocalFile(paths.first()), QUrl::fromLocalFile(paths.last())});
    QDragEnterEvent enter(QPoint(20, 20), Qt::CopyAction, &mime, Qt::LeftButton, Qt::NoModifier);
    QApplication::sendEvent(&window, &enter);
    QVERIFY(enter.isAccepted());
    QDropEvent drop(QPoint(20, 20), Qt::CopyAction, &mime, Qt::LeftButton, Qt::NoModifier);
    QApplication::sendEvent(&window, &drop);
    QVERIFY(drop.isAccepted());
    model = qobject_cast<StandardModel *>(MainWindow::getCurrentModel());
    QCOMPARE(model->rowCount(), 6);
    QCOMPARE(model->index(0, 1).data().toString(), QString("Note.txt"));
    QVERIFY(!model->index(0, 7).data().toString().isEmpty());
    QVERIFY(!model->index(1, 6).data().toString().isEmpty());
    QCOMPARE(copies.entryList(QDir::Files).size(), before.size() + 2);
    QVERIFY(!copies.entryList({"*.txt"}, QDir::Files).isEmpty());
    auto *cards = window.findChild<CardView *>();
    window.resize(1200, 760);
    window.findChild<QSlider *>("cardSize")->setValue(260);
    QCOMPARE(cards->cardWidth(), 260);
    auto previewReady = [&] {
        const auto rect = cards->visualRect(model->index(1, 1));
        const auto pixmap = cards->viewport()->grab();
        const auto point = QPoint(rect.center().x(), rect.top() + 60);
        return rect.isValid() && cards->viewport()->rect().contains(point)
               && pixmap.toImage().pixelColor(point * pixmap.devicePixelRatio()) == QColor(Qt::blue);
    };
    QTRY_VERIFY(previewReady());
    const auto card = cards->visualRect(model->index(1, 1));
    QTest::mouseClick(cards->viewport(), Qt::LeftButton, {}, QPoint(card.right()-28, card.top()+28));
    QVERIFY(model->index(1, 2).data().toBool());
    MainWindow::getUndoStack()->undo();
    QVERIFY(!model->index(1, 2).data().toBool());
    QTest::keyClick(cards, Qt::Key_F);
    QVERIFY(model->index(1, 2).data().toBool());
    QVERIFY(text.open(QIODevice::ReadOnly));
    QCOMPARE(text.readAll(), QByteArray("original"));
    QCOMPARE(QImage(photo).size(), image.size());
    QVERIFY(QMetaObject::invokeMethod(&window, "newRecordActionTriggered"));
    auto *form = window.findChild<FormView *>();
    model = qobject_cast<StandardModel *>(MainWindow::getCurrentModel());
    QVERIFY(model->index(form->getCurrentRow(), 1).data().toString().isEmpty());
    QSqlQuery fill(DatabaseManager::getInstance().getDatabase());
    QVERIFY(fill.exec(QString(R"(WITH RECURSIVE seq(n) AS (SELECT 1 UNION ALL SELECT n+1 FROM seq WHERE n<1200)
                               INSERT INTO "%1" ("1") SELECT 'Bulk ' || n FROM seq)").arg(meta.getTableName(cid))));
    window.refreshWorkspace(cid, false);
    toolbar->setSearchText("Bulk ");
    model = qobject_cast<StandardModel *>(MainWindow::getCurrentModel());
    QVERIFY(model->canFetchMore());
    form->navigateToRecord(600);
    QCOMPARE(form->getCurrentRow(), 600);
    QVERIFY(QMetaObject::invokeMethod(&window, "selectAllActionTriggered"));
    QCOMPARE(model->rowCount(), 1200);
    QCOMPARE(form->selectionModel()->selectedIndexes().size(), 1200 * (model->columnCount() - 1));
    const auto flower = QFINDTESTDATA("../../resources/images/sample/calendula.jpg");
    const auto second = source.filePath("Marigold.jpg");
    QVERIFY(QFile::copy(flower, second));
    QVERIFY(storage.importLibraryFiles(cid, {flower, QFINDTESTDATA("../../resources/images/sample/coffea.jpg"),
                                             QFINDTESTDATA("../../resources/images/sample/botanical.jpg"), second}).isEmpty());
    const auto priorPalette = qApp->palette();
    const auto priorStyle = qApp->styleSheet();
    applyMaterialTheme(*qApp, qEnvironmentVariable("ROWSEED_TEST_THEME", "light"));
    ExploreDialog files;
    files.show();
    files.findChild<QTabBar *>()->setCurrentIndex(1);
    auto *tree = files.findChild<QTreeWidget *>("workspaceResults");
    QVERIFY(tree->topLevelItemCount() >= 2);
    auto *scan = files.findChild<QPushButton *>("analyzeFiles");
    QVERIFY(scan);
    scan->click();
    QTRY_VERIFY(scan->isEnabled());
    QVERIFY(!tree->topLevelItem(0)->text(2).isEmpty());
    const auto identical = tree->findItems("Marigold.jpg", Qt::MatchExactly);
    QCOMPARE(identical.size(), 1);
    QCOMPARE(identical.first()->text(3), QString("2"));
    tree->setCurrentItem(identical.first());
    const auto selection = tree->visualItemRect(identical.first());
    const auto rendered = tree->viewport()->grab();
    const auto point = QPoint(tree->columnWidth(0) - 24, selection.center().y());
    QVERIFY(tree->viewport()->rect().contains(point));
    QCOMPARE(rendered.toImage().pixelColor(point * rendered.devicePixelRatio()), qApp->palette().highlight().color());
    if (qEnvironmentVariableIsSet("ROWSEED_TEST_SCREENSHOT"))
        files.grab().save(qEnvironmentVariable("ROWSEED_TEST_SCREENSHOT"));
    bool filtered = false;
    for (auto *filter : files.findChildren<QPushButton *>()) {
        if (filter->text() == "Exact duplicates") {
            filter->click();
            QCOMPARE(tree->topLevelItemCount(), 2);
            filtered = true;
            filter->click();
        }
    }
    QVERIFY(filtered);
    files.close();
    qApp->setStyleSheet(priorStyle);
    qApp->setPalette(priorPalette);
    auto *exploreAction = window.findChild<QAction *>("exploreWorkspace");
    QVERIFY(exploreAction);
    bool activated = false;
    QTimer::singleShot(0, &window, [&] {
        auto *dialog = dynamic_cast<ExploreDialog *>(QApplication::activeModalWidget());
        if (!dialog)
            return;
        auto *tree = dialog->findChild<QTreeWidget *>("workspaceResults");
        dialog->findChild<QLineEdit *>("workspaceSearch")->setText("Sample.png");
        QTest::qWait(220);
        if (tree->topLevelItemCount() == 1) {
            activated = true;
            tree->itemActivated(tree->topLevelItem(0), 0);
        } else {
            dialog->reject();
        }
    });
    exploreAction->trigger();
    QVERIFY(activated);
    model = qobject_cast<StandardModel *>(MainWindow::getCurrentModel());
    QVERIFY(toolbar->searchText().isEmpty());
    QCOMPARE(model->index(form->getCurrentRow(), 1).data().toString(), QString("Sample.png"));

    auto request = [](QString method, QJsonObject args) {
        return WorkspaceApi::execute({{"version", 1}, {"method", method}, {"params", args}}).body;
    };
    const auto libraries = request("list_libraries", {}).value("result").toObject().value("libraries").toArray();
    QCOMPARE(libraries.size(), 1);
    auto link = libraries.first().toObject();
    QCOMPARE(link.value("id").toInt(), cid);
    link.insert("title", "Research");
    link.insert("tags", "design");
    link.insert("url", "file:///secret");
    QVERIFY(request("save_link", link).contains("error"));
    link.insert("url", "https://example.org/document");
    auto stale = link;
    stale.insert("target", "another-workspace");
    QVERIFY(request("save_link", stale).contains("error"));
    QVERIFY(request("save_link", link).contains("result"));
    QVERIFY(fill.exec(QString("SELECT \"1\",\"3\",\"5\" FROM %1 WHERE \"1\"='Research'").arg(meta.getTableName(cid))));
    QVERIFY(fill.next());
    QCOMPARE(fill.value(1).toString(), QString("design"));
    QCOMPARE(fill.value(2).toString(), QString("https://example.org/document"));
    QVERIFY(!fill.next());
    // With an isolated HOME, also exercise the packaged CLI and native message framing.
    const auto binary = qEnvironmentVariable("ROWSEED_TEST_CAPTURE");
    if (!binary.isEmpty()) {
        QVERIFY(QFileInfo(QDir::homePath()).fileName().startsWith("rowseed-capture-"));
        WorkspaceSocket server;
        QVERIFY(server.isListening());
        QProcess process;
        process.start("python3", {QFINDTESTDATA("../../tools/capture/host.py"), binary});
        QVERIFY(process.waitForStarted());
        link.insert("title", "Browser café");
        const auto json = QJsonDocument(QJsonObject{{"method", "save_link"}, {"params", link}}).toJson(QJsonDocument::Compact);
        const quint32 length = json.size();
        process.write(reinterpret_cast<const char *>(&length), sizeof(length));
        process.write(json);
        process.closeWriteChannel();
        QTRY_COMPARE_WITH_TIMEOUT(process.state(), QProcess::NotRunning, 25000);
        const auto response = process.readAllStandardOutput();
        QVERIFY2(response.size() > 4, process.readAllStandardError().constData());
        QVERIFY2(QJsonDocument::fromJson(response.mid(4)).object().value("result").toObject().value("saved").toBool(),
                 response.mid(4).constData());
        QVERIFY(fill.exec(QString("SELECT \"1\" FROM %1 WHERE \"1\"='Browser café'").arg(meta.getTableName(cid))));
        QVERIFY(fill.next());
    }
    window.close();
}

void GuiSmokeTest::testFilteredSummary()
{
    TestWorkspace workspace;
    QVERIFY(workspace.initialize());
    auto &meta = MetadataEngine::getInstance();
    QSqlQuery q(DatabaseManager::getInstance().getDatabase());
    QVERIFY(q.exec("INSERT INTO collections (name) VALUES ('Summary')"));
    const int cid = meta.createNewCollection();
    meta.setCurrentCollectionId(cid);
    for (const QString &name : QStringList{"Amount", "Tax", "Unused"})
        QVERIFY(meta.createField(name, MetadataEngine::NumericType, {}, {}, {}, cid) > 0);
    QVERIFY(q.exec(QString(R"(INSERT INTO "%1" ("1","2") VALUES (0,4),(10,NULL),(' ',6),(100,100))")
                   .arg(meta.getTableName(cid))));
    TableSummaryBar bar;
    auto *count = bar.findChild<QLabel *>("recordCount");
    auto *summary = bar.findChild<QLabel *>("aggregates");
    auto *combo = bar.findChild<QComboBox *>();
    QVERIFY(count && summary && combo);
    bar.refresh(cid, R"("2" IS NULL OR "2" < 10)");
    QCOMPARE(count->text(), QString("3 records"));
    const QStringList expected{"10", QLocale().toString(5.0, 'f', 2), "0", "10"};
    for (int i = 0; i < expected.size(); ++i) {
        combo->setCurrentIndex(i);
        QVERIFY(summary->text().startsWith("Amount (" + combo->currentText() + "): " + expected.at(i)));
        QVERIFY(!summary->text().contains("Unused"));
    }
    bar.refresh(cid, "0");
    QCOMPARE(count->text(), QString("0 records"));
    QVERIFY(summary->text().isEmpty());
    bar.refresh(cid, "invalid_column");
    QVERIFY(count->text().contains("unavailable"));
}

void GuiSmokeTest::testBulkRecordCreationSortFilterDeleteStress()
{
    TestWorkspace workspace;
    QVERIFY(workspace.initialize());
    (void)DatabaseManager::getInstance();

    MetadataEngine &meta = MetadataEngine::getInstance();
    QSqlQuery q(DatabaseManager::getInstance().getDatabase());
    QVERIFY(q.exec("INSERT INTO \"collections\" (\"name\") VALUES ('BulkStress')"));
    const int cid = meta.createNewCollection();
    QVERIFY(cid > 0);
    meta.setCurrentCollectionId(cid);

    const int colName = meta.createField("Name", MetadataEngine::TextType,
                                         QString(), QString(), QString(), cid);
    const int colAmount = meta.createField("Amount", MetadataEngine::NumericType,
                                           "precision:2;", QString(), QString(), cid);
    const int colDate = meta.createField("Date", MetadataEngine::DateType,
                                         QString(), QString(), QString(), cid);
    const int colFlag = meta.createField("Active", MetadataEngine::CheckboxType,
                                         QString(), QString(), QString(), cid);
    const int colTag = meta.createField("Tag", MetadataEngine::ComboboxType,
                                        "items:Alpha,Beta,Gamma;", QString(), QString(), cid);
    QVERIFY(colName > 0 && colAmount > 0 && colDate > 0 && colFlag > 0 && colTag > 0);

    std::unique_ptr<StandardModel> model(
        qobject_cast<StandardModel *>(meta.createModel(MetadataEngine::StandardCollection, cid)));
    QVERIFY(model != nullptr);

    FormView formView;
    TableView tableView;
    CardView cardView;
    formView.setModel(model.get());
    tableView.setModel(model.get());
    cardView.setModel(model.get());
    tableView.setSelectionModel(formView.selectionModel());

    // 1. Create 300 records (> 256 SQLite fetchMore batch size)
    //    First 30 via interactive addRecord() + select() + setData() (the exact UI new-record path),
    //    remaining 270 via insertRecord() inside a transaction (bulk import path).
    constexpr int kInteractiveCount = 30;
    constexpr int kRecordCount = 300;
    QElapsedTimer timer;
    timer.start();
    for (int i = 0; i < kInteractiveCount; ++i) {
        model->addRecord();
        model->select();
        const int row = model->realRowCount() - 1;
        QVERIFY(model->setData(model->index(row, colName),
                               QString("Record #%1 %2").arg(i, 4, 10, QChar('0'))
                                   .arg(i % 7 == 0 ? "O'Reilly 50% _test_" : "standard")));
        QVERIFY(model->setData(model->index(row, colAmount), (i % 2 == 0 ? 1.0 : -1.0) * (i * 1.25)));
        QVERIFY(model->setData(model->index(row, colDate), QDateTime(QDate(2025, 1, 1).addDays(i), QTime(9, 0))));
        QVERIFY(model->setData(model->index(row, colFlag), (i % 3) == 0 ? 1 : 0));
        QVERIFY(model->setData(model->index(row, colTag), i % 3));
    }
    const qint64 interactiveMs = timer.elapsed();

    timer.restart();
    DatabaseManager::getInstance().beginTransaction();
    model->blockSignals(true);
    for (int i = kInteractiveCount; i < kRecordCount; ++i) {
        QSqlRecord rec = model->record();
        rec.setValue(colName, QString("Record #%1 %2").arg(i, 4, 10, QChar('0'))
                                  .arg(i % 7 == 0 ? "O'Reilly 50% _test_" : "standard"));
        rec.setValue(colAmount, (i % 2 == 0 ? 1.0 : -1.0) * (i * 1.25));
        rec.setValue(colDate, QDateTime(QDate(2025, 1, 1).addDays(i), QTime(9, 0)));
        rec.setValue(colFlag, (i % 3) == 0 ? 1 : 0);
        rec.setValue(colTag, i % 3);
        QVERIFY(model->insertRecord(-1, rec));
    }
    DatabaseManager::getInstance().endTransaction();
    model->blockSignals(false);
    model->select();
    const qint64 bulkMs = timer.elapsed();

    QCOMPARE(model->realRowCount(), kRecordCount);
    qInfo() << "Created" << kInteractiveCount << "interactive records in" << interactiveMs
            << "ms and" << (kRecordCount - kInteractiveCount) << "bulk records in" << bulkMs << "ms";

    // Re-attach views and jump across the 256-row fetch boundary
    formView.setModel(model.get());
    tableView.setModel(model.get());
    cardView.setModel(model.get());
    tableView.setSelectionModel(formView.selectionModel());
    for (int targetRow : {0, 1, 128, 255, 256, 299, 0}) {
        formView.selectionModel()->setCurrentIndex(
            model->index(targetRow, colName),
            QItemSelectionModel::ClearAndSelect | QItemSelectionModel::Current);
        QCoreApplication::processEvents();
    }

    // 2. Sort every column ascending and descending
    timer.restart();
    for (int col = 1; col < model->columnCount(); ++col) {
        model->sort(col, Qt::AscendingOrder);
        QCoreApplication::processEvents();
        model->sort(col, Qt::DescendingOrder);
        QCoreApplication::processEvents();
    }
    qInfo() << "Sorted all columns asc/desc in" << timer.elapsed() << "ms";

    // 3. Search filters with tricky SQL characters
    const QStringList queries = {
        "Record #0299",
        "O'Reilly",
        "50%",
        "_test_",
        "\"quoted\"",
        "nonexistent_xyz_999"
    };
    for (const QString &term : queries) {
        model->setFilter(StandardModel::searchFilter(cid, term));
        model->select();
        QCoreApplication::processEvents();
        if (term == "Record #0299")
            QCOMPARE(model->realRowCount(), 1);
        else if (term == "nonexistent_xyz_999")
            QCOMPARE(model->realRowCount(), 0);
        else if (term == "O'Reilly")
            QVERIFY(model->realRowCount() > 0);
    }
    model->setFilter(QString());
    model->select();
    QCOMPARE(model->realRowCount(), kRecordCount);

    // 4. Duplicate a record past row 256
    model->duplicateRecord(290);
    model->select();
    QCOMPARE(model->realRowCount(), kRecordCount + 1);

    // 5. Delete records in batches down to 0, then add a fresh record
    DatabaseManager::getInstance().beginTransaction();
    model->blockSignals(true);
    for (int r = model->realRowCount() - 1; r >= 0; --r) {
        QVERIFY(model->removeRow(r));
    }
    DatabaseManager::getInstance().endTransaction();
    model->blockSignals(false);
    model->select();
    QCOMPARE(model->realRowCount(), 0);

    QSqlQuery trash(DatabaseManager::getInstance().getDatabase());
    QVERIFY(trash.exec("SELECT COUNT(*) FROM rowseed_trash"));
    QVERIFY(trash.next());
    QVERIFY(trash.value(0).toInt() >= kRecordCount+1);

    // Views must handle transition to 0 rows cleanly (no crash)
    formView.setModel(model.get());
    tableView.setModel(model.get());
    cardView.setModel(model.get());
    QCoreApplication::processEvents();

    // And adding a new record after emptying must work cleanly
    model->addRecord();
    model->select();
    QCOMPARE(model->realRowCount(), 1);
    QVERIFY(model->setData(model->index(0, colName), "Phoenix Record"));
    QCOMPARE(model->data(model->index(0, colName)).toString(), QString("Phoenix Record"));

    formView.setModel(nullptr);
    tableView.setModel(nullptr);
    cardView.setModel(nullptr);
}

QTEST_MAIN(GuiSmokeTest)
#include "tst_guismoketest.moc"

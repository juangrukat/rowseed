#include "../testworkspace.h"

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
#include "../../widgets/templatedialog.h"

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

class GuiSmokeTest : public QObject
{
    Q_OBJECT

private slots:
    void testAllFormWidgetsEdgeCases();
    void testEveryFieldTypeWithEmptyMetadata();
    void testTableViewDelegateAllTypes();
    void testAllTemplatesInMainWindow();
    void testFormulaAndCascadeEdgeCases();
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

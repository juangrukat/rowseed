#include <QtCore/QString>
#include <QtTest/QtTest>
#include <QtSql/QSqlDatabase>
#include <QtSql/QSqlQuery>
#include <QFile>
#include <QImage>
#include <QScopedPointer>

#include "../../components/backupmanager.h"
#include "../../components/filemanager.h"
#include "../../components/collectionpreferences.h"
#include "../../components/workspaceapi.h"
#include "../../models/standardmodel.h"
#include <QJsonArray>
#include "../testworkspace.h"

class DatabaseManagerTest : public QObject
{
    Q_OBJECT
    
private Q_SLOTS:
    void initTestCase();
    void testGetDatabase();
    void testTransaction();
    void testOptimizeDatabaseSize();
    void testTruncateTable();
    void testGetDatabaseFileSize();
    void testStrictFieldWrites();
    void testGalleryCopies();
    void testCollectionAutomation();
    void testLegacyWorkspaceBackupRoundTrip();

private:
    TestWorkspace m_workspace;
};

void DatabaseManagerTest::initTestCase()
{
    QVERIFY(m_workspace.initialize());
    SettingsManager legacySettings;
    legacySettings.saveProperty("cloudSyncActive", "cloudSync", true);
    legacySettings.saveProperty("cloudSyncInit", "cloudSync", true);
    QVERIFY(DatabaseManager::getInstance().getDatabase().isOpen());
}

void DatabaseManagerTest::testGetDatabase()
{
    QSqlDatabase db = DatabaseManager::getInstance().getDatabase();

    QVERIFY(db.isValid());
    QVERIFY(db.isOpen());
}

void DatabaseManagerTest::testTransaction()
{
    QSqlQuery query(DatabaseManager::getInstance().getDatabase());

    DatabaseManager::getInstance().beginTransaction();
    query.exec("CREATE TABLE test ('_id' INTEGER PRIMARY KEY, 'value' INTEGER)");
    query.exec("INSERT INTO test('value') VALUES (99)");
    DatabaseManager::getInstance().endTransaction();

    int r = 0;
    query.exec("SELECT value FROM test");
    if (query.next())
        r = query.value(0).toInt();

    QVERIFY(r == 99);
}

void DatabaseManagerTest::testOptimizeDatabaseSize()
{
    DatabaseManager::getInstance().optimizeDatabaseSize();

    QVERIFY(DatabaseManager::getInstance().getDatabase().isValid());
    QVERIFY(DatabaseManager::getInstance().getDatabase().isOpen());
}

void DatabaseManagerTest::testTruncateTable()
{
    DatabaseManager::getInstance().truncateTable("test");

    QSqlQuery query(DatabaseManager::getInstance().getDatabase());
    query.exec("SELECT value FROM test");

    QVERIFY(!query.next());
}

void DatabaseManagerTest::testGetDatabaseFileSize()
{
    int size = DatabaseManager::getInstance().getDatabaseFileSize();

    QVERIFY(size > 0);
}

void DatabaseManagerTest::testStrictFieldWrites()
{
    auto &metadata = MetadataEngine::getInstance();
    const int field = metadata.createField("Quantity", MetadataEngine::NumericType, "", "strict:1;", "");
    QVERIFY(field > 0);
    const int choice = metadata.createField("Status", MetadataEngine::ComboboxType,
                                           "items:Open,Closed;", "strict:1;", "");
    QVERIFY(choice > 0);
    {
        QScopedPointer<QAbstractItemModel> model(metadata.createModel(MetadataEngine::StandardCollection, 1));
        const auto quantity = model->index(0, field);
        QVERIFY(quantity.isValid());
        QVERIFY(model->setData(quantity, 10.5));
        QVERIFY(!model->setData(quantity, "ten"));
        QCOMPARE(model->data(quantity, Qt::EditRole).toDouble(), 10.5);
        QVERIFY(model->setData(quantity, QVariant()));
        QVERIFY(model->data(quantity, Qt::EditRole).isNull());

        const auto status = model->index(0, choice);
        QVERIFY(model->setData(status, 0));
        QVERIFY(!model->setData(status, 2));
        QCOMPARE(model->data(status, Qt::EditRole).toInt(), 0);
        QVERIFY(model->setData(status, -1));
    }
    metadata.deleteField(choice);
    metadata.deleteField(field);
}

void DatabaseManagerTest::testGalleryCopies()
{
    auto &metadata = MetadataEngine::getInstance();
    QCOMPARE(metadata.getCurrentCollectionId(), 1);
    const int field = metadata.createField("Images", MetadataEngine::FilesType, "gallery:1;", "", "");
    QVERIFY(field > 0);
    QScopedPointer<QAbstractItemModel> model(metadata.createModel(MetadataEngine::StandardCollection, 1));
    auto *records = qobject_cast<StandardModel *>(model.data());
    QVERIFY(records);
    QVERIFY(records->setData(records->index(0, field), "2,1,"));
    const int count = records->rowCount();
    records->duplicateRecord(0);
    QCOMPARE(records->rowCount(), count + 1);

    QSqlQuery query(DatabaseManager::getInstance().getDatabase());
    const QString table = metadata.getTableName(1);
    QVERIFY(query.exec(QString("SELECT _id, \"%1\" FROM \"%2\" ORDER BY _id DESC LIMIT 1").arg(field).arg(table)));
    QVERIFY(query.next());
    const int duplicateId = query.value(0).toInt();
    const auto ids = query.value(1).toString().split(',', QString::SkipEmptyParts);
    query.finish();
    QVERIFY(records->select());
    const auto matches = records->match(records->index(0, 0), Qt::EditRole, duplicateId, 1, Qt::MatchExactly);
    QVERIFY(!matches.isEmpty());
    const int duplicateRow = matches.first().row();
    QCOMPARE(ids.size(), 2);
    FileManager files;
    for (int i = 0; i < ids.size(); ++i) {
        const int original = i == 0 ? 2 : 1;
        const int duplicate = ids.at(i).toInt();
        QVERIFY(duplicate > 2);
        const auto names = metadata.getAllContentFiles();
        const auto originalImage = QImage(files.getFilesDirectory() + names.value(original));
        const auto duplicateImage = QImage(files.getFilesDirectory() + names.value(duplicate));
        QVERIFY(!duplicateImage.isNull());
        QCOMPARE(duplicateImage, originalImage);
    }

    QVERIFY(records->removeRow(duplicateRow));
    model.reset();

    QVERIFY(query.exec("INSERT INTO collections (name, c_order) VALUES ('Gallery copy test', 2)"));
    const int expectedId = query.lastInsertId().toInt();
    const int duplicateCollection = metadata.duplicateCollection(1, false);
    QCOMPARE(duplicateCollection, expectedId);
    QVERIFY(query.exec(QString("SELECT \"%1\" FROM \"%2\" WHERE _id=1")
                       .arg(field).arg(metadata.getTableName(duplicateCollection))));
    QVERIFY(query.next());
    const auto copiedGallery = query.value(0).toString().split(',', QString::SkipEmptyParts);
    QCOMPARE(copiedGallery.size(), 2);
    query.finish();
    const auto copiedFiles = metadata.getAllCollectionContentFiles(duplicateCollection);
    const auto fileNames = metadata.getAllContentFiles();
    for (int i = 0; i < copiedGallery.size(); ++i) {
        const auto copiedId = copiedGallery.at(i).toInt();
        const int originalId = i == 0 ? 2 : 1;
        QVERIFY(copiedId > 3);
        const QImage originalImage(files.getFilesDirectory() + fileNames.value(originalId));
        const QImage copiedImage(files.getFilesDirectory() + fileNames.value(copiedId));
        QCOMPARE(copiedImage, originalImage);
    }
    metadata.deleteCollection(duplicateCollection);
    query.prepare("DELETE FROM collections WHERE _id=?");
    query.addBindValue(duplicateCollection);
    QVERIFY(query.exec());
    for (const auto &file : copiedFiles)
        files.discardLocalAttachment(file.toInt());
    metadata.deleteField(field);
    for (const auto &id : ids)
        files.discardLocalAttachment(id.toInt());
}

void DatabaseManagerTest::testCollectionAutomation()
{
    const auto send = [](const QString &method, const QJsonObject &params) {
        return WorkspaceApi::execute({{"version", 1}, {"method", method}, {"params", params}}).body;
    };
    const QJsonObject option{{"label", "Hardware"}, {"children", QJsonArray{QJsonObject{{"label", "Parts"}}}}};
    QJsonObject spec{{"name", "Structured inventory"}, {"fields", QJsonArray{
        QJsonObject{{"name", "Item"}, {"type", "text"}, {"required", true}},
        QJsonObject{{"name", "Category"}, {"type", "cascade"}, {"choices", QJsonArray{option}}}
    }}};
    const auto created = send("create_collection", spec).value("result").toObject();
    QVERIFY(!created.isEmpty());
    const int id = created.value("id").toInt();
    const auto fields = created.value("fields").toArray();
    QCOMPARE(fields.count(), 2);
    auto &metadata = MetadataEngine::getInstance();
    QCOMPARE(fields.at(1).toObject().value("type").toString(), QString("cascade"));
    const auto category = fields.at(1).toObject();
    const auto leaf = category.value("choices").toArray().first().toObject().value("children")
            .toArray().first().toObject().value("id").toString();
    const auto key = QString::number(category.value("id").toInt());
    const auto first = QString::number(fields.at(0).toObject().value("id").toInt());

    QCOMPARE(send("insert_record", {{"collection_id", id}, {"values", QJsonObject{{first, "Pump"}, {key, "missing"}}}})
             .value("error").toObject().value("code").toString(), QString("invalid_value"));
    QVERIFY(send("insert_record", {{"collection_id", id}, {"values", QJsonObject{{first, "Pump"}, {key, leaf}}}})
            .contains("result"));
    QScopedPointer<QAbstractItemModel> records(metadata.createModel(MetadataEngine::StandardCollection, id));
    QCOMPARE(records->rowCount(), 1);
    QCOMPARE(records->index(0, 2).data().toString(), leaf);
    QVERIFY(!records->setData(records->index(0, 2), "invalid choice"));

    const auto savedForm = created.value("form").toObject();
    const auto revision = savedForm.value("revision");
    const QJsonObject add{{"collection_id", id}, {"revision", revision},
                          {"field", QJsonObject{{"name", "Notes"}, {"type", "text"}}}};
    const auto updated = send("add_field", add).value("result").toObject();
    QVERIFY(updated.value("added_field_id").toInt() > 0);
    QCOMPARE(send("add_field", add).value("error").toObject().value("code").toString(), QString("conflict"));
    records.reset();
    metadata.deleteCollection(id);
    QSqlQuery query(DatabaseManager::getInstance().getDatabase());
    query.prepare("DELETE FROM collections WHERE _id=?");
    query.addBindValue(id);
    QVERIFY(query.exec());
}

void DatabaseManagerTest::testLegacyWorkspaceBackupRoundTrip()
{
    auto &metadata = MetadataEngine::getInstance();
    QCOMPARE(metadata.getCurrentCollectionId(), 1);
    QCOMPARE(metadata.getCurrentCollectionName(), QString("Medicinal Plants"));

    const int attachmentField = metadata.createField("Notes", MetadataEngine::FilesType,
                                                     "", "", "");
    QVERIFY(attachmentField > 0);
    metadata.setFieldCoordinate(attachmentField, 0, 3);
    metadata.setFieldFormLayoutSize(attachmentField, 2, 1);

    QTemporaryDir fixture;
    QVERIFY(fixture.isValid());
    const QByteArray attachmentContents("Symphytum compatibility fixture\n");
    QFile attachment(fixture.filePath("notes.txt"));
    QVERIFY(attachment.open(QIODevice::WriteOnly));
    QCOMPARE(attachment.write(attachmentContents), qint64(attachmentContents.size()));
    attachment.close();

    FileManager files;
    QSignalSpy added(&files, &FileManager::addFileCompletedSignal);
    files.startAddFile(attachment.fileName());
    QTRY_COMPARE(added.count(), 1);
    const QString storedAttachment = added.takeFirst().at(0).toString();
    const int fileId = metadata.getContentFileId(storedAttachment);
    QVERIFY(fileId > 0);
    const QString imageName = metadata.getAllContentFiles().value(1);
    QVERIFY(!QImage(files.getFilesDirectory() + imageName).isNull());

    const QString collectionTable = metadata.getTableName(1);
    {
        QScopedPointer<QAbstractItemModel> model(metadata.createModel(MetadataEngine::StandardCollection, 1));
        QVERIFY(model);
        const auto records = model->match(model->index(0, 0), Qt::EditRole, 1, 1, Qt::MatchExactly);
        QCOMPARE(records.size(), 1);
        const int row = records.first().row();
        QVERIFY(model->setData(model->index(row, 1), "Edited sample record"));
        QVERIFY(model->setData(model->index(row, attachmentField), QString::number(fileId) + ","));
    }

    const QJsonObject savedSearch{{"query", "Edited"}, {"icon", QJsonObject{{"kind", "emoji"}, {"value", "🌱"}}}};
    const QJsonObject report{{"title", "Inventory report"}};
    QVERIFY(CollectionPreferences::save(1, "search", "Edited records", savedSearch));
    QVERIFY(CollectionPreferences::save(1, "reports", "Inventory", report));
    QVERIFY(CollectionPreferences::save(1, "form", "icon", savedSearch.value("icon").toObject()));
    const QString backupPath = fixture.filePath("legacy.sym");
    BackupManager backup;
    QSignalSpy exported(&backup, &BackupManager::exportCompleted);
    QSignalSpy restored(&backup, &BackupManager::importCompleted);
    QSignalSpy errors(&backup, &BackupManager::backupTaskFailed);
    backup.startExport(backupPath);
    QTRY_VERIFY(!exported.isEmpty() || !errors.isEmpty());
    QVERIFY2(errors.isEmpty(), errors.isEmpty() ? "" : qPrintable(errors.first().at(0).toString()));
    QCOMPARE(exported.count(), 1);

    QVERIFY(QFile::remove(files.getFilesDirectory() + storedAttachment));
    {
        QSqlQuery query(DatabaseManager::getInstance().getDatabase());
        QVERIFY(query.exec(QString("UPDATE %1 SET \"1\" = 'Changed after backup' WHERE _id = 1")
                           .arg(collectionTable)));
    }

    backup.startImport(backupPath);
    QTRY_VERIFY(!restored.isEmpty() || !errors.isEmpty());
    QVERIFY2(errors.isEmpty(), errors.isEmpty() ? "" : qPrintable(errors.first().at(0).toString()));
    QCOMPARE(restored.count(), 1);
    QCOMPARE(CollectionPreferences::load(1, "search", "Edited records"), savedSearch);
    QCOMPARE(CollectionPreferences::load(1, "reports", "Inventory"), report);
    QCOMPARE(CollectionPreferences::load(1, "form", "icon"), savedSearch.value("icon").toObject());

    auto database = DatabaseManager::getInstance().getDatabase();
    QSqlQuery query(database);
    QVERIFY(query.exec("PRAGMA integrity_check"));
    QVERIFY(query.next());
    QCOMPARE(query.value(0).toString(), QString("ok"));
    QVERIFY(query.exec(QString("SELECT \"1\", \"6\", \"%1\" FROM %2 WHERE _id = 1")
                       .arg(attachmentField).arg(collectionTable)));
    QVERIFY(query.next());
    QCOMPARE(query.value(0).toString(), QString("Edited sample record"));
    QCOMPARE(query.value(1).toInt(), 1);
    QCOMPARE(query.value(2).toString(), QString::number(fileId) + ",");

    int x, y, width, height;
    QVERIFY(metadata.getFieldCoordinate(attachmentField, x, y));
    QCOMPARE(x, 0);
    QCOMPARE(y, 3);
    metadata.getFieldFormLayoutSize(attachmentField, width, height);
    QCOMPARE(width, 2);
    QCOMPARE(height, 1);

    QVERIFY(!QImage(files.getFilesDirectory() + imageName).isNull());
    QFile restoredAttachment(files.getFilesDirectory() + storedAttachment);
    QVERIFY(restoredAttachment.open(QIODevice::ReadOnly));
    QCOMPARE(restoredAttachment.readAll(), attachmentContents);

    QVERIFY(query.exec("SELECT sqlite_version()"));
    QVERIFY(query.next());
    qInfo() << "QSQLITE runtime:" << query.value(0).toString();
}

QTEST_MAIN(DatabaseManagerTest)

#include "tst_databasemanagertest.moc"

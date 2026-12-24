#include <QtCore/QString>
#include <QtTest/QtTest>
#include <QtSql/QSqlDatabase>
#include <QtSql/QSqlQuery>
#include <QSqlError>
#include <QFile>
#include <QImage>
#include <QScopedPointer>

#include "../../components/backupmanager.h"
#include "../../components/filemanager.h"
#include "../../components/collectionpreferences.h"
#include "../../components/workspaceapi.h"
#include "../../components/recordreferences.h"
#include "../../components/schemaviews.h"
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
    void testBatchAutomation();
    void testRecordReferences();
    void testAgentSchemaViews();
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
    const auto ids = query.value(1).toString().split(',', Qt::SkipEmptyParts);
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
    const auto copiedGallery = query.value(0).toString().split(',', Qt::SkipEmptyParts);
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

void DatabaseManagerTest::testRecordReferences()
{
    auto send = [](QString method, QJsonObject params) {
        return WorkspaceApi::execute({{"version", 1}, {"method", method}, {"params", params}})
                .body.value("result").toObject();
    };
    const auto create = send("create_collection", {{"name", "Flowers"}, {"fields", QJsonArray{
        QJsonObject{{"name", "Name"}, {"type", "text"}}}}});
    const int id = create.value("id").toInt();
    QVERIFY(id > 0);
    const auto key = QString::number(create.value("fields").toArray().first().toObject().value("id").toInt());
    const QJsonObject rose{{"collection_id", id}, {"values", QJsonObject{{key, "Red Rose 1"}}}};
    const int rid = send("insert_record", rose).value("id").toInt();
    QVERIFY(rid > 0);
    auto resolve = [&](QString text) {
        return send("resolve_records", {{"references", text}}).value("results").toArray().at(0).toObject();
    };
    const auto found = resolve("flowers db red rose 1");
    QCOMPARE(found.value("status").toString(), QString("resolved"));
    const auto ref = found.value("reference").toString();
    QVERIFY(ref.startsWith("rowseed://"));
    QCOMPARE(resolve(ref).value("record_id").toInt(), rid);
    QVERIFY(send("insert_record", rose).value("id").toInt() > rid);
    QCOMPARE(resolve("flowers db Red Rose 1").value("status").toString(), QString("ambiguous"));
    QCOMPARE(resolve(ref).value("record_id").toInt(), rid);
    QCOMPARE(resolve("flowers db rose").value("status").toString(), QString("not_found"));
    QVERIFY(send("update_record", {{"collection_id", id}, {"record_id", rid},
                                  {"values", QJsonObject{{key, "Pink Rose"}}}}).contains("id"));
    QCOMPARE(resolve(ref).value("status").toString(), QString("stale"));
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const auto db = DatabaseManager::getInstance().getDatabasePath();
    const auto tree = dir.filePath("Tree.db");
    const auto animal = dir.filePath("Animal.db");
    for (const auto &path : {tree, animal}) {
        QSqlQuery q(DatabaseManager::getInstance().getDatabase());
        q.prepare("VACUUM INTO ?");
        q.addBindValue(path);
        QVERIFY2(q.exec(), qPrintable(q.lastError().text()));
    }
    QVERIFY(!RecordReferences::linkDatabase(db));
    QVERIFY(RecordReferences::linkDatabase(tree));
    QVERIFY(!RecordReferences::linkDatabase(tree));
    QVERIFY(RecordReferences::linkDatabase(animal));
    const auto external = resolve("tree/flowers db pink rose");
    QCOMPARE(external.value("status").toString(), QString("resolved"));
    QVERIFY(!external.value("active_workspace").toBool(true));
    QCOMPARE(external.value("record_id").toInt(), rid);
    const auto linked = external.value("reference").toString();
    QVERIFY(!linked.isEmpty());
    QCOMPARE(resolve(linked).value("source").toString(), QString("Tree"));
    QCOMPARE(resolve("animal db pink rose").value("source").toString(), QString("Animal"));
    QCOMPARE(resolve("flowers db pink rose").value("candidates").toArray().size(), 3);
    const auto lines = RecordReferences::copy(id, {rid});
    QCOMPARE(lines.size(), 1);
    QVERIFY(resolve(lines.first()).value("active_workspace").toBool());
    RecordReferences::unlinkDatabase(tree);
    QCOMPARE(resolve(linked).value("status").toString(), QString("not_found"));
    QVERIFY(QFile::exists(tree));
    const auto stored = QFileInfo(animal).canonicalFilePath();
    QVERIFY(QFile::remove(animal));
    QCOMPARE(resolve("animal db pink rose").value("status").toString(), QString("unavailable"));
    QVERIFY(!QFile::exists(animal));
    RecordReferences::unlinkDatabase(stored);
    QVERIFY(RecordReferences::databases().isEmpty());
}

void DatabaseManagerTest::testBatchAutomation()
{
    auto call = [](QString method, QJsonObject params) {
        return WorkspaceApi::execute({{"version",1},{"method",method},{"params",params}}).body;
    };
    const auto details = call("create_collection", {{"name","Orders"},{"fields", QJsonArray{
        QJsonObject{{"name","SKU"},{"type","text"},{"required",true}},
        QJsonObject{{"name","Stock"},{"type","number"},{"strict",true}},
        QJsonObject{{"name","Receipts"},{"type","files"}}}}}).value("result").toObject();
    const int id = details.value("id").toInt();
    const auto fields = details.value("fields").toArray();
    const auto sku = fields.at(0).toObject().value("id").toInt();
    const auto stock = QString::number(fields.at(1).toObject().value("id").toInt());
    auto row = [&](QString name, QString quantity) {
        return QJsonObject{{"values",QJsonObject{{QString::number(sku), name},{stock,quantity}}}};
    };
    auto records = [&] {
        return call("list_records", {{"collection_id",id}}).value("result").toObject().value("records").toArray();
    };
    QJsonObject batch{{"collection_id",id},{"match_field_id",sku},{"rows",QJsonArray{row("A","1"),row("B","2")}}};
    auto preview = call("preview_batch",batch).value("result").toObject();
    QCOMPARE(preview.value("inserts").toInt(),2);
    QVERIFY(records().isEmpty());
    QVERIFY(call("apply_batch",batch).contains("error"));
    batch.insert("preview_token",preview.value("preview_token"));
    QVERIFY(call("apply_batch",batch).contains("result"));
    QCOMPARE(records().size(),2);
    QVERIFY(call("apply_batch",batch).contains("error"));
    batch.remove("preview_token");
    batch.insert("rows",QJsonArray{row("A","3"),row("B","bad")});
    QVERIFY(call("preview_batch",batch).contains("error"));
    QCOMPARE(records().first().toObject().value("values").toObject().value(stock).toVariant().toInt(),1);
    batch.insert("rows",QJsonArray{row("A","3"),row("A","4")});
    QVERIFY(call("preview_batch",batch).contains("error"));
    batch.insert("rows",QJsonArray{row("A","3"),row("C","4")});
    preview = call("preview_batch",batch).value("result").toObject();
    QCOMPARE(preview.value("updates").toInt(),1);
    QCOMPARE(preview.value("inserts").toInt(),1);
    batch.insert("preview_token",preview.value("preview_token"));
    const auto record = records().first().toObject();
    QVERIFY(call("update_record",{{"collection_id",id},{"record_id",record.value("id")},
                                   {"values",QJsonObject{{stock,9}}}}).contains("result"));
    QVERIFY(call("apply_batch",batch).contains("error"));
    QCOMPARE(records().size(),2);
    QCOMPARE(records().first().toObject().value("values").toObject().value(stock).toVariant().toInt(),9);
    QTemporaryDir source;
    QFile note(source.filePath("note.txt"));
    QVERIFY(note.open(QIODevice::WriteOnly));
    note.write("sample");
    note.close();
    const auto before = QDir(FileManager().getFilesDirectory()).entryList(QDir::Files);
    QJsonObject attach{{"collection_id",id},{"record_id",record.value("id")},
                       {"field_id",fields.at(2).toObject().value("id")},
                       {"paths",QJsonArray{note.fileName(),source.filePath("missing")}}};
    QVERIFY(call("attach_files",attach).contains("error"));
    QCOMPARE(QDir(FileManager().getFilesDirectory()).entryList(QDir::Files),before);
    attach.insert("paths",QJsonArray{note.fileName()});
    QVERIFY(call("attach_files",attach).contains("result"));
    const auto withAttachment = call("get_record",{{"collection_id",id},{"record_id",record.value("id")}}).value("result").toObject();
    const auto fieldAttachments = withAttachment.value("attachments").toObject()
        .value(QString::number(fields.at(2).toObject().value("id").toInt())).toArray();
    QCOMPARE(fieldAttachments.size(),1);
    const QString attachmentPath = fieldAttachments.first().toObject().value("path").toString();
    QVERIFY(QFileInfo::exists(attachmentPath));
    QVERIFY(attachmentPath.startsWith(QDir::cleanPath(FileManager().getFilesDirectory())));
    QVERIFY(call("export_csv",{{"collection_id",id},{"output_path",note.fileName()}}).contains("error"));
    QVERIFY(note.open(QIODevice::ReadOnly));
    QCOMPARE(note.readAll(),QByteArray("sample"));
    QSqlQuery guard(DatabaseManager::getInstance().getDatabase());
    QVERIFY(guard.exec(QString("CREATE TEMP TRIGGER prevent_delete BEFORE DELETE ON collections "
                               "WHEN OLD._id=%1 BEGIN SELECT RAISE(ABORT, 'blocked'); END").arg(id)));
    QVERIFY(call("delete_collection",{{"collection_id",id}}).contains("error"));
    QCOMPARE(records().size(), 2);
    QVERIFY(guard.exec("DROP TRIGGER prevent_delete"));
    QVERIFY(call("delete_collection",{{"collection_id",id}}).contains("result"));
    QVERIFY(call("describe_collection",{{"collection_id",id}}).contains("error"));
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

void DatabaseManagerTest::testAgentSchemaViews()
{
    QCOMPARE(SchemaViews::slugify("Movie & TV Watchlist"), QString("movie_tv_watchlist"));
    QCOMPARE(SchemaViews::slugify("Synopsis & Notes"), QString("synopsis_notes"));
    QCOMPARE(SchemaViews::slugify("Cafés & Thé"), QString("cafes_the"));
    QCOMPARE(SchemaViews::slugify("   ", "collection_9"), QString("collection_9"));

    auto db = DatabaseManager::getInstance().getDatabase();
    QVERIFY(SchemaViews::sync(db));

    QSqlQuery query(db);
    // Built-in catalog & docs views exist and are queryable
    QVERIFY(query.exec("SELECT collection_id, name, view_name, field_count FROM rowseed_collections ORDER BY collection_id"));
    QVERIFY(query.next());
    QCOMPARE(query.value(0).toInt(), 1);
    QCOMPARE(query.value(1).toString(), QString("Medicinal Plants"));
    QCOMPARE(query.value(2).toString(), QString("v_medicinal_plants"));
    QVERIFY(query.value(3).toInt() >= 6);

    QVERIFY(query.exec("SELECT COUNT(*) FROM rowseed_schema_docs"));
    QVERIFY(query.next());
    QVERIFY(query.value(0).toInt() >= 5);

    // Human-readable view decodes single-select choice labels (Recommended dosage: 10 ml, 30 ml, 50 ml)
    QVERIFY(query.exec("SELECT name, recommended_dosage FROM v_medicinal_plants WHERE _id = 1"));
    QVERIFY(query.next());
    QCOMPARE(query.value(0).toString(), QString("Symphytum officinale"));
    QCOMPARE(query.value(1).toString(), QString("30 ml"));

    // Create a collection with special chars, single-select & multi-select choices, then rename and delete
    auto &metadata = MetadataEngine::getInstance();
    const QVector<MetadataEngine::FieldDefinition> fields = {
        {"Title & Name", MetadataEngine::TextType, "", "", "", {}},
        {"Status", MetadataEngine::ComboboxType, "items:To Watch,Watching,Watched;", "", "", {}},
        {"Tags", MetadataEngine::ComboboxType, "items:Sci-Fi,Drama,Comedy;multiSelect:1;", "", "", {}},
        {"2026 Score", MetadataEngine::NumericType, "", "", "", {}}
    };
    const int cid = metadata.createCollection("Movie & TV Watchlist", fields);
    QVERIFY(cid > 0);

    const QString rawTable = metadata.getTableName(cid);
    QVERIFY(query.exec(QString("INSERT INTO \"%1\" (\"1\", \"2\", \"3\", \"4\") VALUES ('Dune', 2, '0,1', 9.5)").arg(rawTable)));

    QVERIFY(query.exec("SELECT title_name, status, tags, f_2026_score FROM v_movie_tv_watchlist"));
    QVERIFY(query.next());
    QCOMPARE(query.value(0).toString(), QString("Dune"));
    QCOMPARE(query.value(1).toString(), QString("Watched"));
    QCOMPARE(query.value(2).toString(), QString("0,1"));
    QCOMPARE(query.value(3).toDouble(), 9.5);

    // Verify rowseed_fields exposes choice mappings
    QVERIFY(query.exec(QString("SELECT column_name, field_type, choices FROM rowseed_fields WHERE collection_id=%1 ORDER BY column_index").arg(cid)));
    QVERIFY(query.next());
    QCOMPARE(query.value(0).toString(), QString("title_name"));
    QVERIFY(query.next());
    QCOMPARE(query.value(0).toString(), QString("status"));
    QCOMPARE(query.value(1).toString(), QString("choice"));
    QCOMPARE(query.value(2).toString(), QString("0=To Watch, 1=Watching, 2=Watched"));
    QVERIFY(query.next());
    QCOMPARE(query.value(0).toString(), QString("tags"));
    QCOMPARE(query.value(1).toString(), QString("multi_choice"));

    // Rename collection via WorkspaceApi and verify old view is dropped and new view exists
    const auto renamed = WorkspaceApi::execute(QJsonObject{
        {"version", 1}, {"method", "rename_collection"},
        {"params", QJsonObject{{"collection_id", cid}, {"name", "Watch Queue"}}}
    });
    QCOMPARE(renamed.body.value("result").toObject().value("view_name").toString(), QString("v_watch_queue"));
    QVERIFY(query.exec("SELECT title_name, status FROM v_watch_queue"));
    QVERIFY(query.next());
    QCOMPARE(query.value(0).toString(), QString("Dune"));
    QCOMPARE(query.value(1).toString(), QString("Watched"));
    QVERIFY(!query.exec("SELECT * FROM v_movie_tv_watchlist"));

    // Delete collection via WorkspaceApi and verify view is cleaned up
    const auto deleted = WorkspaceApi::execute(QJsonObject{
        {"version", 1}, {"method", "delete_collection"},
        {"params", QJsonObject{{"collection_id", cid}}}
    });
    QCOMPARE(deleted.body.value("result").toObject().value("deleted_collection_id").toInt(), cid);
    QVERIFY(!query.exec("SELECT * FROM v_watch_queue"));
}

QTEST_MAIN(DatabaseManagerTest)

#include "tst_databasemanagertest.moc"

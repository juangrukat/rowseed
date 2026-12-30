#include "workspaceapi.h"
#include "backupmanager.h"
#include "recordreferences.h"
#include <QRegularExpression>
#include "collectiontemplates.h"
#include "organizer.h"
#include "../utils/formulaevaluator.h"
#include "collectionpreferences.h"
#include <QUrl>

#include "databasemanager.h"
#include "schemaviews.h"
#include "filemanager.h"
#include "metadataengine.h"
#include "../models/standardmodel.h"
#include "../utils/formwidgetvalidator.h"
#include "../utils/cascadechoices.h"
#include "../utils/metadatapropertiesparser.h"

#include <QCryptographicHash>
#include <QDateTime>
#include <QElapsedTimer>
#include <QDebug>
#include "../utils/autonumber.h"
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QMap>
#include <QSqlDriver>
#include <QSqlError>
#include <QSqlQuery>
#include <QSqlRecord>
#include <QSet>
#include <QScopeGuard>
#include <QImageReader>
#include <QStringList>
#include <QTextStream>
#include <QUuid>
#include <cmath>

namespace {

using Reply = WorkspaceApi::Reply;
using Field = MetadataEngine::FieldType;

class Transaction
{
public:
    explicit Transaction(QSqlDatabase database)
        : db(database), active(db.transaction()) {}
    ~Transaction() { if (active) db.rollback(); }

    bool started() const { return active; }
    bool commit()
    {
        if (!active || !db.commit())
            return false;
        active = false;
        return true;
    }

private:
    QSqlDatabase db;
    bool active;
};

const QMap<QString, Field> types = {
    {"text", Field::TextType}, {"phone", Field::TextType}, {"markdown", Field::TextType},
    {"location", Field::TextType}, {"section", Field::TextType}, {"calculation", Field::TextType},
    {"link", Field::TextType}, {"duration", Field::TextType}, {"date_range", Field::TextType},
    {"tags", Field::TextType}, {"color", Field::TextType}, {"barcode", Field::TextType},
    {"code", Field::TextType}, {"secret", Field::TextType}, {"uuid", Field::TextType},
    {"lookup", Field::TextType}, {"rollup", Field::TextType}, {"button", Field::TextType},
    {"subtable", Field::TextType},
    {"number", Field::NumericType}, {"currency", Field::NumericType}, {"percent", Field::NumericType},
    {"autonumber", Field::NumericType},
    {"date", Field::DateType}, {"created", Field::CreationDateType}, {"modified", Field::ModDateType},
    {"checkbox", Field::CheckboxType}, {"choice", Field::ComboboxType}, {"progress", Field::ProgressType},
    {"rating", Field::ProgressType}, {"cascade", Field::ComboboxType},
    {"image", Field::ImageType}, {"signature", Field::ImageType},
    {"files", Field::FilesType}, {"gallery", Field::FilesType},
    {"audio", Field::FilesType}, {"video", Field::FilesType}, {"url", Field::URLTextType},
    {"email", Field::EmailTextType}
};

Reply error(const QString &code, const QString &message)
{
    return {{{"error", QJsonObject{{"code", code}, {"message", message}}}}};
}

Reply result(const QJsonObject &value, int changed = 0, bool listChanged = false)
{
    return {{{"result", value}}, changed, listChanged};
}

struct Collection {
    int id = 0;
    QString name;
    QString table;
    QString metadata;
    QMap<int, int> columns;
    QSet<int> masked;
    bool hasRelations = false;
};

Collection readCollection(const QSqlDatabase &db, int id)
{
    QSqlQuery query(db);
    query.prepare("SELECT name, table_name FROM collections WHERE _id=? AND type=?");
    query.addBindValue(id);
    query.addBindValue(int(MetadataEngine::StandardCollection));
    if (!query.exec() || !query.next())
        return {};

    const QString table = query.value(1).toString();
    Collection collection;
    collection.id = id;
    collection.name = query.value(0).toString();
    collection.table = db.driver()->escapeIdentifier(table, QSqlDriver::TableName);
    collection.metadata = db.driver()->escapeIdentifier(table + "_metadata", QSqlDriver::TableName);
    if (!query.exec(QString("SELECT _id, key FROM %1 WHERE key GLOB 'col[0-9]*_type'").arg(collection.metadata)))
        return {};
    while (query.next()) {
        const QString key = query.value(1).toString();
        const int column = key.mid(3, key.size() - 8).toInt();
        if (column > 0)
            collection.columns.insert(query.value(0).toInt(), column);
    }
    if (!query.exec(QString("SELECT key,value FROM %1 WHERE key GLOB 'col[0-9]*_display'").arg(collection.metadata)))
        return {};
    while (query.next()) {
        const MetadataPropertiesParser props(query.value(1).toString());
        collection.hasRelations |= props.getValue("lookup") == "1" || props.getValue("rollup") == "1";
        if (props.getValue("secret") == "1")
            collection.masked.insert(query.value(0).toString().section('_', 0, 0).mid(3).toInt());
    }
    return collection;
}

QString revision(const QJsonValue &value)
{
    const auto data = value.isArray() ? QJsonDocument(value.toArray()) : QJsonDocument(value.toObject());
    return QString::fromLatin1(QCryptographicHash::hash(data.toJson(QJsonDocument::Compact),
                                                        QCryptographicHash::Sha256).toHex());
}

QJsonObject position(const QRect &rect)
{
    return {{"x", rect.x()}, {"y", rect.y()}, {"width", rect.width()}, {"height", rect.height()}};
}

bool readPosition(const QJsonObject &json, QRect &rect)
{
    const int x = json.value("x").toInt(-1);
    const int y = json.value("y").toInt(-1);
    const int width = json.value("width").toInt(1);
    const int height = json.value("height").toInt(1);
    if (x < 0 || y < 0 || width < 1 || height < 1 || width > 12 || height > 30 ||
            x > 12 - width || y > 1000 - height)
        return false;
    rect = QRect(x, y, width, height);
    return true;
}

bool overlaps(const QVector<QRect> &placed, const QRect &rect)
{
    for (const auto &other : placed) {
        if (other.intersects(rect))
            return true;
    }
    return false;
}

QJsonObject describe(const Collection &collection)
{
    auto &metadata = MetadataEngine::getInstance();
    QMap<int,QString> sqlNames;
    QSqlQuery names(DatabaseManager::getInstance().getDatabase());
    names.prepare("SELECT field_id,column_name FROM rowseed_fields WHERE collection_id=?");
    names.addBindValue(collection.id);
    if (names.exec()) while (names.next()) sqlNames.insert(names.value(0).toInt(),names.value(1).toString());
    QJsonArray fields;
    QJsonArray placements;
    for (auto it = collection.columns.cbegin(); it != collection.columns.cend(); ++it) {
        const int column = it.value();
        const Field type = metadata.getFieldType(column, collection.id);
        const auto edit = metadata.getFieldProperties(MetadataEngine::EditProperty, column, collection.id);
        const auto display = metadata.getFieldProperties(MetadataEngine::DisplayProperty, column, collection.id);
        QJsonObject field{
            {"id", it.key()}, {"name", metadata.getFieldName(column, collection.id)},
            {"type", SchemaViews::resolveFieldTypeName(type,display,edit)},
            {"column_index",column}, {"sql_column",sqlNames.value(it.key())}, {"strict", FormWidgetValidator::isStrict(edit)},
            {"required", MetadataPropertiesParser(edit).getValue("noEmpty") == "1"}
        };
        MetadataPropertiesParser rules(edit);
        if (!collection.masked.contains(column) && !rules.getValue("defaultValue").isEmpty())
            field.insert("default", rules.getValue("defaultValue"));
        field.insert("indexed",rules.getValue("indexed")=="1");
        if (rules.getValue("autoInc") == "1")
            field.insert("auto_increment", true);
        if (type == Field::TextType) {
            MetadataPropertiesParser properties(display);
            if (properties.getValue("link") == "1") {
                field.insert("link_collection_id", properties.getValue("linkCollection").toInt());
                field.insert("link_display_column", properties.getValue("linkDisplayCol").toInt());
            }
            if (properties.getValue("calc") == "1") {
                QString f = properties.getValue("formula");
                f.replace("\\colon", ":").replace("\\semicolon", ";");
                field.insert("formula", f);
            }
            if (properties.getValue("lookup") == "1") {
                field.insert("lookup_link_field_id", properties.getValue("lookupLinkField").toInt());
                field.insert("lookup_target_column", properties.getValue("lookupTargetCol").toInt());
            }
            if (properties.getValue("rollup") == "1") {
                field.insert("rollup_collection_id", properties.getValue("rollupCollection").toInt());
                field.insert("rollup_link_column", properties.getValue("rollupLinkCol").toInt());
                field.insert("rollup_target_column", properties.getValue("rollupTargetCol").toInt());
                field.insert("rollup_op", properties.getValue("rollupOp"));
            }
            if (properties.getValue("button") == "1") {
                field.insert("button_label", properties.getValue("buttonLabel"));
                field.insert("button_action", properties.getValue("buttonAction"));
                if (!properties.getValue("buttonTargetCol").isEmpty())
                    field.insert("button_target_column", properties.getValue("buttonTargetCol").toInt());
            }
            if (properties.getValue("subtable") == "1") {
                QJsonArray cols;
                for (QString colName : properties.getValue("subtableCols").split(',', Qt::SkipEmptyParts)) {
                    colName.replace("\\comma", ",").replace("\\colon", ":").replace("\\semicolon", ";");
                    cols.append(colName);
                }
                field.insert("subtable_columns", cols);
            }
        } else if (type == Field::NumericType) {
            MetadataPropertiesParser properties(display);
            const QString mode = properties.getValue("displayMode");
            if (mode == "currency") {
                field.insert("currency_symbol", properties.getValue("currencySymbol").isEmpty()
                                                    ? QString("$") : properties.getValue("currencySymbol"));
                field.insert("precision", properties.getValue("precision").isEmpty()
                                              ? 2 : properties.getValue("precision").toInt());
            } else if (mode == "percentage") {
                field.insert("precision", properties.getValue("precision").isEmpty()
                                              ? 1 : properties.getValue("precision").toInt());
            }
        } else if (type == Field::ProgressType) {
            MetadataPropertiesParser properties(display);
            field.insert("maximum", properties.getValue("max").toInt());
        }
        if (type == Field::ComboboxType && CascadeChoices::enabled(display)) {
            field.insert("choices", CascadeChoices::tree(display));
        } else if (type == Field::ComboboxType) {
            field.insert("type", "choice");
            field.insert("multi_select", MetadataPropertiesParser(display).getValue("multiSelect") == "1");
            QJsonArray choices;
            const auto items = MetadataPropertiesParser(display).getValue("items").split(',', Qt::SkipEmptyParts);
            for (QString label : items) {
                label.replace("\\comma", ",").replace("\\colon", ":").replace("\\semicolon", ";")
                        .replace("\\doublequote", "\"").replace("\\singlequote", "'");
                choices.append(label);
            }
            field.insert("choices", choices);
        }
        fields.append(field);
        int x, y, width, height;
        const bool placed = metadata.getFieldCoordinate(column, x, y, collection.id);
        metadata.getFieldFormLayoutSize(column, width, height, collection.id);
        QJsonObject placement{{"field_id", it.key()}};
        if (placed) {
            placement = position(QRect(x, y, qMax(1, width), qMax(1, height)));
            placement.insert("field_id", it.key());
        }
        placements.append(placement);
    }
    const auto target = revision(QJsonArray{DatabaseManager::getInstance().getDatabasePath(),
                                             collection.table, collection.id, collection.name, fields});
    const QString viewName = SchemaViews::collectionViewNames(DatabaseManager::getInstance().getDatabase())
                                 .value(collection.id);
    return {{"id", collection.id}, {"name", collection.name}, {"view_name", viewName},
            {"fields", fields}, {"target", target},
            {"form", QJsonObject{{"version", 1}, {"placements", placements},
                                  {"revision", revision(placements)}}}};
}

bool buildCascade(const QJsonArray &input, QJsonArray &output, int depth, int &count)
{
    if (depth > 8)
        return false;
    for (const auto &entry : input) {
        const auto node = entry.toObject();
        const auto label = node.value("label").toString().trimmed();
        if (++count > 300 || label.isEmpty() || label.size() > 200)
            return false;
        QJsonArray children;
        if (node.contains("children")) {
            if (!node.value("children").isArray())
                return false;
            const auto list = node.value("children").toArray();
            if (!list.isEmpty() && !buildCascade(list, children, depth + 1, count))
                return false;
        }
        const auto supplied = node.value("id").toString();
        static const QRegularExpression leafId("^c[0-9a-f]{32}$");
        const auto id = leafId.match(supplied).hasMatch() ? supplied : "c"+QUuid::createUuid().toString(QUuid::Id128);
        output.append(QJsonObject{{"label", label}, {"id", id},
                                  {"children", children}});
    }
    return true;
}

QString readField(const QJsonObject &field, MetadataEngine::FieldDefinition &result)
{
    const QString name = field.value("name").toString().trimmed();
    const QString type = field.value("type").toString();
    if (name.isEmpty() || name.size() > 200 || !types.contains(type))
        return "Every field needs a valid name and type.";

    Field resolvedType = types.value(type);
    QString display = type == "gallery" ? QString("gallery:1;")
                     : type == "audio" ? QString("audio:1;")
                     : type == "video" ? QString("video:1;")
                     : type == "phone" ? QString("phone:1;")
                     : type == "markdown" ? QString("markdown:1;")
                     : type == "location" ? QString("location:1;")
                     : type == "section" ? QString("section:1;")
                     : type == "calculation" ? QString("calc:1;")
                     : type == "duration" ? QString("duration:1;")
                     : type == "date_range" ? QString("dateRange:1;")
                     : type == "tags" ? QString("tags:1;")
                     : type == "color" ? QString("color:1;")
                     : type == "barcode" ? QString("barcode:1;")
                     : type == "code" ? QString("code:1;")
                     : type == "secret" ? QString("secret:1;")
                     : type == "uuid" ? QString("uuid:1;")
                     : type == "signature" ? QString("signature:1;")
                     : type == "rating" ? QString("rating:1;max:5;")
                     : type == "progress" ? QString("max:100;") : QString();
    QString edit;
    if (type == "currency") {
        QString sym = field.value("currency_symbol").toString("$").trimmed();
        if (sym.isEmpty()) sym = "$";
        sym.replace(":", "").replace(";", "");
        const int prec = qBound(0, field.value("precision").toInt(2), 6);
        display = QString("displayMode:currency;precision:%1;currencySymbol:%2;").arg(prec).arg(sym);
    } else if (type == "percent") {
        const int prec = qBound(0, field.value("precision").toInt(1), 6);
        display = QString("displayMode:percentage;precision:%1;").arg(prec);
    } else if (type == "autonumber") {
        QString prefix = field.value("prefix").toString();
        edit += "autoInc:1;";
        if (!prefix.isEmpty()) {
            resolvedType = Field::TextType;
            prefix.replace(":", "\\colon").replace(";", "\\semicolon");
            edit += "defaultValue:" + prefix + ";";
        }
    } else if (type == "uuid") {
        edit += "autoUuid:1;";
    } else if (type == "lookup") {
        const int linkFieldId = field.value("lookup_link_field_id").toInt();
        const int targetCol = qMax(1, field.value("lookup_target_column").toInt(1));
        if (linkFieldId <= 0 && field.value("lookup_link_column").toInt() <= 0)
            return "A lookup needs lookup_link_field_id pointing to a link field in this collection.";
        display = QString("lookup:1;lookupLinkField:%1;lookupTargetCol:%2;").arg(linkFieldId).arg(targetCol);
    } else if (type == "rollup") {
        const auto target = readCollection(DatabaseManager::getInstance().getDatabase(),
                                           field.value("rollup_collection_id").toInt());
        const int linkCol = field.value("rollup_link_column").toInt();
        const int targetCol = field.value("rollup_target_column").toInt(1);
        const QString op = field.value("rollup_op").toString("count").toLower();
        static const QStringList ops{"count", "sum", "avg", "min", "max", "join"};
        if (!target.id || !target.columns.values().contains(linkCol) || !ops.contains(op))
            return "A rollup needs an existing rollup_collection_id, valid rollup_link_column, and rollup_op (count/sum/avg/min/max/join).";
        if (op != "count" && !target.columns.values().contains(targetCol))
            return "A non-count rollup needs a valid rollup_target_column.";
        display = QString("rollup:1;rollupCollection:%1;rollupLinkCol:%2;rollupTargetCol:%3;rollupOp:%4;")
                      .arg(target.id).arg(linkCol).arg(targetCol).arg(op);
    } else if (type == "button") {
        static const QStringList actions{"open_url", "copy_ref", "stamp_date", "increment"};
        const QString action = field.value("button_action").toString("copy_ref").toLower();
        if (!actions.contains(action))
            return "Button action must be open_url, copy_ref, stamp_date, or increment.";
        QString label = field.value("button_label").toString(name).trimmed();
        label.replace(":", "").replace(";", "");
        const int targetCol = field.value("button_target_column").toInt(0);
        display = QString("button:1;buttonLabel:%1;buttonAction:%2;").arg(label, action);
        if (targetCol > 0)
            display += QString("buttonTargetCol:%1;").arg(targetCol);
    } else if (type == "subtable") {
        QStringList cols;
        for (const auto &c : field.value("subtable_columns").toArray()) {
            QString label = c.toString().trimmed();
            if (!label.isEmpty())
                cols.append(label.replace(",", "\\comma").replace(":", "\\colon").replace(";", "\\semicolon"));
        }
        if (cols.isEmpty())
            cols << "Item" << "Value";
        display = "subtable:1;subtableCols:" + cols.join(',') + ";";
    }
    if (type == "link") {
        const auto linked = readCollection(DatabaseManager::getInstance().getDatabase(), field.value("link_collection_id").toInt());
        const int displayCol = field.value("link_display_column").toInt(1);
        if (!linked.id || linked.masked.contains(displayCol) || !linked.columns.values().contains(displayCol))
            return "A link needs an existing collection and display column.";
        display = QString("link:1;linkCollection:%1;linkDisplayCol:%2;").arg(linked.id).arg(displayCol);
    }
    if (type == "choice") {
        QStringList choices;
        for (const auto &item : field.value("choices").toArray()) {
            QString label = item.toString().trimmed();
            if (label.isEmpty())
                return "Pick list choices must be nonempty text.";
            choices.append(label.replace(",", "\\comma").replace(":", "\\colon").replace(";", "\\semicolon")
                                 .replace("\"", "\\doublequote").replace("'", "\\singlequote"));
        }
        if (choices.isEmpty() || choices.size() > 200)
            return "A pick list needs one to 200 choices.";
        display = "items:" + choices.join(',') + ";";
        if (field.value("multi_select").toBool())
            display += "multiSelect:1;";
    } else if (type == "cascade") {
        QJsonArray choices;
        int count = 0;
        if (!buildCascade(field.value("choices").toArray(), choices, 1, count) || choices.isEmpty())
            return "Supply a choice tree with up to 300 labels and eight levels.";
        display = CascadeChoices::encode(choices);
    }
    if (type == "calculation" && field.contains("formula")) {
        QString f = field.value("formula").toString().trimmed();
        f.replace(":", "\\colon").replace(";", "\\semicolon");
        if (!f.isEmpty())
            display += "formula:" + f + ";";
    }
    if (field.value("indexed").toBool()) {
        if (type=="secret") return "Masked fields cannot be indexed.";
        edit += "indexed:1;";
    }
    if (field.value("strict").toBool())
        edit += "strict:1;";
    if (field.value("required").toBool())
        edit += "noEmpty:1;";

    QRect layout;
    if (field.contains("placement") && !readPosition(field.value("placement").toObject(), layout))
        return "The field placement must fit the form grid.";
    result = {name, resolvedType, display, edit, {}, layout};
    return {};
}

Reply createCollection(const QSqlDatabase &db, const QJsonObject &args, bool nested = false)
{
    const QString name = args.value("name").toString().trimmed();
    const auto spec = args.value("fields").toArray();
    if (name.isEmpty() || name.size() > 200 || spec.isEmpty() || spec.size() > 100)
        return error("invalid_input", "Supply a collection name and one to 100 fields.");

    QVector<MetadataEngine::FieldDefinition> fields;
    QVector<QRect> placements;
    QSet<int> automatic;
    for (const auto &item : spec) {
        MetadataEngine::FieldDefinition field{};
        const auto reason = readField(item.toObject(), field);
        if (!reason.isEmpty())
            return error("invalid_field", reason);
        if (item.toObject().contains("lookup_link_column")) {
            const int col = item.toObject().value("lookup_link_column").toInt();
            if (col < 1 || col > spec.size() || spec.at(col-1).toObject().value("type") != "link")
                return error("invalid_field","Lookup requires a link field.");
            field.lookupLinkColumn = col;
        }
        if (field.layout.isValid()) {
            if (overlaps(placements, field.layout))
                return error("invalid_layout", "Field placements cannot overlap.");
            placements.append(field.layout);
        } else {
            automatic.insert(fields.size());
        }
        fields.append(field);
    }
    int nextRow = 0;
    for (int i = 0; i < fields.size(); ++i) {
        if (!automatic.contains(i))
            continue;
        QRect slot(0, nextRow, 1, 1);
        while (overlaps(placements, slot))
            slot.moveTop(++nextRow);
        if (slot.y() >= 1000)
            return error("invalid_layout", "There is no space for the generated layout.");
        placements.append(slot);
        fields[i].layout = slot;
        ++nextRow;
    }
    auto &meta = MetadataEngine::getInstance();
    const int id = nested ? meta.createCollectionInTransaction(name,fields) : meta.createCollection(name,fields);
    if (nested && id) return result({{"id",id}});
    return id ? result(describe(readCollection(db, id)), id, true)
              : error("storage_error", "Could not create the collection.");
}

Reply addField(const QSqlDatabase &db, const Collection &collection, const QJsonObject &args)
{
    if (collection.columns.size() >= 100)
        return error("invalid_field", "The automation interface supports up to 100 fields per collection.");
    MetadataEngine::FieldDefinition field{};
    const auto reason = readField(args.value("field").toObject(), field);
    if (!reason.isEmpty())
        return error("invalid_field", reason);

    const auto form = describe(collection).value("form").toObject();
    const QString expectedRevision = args.value("revision").toString();
    if (!expectedRevision.isEmpty() && form.value("revision").toString() != expectedRevision)
        return error("conflict", "The form changed. Read it again before adding a field.");
    if (field.layout.isValid()) {
        for (const auto &item : form.value("placements").toArray()) {
            QRect existing;
            if (readPosition(item.toObject(), existing) && field.layout.intersects(existing))
                return error("invalid_layout", "The new field would overlap an existing field.");
        }
    }
    const int column = MetadataEngine::getInstance().createField(collection.id, field);
    if (!column)
        return error("storage_error", "Could not add the field.");
    auto details = describe(readCollection(db, collection.id));
    details.insert("added_field_id", MetadataEngine::getInstance().stableFieldId(collection.id, column));
    return result(details, collection.id);
}

Reply renameCollection(const QSqlDatabase &db, const Collection &collection, const QJsonObject &args)
{
    const QString name = args.value("name").toString().trimmed();
    if (name.isEmpty() || name.size() > 200)
        return error("invalid_input", "Supply a collection name between 1 and 200 characters.");
    QSqlQuery query(db);
    query.prepare("UPDATE collections SET name=? WHERE _id=?");
    query.addBindValue(name);
    query.addBindValue(collection.id);
    if (!query.exec())
        return error("storage_error", "Could not rename the collection.");
    SchemaViews::sync(db);
    return result(describe(readCollection(db, collection.id)), collection.id, true);
}

Reply deleteCollection(const Collection &collection)
{
    const auto failure = BackupManager::recoveryPoint("before-api-collection-delete");
    if (!failure.isEmpty()) return error("backup_failed",failure);
    auto &meta = MetadataEngine::getInstance();
    emit meta.finishingReadsForSchemaChange();
    auto db = DatabaseManager::getInstance().getDatabase();
    Transaction transaction(db);
    if (!transaction.started()) return error("storage_error",db.lastError().text());
    QSqlQuery query(db);
    if (!query.exec("DROP TABLE " + collection.table) || !query.exec("DROP TABLE " + collection.metadata))
        return error("drop_failed", "Collection retained. " + query.lastError().text());
    if (!query.exec(QString("DELETE FROM alarms WHERE collection_id=%1").arg(collection.id)) ||
        !query.exec(QString("DELETE FROM collections WHERE _id=%1").arg(collection.id)) ||
        query.numRowsAffected() != 1)
        return error("storage_error","Collection retained. " + query.lastError().text());
    if (!SchemaViews::sync(db) || !transaction.commit())
        return error("storage_error","Could not finalize collection deletion. " + db.lastError().text());
    if (meta.getCurrentCollectionId() == collection.id)
        meta.setCurrentCollectionId(meta.getAllCollections().value(0).toInt());
    return result({{"deleted_collection_id", collection.id}}, 0, true);
}

QString replaceProperty(const QString &source, const QString &key, const QString &value)
{
    auto parts = source.split(';', Qt::SkipEmptyParts);
    for (int i = parts.size()-1; i >= 0; --i)
        if (parts.at(i).startsWith(key + ':'))
            parts.removeAt(i);
    if (!value.isEmpty())
        parts.append(key + ':' + value);
    return parts.isEmpty() ? QString() : parts.join(';') + ';';
}

Reply modifyField(const QSqlDatabase &db, const Collection &collection, const QJsonObject &args)
{
    const int fieldId = args.value("field_id").toInt();
    if (!collection.columns.contains(fieldId))
        return error("not_found", "The field does not exist.");
    const QString expectedRevision = args.value("revision").toString();
    if (!expectedRevision.isEmpty() && describe(collection).value("form").toObject().value("revision").toString() != expectedRevision)
        return error("conflict", "The form changed. Read it again before modifying a field.");

    auto &metadata = MetadataEngine::getInstance();
    const int column = collection.columns.value(fieldId);
    const Field type = metadata.getFieldType(column, collection.id);
    QString name = args.contains("name") ? args.value("name").toString().trimmed()
                                         : metadata.getFieldName(column, collection.id);
    if (name.isEmpty() || name.size() > 200)
        return error("invalid_field", "Field name must be between 1 and 200 characters.");

    QString display = metadata.getFieldProperties(MetadataEngine::DisplayProperty, column, collection.id);
    QString edit = metadata.getFieldProperties(MetadataEngine::EditProperty, column, collection.id);
    const QString trigger = metadata.getFieldProperties(MetadataEngine::TriggerProperty, column, collection.id);

    if (args.contains("choices") && type != Field::ComboboxType)
        return error("invalid_field", "Only choice fields have choices.");
    if (args.contains("choices")) {
        QSqlQuery used(db);
        if (!used.exec(QString("SELECT 1 FROM %1 WHERE \"%2\" IS NOT NULL AND \"%2\" NOT IN ('', '-1') LIMIT 1")
                       .arg(collection.table).arg(column)))
            return error("storage_error", "Could not check for saved choices.");
        const bool populated = used.next();
        used.finish();
        if (CascadeChoices::enabled(display)) {
            if (populated)
                return error("conflict", "Replacing this tree would invalidate saved selections. Migrate them first.");
            QJsonArray choices;
            int count = 0;
            if (!buildCascade(args.value("choices").toArray(), choices, 1, count) || choices.isEmpty())
                return error("invalid_field", "Supply a choice tree with up to 300 labels and eight levels.");
            display = CascadeChoices::encode(choices);
        } else {
            QStringList choices;
            for (const auto &item : args.value("choices").toArray()) {
                QString label = item.toString().trimmed();
                if (label.isEmpty())
                    return error("invalid_field", "Pick list choices must be nonempty text.");
                choices.append(label.replace(",", "\\comma").replace(":", "\\colon").replace(";", "\\semicolon")
                                     .replace("\"", "\\doublequote").replace("'", "\\singlequote"));
            }
            if (choices.isEmpty() || choices.size() > 200)
                return error("invalid_field", "A pick list needs one to 200 choices.");
            const auto old = MetadataPropertiesParser(display).getValue("items").split(',', Qt::SkipEmptyParts);
            if (populated && choices.mid(0, old.size()) != old)
                return error("conflict", "Existing selections use choice indexes. Only append options until data is migrated.");
            display = replaceProperty(display, "items", choices.join(','));
        }
    }

    if (args.contains("strict") || args.contains("required")) {
        const bool strictVal = args.contains("strict") ? args.value("strict").toBool()
                                                       : FormWidgetValidator::isStrict(edit);
        const bool requiredVal = args.contains("required") ? args.value("required").toBool()
                                                           : (MetadataPropertiesParser(edit).getValue("noEmpty") == "1");
        edit = replaceProperty(edit, "strict", strictVal ? "1" : "");
        edit = replaceProperty(edit, "noEmpty", requiredVal ? "1" : "");
    }

    if (args.contains("indexed")) {
        if (!args.value("indexed").isBool() || (args.value("indexed").toBool() && collection.masked.contains(column)))
            return error("invalid_field","Choose an unmasked field to index.");
        edit = replaceProperty(edit,"indexed",args.value("indexed").toBool() ? "1" : "");
    }
    if (!metadata.modifyField(column, name, display, edit, trigger, collection.id))
        return error("storage_error","Could not update field or index.");
    return result(describe(readCollection(db, collection.id)), collection.id);
}

Reply deleteField(const QSqlDatabase &db, const Collection &collection, const QJsonObject &args)
{
    const int fieldId = args.value("field_id").toInt();
    if (!collection.columns.contains(fieldId))
        return error("not_found", "The field does not exist.");
    const QString expectedRevision = args.value("revision").toString();
    if (!expectedRevision.isEmpty() && describe(collection).value("form").toObject().value("revision").toString() != expectedRevision)
        return error("conflict", "The form changed. Read it again before deleting a field.");

    const int column = collection.columns.value(fieldId);
    if (!MetadataEngine::getInstance().deleteField(column, collection.id))
        return error("storage_error", "Could not remove the field.");
    auto details = describe(readCollection(db, collection.id));
    details.insert("deleted_field_id", fieldId);
    return result(details, collection.id);
}

Reply changeForm(QSqlDatabase db, const Collection &collection, const QJsonObject &args, bool apply)
{
    const auto items = args.value("placements").toArray();
    if (args.value("version").toInt() != 1 || items.size() != collection.columns.size())
        return error("invalid_layout", "Supply a version 1 layout with one placement per field.");

    QVector<QRect> placed;
    QMap<int, QRect> updates;
    for (const auto &item : items) {
        const auto json = item.toObject();
        const int field = json.value("field_id").toInt();
        QRect rect;
        if (!collection.columns.contains(field) || updates.contains(field)
                || !readPosition(json, rect) || overlaps(placed, rect))
            return error("invalid_layout", "Each field must appear once with a valid, non-overlapping placement.");
        placed.append(rect);
        updates.insert(field, rect);
    }
    if (!apply)
        return result({{"version", 1}, {"placements", items}, {"valid", true}});
    Transaction transaction(db);
    if (!transaction.started())
        return error("storage_error", "Could not start saving the form.");
    const auto current = describe(collection).value("form").toObject();
    const QString expectedRevision = args.value("revision").toString();
    if (!expectedRevision.isEmpty() && current.value("revision").toString() != expectedRevision)
        return error("conflict", "The form changed. Read it again before applying a layout.");

    QSqlQuery query(db);
    query.prepare(QString("UPDATE %1 SET value=? WHERE key=?").arg(collection.metadata));
    for (auto it = updates.cbegin(); it != updates.cend(); ++it) {
        const auto rect = it.value();
        const QString prefix = QString("col%1_").arg(collection.columns.value(it.key()));
        for (bool coordinates : {true, false}) {
            query.bindValue(0, coordinates ? QString("%1;%2").arg(rect.x()).arg(rect.y())
                                           : QString("%1;%2").arg(rect.width()).arg(rect.height()));
            query.bindValue(1, prefix + (coordinates ? "pos" : "size"));
            if (!query.exec() || query.numRowsAffected() != 1)
                return error("storage_error", "Could not save the form placement.");
        }
    }
    if (!transaction.commit())
        return error("storage_error", "Could not save the form.");
    return result(describe(collection).value("form").toObject(), collection.id);
}

QJsonObject readRecord(const Collection &collection, const QSqlQuery &row, bool live = false)
{
    QJsonObject values;
    for (auto it = collection.columns.cbegin(); it != collection.columns.cend(); ++it)
        values.insert(QString::number(it.key()), row.isNull(it.value()) ? QJsonValue(QJsonValue::Null)
                                                                         : QJsonValue::fromVariant(row.value(it.value())));
    const auto token = revision(values);
    if (live && collection.hasRelations) {
        const auto derived = WorkspaceApi::derivedValues(collection.id,row.value(0).toInt());
        for (auto it = derived.cbegin(); it != derived.cend(); ++it)
            values.insert(QString::number(collection.columns.key(it.key())),QJsonValue::fromVariant(it.value()));
    }
    for (int col : collection.masked)
        values.insert(QString::number(collection.columns.key(col)), QJsonValue::Null);
    return {{"id", row.value(0).toInt()}, {"values", values}, {"revision", token}};
}

// Preserve the original record shape unless a caller requests a projection.
Reply project(const Collection &collection, const QJsonObject &args, QJsonObject page, bool single=false)
{
    if (!args.contains("fields") && !args.contains("format") && !args.contains("include_revision")
        && !args.contains("max_text_length") && !args.contains("max_bytes")) return result(page);
    const bool compact = args.value("format")=="compact";
    const bool revisions = args.value("include_revision").toBool(true);
    const auto maxChars = args.value("max_text_length").toInt(-1);
    const int budget = args.value("max_bytes").toInt(INT_MAX);
    auto &meta = MetadataEngine::getInstance();
    struct Column { QString key, name; QMap<QString,QString> labels; bool multi; };
    QList<Column> fields;
    QJsonArray columns{"id"};
    QSet<QString> selected;
    auto requested = args.value("fields").toArray();
    if (!args.contains("fields"))
        for (int id : collection.columns.keys()) requested.append(id);
    for (const auto &key : requested) {
        int id = key.toInt();
        if (key.isString()) {
            for (auto it=collection.columns.cbegin(); it!=collection.columns.cend(); ++it)
                if (!meta.getFieldName(it.value(),collection.id).compare(key.toString(),Qt::CaseInsensitive)) {
                    if (id) return error("invalid_field","Ambiguous field name. Use a field ID.");
                    id=it.key();
                }
        }
        if (!collection.columns.contains(id)) return error("invalid_field","Unknown projected field.");
        const int col = collection.columns.value(id);
        const auto name = meta.getFieldName(col,collection.id);
        if (selected.contains(name)) return error("invalid_field","Duplicate projected field.");
        const auto display = meta.getFieldProperties(MetadataEngine::DisplayProperty,col,collection.id);
        fields.append(Column{QString::number(id),name, CascadeChoices::labels(display),
                             MetadataPropertiesParser(display).getValue("multiSelect")=="1"});
        selected.insert(name);
        columns.append(name);
    }
    if (revisions) columns.append("revision");
    const auto source = single ? QJsonArray{page} : page.take("records").toArray();
    if (single) page = {};
    if (compact) page.insert("columns",columns);
    QJsonArray output;
    // Budget trimming only removes a suffix, so one position covers every retained prefix.
    qsizetype firstShortened = -1;
    int last = 0;
    qint64 used = 0;
    for (const auto &item : source) {
        const auto row = item.toObject();
        const auto values = row.value("values").toObject();
        QJsonArray cells{row.value("id")};
        QJsonObject named;
        bool shortened = false;
        for (const auto &field : fields) {
            auto value = values.value(field.key);
            if (!field.labels.isEmpty() && !value.isNull()) {
                const auto raw = value.toVariant().toString();
                if (field.multi) {
                    QJsonArray labels;
                    for (const auto &part : raw.split(',',Qt::SkipEmptyParts))
                        labels.append(field.labels.value(part,part));
                    value = labels;
                } else value = field.labels.value(raw,raw);
            } else if (value.isString() && maxChars>=0 && value.toString().size()>maxChars) {
                const auto chars = value.toString().toUcs4();
                if (chars.size()>maxChars) {
                    value = QString::fromUcs4(chars.constData(),maxChars);
                    shortened = true;
                }
            }
            if (compact) cells.append(value);
            else named.insert(field.name,value);
        }
        QJsonObject record{{"id",row.value("id")},{"values",named}};
        if (revisions) {
            cells.append(row.value("revision"));
            record.insert("revision",row.value("revision"));
        }
        const QJsonValue entry = compact ? QJsonValue(cells) : QJsonValue(record);
        if (budget!=INT_MAX) {
            used += QJsonDocument(QJsonArray{entry}).toJson(QJsonDocument::Compact).size()-1;
            if (used>budget) break;
        }
        if (shortened && firstShortened < 0) firstShortened = output.size();
        output.append(entry);
        last=row.value("id").toInt();
    }
    while (!output.isEmpty() || source.isEmpty()) {
        if (firstShortened >= 0 && firstShortened < output.size()) page.insert("text_truncated",true);
        else page.remove("text_truncated");
        if (single && !compact) {
            const auto record=output.first().toObject();
            for (auto it=record.begin(); it!=record.end(); ++it) page.insert(it.key(),it.value());
        } else page.insert(compact ? "rows" : "records",output);
        if (output.size()<source.size()) page.insert("next_after_id",last);
        if (budget==INT_MAX || QJsonDocument(page).toJson(QJsonDocument::Compact).size()<=budget)
            return result(page);
        if (output.size()<=1) break;
        output.removeLast();
        last=source.at(output.size()-1).toObject().value("id").toInt();
    }
    return error("response_too_large","Increase max_bytes or request fewer fields or shorter text.");
}

Reply records(const QSqlDatabase &db, const Collection &collection, const QJsonObject &args)
{
    const int offset = qMax(0, args.value("offset").toInt());
    const int limit = qBound(1, args.value("limit").toInt(50), 100);
    QString where, order = "_id";
    int sort = 0;
    bool descending = false;
    if (args.contains("view")) {
        const auto view = CollectionPreferences::load(collection.id, "search", args.value("view").toString());
        if (!view.value("query").isString())
            return error("not_found", "Choose a view from list_saved_views.");
        const auto filter = StandardModel::searchFilter(collection.id, view.value("query").toString(),
                                                        view.value("literal").toBool(),args.value("accent_insensitive").toBool());
        if (!filter.isEmpty())
            where = " WHERE (" + filter + ")";
        sort = view.value("sort").toInt(0);
        if (sort > 0) {
            if (!collection.columns.values().contains(sort) || collection.masked.contains(sort))
                return error("invalid_view", "The saved sort field no longer exists.");
            order = QString("\"%1\"").arg(sort);
        }
        descending = view.value("descending").toBool();
        order += descending ? " DESC" : " ASC";
        if (sort > 0)
            order += ", _id";
    }
    QVariantList binds;
    if (args.contains("after_id")) {
        const int after = args.value("after_id").toInt(-1);
        if (after<0 || offset) return error("invalid_input","Use after_id without an offset.");
        if (after) {
            QString predicate = descending ? "_id < ?" : "_id > ?";
            if (sort) {
                const auto col = QString("\"%1\"").arg(sort);
                QSqlQuery anchor(db);
                anchor.prepare("SELECT "+col+" FROM "+collection.table+" WHERE _id=?");
                anchor.addBindValue(after);
                if (!anchor.exec() || !anchor.next()) return error("conflict","Cursor row removed. Restart pagination.");
                if (anchor.isNull(0)) {
                    predicate = col+" IS NULL AND _id > ?";
                    if (!descending) predicate += " OR "+col+" IS NOT NULL";
                } else if (descending) {
                    predicate = col+" < ? OR "+col+" IS NULL OR ("+col+" = ? AND _id > ?)";
                    binds << anchor.value(0) << anchor.value(0);
                } else {
                    predicate = "("+col+",_id) > (?,?)";
                    binds << anchor.value(0);
                }
            }
            binds << after;
            where += (where.isEmpty() ? " WHERE (" : " AND (") + predicate + ")";
        }
    }
    QSqlQuery rows(db);
    rows.prepare(QString("SELECT * FROM %1%2 ORDER BY %3 LIMIT ? OFFSET ?").arg(collection.table, where, order));
    for (const auto &bind : binds) rows.addBindValue(bind);
    rows.addBindValue(limit);
    rows.addBindValue(offset);
    if (!rows.exec())
        return error("storage_error", "Could not read the records.");
    QJsonArray records;
    while (rows.next())
        records.append(readRecord(collection, rows, true));
    QJsonObject page{{"records", records}, {"offset", offset}, {"limit", limit}};
    if (records.size() == limit)
        page.insert("next_after_id", records.last().toObject().value("id"));
    return project(collection,args,page);
}

// Read schema metadata once per operation, including for a thousand-row import.
struct WriteField {
    Field type;
    QString name, edit, display, formula, defaultValue;
    bool autoIncrement;
    bool autoUuid;
};
using WriteFields = QMap<int, WriteField>;

WriteFields writeFields(const Collection &collection)
{
    WriteFields fields;
    auto &meta = MetadataEngine::getInstance();
    for (auto it = collection.columns.cbegin(); it != collection.columns.cend(); ++it) {
        const auto col = it.value();
        const auto edit = meta.getFieldProperties(MetadataEngine::EditProperty, col, collection.id);
        const auto display = meta.getFieldProperties(MetadataEngine::DisplayProperty, col, collection.id);
        MetadataPropertiesParser rules(edit), properties(display);
        QString formula, def = rules.getValue("defaultValue");
        if (properties.getValue("calc") == "1")
            formula = properties.getValue("formula");
        for (auto *text : {&def, &formula})
            text->replace("\\colon", ":").replace("\\semicolon", ";");
        fields.insert(it.key(), {meta.getFieldType(col, collection.id), meta.getFieldName(col, collection.id),
                                 edit, display, formula, def, rules.getValue("autoInc") == "1",
                                 rules.getValue("autoUuid") == "1" || properties.getValue("uuid") == "1"});
    }
    return fields;
}

bool recalculate(QSqlDatabase db, const Collection &collection, const WriteFields &fields, QSqlQuery &row, QMap<int, QVariant> *preview = nullptr)
{
    QHash<QString, QVariant> values;
    QMap<int, WriteField> lookups, rollups, calculations;
    for (auto it = fields.cbegin(); it != fields.cend(); ++it) {
        const auto column = collection.columns.value(it.key());
        if (!collection.masked.contains(column)) values.insert(it->name.trimmed().toLower(), row.value(column));
        MetadataPropertiesParser props(it->display);
        if (props.getValue("lookup") == "1")
            lookups.insert(column, it.value());
        else if (props.getValue("rollup") == "1")
            rollups.insert(column, it.value());
        else if (!it->formula.isEmpty())
            calculations.insert(column, it.value());
    }
    if (lookups.isEmpty() && rollups.isEmpty() && calculations.isEmpty())
        return true;
    const int id = row.value(0).toInt();
    QMap<int, QVariant> currentCols;
    for (auto it = collection.columns.cbegin(); it != collection.columns.cend(); ++it)
        currentCols.insert(it.value(), row.value(it.value()));
    row.finish();
    QStringList assignments;
    QVariantList parameters;

    for (auto it = lookups.cbegin(); it != lookups.cend(); ++it) {
        MetadataPropertiesParser props(it->display);
        const int linkFieldId = props.getValue("lookupLinkField").toInt();
        const int targetCol = qMax(1, props.getValue("lookupTargetCol").toInt());
        QVariant computed;
        if (fields.contains(linkFieldId) && collection.columns.contains(linkFieldId)) {
            const int linkCol = collection.columns.value(linkFieldId);
            const int linkedRecordId = currentCols.value(linkCol).toInt();
            MetadataPropertiesParser linkProps(fields.value(linkFieldId).display);
            const auto target = readCollection(db, linkProps.getValue("linkCollection").toInt());
            if (linkedRecordId > 0 && target.id && !target.masked.contains(targetCol) && target.columns.values().contains(targetCol)) {
                QSqlQuery lq(db);
                lq.prepare(QString("SELECT \"%1\" FROM %2 WHERE _id=?").arg(targetCol).arg(target.table));
                lq.addBindValue(linkedRecordId);
                if (lq.exec() && lq.next())
                    computed = lq.value(0).toString();
            }
        }
        assignments.append(QString("\"%1\"=?").arg(it.key()));
        if (preview) preview->insert(it.key(), computed);
        parameters.append(computed);
        values.insert(it->name.trimmed().toLower(), computed);
    }

    for (auto it = rollups.cbegin(); it != rollups.cend(); ++it) {
        MetadataPropertiesParser props(it->display);
        const auto target = readCollection(db, props.getValue("rollupCollection").toInt());
        const int linkCol = props.getValue("rollupLinkCol").toInt();
        const int targetCol = qMax(1, props.getValue("rollupTargetCol").toInt());
        const QString op = props.getValue("rollupOp").toLower();
        QVariant computed;
        if (target.id && !target.masked.contains(linkCol) && !target.masked.contains(targetCol) && target.columns.values().contains(linkCol)) {
            QSqlQuery rq(db);
            if (op == "count") {
                rq.prepare(QString("SELECT COUNT(*) FROM %1 WHERE CAST(\"%2\" AS INTEGER)=?").arg(target.table).arg(linkCol));
                rq.addBindValue(id);
                if (rq.exec() && rq.next())
                    computed = QString::number(rq.value(0).toLongLong());
            } else if (target.columns.values().contains(targetCol)) {
                rq.prepare(QString("SELECT \"%1\" FROM %2 WHERE CAST(\"%3\" AS INTEGER)=? ORDER BY _id")
                               .arg(targetCol).arg(target.table).arg(linkCol));
                rq.addBindValue(id);
                if (rq.exec()) {
                    QStringList texts;
                    QList<double> nums;
                    while (rq.next()) {
                        const QString s = rq.value(0).toString().trimmed();
                        if (!s.isEmpty()) texts.append(s);
                        bool ok = false;
                        const double d = s.toDouble(&ok);
                        if (ok && std::isfinite(d)) nums.append(d);
                    }
                    if (op == "join") {
                        computed = texts.join(", ");
                    } else if (!nums.isEmpty()) {
                        double acc = nums.first();
                        if (op == "sum" || op == "avg") {
                            acc = 0.0;
                            for (double d : nums) acc += d;
                            if (op == "avg") acc /= nums.size();
                        } else if (op == "min") {
                            for (double d : nums) acc = qMin(acc, d);
                        } else if (op == "max") {
                            for (double d : nums) acc = qMax(acc, d);
                        }
                        computed = QString::number(acc, 'g', 12);
                    }
                }
            }
        }
        assignments.append(QString("\"%1\"=?").arg(it.key()));
        if (preview) preview->insert(it.key(), computed);
        parameters.append(computed);
        values.insert(it->name.trimmed().toLower(), computed);
    }

    for (auto it = calculations.cbegin(); it != calculations.cend(); ++it) {
        const auto computed = FormulaEvaluator::evaluate(it->formula, values);
        assignments.append(QString("\"%1\"=?").arg(it.key()));
        if (preview) preview->insert(it.key(), computed);
        parameters.append(computed);
        values.insert(it->name.trimmed().toLower(), computed);
    }
    if (preview) return true;
    QSqlQuery update(db);
    update.prepare(QString("UPDATE %1 SET %2 WHERE _id=?").arg(collection.table, assignments.join(',')));
    for (const auto &parameter : parameters)
        update.addBindValue(parameter);
    update.addBindValue(id);
    return update.exec() && row.exec() && row.next();
}

Reply writeRow(QSqlDatabase db, const Collection &collection, const WriteFields &fields,
               const QJsonObject &args, bool update,
               QJsonObject *previous = nullptr, AutoNumbers *batchNumbers = nullptr)
{
    const int id = args.value("record_id").toInt();
    if (!args.value("values").isObject())
        return error("invalid_input", "Provide a values object keyed by field ID.");
    const auto values = args.value("values").toObject();
    if (values.isEmpty() && update)
        return error("invalid_input", "Provide at least one value to update.");

    QStringList columns, assignments, placeholders;
    QVariantList parameters;
    for (auto it = values.begin(); it != values.end(); ++it) {
        const int field = it.key().toInt();
        if (!collection.columns.contains(field) || QString::number(field) != it.key() ||
                it->isObject() || it->isArray())
            return error("invalid_field", "The values object contains an unknown field or unsupported value.");
    }
    const auto timestamp = QDateTime::currentDateTime().toString(Qt::ISODateWithMs);
    for (auto it = collection.columns.cbegin(); it != collection.columns.cend(); ++it) {
        const int column = it.value();
        const auto &field = fields.constFind(it.key()).value();
        const auto type = field.type;
        const auto key = QString::number(it.key());
        bool supplied = values.contains(key);
        const bool generated = type == Field::ModDateType || (type == Field::CreationDateType && !update);
        const bool protectedField = type == Field::CreationDateType || type == Field::ModDateType ||
                type == Field::ImageType || type == Field::FilesType;
        if (supplied && protectedField)
            return error("read_only_field", "The API cannot write timestamps or attachments directly.");
        if (!supplied && !generated && update)
            continue;

        QVariant value;
        if (generated) {
            value = timestamp;
        } else {
            const auto &edit = field.edit;
            const auto &display = field.display;
            MetadataPropertiesParser properties(display);
            if (type == Field::TextType && (properties.getValue("calc") == "1"
                    || properties.getValue("section") == "1"
                    || properties.getValue("lookup") == "1"
                    || properties.getValue("rollup") == "1"
                    || properties.getValue("button") == "1")) {
                if (supplied)
                    return error("read_only_field", "Skip calculated, lookup, rollup, button, and section fields.");
                continue;
            }
            value = values.value(key).toVariant();
            if (supplied && field.autoIncrement && batchNumbers) batchNumbers->invalidate(it.key());
            // ID-only MCP writes can resolve labels here without a schema round trip.
            if (type == Field::ComboboxType && args.value("resolve_choice_labels").toBool()
                && values.value(key).isString() && !value.toString().isEmpty()) {
                const auto labels = CascadeChoices::labels(display);
                const bool cascade = CascadeChoices::enabled(display);
                const auto parts = properties.getValue("multiSelect") == "1"
                    ? value.toString().split(',') : QStringList{value.toString()};
                QStringList resolved;
                for (auto part : parts) {
                    part = part.trimmed();
                    if (cascade) part.replace(" > ", " › ");
                    QString match;
                    for (auto i = labels.cbegin(); i != labels.cend(); ++i) {
                        if (i.value().compare(part, cascade ? Qt::CaseSensitive : Qt::CaseInsensitive)) continue;
                        if (!match.isEmpty()) return error("invalid_value","Ambiguous choice. Use a numeric index.");
                        match = i.key();
                    }
                    if (match.isEmpty() && labels.contains(part)) match = part;
                    if (match.isEmpty()) return error("invalid_value",QString("Field %1 received %2. Expected one of %3 (%4 choices).")
                        .arg(field.name,part.left(80),QStringList(labels.values().mid(0,12)).join(", ").left(400),
                             QString::number(labels.size())));
                    if (!resolved.contains(match)) resolved.append(match);
                }
                value = resolved.join(',');
            }
            if (!update && !supplied && !protectedField && field.autoUuid) {
                supplied = true;
                value = QUuid::createUuid().toString(QUuid::WithoutBraces);
            } else if (!update && !supplied && !protectedField && (field.autoIncrement || !field.defaultValue.isEmpty())) {
                supplied = true;
                value = field.defaultValue;
                if (field.autoIncrement) {
                    const bool numeric = type == Field::NumericType;
                    AutoNumbers local;
                    value = (batchNumbers ? batchNumbers : &local)->next(db, collection.table,
                        collection.metadata, column, it.key(), numeric, field.defaultValue);
                    if (!value.isValid()) return error("storage_error", "Cannot allocate autonumber.");
                }
            }
            if (type == Field::TextType && properties.getValue("link") == "1" && !value.toString().isEmpty()) {
                const auto target = readCollection(db, properties.getValue("linkCollection").toInt());
                QSqlQuery exists(db);
                exists.prepare(QString("SELECT _id FROM %1 WHERE _id=?").arg(target.table));
                exists.addBindValue(value.toInt());
                if (!target.id || !exists.exec() || !exists.next())
                    return error("invalid_value", "The linked record does not exist.");
            }
            // The desktop widgets constrain these inputs even without a strict rule.
            const bool constrained = type == Field::ComboboxType || type == Field::ProgressType ||
                                     type == Field::CheckboxType || type == Field::DateType;
            const auto rules = constrained ? edit + ";strict:1;" : edit;
            QString reason = FormWidgetValidator::strictError(type, value, rules, display);
            if (reason.isEmpty() && value.toString().trimmed().isEmpty() &&
                    MetadataPropertiesParser(edit).getValue("noEmpty") == "1")
                reason = "Enter a value.";
            if (!reason.isEmpty())
                return error("invalid_value", field.name + " — " + reason);
        }
        if (!supplied && !generated)
            continue;
        const auto identifier = QString("\"%1\"").arg(column);
        columns.append(identifier);
        assignments.append(identifier + "=?");
        placeholders.append("?");
        parameters.append(value);
    }

    const auto select = QString("SELECT * FROM %1 WHERE _id=?").arg(collection.table);
    QSqlQuery query(db);
    if (update) {
        query.prepare(select);
        query.addBindValue(id);
        if (!query.exec() || !query.next())
            return error("not_found", "The record does not exist.");
        const auto current = readRecord(collection, query);
        if (previous)
            *previous = current;
        const QString expectedRevision = args.value("revision").toString();
        if (!expectedRevision.isEmpty() && current.value("revision").toString() != expectedRevision)
            return error("conflict", "The record changed. Read it again before updating.");
        query.finish();
    }
    const QString sql = update ? QString("UPDATE %1 SET %2 WHERE _id=?").arg(collection.table, assignments.join(','))
                        : columns.isEmpty() ? QString("INSERT INTO %1 DEFAULT VALUES").arg(collection.table)
                        : QString("INSERT INTO %1 (%2) VALUES (%3)").arg(collection.table, columns.join(','), placeholders.join(','));
    query.prepare(sql);
    for (const auto &parameter : parameters)
        query.addBindValue(parameter);
    if (update)
        query.addBindValue(id);
    if (!query.exec())
        return error("storage_error", "Could not save the record.");
    const int savedId = update ? id : query.lastInsertId().toInt();
    query.prepare(select);
    query.addBindValue(savedId);
    if (!query.exec() || !query.next())
        return error("storage_error", "Could not read the saved record.");
    if (!recalculate(db, collection, fields, query))
        return error("storage_error", "Could not save calculated fields.");
    const auto saved = readRecord(collection, query);
    query.finish();
    return result(saved, collection.id);
}

Reply writeRecord(QSqlDatabase db, const Collection &collection, const QJsonObject &args, bool update)
{
    Transaction transaction(db);
    if (!transaction.started())
        return error("storage_error", "Could not start saving the record.");
    const auto reply = writeRow(db, collection, writeFields(collection), args, update);
    if (reply.body.contains("error"))
        return reply;
    if (!transaction.commit())
        return error("storage_error", "Could not commit the record.");
    return reply;
}

// Preview runs the same validation and SQL as apply, then rolls back. Bind the
// plan to the workspace, field definitions, input rows and matched revisions.
Reply batchRecords(QSqlDatabase db, const Collection &collection, QJsonObject args, bool apply, bool singleUsePreview)
{
    const auto rows = args.value("rows").toArray();
    const auto token = args.take("preview_token").toString();
    const int key = args.value("match_field_id").toInt();
    if (rows.isEmpty() || rows.size() > 1000 || (apply && token.isEmpty()))
        return error("invalid_input", "Provide 1–1000 rows and preview before applying.");
    if (args.contains("match_field_id") && !collection.columns.contains(key))
        return error("invalid_field", "Choose a valid match field.");
    Transaction transaction(db);
    if (!transaction.started())
        return error("storage_error", "Could not start a batch.");
    const auto schema = describe(collection);
    if (args.contains("target") && args.value("target") != schema.value("target"))
        return error("conflict", "The workspace or schema changed. Read the collection again.");

    const auto fields = writeFields(collection);
    QJsonArray changes, sample, ids, generated;
    AutoNumbers numbers;
    QElapsedTimer clock;
    clock.start();
    const bool timing = qEnvironmentVariableIsSet("ROWSEED_BATCH_TIMING");
    if (timing) {
        qInfo() << "batch start ms" << QDateTime::currentMSecsSinceEpoch();
        QSqlQuery setting(db);
        for (const QString key : {"journal_mode","synchronous","cache_size"})
            if (setting.exec("PRAGMA " + key) && setting.next()) qInfo() << key << setting.value(0);
    }
    QSet<int> touched;
    int inserts = 0;
    for (int i = 0; i < rows.size(); ++i) {
        auto row = rows.at(i).toObject();
        const auto values = row.value("values").toObject();
        const auto fail = [i](const QString &reason) {
            return error("invalid_row", QString("Row %1: %2").arg(i+1).arg(reason));
        };
        int id = row.value("record_id").toInt();
        if (values.isEmpty() || (row.contains("record_id") && (id <= 0 || key)))
            return fail("Supply values and either a valid record ID or a match field.");
        if (key) {
            const auto value = values.value(QString::number(key)).toVariant();
            if (value.toString().trimmed().isEmpty())
                return fail("The match field cannot be blank.");
            QSqlQuery match(db);
            match.prepare(QString("SELECT _id FROM %1 WHERE \"%2\"=? LIMIT 2")
                          .arg(collection.table).arg(collection.columns.value(key)));
            match.addBindValue(value);
            if (!match.exec())
                return fail("Cannot look up the match field.");
            if (match.next()) {
                id = match.value(0).toInt();
                if (match.next())
                    return fail("More than one existing record matches this key.");
                row.insert("record_id", id);
            } else if (args.value("update_only").toBool()) {
                return fail("No matching record exists.");
            }
        }
        if (!id && (args.value("update_only").toBool() || row.contains("revision")))
            return fail("An existing record is required.");
        if (id && touched.contains(id))
            return fail("The same record or key appears twice.");
        QJsonObject previous;
        auto reply = writeRow(db, collection, fields, row, id > 0, &previous, &numbers);
        if (reply.body.contains("error"))
            return fail(reply.body.value("error").toObject().value("message").toString());
        const auto saved = reply.body.value("result").toObject();
        const auto savedId = saved.value("id").toInt();
        if (!id)
            ++inserts;
        touched.insert(savedId);
        ids.append(savedId);
        // Re-evaluate matches inside the transaction. Only existing rows have stable IDs.
        if (id) changes.append(QJsonArray{"update",savedId,previous.value("revision")});
        else {
            // Only the socket can authenticate and consume a staged plan. Retain
            // the old ID binding for callers using a standalone fingerprint.
            changes.append(singleUsePreview ? QJsonValue("insert") : QJsonValue(savedId));
            if (apply) {
                QJsonObject valuesGenerated;
                for (auto f=fields.cbegin(); f!=fields.cend(); ++f) {
                    const auto key = QString::number(f.key());
                    if (f->autoIncrement && !values.contains(key))
                        valuesGenerated.insert(key,saved.value("values").toObject().value(key));
                }
                if (!valuesGenerated.isEmpty())
                    generated.append(QJsonObject{{"id",savedId},{"values",valuesGenerated}});
            }
        }
        if (i < 5) {
            QJsonObject before;
            const auto oldValues = previous.value("values").toObject();
            for (auto it = values.begin(); it != values.end(); ++it)
                before.insert(it.key(), oldValues.value(it.key()));
            auto visible = values;
            for (int col : collection.masked) visible.remove(QString::number(collection.columns.key(col)));
            sample.append(QJsonObject{{"row", i+1}, {"action", id ? "update" : "insert"},
                                      {"record_id", id ? QJsonValue(savedId) : QJsonValue(QJsonValue::Null)}, {"before", before}, {"values", visible}});
        }
    }
    const auto expected = revision(QJsonArray{schema.value("target"), args, changes});
    if (timing) qInfo() << (apply ? "apply" : "preview") << "rows" << rows.size()
                        << "validation and SQL us" << clock.nsecsElapsed()/1000;
    QJsonObject summary{{"applied", apply}, {"inserts", inserts}, {"updates", int(rows.size()) - inserts}};
    if (!apply) {
        for (const auto &field : fields)
            if (field.autoIncrement && inserts) summary.insert("autonumbers_assigned_on_commit",true);
        summary.insert("preview_token", expected);
        summary.insert("sample", sample);
        return result(summary);
    }
    if (token != expected)
        return error("conflict", "Input or matching records changed since preview. Preview again.");
    clock.restart();
    if (!transaction.commit())
        return error("storage_error", "Could not commit the batch.");
    if (timing) qInfo() << "commit us" << clock.nsecsElapsed()/1000;
    if (!generated.isEmpty()) summary.insert("generated_values",generated);
    summary.insert("record_ids", ids);
    return result(summary, collection.id);
}

Reply deleteRecord(QSqlDatabase db, const Collection &collection, const QJsonObject &args)
{
    const int id = args.value("record_id").toInt();
    if (id <= 0)
        return error("invalid_input", "Provide a valid record_id.");
    QSqlQuery query(db);
    Transaction transaction(db);
    if (!transaction.started())
        return error("storage_error", "Could not start deletion.");
    if (args.contains("revision")) {
        query.prepare(QString("SELECT * FROM %1 WHERE _id=?").arg(collection.table));
        query.addBindValue(id);
        if (!query.exec() || !query.next() || readRecord(collection, query).value("revision") != args.value("revision"))
            return error("conflict", "The record changed or was deleted.");
        query.finish();
    }
    query.prepare(QString("SELECT 1 FROM %1 WHERE _id=?").arg(collection.table));
    query.addBindValue(id);
    if (!query.exec() || !query.next())
        return error("not_found", "The record does not exist.");
    query.finish();
    if (!DatabaseManager::getInstance().moveToTrash(collection.id, id) || !transaction.commit())
        return error("storage_error", "Could not move the record to Trash.");
    return result({{"deleted_record_id", id}}, collection.id);
}

Reply searchRecords(const QSqlDatabase &db, const Collection &collection, const QJsonObject &args)
{
    const QString text = args.value("query").toString();
    const int offset = qMax(0, args.value("offset").toInt());
    const int limit = qBound(1, args.value("limit").toInt(50), 200);
    const QString filter = StandardModel::searchFilter(collection.id, text,false,args.value("accent_insensitive").toBool());
    QSqlQuery rows(db);
    QString where = filter.isEmpty() ? QString() : QString(" WHERE (%1)").arg(filter);
    const int after = args.value("after_id").toInt(-1);
    if (args.contains("after_id")) {
        if (after < 0 || offset) return error("invalid_input","Use after_id without an offset.");
        where += where.isEmpty() ? " WHERE _id>?" : " AND _id>?";
    }
    rows.prepare(QString("SELECT * FROM %1%2 ORDER BY _id LIMIT ? OFFSET ?").arg(collection.table, where));
    if (after >= 0) rows.addBindValue(after);
    rows.addBindValue(limit);
    rows.addBindValue(offset);
    if (!rows.exec())
        return error("storage_error", "Could not search the records.");
    QJsonArray items;
    while (rows.next())
        items.append(readRecord(collection, rows, true));
    QJsonObject page{{"records", items}, {"offset", offset}, {"limit", limit}, {"query", text}};
    if (items.size() == limit) page.insert("next_after_id",items.last().toObject().value("id"));
    return project(collection,args,page);
}

Reply attachFiles(QSqlDatabase db, const Collection &collection, const QJsonObject &args)
{
    const int recordId = args.value("record_id").toInt();
    const int fieldId = args.value("field_id").toInt();
    const auto paths = args.value("paths").toArray();
    const bool replace = args.value("replace").toBool(false);
    if (recordId <= 0 || !collection.columns.contains(fieldId) || paths.isEmpty())
        return error("invalid_input", "Provide record_id, field_id, and one or more local file paths.");

    auto &metadata = MetadataEngine::getInstance();
    const int column = collection.columns.value(fieldId);
    const Field type = metadata.getFieldType(column, collection.id);
    if (type != Field::ImageType && type != Field::FilesType)
        return error("invalid_field", "Target field must be an image, gallery, files, audio, or video field.");
    if (type == Field::ImageType && paths.size() > 1)
        return error("invalid_input", "Single image fields accept one file path.");

    QStringList copies;
    auto cleanup = qScopeGuard([&] {
        for (const auto &path : copies)
            if (!QFile::remove(path))
                qWarning("Could not remove staged Rowseed attachment.");
    });
    Transaction transaction(db);
    if (!transaction.started())
        return error("storage_error", "Could not start an attachment transaction.");
    QSqlQuery query(db);
    const auto select = QString("SELECT * FROM %1 WHERE _id=?").arg(collection.table);
    query.prepare(select);
    query.addBindValue(recordId);
    if (!query.exec() || !query.next())
        return error("not_found", "The record does not exist.");
    if (args.contains("revision") && readRecord(collection, query).value("revision") != args.value("revision"))
        return error("conflict", "The record changed. Read it again before attaching files.");
    const QString existing = query.value(column).toString();
    query.finish();

    FileManager files;
    const QString destDir = files.getFilesDirectory();
    if (type == Field::ImageType && existing.toInt() && !replace)
        return error("conflict", "Set replace=true to replace an existing image.");
    QStringList addedIds;
    for (const auto &entry : paths) {
        const QFileInfo info(entry.toString());
        if (!info.isAbsolute() || !info.isFile())
            return error("not_found", "File not found: " + entry.toString());
        if (type == Field::ImageType && !QImageReader(info.absoluteFilePath()).canRead())
            return error("invalid_input", "Choose a readable image.");
        QString hashName = QUuid::createUuid().toString(QUuid::Id128);
        if (!info.suffix().isEmpty())
            hashName += "." + info.suffix();
        const QString destPath = destDir + hashName;
        if (!QFile::copy(info.absoluteFilePath(), destPath))
            return error("storage_error", "Could not copy file: " + info.fileName());
        copies.append(destPath);
        query.prepare("INSERT INTO files (name, hash_name, date_added, original_dir_path) VALUES (?,?,?,?)");
        query.addBindValue(info.fileName());
        query.addBindValue(hashName);
        query.addBindValue(QDateTime::currentDateTime());
        query.addBindValue(info.absolutePath());
        if (!query.exec() || query.lastInsertId().toInt() <= 0)
            return error("storage_error", "Could not register the file.");
        addedIds.append(query.lastInsertId().toString());
    }

    QVariant newValue;
    if (type == Field::ImageType) {
        newValue = addedIds.first().toInt();
    } else {
        QStringList combined = replace ? QStringList() : existing.split(',', Qt::SkipEmptyParts);
        combined.append(addedIds);
        newValue = combined.join(',') + ',';
    }

    QStringList setters{QString("\"%1\"=?").arg(column)};
    for (int col : collection.columns)
        if (metadata.getFieldType(col, collection.id) == Field::ModDateType)
            setters.append(QString("\"%1\"=?").arg(col));
    query.prepare(QString("UPDATE %1 SET %2 WHERE _id=?").arg(collection.table, setters.join(',')));
    query.addBindValue(newValue);
    for (int i = 1; i < setters.size(); ++i)
        query.addBindValue(QDateTime::currentDateTime().toString(Qt::ISODateWithMs));
    query.addBindValue(recordId);
    if (!query.exec())
        return error("storage_error", "Could not update the record with attached files.");

    query.prepare(select);
    query.addBindValue(recordId);
    if (!query.exec() || !query.next())
        return error("storage_error", "Could not read the updated record.");
    auto saved = readRecord(collection, query);
    QJsonArray ids;
    for (const auto &idStr : addedIds)
        ids.append(idStr.toInt());
    saved.insert("attached_file_ids", ids);
    query.finish();
    if (!transaction.commit())
        return error("storage_error", "Could not commit attachments.");
    cleanup.dismiss();
    return result(saved, collection.id);
}

Reply exportCsv(const QSqlDatabase &db, const Collection &collection, const QJsonObject &args)
{
    const QString outputPath = args.value("output_path").toString().trimmed();
    if (outputPath.isEmpty() || !QFileInfo(outputPath).isAbsolute())
        return error("invalid_input", "Provide output_path for the CSV file.");
    QFile file(outputPath);
    if (!file.open(QIODevice::WriteOnly | QIODevice::NewOnly | QIODevice::Text))
        return error("storage_error", "Choose a new, writable output path. Existing files are never overwritten.");
    auto cleanup = qScopeGuard([&] { file.remove(); });

    auto csvEscape = [](QString cell) {
        if (cell.contains(',') || cell.contains('"') || cell.contains('\n') || cell.contains('\r')) {
            cell.replace('"', "\"\"");
            return '"' + cell + '"';
        }
        return cell;
    };

    auto &metadata = MetadataEngine::getInstance();
    QTextStream out(&file);
#if QT_VERSION < QT_VERSION_CHECK(6, 0, 0)
    out.setCodec("UTF-8");
#endif
    QStringList headers;
    QList<int> columns;
    for (auto it = collection.columns.cbegin(); it != collection.columns.cend(); ++it) {
        headers.append(csvEscape(metadata.getFieldName(it.value(), collection.id)));
        columns.append(it.value());
    }
    out << headers.join(',') << '\n';

    QSqlQuery rows(db);
    if (!rows.exec(QString("SELECT * FROM %1 ORDER BY _id").arg(collection.table)))
        return error("storage_error", "Could not read records for CSV export.");
    int count = 0;
    while (rows.next()) {
        QStringList line;
        for (int col : columns)
            line.append(collection.masked.contains(col) ? QString() : csvEscape(rows.value(col).toString()));
        out << line.join(',') << '\n';
        ++count;
    }
    out.flush();
    if (rows.lastError().isValid() || out.status() != QTextStream::Ok || !file.flush())
        return error("storage_error", "Could not finish writing the CSV file.");
    cleanup.dismiss();
    return result({{"output_path", QFileInfo(file).absoluteFilePath()}, {"rows_exported", count}});
}

Reply querySql(QSqlDatabase db, const QJsonObject &args)
{
    const QString sql = args.value("sql").toString().trimmed();
    if (sql.isEmpty())
        return error("invalid_input", "Provide a SQL statement.");
    QSqlQuery query(db);
    if (!query.exec(sql))
        return error("sql_error", query.lastError().text());
    if (query.isSelect()) {
        const QSqlRecord rec = query.record();
        QJsonArray columns;
        for (int i = 0; i < rec.count(); ++i)
            columns.append(rec.fieldName(i));
        QJsonArray rows;
        int limit = qBound(1, args.value("limit").toInt(500), 5000);
        while (rows.size() < limit && query.next()) {
            QJsonArray row;
            for (int i = 0; i < rec.count(); ++i)
                row.append(query.isNull(i) ? QJsonValue(QJsonValue::Null)
                                           : QJsonValue::fromVariant(query.value(i)));
            rows.append(row);
        }
        return result({{"columns", columns}, {"rows", rows}});
    }
    return result({{"rows_affected", query.numRowsAffected()}}, 0, true);
}

Reply queryView(QSqlDatabase db, const QJsonObject &args)
{
    const auto name = args.value("view_name").toString();
    if (!QStringList{"rowseed_collections","rowseed_fields","rowseed_schema_docs"}.contains(name)
        && !SchemaViews::collectionViewNames(db).values().contains(name))
        return error("invalid_view","Unknown readable view: " + name);
    const auto schema = db.record(name);
    QStringList cols;
    for (const auto &col : args.value("columns").toArray()) {
        if (!schema.contains(col.toString())) return error("invalid_field","Unknown column: "+col.toString());
        cols << db.driver()->escapeIdentifier(col.toString(),QSqlDriver::FieldName);
    }
    QString sql = "SELECT " + (cols.isEmpty() ? QString("*") : cols.join(',')) + " FROM "
        + db.driver()->escapeIdentifier(name,QSqlDriver::TableName);
    for (const QString key : {"where","order_by"}) {
        const auto clause = args.value(key).toString().trimmed();
        if (clause.isEmpty()) continue;
        if (clause.contains(';') || clause.contains("--") || clause.contains("/*") || clause.contains("*/"))
            return error("invalid_input","Invalid SQL clause.");
        sql += (key == "where" ? " WHERE " : " ORDER BY ") + clause;
    }
    const int limit = args.value("limit").toInt(100), offset = args.value("offset").toInt();
    if (limit < 1 || limit > 1000 || offset < 0) return error("invalid_input","Invalid limit or offset.");
    return querySql(db,{{"sql",sql+QString(" LIMIT %1 OFFSET %2").arg(limit).arg(offset)},{"limit",limit}});
}

Reply saveView(const Collection &collection, const QJsonObject &args, bool nested = false)
{
    const auto name = args.value("name").toString().trimmed();
    const auto view = args.value("view").toObject();
    const int sort = view.value("sort").toInt();
    const auto query = view.value("query").toString();
    const int mode = view.value("mode").toInt(-1);
    const int width = view.value("cardWidth").toInt(-1);
    if ((view.contains("mode") && (mode < 0 || mode > 2))
        || (view.contains("cardWidth") && (width < 140 || width > 480)))
        return error("invalid_view","Expected mode 0–2 and cardWidth 140–480.");
    if (name.isEmpty() || name.size()>200 || !view.value("query").isString()
        || (sort && (!collection.columns.values().contains(sort) || collection.masked.contains(sort)))
        || (query.startsWith("smart:") && StandardModel::searchFilter(collection.id,query)=="0"))
        return error("invalid_view","Check the view name, sort field and filter rules.");
    const bool exists = CollectionPreferences::names(collection.id,"search").contains(name);
    if (args.contains("revision") && (!exists || args.value("revision") != revision(QJsonArray{
            collection.table,name,CollectionPreferences::load(collection.id,"search",name)})))
        return error("conflict","Saved view changed. Read its definition again.");
    if (exists && !args.value("replace").toBool())
        return error("conflict","View already exists. Set replace=true to update it.");
    const bool ok = nested ? CollectionPreferences::saveInTransaction(collection.id,"search",name,view)
                           : CollectionPreferences::save(collection.id,"search",name,view);
    if (!ok) return error("storage_error","Could not save view.");
    return result({{"name",name},{"updated",exists},{"revision",revision(QJsonArray{collection.table,name,view})}},collection.id);
}

Reply collectionSpec(QSqlDatabase db, QJsonObject args, bool apply)
{
    auto &meta = MetadataEngine::getInstance();
    if (apply) emit meta.finishingReadsForSchemaChange();
    Transaction tx(db);
    if (!tx.started()) return error("storage_error","Could not start collection creation.");
    const auto name = args.value("name").toString().trimmed();
    for (const auto &cid : meta.getAllCollections())
        if (!meta.getCollectionName(cid.toInt()).trimmed().compare(name,Qt::CaseInsensitive))
            return error("conflict","A collection with that name already exists. No changes made.");
    QSqlQuery version(db);
    if (!version.exec("PRAGMA schema_version") || !version.next()) return error("storage_error","Cannot read schema.");
    const auto expected = args.take("target");
    QJsonArray dependencies{DatabaseManager::getInstance().getDatabasePath(),version.value(0).toInt(),args};
    version.finish();
    for (const auto &item : args.value("fields").toArray()) {
        for (const QString key : {"link_collection_id","rollup_collection_id"}) {
            const int id = item.toObject().value(key).toInt();
            if (id) dependencies.append(describe(readCollection(db,id)).value("target"));
        }
    }
    const auto target = revision(dependencies);
    if (apply && expected != target) return error("conflict","Workspace or schema changed. Preview again.");
    auto created = createCollection(db,args,true);
    if (created.body.contains("error")) return created;
    const int id = created.body.value("result").toObject().value("id").toInt();
    const auto collection = readCollection(db,id);
    if (!collection.id) return error("storage_error","Could not read new schema.");
    QJsonArray views;
    for (const auto &item : args.value("views").toArray()) {
        const auto saved = saveView(collection,item.toObject(),true);
        if (saved.body.contains("error")) return saved;
        views.append(item.toObject().value("name"));
    }
    const auto fields = writeFields(collection);
    const auto rows = args.value("rows").toArray();
    if (rows.size()>1000) return error("invalid_input","Use at most 1000 seed rows.");
    AutoNumbers numbers;
    int count = 0;
    for (const auto &item : rows) {
        const auto input = item.toObject().value("values").toObject();
        QJsonObject values;
        for (auto it=input.begin(); it!=input.end(); ++it) {
            const int field = collection.columns.key(it.key().toInt());
            if (!field) return error("invalid_field","Unknown seed column.");
            values.insert(QString::number(field),it.value());
        }
        auto saved = writeRow(db,collection,fields,{{"values",values}},false,nullptr,&numbers);
        if (saved.body.contains("error")) return error("invalid_row",QString("Row %1: ").arg(count+1)
            + saved.body.value("error").toObject().value("message").toString());
        ++count;
    }
    QJsonObject summary{{"name",name},{"fields",int(fields.size())},{"views",views},{"inserts",count},{"applied",apply}};
    if (!apply) {
        summary.insert("target",target);
        const auto form = describe(collection).value("form").toObject();
        QJsonArray placements;
        for (const auto &entry : form.value("placements").toArray()) {
            auto placement = entry.toObject();
            placement.insert("column",collection.columns.value(placement.take("field_id").toInt()));
            placements.append(placement);
        }
        summary.insert("form",QJsonObject{{"placements",placements}});
        return result(summary);
    }
    if (!SchemaViews::sync(db)) return error("storage_error","Could not build readable views.");
    if (!tx.commit()) return error("storage_error","Could not save collection.");
    summary.insert("collection_id",id);
    return result(summary,id,true);
}

// Use stable field IDs so reordering fields cannot send a URL into another column.
// Older libraries recorded only the title, favorite and attachment roles.
QJsonObject captureFields(const Collection &collection)
{
    const int id = collection.id;
    const auto roles = CollectionPreferences::load(id, "library", "fields");
    if (!roles.contains("title") || !roles.contains("preview"))
        return {};
    auto &meta = MetadataEngine::getInstance();
    QJsonObject fields;
    for (const QString &key : QStringList{"title", "source", "tags", "notes"}) {
        const auto expected = key == "source" ? Field::URLTextType : Field::TextType;
        for (auto it = collection.columns.cbegin(); it != collection.columns.cend(); ++it) {
            if (meta.getFieldType(it.value(), id) != expected)
                continue;
            if (roles.contains(key) ? roles.value(key).toInt() == it.key() :
                    meta.getFieldName(it.value(), id).compare(key, Qt::CaseInsensitive) == 0) {
                if (fields.contains(key))
                    return {};
                fields.insert(key, it.key());
            }
        }
    }
    return fields.size() == 4 ? fields : QJsonObject();
}

QString captureTarget(const QSqlDatabase &db, const Collection &collection, const QJsonObject &fields)
{
    const QJsonArray identity{db.databaseName(), collection.table, collection.name, fields};
    return QString::fromLatin1(QCryptographicHash::hash(QJsonDocument(identity).toJson(QJsonDocument::Compact),
                                                        QCryptographicHash::Sha256).toHex());
}

Reply saveLink(QSqlDatabase db, const Collection &collection, const QJsonObject &args)
{
    const auto fields = captureFields(collection);
    if (fields.isEmpty() || args.value("target").toString() != captureTarget(db, collection, fields))
        return error("stale_library", "Reopen the extension and choose a Visual Library.");
    const QUrl url(args.value("url").toString(), QUrl::StrictMode);
    if (!url.isValid() || url.host().isEmpty() || !url.userInfo().isEmpty() ||
            (url.scheme() != "https" && url.scheme() != "http"))
        return error("invalid_url", "Choose an HTTP or HTTPS page without embedded credentials.");
    QJsonObject values;
    for (auto it = fields.begin(); it != fields.end(); ++it) {
        const auto value = args.value(it.key() == "source" ? QString("url") : it.key());
        if (value.isUndefined() && (it.key() == "tags" || it.key() == "notes"))
            continue;
        if (!value.isString() || value.toString().size() > 32768 ||
                (it.key() == "title" && value.toString().trimmed().isEmpty()))
            return error("invalid_value", "Enter a title and keep each field within 32,768 characters.");
        values.insert(QString::number(it.value().toInt()), value);
    }
    const auto reply = writeRecord(db, collection, {{"values", values}}, false);
    if (reply.body.contains("error"))
        return reply;
    return result({{"saved", true}, {"record_id", reply.body.value("result").toObject().value("id")}}, collection.id);
}

Reply getRecord(QSqlDatabase db, const Collection &collection, int id, const QJsonObject &args)
{
    QSqlQuery q(db);
    q.prepare(QString("SELECT * FROM %1 WHERE _id=?").arg(collection.table));
    q.addBindValue(id);
    if (!q.exec() || !q.next())
        return error("not_found", "The record does not exist.");
    auto record = readRecord(collection, q);
    if (args.contains("fields") || args.contains("format") || args.contains("include_revision")
        || args.contains("max_text_length") || args.contains("max_bytes"))
        return project(collection,args,record,true);
    QJsonObject attachments;
    auto &meta = MetadataEngine::getInstance();
    const QString filesDir = FileManager().getFilesDirectory();
    for (auto it = collection.columns.cbegin(); it != collection.columns.cend(); ++it) {
        const auto type = meta.getFieldType(it.value(), collection.id);
        if (type != Field::FilesType && type != Field::ImageType)
            continue;
        QJsonArray files;
        for (const auto &key : q.value(it.value()).toString().split(',', Qt::SkipEmptyParts)) {
            QString name, stored, original;
            QDateTime added;
            if (key.toInt() > 0 && meta.getContentFile(key.toInt(), name, stored, added, original)) {
                QJsonObject item{{"id", key.toInt()}, {"name", name}, {"added", added.toString(Qt::ISODate)}};
                if (!stored.isEmpty() && !stored.contains('/') && !stored.contains('\\')
                        && stored != "." && stored != "..")
                    item.insert("path", QDir::cleanPath(filesDir + stored));
                files.append(item);
            }
        }
        attachments.insert(QString::number(it.key()), files);
    }
    record.insert("attachments", attachments);
    return result(record);
}

Reply searchWorkspace(const QJsonObject &args)
{
    const auto term = args.value("query").toString().trimmed();
    if (term.isEmpty())
        return error("invalid_input", "Supply a search term.");
    const int offset = qMax(0, args.value("offset").toInt());
    const int limit = qBound(1, args.value("limit").toInt(50), 100);
    QJsonArray items;
    int matches = 0;
    QString problem;
    const auto rows = Organizer::read(problem);
    if (!problem.isEmpty())
        return error("storage_error", problem);
    for (int i : Organizer::matching(rows, term,args.value("accent_insensitive").toBool())) {
        const auto &row = rows.at(i);
        if (matches++ < offset || items.size() >= limit)
            continue;
        items.append(QJsonObject{{"collection_id", row.collection}, {"collection", row.name},
                                 {"record_id", row.id}, {"title", row.title}, {"tags", row.tags},
                                 {"status", row.group}, {"date", row.date.toString(Qt::ISODate)}});
    }
    return result({{"records", items}, {"total", matches}, {"offset", offset}});
}

Reply templates(const QJsonObject &args, bool create, QSqlDatabase db)
{
    QJsonArray names;
    for (const auto &tpl : builtInTemplates()) {
        if (!create) {
            names.append(QJsonObject{{"name", tpl.name}, {"description", tpl.description}});
            continue;
        }
        if (tpl.name != args.value("template").toString())
            continue;
        const auto name = args.value("name").toString(tpl.name).trimmed();
        if (name.isEmpty() || name.size() > 200)
            return error("invalid_input", "Use a collection name of 1–200 characters.");
        bool saved = false;
        const int id = createFromTemplate(tpl, name, saved);
        if (!id)
            return error("storage_error", "Could not create the collection.");
        auto info = describe(readCollection(db, id));
        if (!saved)
            info.insert("warning", "Collection created but some shortcuts could not be saved.");
        return result(info, id, true);
    }
    if (create)
        return error("invalid_input", "Use a template name from list_templates.");
    return result({{"templates", names}});
}

} // namespace

QMap<int, QVariant> WorkspaceApi::derivedValues(int collectionId, int recordId)
{
    auto db = DatabaseManager::getInstance().getDatabase();
    const auto collection = readCollection(db, collectionId);
    QMap<int, QVariant> values;
    if (!collection.id || recordId <= 0) return values;
    QSqlQuery row(db);
    row.prepare("SELECT * FROM " + collection.table + " WHERE _id=?");
    row.addBindValue(recordId);
    if (row.exec() && row.next())
        recalculate(db, collection, writeFields(collection), row, &values);
    return values;
}

WorkspaceApi::Reply WorkspaceApi::execute(const QJsonObject &request)
{
    return executeRequest(request,false);
}

WorkspaceApi::Reply WorkspaceApi::executeRequest(const QJsonObject &request, bool singleUsePreview)
{
    if (request.value("version").toInt() != 1 || !request.value("params").isObject())
        return error("invalid_request", "Supply version 1 and a params object.");
    const QString method = request.value("method").toString();
    const auto args = request.value("params").toObject();
    auto db = DatabaseManager::getInstance().getDatabase();
    if (!db.isOpen())
        return error("storage_error", "The workspace is unavailable.");

    if (method == "list_templates" || method == "create_from_template")
        return templates(args, method == "create_from_template", db);
    if (method == "resolve_records") {
        const auto input = args.value("references").toString();
        const auto parts = input.split(QRegularExpression("[;\\r\\n]+"), Qt::SkipEmptyParts);
        QStringList refs;
        for (const auto &part : parts)
            if (!part.trimmed().isEmpty())
                refs << part.trimmed();
        if (refs.isEmpty() || refs.size() > 50 || input.size() > 32768)
            return error("invalid_input", "Provide 1 to 50 references separated by semicolons or newlines.");
        return result(RecordReferences::resolve(refs));
    }
    if (method == "search_workspace")
        return searchWorkspace(args);
    if (method == "list_libraries") {
        QJsonArray items;
        for (const auto &key : MetadataEngine::getInstance().getAllCollections()) {
            const auto library = readCollection(db, key.toInt());
            const auto fields = captureFields(library);
            if (!fields.isEmpty())
                items.append(QJsonObject{{"id", library.id}, {"name", library.name},
                                         {"target", captureTarget(db, library, fields)}});
        }
        return result({{"libraries", items}});
    }
    if (method == "list_collections") {
        QSqlQuery query(db);
        if (!query.exec("SELECT _id, name FROM collections WHERE type=1 ORDER BY c_order, _id"))
            return error("storage_error", "Could not read the collections.");
        const auto viewNames = SchemaViews::collectionViewNames(db);
        QJsonArray items;
        while (query.next()) {
            const int cid = query.value(0).toInt();
            items.append(QJsonObject{{"id", cid}, {"name", query.value(1).toString()},
                                     {"view_name", viewNames.value(cid)}});
        }
        return result({{"collections", items}});
    }
    if (method == "create_collection")
        return createCollection(db, args);
    if (method == "query_view") return queryView(db,args);
    if (method == "preview_spec" || method == "apply_spec") return collectionSpec(db,args,method=="apply_spec");
    if (method == "query_sql")
        return querySql(db, args);

    const auto key = args.value(method == "save_link" ? "id" : "collection_id");
    int cid = key.toInt();
    if (key.isString()) {
        const auto name = key.toString().trimmed();
        QSqlQuery names(db);
        if (name.isEmpty() || !names.exec("SELECT _id,name FROM collections WHERE type=1"))
            return error("invalid_input","Supply a collection name or ID.");
        while (names.next()) {
            if (name.compare(names.value(1).toString().trimmed(),Qt::CaseInsensitive)) continue;
            if (cid) return error("ambiguous","Ambiguous collection name. Supply the numeric ID.");
            cid = names.value(0).toInt();
        }
        if (names.lastError().isValid()) return error("storage_error",names.lastError().text());
        if (!cid) return error("not_found","Unknown collection name. Use list_collections.");
    }
    const auto collection = readCollection(db,cid);
    if (!collection.id)
        return error("not_found", "The collection does not exist.");
    if (args.contains("target") && method!="save_link" && method!="import_library_files"
        && method!="preview_batch" && method!="apply_batch" && args.value("target") != describe(collection).value("target"))
        return error("conflict","Collection changed. Read the schema again.");
    if (method=="save_view") return saveView(collection,args);
    if (method=="delete_view") {
        const auto name = args.value("name").toString();
        if (args.contains("revision") && args.value("revision") != revision(QJsonArray{
                collection.table,name,CollectionPreferences::load(collection.id,"search",name)}))
            return error("conflict","Saved view changed. Read its definition again.");
        if (!CollectionPreferences::remove(collection.id,"search",args.value("name").toString()))
            return error("not_found","Saved view not found.");
        return result({{"deleted",true}},collection.id);
    }
    if (method == "get_record")
        return getRecord(db, collection, args.value("record_id").toInt(),args);
    if (method == "import_library_files") {
        const auto fields = captureFields(collection);
        if (fields.isEmpty() || args.value("target").toString() != captureTarget(db, collection, fields))
            return error("stale_library", "Choose a Visual Library from list_libraries.");
        QStringList paths;
        for (const auto &entry : args.value("paths").toArray()) {
            if (!QFileInfo(entry.toString()).isAbsolute())
                return error("invalid_input", "Use absolute paths.");
            paths.append(entry.toString());
        }
        QList<int> ids;
        const auto problem = FileManager().importLibraryFiles(collection.id, paths, &ids);
        if (!problem.isEmpty())
            return error("storage_error", problem);
        QJsonArray added;
        for (int id : ids)
            added.append(id);
        return result({{"record_ids", added}}, collection.id);
    }
    if (method == "save_link")
        return saveLink(db, collection, args);
    if (method == "describe_collection")
        return result(describe(collection));
    if (method == "rename_collection")
        return renameCollection(db, collection, args);
    if (method == "delete_collection")
        return deleteCollection(collection);
    if (method == "add_field")
        return addField(db, collection, args);
    if (method == "modify_field")
        return modifyField(db, collection, args);
    if (method == "delete_field")
        return deleteField(db, collection, args);
    if (method == "get_form")
        return result(describe(collection).value("form").toObject());
    if (method == "preview_form" || method == "apply_form")
        return changeForm(db, collection, args, method == "apply_form");
    if (method == "preview_batch" || method == "apply_batch")
        return batchRecords(db, collection, args, method == "apply_batch", singleUsePreview);
    if (method=="list_saved_views" && args.value("include_definition").toBool()) {
        QJsonArray views;
        for (const auto &name : CollectionPreferences::names(collection.id,"search")) {
            const auto view = CollectionPreferences::load(collection.id,"search",name);
            QJsonObject entry{{"name",name},{"view",view},{"revision",revision(QJsonArray{collection.table,name,view})}};
            const auto query = view.value("query").toString();
            if (query.startsWith("smart:"))
                entry.insert("filter",QJsonDocument::fromJson(query.mid(6).toUtf8()).object());
            views.append(entry);
        }
        return result({{"views",views}});
    }
    if (method == "list_saved_views")
        return result({{"views", QJsonArray::fromStringList(CollectionPreferences::names(collection.id, "search"))}});
    if (method == "list_records")
        return records(db, collection, args);
    if (method == "search_records")
        return searchRecords(db, collection, args);
    if (method == "insert_record" || method == "update_record")
        return writeRecord(db, collection, args, method == "update_record");
    if (method == "delete_record")
        return deleteRecord(db, collection, args);
    if (method == "attach_files")
        return attachFiles(db, collection, args);
    if (method == "export_csv")
        return exportCsv(db, collection, args);
    return error("unknown_method", "The requested operation does not exist.");
}

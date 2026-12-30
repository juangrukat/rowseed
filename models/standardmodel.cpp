#include "../utils/searchtext.h"
/*
 *  Copyright (c) 2012 Giorgio Wicklein <giowckln@gmail.com>
 */

//-----------------------------------------------------------------------------
// Hearders
//-----------------------------------------------------------------------------

#include "standardmodel.h"
#include "../components/workspaceapi.h"
#include "../components/databasemanager.h"
#include "../components/metadataengine.h"
#include "../utils/metadatapropertiesparser.h"
#include "../utils/formwidgetvalidator.h"
#include "../utils/formulaevaluator.h"
#include "../utils/cascadechoices.h"
#include "../components/alarmmanager.h"
#include "../components/filemanager.h"

#include <QtSql/QSqlQuery>
#include <QtSql/QSqlRecord>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLocale>
#include "../utils/autonumber.h"
#include <QSqlDriver>


//-----------------------------------------------------------------------------
// Public
//-----------------------------------------------------------------------------

StandardModel::StandardModel(MetadataEngine *meta, int collectionId, QObject *parent) :
    QSqlTableModel(parent, DatabaseManager::getInstance().getDatabase()),
    m_metadataEngine(meta), m_collectionId(collectionId)
{
    // SQLite cannot drop a table with a partially consumed statement on this connection.
    connect(meta,&MetadataEngine::finishingReadsForSchemaChange,this,[this] {
        while (canFetchMore({})) {
            const int before = rowCount();
            fetchMore({});
            if (rowCount() == before) break;
        }
    });
    //save data to db immediately after change
    setEditStrategy(QSqlTableModel::OnFieldChange);
}

StandardModel::~StandardModel()
{

}

QVariant StandardModel::headerData(int section, Qt::Orientation orientation,
                                   int role) const
{
    if ((role == Qt::DisplayRole) && (orientation == Qt::Horizontal)) {
        QString header("_unknown_header_"); //placeholder for invalid header

        //query field name from metadata
        header = m_metadataEngine->getFieldName(section);

        return header;
    } else {
        return QSqlTableModel::headerData(section, orientation, role);
    }
}

void StandardModel::sort(int column, Qt::SortOrder order)
{
    QSqlTableModel::sort(column, order);

    emit modelSortedSignal(column);
}

// Capture the inserted SQLite id before any alarm inserts or view sorting.
static int insertedRecordId()
{
    QSqlQuery query(DatabaseManager::getInstance().getDatabase());
    return query.exec("SELECT last_insert_rowid()") && query.next() ? query.value(0).toInt() : 0;
}

static QVariant generatedNumber(MetadataEngine *meta, int cid, int col, QString prefix)
{
    auto db = DatabaseManager::getInstance().getDatabase();
    const auto name = meta->getTableName(cid);
    return AutoNumbers().next(db, db.driver()->escapeIdentifier(name,QSqlDriver::TableName),
        db.driver()->escapeIdentifier(name+"_metadata",QSqlDriver::TableName),
        col, meta->stableFieldId(cid,col), meta->getFieldType(col,cid)==MetadataEngine::NumericType,prefix);
}

int StandardModel::addRecord()
{
    QSqlRecord newRecord(record());

    for (int i = 1; i < newRecord.count(); i++) { //starting by 1 because of _id
        switch (m_metadataEngine->getFieldType(i)) {
        case MetadataEngine::CreationDateType:
        case MetadataEngine::DateType:
        {
            //init date
            QDateTime nowDateTime = QDateTime::currentDateTime();

            //if date field has no time part, set time to 00:00 (midnight)
            MetadataPropertiesParser parser(m_metadataEngine->getFieldProperties(
                                                MetadataEngine::DisplayProperty,
                                                i));
            QString v;
            v = parser.getValue("dateFormat");
            if ((v == "2") || (v == "4") || (v == "6")) { //formats without time part
                nowDateTime.setTime(QTime(0, 0));
            }

            //set current date & time if the edit property is set
            MetadataPropertiesParser eParser(m_metadataEngine->getFieldProperties(
                                                 MetadataEngine::EditProperty,
                                                 i));
            if (!eParser.getValue("initWithEmptyDateTime").toInt()) {
                //init new record with current date/time
                //if appropriate edit trigger is set
                newRecord.setValue(i, nowDateTime);
            }
        }
            break;
        default:
        {
            MetadataPropertiesParser eParser(m_metadataEngine->getFieldProperties(
                                                 MetadataEngine::EditProperty, i, m_collectionId));
            QString def = eParser.getValue("defaultValue");
            def.replace("\\colon", ":").replace("\\semicolon", ";");
            if (eParser.getValue("autoInc") == "1") {
                const auto value = generatedNumber(m_metadataEngine,m_collectionId,i,def);
                if (!value.isValid()) return 0;
                newRecord.setValue(i,value);
            } else if (!def.isEmpty()) {
                if (m_metadataEngine->getFieldType(i, m_collectionId) == MetadataEngine::NumericType) {
                    bool ok = false;
                    double num = def.toDouble(&ok);
                    newRecord.setValue(i, ok ? QVariant(num) : QVariant(def));
                } else {
                    newRecord.setValue(i, def);
                }
            }
        }
            break;
        }
    }

    return insertRecord(-1, newRecord) ? insertedRecordId() : 0;
}

int StandardModel::duplicateRecord(int row)
{
    if (!index(row,0).isValid()) return 0;
    QSqlRecord original(record(row));
    QSqlRecord duplicate(record());

    //this is a fieldId, date map for alarms
    //that need to be added later
    //in case of date fields with alarm property
    QHash<int, QDateTime> addToAlarmsTable;
    QList<int> copiedAttachments;
    FileManager attachments;

    for (int i = 1; i < original.count(); i++) { //starting by 1 because of _id
        const MetadataPropertiesParser edit(m_metadataEngine->getFieldProperties(MetadataEngine::EditProperty,i,m_collectionId));
        if (edit.getValue("autoInc")=="1") {
            QString prefix=edit.getValue("defaultValue");
            prefix.replace("\\colon",":").replace("\\semicolon",";");
            const auto number=generatedNumber(m_metadataEngine,m_collectionId,i,prefix);
            if (!number.isValid()) {
                for (int file : copiedAttachments) attachments.discardLocalAttachment(file);
                return 0;
            }
            duplicate.setValue(i,number);
            continue;
        }
        switch (m_metadataEngine->getFieldType(i, m_collectionId)) {
        case MetadataEngine::FilesType: {
            const auto display = m_metadataEngine->getFieldProperties(MetadataEngine::DisplayProperty, i,
                                                                       m_collectionId);
            MetadataPropertiesParser properties(display);
            if (properties.getValue("gallery") != "1" && properties.getValue("audio") != "1"
                    && properties.getValue("video") != "1")
                break;
            QString ids;
            for (const auto &source : original.value(i).toString().split(',', Qt::SkipEmptyParts)) {
                const int copy = attachments.copyLocalAttachment(source.toInt());
                if (!copy) {
                    for (int file : copiedAttachments)
                        attachments.discardLocalAttachment(file);
                    return 0;
                }
                copiedAttachments.append(copy);
                ids += QString::number(copy) + ",";
            }
            duplicate.setValue(i, ids);
            break;
        }
        case MetadataEngine::ImageType:
        case MetadataEngine::ModDateType:
            //don't duplicate (not supported)
            break;
        case MetadataEngine::CreationDateType:
        {
            //init date
            QDateTime nowDateTime = QDateTime::currentDateTime();
            duplicate.setValue(i, nowDateTime);
        }
            break;
        case MetadataEngine::DateType:
        {
            //if alarm property, add to alarm table
            QModelIndex index = this->index(row, i);
            if (index.isValid()) {
                MetadataPropertiesParser parser(m_metadataEngine->getFieldProperties(
                                                    MetadataEngine::TriggerProperty,
                                                    index.column(), m_collectionId));
                if (parser.size() > 0) {
                    if (parser.getValue("alarmOnDate") == "1") {
                        QDateTime d = index.data().toDateTime();
                        if (d > QDateTime::currentDateTime()) //add alarm
                            addToAlarmsTable.insert(i, d);
                    }
                }
            }

            duplicate.setValue(i, original.value(i));
        }
            break;
        default:
            duplicate.setValue(i, original.value(i));
        }
    }

    if (!insertRecord(-1, duplicate)) {
        for (int file : copiedAttachments)
            attachments.discardLocalAttachment(file);
        return 0;
    }

    const int recordId = insertedRecordId();
    if (recordId && !addToAlarmsTable.isEmpty()) {
        AlarmManager alarms(this);
        for (auto it = addToAlarmsTable.begin(); it != addToAlarmsTable.end(); ++it)
            alarms.addOrUpdateAlarm(m_collectionId,it.key(),recordId,it.value());
    }
    return recordId;
}

bool StandardModel::deleteRowFromTable(int row)
{
    return DatabaseManager::getInstance().moveToTrash(m_collectionId, index(row, 0).data().toInt());
}

bool StandardModel::removeRows(int row, int count, const QModelIndex &parent)
{
    bool r = QSqlTableModel::removeRows(row, count, parent);

    if (r)
        emit rowsDeleted(row, count);

    return r;
}

void StandardModel::fetchThrough(QAbstractItemModel *model, int row)
{
    if (!model)
        return;
    while (model->rowCount() <= row && model->canFetchMore({})) {
        const int previous = model->rowCount();
        model->fetchMore({});
        if (previous == model->rowCount())
            break;
    }
}

int StandardModel::realRowCount()
{
    while(canFetchMore())
        fetchMore();

    return rowCount();
}

bool StandardModel::setData(const QModelIndex &index, const QVariant &value, int role)
{
    m_editError.clear();
    const int field = index.column();
    if (index.isValid() && field > 0 && role == Qt::EditRole && m_collectionId) {
        const auto edit = m_metadataEngine->getFieldProperties(MetadataEngine::EditProperty, field, m_collectionId);
        const auto type = m_metadataEngine->getFieldType(field, m_collectionId);
        if (type == MetadataEngine::ComboboxType || FormWidgetValidator::isStrict(edit)) {
            const auto display = m_metadataEngine->getFieldProperties(MetadataEngine::DisplayProperty, field, m_collectionId);
            const auto reason = FormWidgetValidator::strictError(type, value, edit, display);
            if (!reason.isEmpty()) {
                m_editError = tr("%1: %2").arg(m_metadataEngine->getFieldName(field, m_collectionId), reason);
                return false;
            }
        }
    }
    const bool saved = QSqlTableModel::setData(index, value, role);
    if (saved && index.isValid() && field > 0 && role == Qt::EditRole && m_collectionId)
        recalculateRow(index.row());
    return saved;
}

void StandardModel::recalculateRow(int row)
{
    if (row < 0 || !m_collectionId)
        return;
    const int count = m_metadataEngine->getFieldCount(m_collectionId);
    for (int col = 1; col < count; ++col) {
        if (m_metadataEngine->getFieldType(col,m_collectionId) != MetadataEngine::TextType) continue;
        const MetadataPropertiesParser props(m_metadataEngine->getFieldProperties(
            MetadataEngine::DisplayProperty,col,m_collectionId));
        if (props.getValue("calc") != "1" && props.getValue("lookup") != "1"
            && props.getValue("rollup") != "1") continue;
        const auto values = WorkspaceApi::derivedValues(m_collectionId,index(row,0).data().toInt());
        for (auto it = values.cbegin(); it != values.cend(); ++it) {
            const auto target = index(row,it.key());
            if (data(target) != it.value())
                QSqlTableModel::setData(target,it.value(),Qt::EditRole);
        }
        break;
    }
}

QString StandardModel::searchFilter(int collection, const QString &query, bool literal, bool accents)
{
    if (query.isEmpty())
        return {};

    if (query.startsWith("smart:")) {
        const auto doc = QJsonDocument::fromJson(query.mid(6).toUtf8());
        if (!doc.isObject())
            return "0";
        const auto obj = doc.object();
        const QString match = obj.value("match").toString("AND");
        if (match != "AND" && match != "OR")
            return "0";
        const QString joiner = match == "OR" ? " OR " : " AND ";
        const int fieldCount = MetadataEngine::getInstance().getFieldCount(collection);
        QStringList clauses;
        for (const auto &entry : obj.value("rules").toArray()) {
            const auto r = entry.toObject();
            const int col = r.value("col").toInt();
            if (col < 1 || col >= fieldCount ||
                MetadataPropertiesParser(MetadataEngine::getInstance().getFieldProperties(
                    MetadataEngine::DisplayProperty, col, collection)).getValue("secret") == "1")
                return "0";
            const QString op = r.value("op").toString();
            const QString val = r.value("val").toString();
            if (op != "empty" && op != "not_empty" && val.isEmpty())
                return "0";
            const QString esc = QString(val).replace("'", "''");
            const QString colIdent = QString("\"%1\"").arg(col);
            if ((op=="contains" || op=="not_contains" || op=="eq" || op=="neq")
                && (accents || val.toLatin1()!=val.toUtf8())) {
                const auto test = SearchText::predicate(colIdent,val,accents,false,op=="eq" || op=="neq");
                clauses.append(op=="neq" || op=="not_contains" ? "("+colIdent+" IS NULL OR NOT ("+test+"))" : test);
            } else if (op == "contains")
                clauses.append(QString("%1 LIKE '%%2%'").arg(colIdent, esc));
            else if (op == "not_contains")
                clauses.append(QString("(%1 IS NULL OR %1 NOT LIKE '%%2%')").arg(colIdent, esc));
            else if (op == "eq")
                clauses.append(QString("LOWER(CAST(%1 AS TEXT)) = LOWER('%2')").arg(colIdent, esc));
            else if (op == "neq")
                clauses.append(QString("(%1 IS NULL OR LOWER(CAST(%1 AS TEXT)) != LOWER('%2'))").arg(colIdent, esc));
            else if (op == "gt" || op == "gte" || op == "lt" || op == "lte") {
                const QString sqlOp = op == "gt" ? ">" : op == "gte" ? ">=" : op == "lt" ? "<" : "<=";
                bool ok = false;
                const double num = val.toDouble(&ok);
                if (ok)
                    clauses.append(QString("CAST(%1 AS REAL) %2 %3").arg(colIdent, sqlOp).arg(num));
                else
                    clauses.append(QString("CAST(%1 AS TEXT) %2 '%3'").arg(colIdent, sqlOp, esc));
            } else if (op == "empty")
                clauses.append(QString("(%1 IS NULL OR TRIM(CAST(%1 AS TEXT)) = '')").arg(colIdent));
            else if (op == "not_empty")
                clauses.append(QString("(%1 IS NOT NULL AND TRIM(CAST(%1 AS TEXT)) != '')").arg(colIdent));
            else
                return "0";
        }
        return clauses.isEmpty() ? QString("0") : clauses.join(joiner);
    }

    QString term = query;
    if (QLocale().decimalPoint() == ',')
        term.replace(',', '.');
    QString pattern = term;
    if (literal)
        pattern.replace("!", "!!").replace("%", "!%").replace("_", "!_");
    const QString escaped = QString(pattern).replace("'", "''");

    const bool unicode = accents || term.toUtf8()!=term.toLatin1();
    const QRegularExpression match(SearchText::pattern(term,accents));
    auto &metadata = MetadataEngine::getInstance();
    QStringList matches;
    const int count = metadata.getFieldCount(collection);
    for (int column = 1; column < count; ++column) {
        const auto type = metadata.getFieldType(column, collection);
        if (type == MetadataEngine::ComboboxType) {
            const auto display = metadata.getFieldProperties(MetadataEngine::DisplayProperty, column, collection);
            QStringList ids;
            const auto labels = CascadeChoices::labels(display);
            for (auto it = labels.cbegin(); it != labels.cend(); ++it) {
                if (match.match(it.value()).hasMatch())
                    ids.append("'" + QString(it.key()).replace("'", "''") + "'");
            }
            if (MetadataPropertiesParser(display).getValue("multiSelect") == "1") {
                for (const auto &id : ids)
                    matches.append(QString("instr(',' || \"%1\" || ',', ',' || %2 || ',') > 0").arg(column).arg(id));
            } else if (!ids.isEmpty()) {
                matches.append(QString("CAST(\"%1\" AS TEXT) IN (%2)").arg(column).arg(ids.join(',')));
            }
        } else if (type == MetadataEngine::TextType || type == MetadataEngine::NumericType ||
                   type == MetadataEngine::EmailTextType || type == MetadataEngine::URLTextType) {
            if (type == MetadataEngine::TextType && MetadataPropertiesParser(
                    metadata.getFieldProperties(MetadataEngine::DisplayProperty, column, collection)).getValue("secret") == "1")
                continue;
            if (unicode) {
                matches.append(SearchText::predicate(QString("\"%1\"").arg(column),term,accents,literal));
                continue;
            }
            matches.append(QString("\"%1\" LIKE '%%2%'").arg(column).arg(escaped)
                           + (literal ? " ESCAPE '!'" : ""));
        }
    }
    return matches.isEmpty() ? QString("0") : matches.join(" OR ");
}

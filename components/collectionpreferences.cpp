#include "collectionpreferences.h"

#include "databasemanager.h"
#include "metadataengine.h"

#include <QJsonDocument>
#include <QJsonArray>
#include <QMap>
#include <QSqlDriver>
#include <QSqlQuery>

namespace {
QString tableFor(const QSqlDatabase &db, int collection)
{
    const auto table = MetadataEngine::getInstance().getTableName(collection);
    return db.driver()->escapeIdentifier(table + "_metadata", QSqlDriver::TableName);
}

QString prefix(const QString &category)
{
    return "rowseed:" + category + ":";
}
}

QStringList CollectionPreferences::names(int collection, const QString &category)
{
    const auto db = DatabaseManager::getInstance().getDatabase();
    QSqlQuery query(db);
    const auto marker = prefix(category);
    query.prepare(QString("SELECT key FROM %1 WHERE key GLOB ? ORDER BY key COLLATE NOCASE").arg(tableFor(db, collection)));
    query.addBindValue(marker + "*");
    QStringList result;
    if (query.exec()) {
        while (query.next())
            result.append(query.value(0).toString().mid(marker.size()));
    }
    return result;
}

QJsonObject CollectionPreferences::load(int collection, const QString &category, const QString &name)
{
    const auto db = DatabaseManager::getInstance().getDatabase();
    QSqlQuery query(db);
    query.prepare(QString("SELECT value FROM %1 WHERE key=?").arg(tableFor(db, collection)));
    query.addBindValue(prefix(category) + name);
    if (!query.exec() || !query.next())
        return {};
    return QJsonDocument::fromJson(query.value(0).toByteArray()).object();
}

bool CollectionPreferences::save(int collection, const QString &category, const QString &name, const QJsonObject &value)
{
    auto db = DatabaseManager::getInstance().getDatabase();
    if (!db.transaction())
        return false;
    if (saveInTransaction(collection,category,name,value) && db.commit()) return true;
    db.rollback();
    return false;
}

bool CollectionPreferences::saveInTransaction(int collection, const QString &category, const QString &name, const QJsonObject &value)
{
    auto db = DatabaseManager::getInstance().getDatabase();
    const auto table = tableFor(db, collection);
    const auto key = prefix(category) + name;
    QSqlQuery query(db);
    query.prepare(QString("DELETE FROM %1 WHERE key=?").arg(table));
    query.addBindValue(key);
    if (query.exec()) {
        query.prepare(QString("INSERT INTO %1 (key, value) VALUES (?, ?)").arg(table));
        query.addBindValue(key);
        query.addBindValue(QString::fromUtf8(QJsonDocument(value).toJson(QJsonDocument::Compact)));
        return query.exec();
    }
    return false;
}

bool CollectionPreferences::remove(int collection, const QString &category, const QString &name)
{
    const auto db = DatabaseManager::getInstance().getDatabase();
    QSqlQuery query(db);
    query.prepare(QString("DELETE FROM %1 WHERE key=?").arg(tableFor(db, collection)));
    query.addBindValue(prefix(category) + name);
    return query.exec() && query.numRowsAffected() > 0;
}

bool CollectionPreferences::rename(int collection, const QString &category,
                                   const QString &from, const QString &to)
{
    auto db = DatabaseManager::getInstance().getDatabase();
    QSqlQuery q(db);
    q.prepare(QString("UPDATE %1 SET key=? WHERE key=? AND NOT EXISTS "
                      "(SELECT 1 FROM %1 WHERE key=?)").arg(tableFor(db, collection)));
    q.addBindValue(prefix(category) + to);
    q.addBindValue(prefix(category) + from);
    q.addBindValue(prefix(category) + to);
    return q.exec() && q.numRowsAffected() == 1;
}

QString CollectionPreferences::adjustQueryForDeletion(const QString &query, int column)
{
    if (!query.startsWith("smart:"))
        return query;
    auto obj = QJsonDocument::fromJson(query.mid(6).toUtf8()).object();
    auto rules = obj.value("rules").toArray();
    bool changed = false;
    for (int i = 0; i < rules.size(); ++i) {
        auto rule = rules.at(i).toObject();
        const int col = rule.value("col").toInt();
        if (col < column)
            continue;
        // Zero is reserved for the internal ID and never a valid filter field.
        rule.insert("col", col == column ? 0 : col - 1);
        rules[i] = rule;
        changed = true;
    }
    if (!changed)
        return query;
    obj.insert("rules", rules);
    return "smart:" + QString::fromUtf8(QJsonDocument(obj).toJson(QJsonDocument::Compact));
}

bool CollectionPreferences::adjustViewsForDeletion(int collection, int column)
{
    const auto db = DatabaseManager::getInstance().getDatabase();
    const auto table = tableFor(db, collection);
    QSqlQuery read(db);
    if (!read.exec(QString("SELECT _id, value FROM %1 WHERE key GLOB 'rowseed:search:*'").arg(table)))
        return false;
    QMap<int, QByteArray> updates;
    while (read.next()) {
        auto saved = QJsonDocument::fromJson(read.value(1).toByteArray()).object();
        const auto before = saved.value("query").toString();
        const auto after = adjustQueryForDeletion(before, column);
        const auto sort = saved.value("sort").toInt();
        if (before == after && sort < column)
            continue;
        saved.insert("query", after);
        if (sort == column)
            saved.remove("sort");
        else if (sort > column)
            saved.insert("sort", sort - 1);
        updates.insert(read.value(0).toInt(), QJsonDocument(saved).toJson(QJsonDocument::Compact));
    }
    read.finish();
    QSqlQuery write(db);
    write.prepare(QString("UPDATE %1 SET value=? WHERE _id=?").arg(table));
    for (auto i = updates.cbegin(); i != updates.cend(); ++i) {
        write.bindValue(0, QString::fromUtf8(i.value()));
        write.bindValue(1, i.key());
        if (!write.exec() || write.numRowsAffected() != 1)
            return false;
    }
    return true;
}

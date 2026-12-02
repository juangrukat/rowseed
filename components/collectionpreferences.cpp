#include "collectionpreferences.h"

#include "databasemanager.h"
#include "metadataengine.h"

#include <QJsonDocument>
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
    const auto table = tableFor(db, collection);
    const auto key = prefix(category) + name;
    QSqlQuery query(db);
    query.prepare(QString("DELETE FROM %1 WHERE key=?").arg(table));
    query.addBindValue(key);
    if (query.exec()) {
        query.prepare(QString("INSERT INTO %1 (key, value) VALUES (?, ?)").arg(table));
        query.addBindValue(key);
        query.addBindValue(QString::fromUtf8(QJsonDocument(value).toJson(QJsonDocument::Compact)));
        if (query.exec() && db.commit())
            return true;
    }
    db.rollback();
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

#include "recordreferences.h"
#include "../utils/metadatapropertiesparser.h"
#include <QSet>
#include "databasemanager.h"
#include "metadataengine.h"
#include "settingsmanager.h"

#include <QCryptographicHash>
#include <QDir>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QRegularExpression>
#include <QSqlDatabase>
#include <QSqlError>
#include <QSqlQuery>
#include <QMap>
#include <QUuid>
#include <utility>

namespace RecordReferences {
namespace {
QString digest(const QByteArray &bytes)
{
    return QString::fromLatin1(QCryptographicHash::hash(bytes, QCryptographicHash::Sha256).toHex().left(24));
}

QString activePath()
{
    return QFileInfo(DatabaseManager::getInstance().getDatabasePath()).canonicalFilePath();
}

QString settingsKey()
{
    return "references/" + digest(activePath().toUtf8());
}

// Use a distinct connection, never ATTACH to the writable workspace.
struct Reader {
    const QString connection = QUuid::createUuid().toString();
    QSqlDatabase db = QSqlDatabase::addDatabase("QSQLITE", connection);
    explicit Reader(const QString &path)
    {
        if (path.isEmpty() || QFileInfo(path).canonicalFilePath() != path)
            return;
        db.setDatabaseName(path);
        db.setConnectOptions("QSQLITE_OPEN_READONLY;QSQLITE_BUSY_TIMEOUT=250");
        if (db.open()) {
            QSqlQuery q(db);
            if (!q.exec("PRAGMA trusted_schema=OFF") || !q.exec("PRAGMA query_only=ON") ||
                !q.exec("SELECT _id,name,table_name,type FROM collections LIMIT 0") ||
                !q.exec("SELECT key,value FROM symphytum_info LIMIT 0"))
                db.close();
        }
    }
    ~Reader()
    {
        db = QSqlDatabase();
        QSqlDatabase::removeDatabase(connection);
    }
};

QString quote(QString identifier)
{
    return '"' + identifier.replace('"', "\"\"") + '"';
}

struct Collection {
    int id = 0;
    QString name, table;
    int title = 0;
    QMap<int, QString> names;
    QMap<int, int> fields;
    QSet<int> masked;
    bool load(QSqlDatabase db)
    {
        QSqlQuery q(db);
        if (!q.exec("SELECT _id,key,value FROM " + quote(table + "_metadata")))
            return false;
        int preferred = 0;
        QMap<int, int> types;
        static const QRegularExpression key("^col([0-9]+)_(name|type|display)$");
        while (q.next()) {
            const auto k = q.value(1).toString();
            if (k == "rowseed:library:fields")
                preferred = QJsonDocument::fromJson(q.value(2).toByteArray()).object().value("title").toInt();
            const auto m = key.match(k);
            if (!m.hasMatch())
                continue;
            const int column = m.captured(1).toInt();
            if (m.captured(2) == "name")
                names[column] = q.value(2).toString();
            else if (m.captured(2) == "display") {
                if (MetadataPropertiesParser(q.value(2).toString()).getValue("secret") == "1")
                    masked.insert(column);
            } else {
                fields[column] = q.value(0).toInt();
                types[column] = q.value(2).toInt();
            }
        }
        for (auto it = types.cbegin(); it != types.cend(); ++it)
            if (!masked.contains(it.key()) && it.value() == MetadataEngine::TextType && (!title || fields.value(it.key()) == preferred))
                title = it.key();
        return !q.lastError().isValid();
    }
};

QString key(QString text)
{
    return text.simplified().normalized(QString::NormalizationForm_C).toCaseFolded();
}

struct Request {
    QString input, scope, title, workspace, token;
    int collection = 0, record = 0;
    QJsonArray matches;
    bool stale = false, unavailable = false, truncated = false;
    explicit Request(const QString &text) : input(text.trimmed())
    {
        static const QRegularExpression uri(
            R"(^(?:.*\[)?(rowseed://([a-f0-9]{24})/([1-9][0-9]*)/([1-9][0-9]*)/[a-f0-9]{24})\]?$)");
        const auto m = uri.match(input);
        if (m.hasMatch()) {
            token = m.captured(1);
            workspace = m.captured(2);
            collection = m.captured(3).toInt();
            record = m.captured(4).toInt();
            return;
        }
        const auto normalized = key(input);
        const int sep = normalized.indexOf(" db ");
        if (sep > 0) {
            scope = normalized.left(sep);
            title = normalized.mid(sep + 4);
        }
    }

    QJsonObject result() const
    {
        QJsonObject result{{"input", input}};
        if (matches.size() > 1) {
            QJsonArray choices;
            for (const auto &value : matches) {
                auto item = value.toObject();
                item.remove("fields");
                choices.append(item);
            }
            result.insert("candidates", choices);
            result.insert("truncated", truncated);
            result.insert("status", "ambiguous");
        } else if (unavailable) {
            result.insert("status", "unavailable");
        } else if (!matches.isEmpty()) {
            result = matches.first().toObject();
            result.insert("input", input);
            result.insert("status", "resolved");
        } else {
            result.insert("status", stale ? "stale" : scope.isEmpty() && token.isEmpty() ? "invalid" : "not_found");
        }
        return result;
    }
};

QJsonObject describe(const Collection &c, const QSqlQuery &q, const QString &workspace,
                     const QString &source, bool active)
{
    const int id = q.value(0).toInt();
    QJsonArray fields;
    for (auto it = c.fields.cbegin(); it != c.fields.cend(); ++it) {
        fields.append(QJsonObject{{"field_id", it.value()}, {"name", c.names.value(it.key())},
                                  {"value", c.masked.contains(it.key()) || q.isNull(it.key()) ? QJsonValue(QJsonValue::Null)
                                                               : QJsonValue::fromVariant(q.value(it.key()))}});
    }
    const auto revision = digest(QJsonDocument(QJsonArray{c.name, c.table, fields}).toJson(QJsonDocument::Compact));
    const auto ref = QString("rowseed://%1/%2/%3/%4").arg(workspace).arg(c.id).arg(id).arg(revision);
    const auto title = c.title ? q.value(c.title).toString().simplified() : QString();
    return {{"reference", ref}, {"source", source}, {"active_workspace", active},
            {"collection", c.name}, {"collection_id", c.id}, {"record_id", id},
            {"title", title.isEmpty() ? "#" + QString::number(id) : title}, {"fields", fields}};
}

void scan(QSqlDatabase db, const QString &path, bool active, QList<Request> &requests)
{
    const auto workspace = digest(path.toUtf8());
    const QFileInfo file(path);
    const auto source = file.fileName() == "data.db" ? file.dir().dirName() : file.completeBaseName();
    QList<Request *> pending;
    for (auto &r : requests)
        if (r.workspace == workspace || !r.scope.isEmpty())
            pending.append(&r);
    if (pending.isEmpty())
        return;
    QSqlQuery catalog(db);
    if (!db.isOpen() || !catalog.exec("SELECT _id,name,table_name FROM collections WHERE type=1 ORDER BY _id")) {
        for (auto *r : pending)
            r->unavailable = true;
        return;
    }
    while (catalog.next()) {
        Collection c;
        c.id = catalog.value(0).toInt();
        c.name = catalog.value(1).toString();
        c.table = catalog.value(2).toString();
        QList<Request *> wanted;
        QMap<QString, QList<Request *>> titles;
        QMap<int, QList<Request *>> ids;
        for (auto *r : pending) {
            if (!r->workspace.isEmpty()) {
                if (r->collection != c.id)
                    continue;
                ids[r->record].append(r);
            } else {
                if (r->scope != key(c.name) && r->scope != key(source) && r->scope != key(source + "/" + c.name))
                    continue;
                titles[r->title].append(r);
            }
            wanted.append(r);
        }
        if (wanted.isEmpty())
            continue;
        QSqlQuery rows(db);
        rows.setForwardOnly(true);
        QString sql = "SELECT * FROM " + quote(c.table);
        if (titles.isEmpty()) {
            QStringList numbers;
            for (int id : ids.keys())
                numbers << QString::number(id);
            sql += " WHERE _id IN (" + numbers.join(',') + ")";
        }
        if (!c.load(db) || !rows.exec(sql)) {
            for (auto *r : wanted)
                r->unavailable = true;
            continue;
        }
        while (rows.next()) {
            const int rid = rows.value(0).toInt();
            auto hits = ids.value(rid);
            if (!titles.isEmpty()) {
                const auto title = c.title ? key(rows.value(c.title).toString()) : QString();
                hits += titles.value(title.isEmpty() ? "#" + QString::number(rid) : title);
            }
            for (auto *r : hits) {
                if (r->matches.size() >= 10) {
                    r->truncated = true;
                    continue;
                }
                const auto record = describe(c, rows, workspace, source, active);
                if (!r->token.isEmpty() && record.value("reference").toString() != r->token)
                    r->stale = true;
                else
                    r->matches.append(record);
            }
        }
        if (rows.lastError().isValid())
            for (auto *r : wanted)
                r->unavailable = true;
    }
    if (catalog.lastError().isValid())
        for (auto *r : pending)
            r->unavailable = true;
}
}

QStringList databases()
{
    return SettingsManager().restoreProperty("files", settingsKey()).toStringList();
}

bool linkDatabase(const QString &path)
{
    const auto file = QFileInfo(path).canonicalFilePath();
    auto files = databases();
    if (file.isEmpty() || file == activePath() || files.contains(file) || !Reader(file).db.isOpen())
        return false;
    files.append(file);
    SettingsManager().saveProperty("files", settingsKey(), files);
    return true;
}

void unlinkDatabase(const QString &path)
{
    auto files = databases();
    if (!files.removeAll(path))
        files.removeAll(QFileInfo(path).canonicalFilePath());
    SettingsManager().saveProperty("files", settingsKey(), files);
}

QStringList copy(int collection, const QList<int> &records)
{
    QList<Request> requests;
    const auto path = activePath();
    for (int id : records) {
        Request r(QStringLiteral(""));
        r.collection = collection;
        r.record = id;
        r.workspace = digest(path.toUtf8());
        requests.append(r);
    }
    scan(DatabaseManager::getInstance().getDatabase(), path, true, requests);
    QStringList lines;
    for (const auto &r : requests) {
        if (r.matches.size() != 1 || r.unavailable)
            return {};
        const auto item = r.matches.first().toObject();
        const auto label = (item.value("collection").toString() + " · " + item.value("title").toString())
                .simplified().left(120).replace(';', ',');
        lines << label + " [" + item.value("reference").toString() + "]";
    }
    return lines;
}

QJsonObject resolve(const QStringList &references)
{
    QList<Request> requests;
    for (const auto &input : references)
        requests.append(Request(input));
    scan(DatabaseManager::getInstance().getDatabase(), activePath(), true, requests);
    for (const auto &path : databases()) {
        // A copied reference targets exactly one file. Avoid opening unrelated databases.
        const auto workspace = digest(path.toUtf8());
        bool needed = false;
        for (const auto &request : std::as_const(requests))
            if (!request.scope.isEmpty() || request.workspace == workspace) {
                needed = true;
                break;
            }
        if (!needed)
            continue;
        Reader external(path);
        scan(external.db, path, false, requests);
    }
    QJsonArray results;
    for (const auto &r : requests)
        results.append(r.result());
    return {{"results", results}};
}
}

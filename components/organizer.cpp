#include "../utils/searchtext.h"
#include "organizer.h"
#include <algorithm>
#include "collectionpreferences.h"
#include "databasemanager.h"
#include "filemanager.h"
#include "metadataengine.h"
#include "../utils/cascadechoices.h"
#include "../utils/formwidgetvalidator.h"
#include "../utils/metadatapropertiesparser.h"

#include <QCryptographicHash>
#include <QFileInfo>
#include <QDir>
#include <QPointer>
#include <QTimer>
#include <QElapsedTimer>
#include <QSaveFile>
#include <QStandardPaths>
#include <QDataStream>
#include <QImageReader>
#include <QLocale>
#include <QSqlDriver>
#include <QSqlError>
#include <QSqlQuery>

namespace Organizer {
using Meta = MetadataEngine;

static QString tableName(QSqlDatabase db, int id)
{
    return db.driver()->escapeIdentifier(Meta::getInstance().getTableName(id), QSqlDriver::TableName);
}

static QList<Record> loadRows(QString &error, const QSet<int> &only = {})
{
    error.clear();
    auto db = DatabaseManager::getInstance().getDatabase();
    auto &meta = Meta::getInstance();
    QList<Record> rows;
    QSqlQuery q(db);
    q.setForwardOnly(true);
    FileManager storage;
    QMap<int, QPair<QString, QString>> files;
    if (!q.exec("SELECT _id,hash_name,name FROM files")) {
        error = q.lastError().text();
        return {};
    }
    while (q.next()) {
        const QString hash = q.value(1).toString();
        if (!hash.isEmpty() && QFileInfo(hash).fileName() == hash && hash != ".." && hash != ".")
            files.insert(q.value(0).toInt(), {storage.getFilesDirectory() + hash, q.value(2).toString()});
    }
    auto collections = meta.getAllCollections();
    std::sort(collections.begin(),collections.end(),[](const QString &a,const QString &b) { return a.toInt() < b.toInt(); });
    for (const auto &key : collections) {
        const int cid = key.toInt();
        if (!only.isEmpty() && !only.contains(cid)) continue;
        Record base;
        base.collection = cid;
        base.name = meta.getCollectionName(cid);
        const auto roles = CollectionPreferences::load(cid, "library", "fields");
        const int count = meta.getFieldCount(cid);
        int title = 0, date = 0;
        QMap<int, QMap<QString, QString>> options;
        QSet<int> masked;
        QVector<Meta::FieldType> types(count);
        for (int c = 1; c < count; ++c) {
            const auto type = types[c] = meta.getFieldType(c, cid);
            const auto name = meta.getFieldName(c, cid);
            if (type == Meta::TextType) {
                if (MetadataPropertiesParser(meta.getFieldProperties(Meta::DisplayProperty, c, cid)).getValue("secret") == "1") {
                    masked.insert(c);
                    continue;
                }
                const auto field = meta.stableFieldId(cid, c);
                if (!title || roles.value("title").toInt() == field)
                    title = c;
                if (roles.contains("tags") ? roles.value("tags").toInt() == field :
                        name.compare("Tags", Qt::CaseInsensitive) == 0)
                    base.tagColumn = c;
            }
            if (type == Meta::ModDateType)
                base.modified = c;
            if (type == Meta::DateType || type == Meta::CreationDateType || type == Meta::ModDateType) {
                if (!date || (type == Meta::DateType && types[date] != Meta::DateType)) {
                    date = c;
                    base.dateName = name;
                }
            }
            if (type == Meta::ComboboxType) {
                const auto display = meta.getFieldProperties(Meta::DisplayProperty, c, cid);
                options[c] = CascadeChoices::labels(display);
                if (MetadataPropertiesParser(display).getValue("multiSelect") != "1" &&
                        (!base.groupColumn || name.compare("Status", Qt::CaseInsensitive) == 0)) {
                    base.groupColumn = c;
                    base.groupName = name;
                    base.choices = options[c];
                }
            }
        }
        if (!q.exec("SELECT * FROM " + tableName(db, cid) + " ORDER BY _id DESC")) {
            error = q.lastError().text();
            return {};
        }
        while (q.next()) {
            Record row = base;
            row.id = q.value(0).toInt();
            row.title = title ? q.value(title).toString().simplified().left(180) : QString();
            if (row.title.isEmpty())
                row.title = QString("#%1").arg(row.id);
            if (date)
                row.date = QDate::fromString(q.value(date).toString().left(10), Qt::ISODate);
            if (row.tagColumn) {
                row.oldTags = q.value(row.tagColumn);
                row.tags = row.oldTags.toString();
            }
            if (row.groupColumn) {
                row.oldGroup = q.value(row.groupColumn);
                row.group = row.choices.value(row.oldGroup.toString());
            }
            row.search = row.name;
            for (int c = 1; c < count; ++c) {
                if (masked.contains(c) || types[c] == Meta::ImageType)
                    continue;
                const QString value = q.value(c).toString();
                if (types[c] == Meta::FilesType) {
                    for (const auto &id : value.split(',', Qt::SkipEmptyParts)) {
                        const auto file = files.value(id.toInt());
                        if (!file.first.isEmpty()) {
                            row.files.insert(file.first, file.second);
                            row.search += '\n' + file.second;
                        }
                    }
                } else if (types[c] == Meta::ComboboxType) {
                    for (const auto &id : value.split(',', Qt::SkipEmptyParts))
                        row.search += '\n' + options[c].value(id);
                } else {
                    row.search += '\n' + value;
                }
            }
            rows.append(row);
        }
        if (q.lastError().isValid()) {
            error = q.lastError().text();
            return {};
        }
    }
    return rows;
}

namespace {
struct SearchCache {
    QPointer<QSqlDriver> driver;
    QString stamp;
    QList<Record> rows;
    bool indexed = false;
    bool tracking = false;
    quint64 generation = 0;
};
SearchCache cache;
const QString indexConnection = QStringLiteral("rowseed-search-cache");

// total_changes covers this connection, data_version covers other writers.
QString stamp(QSqlDatabase db)
{
    QSqlQuery q(db);
    if (!q.exec("SELECT total_changes(), (SELECT data_version FROM pragma_data_version), "
                "(SELECT schema_version FROM pragma_schema_version)") || !q.next()) return {};
    return q.value(0).toString() + "/" + q.value(1).toString() + "/" + q.value(2).toString();
}

// TEMP triggers follow commits and rollbacks on the desktop connection.
// Changes from other connections and schema changes invalidate the whole cache.
bool trackCollections(QSqlDatabase db)
{
    QSqlQuery q(db);
    if (!q.exec("CREATE TEMP TABLE IF NOT EXISTS rowseed_dirty(cid INTEGER PRIMARY KEY)")
        || !q.exec("DELETE FROM temp.rowseed_dirty")) return false;
    auto watch = [&](QString table, int cid) {
        const auto name = db.driver()->escapeIdentifier(table,QSqlDriver::TableName);
        for (const QString op : {"UPDATE","INSERT","DELETE"}) {
            const auto trigger = db.driver()->escapeIdentifier("rowseed_dirty_"+op+"_"+table,QSqlDriver::TableName);
            if (!q.exec(QString("CREATE TEMP TRIGGER IF NOT EXISTS %1 AFTER %2 ON main.%3 "
                                "BEGIN INSERT INTO rowseed_dirty VALUES(%4) ON CONFLICT DO NOTHING; END")
                        .arg(trigger,op,name,QString::number(cid)))) return false;
        }
        return true;
    };
    if (!watch("files",0) || !watch("collections",0)) return false;
    auto &meta = Meta::getInstance();
    for (const auto &key : meta.getAllCollections()) {
        const auto table = meta.getTableName(key.toInt());
        if (!watch(table,key.toInt()) || !watch(table+"_metadata",key.toInt())) return false;
    }
    return true;
}

// Encode the same order as loadRows (collection ascending, record descending).
// A new record never renumbers another record's FTS document.
qint64 documentId(const Record &row)
{
    return (qint64(row.collection) << 32) | (quint32(INT_MAX) - quint32(row.id));
}

bool refreshCollections(QSqlDatabase db, const QString &before, QString &error)
{
    QSqlQuery q(db);
    if (!q.exec("SELECT cid FROM temp.rowseed_dirty")) return false;
    QSet<int> dirty;
    while (q.next()) dirty.insert(q.value(0).toInt());
    if (dirty.isEmpty() || dirty.contains(0) || q.lastError().isValid()) return false;
    const auto fresh = loadRows(error,dirty);
    if (!error.isEmpty() || stamp(db) != before) return false;
    QList<int> positions;
    for (int i = 0; i < cache.rows.size(); ++i)
        if (dirty.contains(cache.rows.at(i).collection)) positions << i;
    if (cache.indexed) {
        auto index = QSqlDatabase::database(indexConnection);
        QSqlQuery replace(index), remove(index);
        if (!replace.prepare("INSERT OR REPLACE INTO terms(rowid,body) VALUES(?,?)")
            || !remove.prepare("DELETE FROM terms WHERE rowid=?") || !index.transaction()) return false;
        int next = 0;
        for (const auto &row : fresh) {
            const auto key = documentId(row);
            while (next < positions.size() && documentId(cache.rows.at(positions.at(next))) < key) {
                remove.bindValue(0,documentId(cache.rows.at(positions.at(next++))));
                if (!remove.exec()) { index.rollback(); return false; }
            }
            if (next < positions.size() && documentId(cache.rows.at(positions.at(next))) == key) {
                const auto &old = cache.rows.at(positions.at(next++));
                if (old.search == row.search) continue;
            }
            replace.bindValue(0,key);
            replace.bindValue(1,row.search.normalized(QString::NormalizationForm_C).toCaseFolded());
            if (!replace.exec()) { index.rollback(); return false; }
        }
        while (next < positions.size()) {
            remove.bindValue(0,documentId(cache.rows.at(positions.at(next++))));
            if (!remove.exec()) { index.rollback(); return false; }
        }
        if (!index.commit()) { index.rollback(); return false; }
    }
    if (!q.exec("DELETE FROM temp.rowseed_dirty")) return false;
    const auto after = stamp(db);
    if (after.section('/',1) != before.section('/',1)) return false;
    // Replace whole collection ranges, including newly populated or empty ranges.
    if (positions.size() == fresh.size() && dirty.size() == 1) {
        for (int i = 0; i < fresh.size(); ++i) cache.rows[positions.at(i)] = fresh.at(i);
    } else {
        QList<Record> merged;
        merged.reserve(cache.rows.size()-positions.size()+fresh.size());
        int next = 0;
        for (const auto &row : std::as_const(cache.rows)) {
            if (dirty.contains(row.collection)) continue;
            while (next < fresh.size() && fresh.at(next).collection < row.collection)
                merged.append(fresh.at(next++));
            merged.append(row);
        }
        while (next < fresh.size()) merged.append(fresh.at(next++));
        cache.rows.swap(merged);
    }
    cache.stamp = after;
    return true;
}

// Yield between batches so a cold search can still use the ordinary scan.
// Keep the index in a private connection. It never participates in user transactions.

void buildIndex(quint64 generation, int next)
{
    if (!cache.driver || generation != cache.generation) return;
    if (!next) {
        if (QSqlDatabase::contains(indexConnection)) QSqlDatabase::removeDatabase(indexConnection);
        auto db = QSqlDatabase::addDatabase("QSQLITE", indexConnection);
        db.setDatabaseName(":memory:");
        if (!db.open()) return;
        QSqlQuery create(db);
        if (!create.exec("CREATE VIRTUAL TABLE terms USING fts5(body,tokenize='trigram')")) return;
    }
    auto db = QSqlDatabase::database(indexConnection);
    QSqlQuery q(db);
    if (!q.prepare("INSERT INTO terms(rowid,body) VALUES(?,?)") || !db.transaction()) return;
    QElapsedTimer timer;
    timer.start();
    do {
        q.bindValue(0,documentId(cache.rows.at(next)));
        q.bindValue(1,cache.rows.at(next).search.normalized(QString::NormalizationForm_C).toCaseFolded());
        if (!q.exec()) {
            db.rollback();
            return;
        }
        ++next;
    } while (next < cache.rows.size() && timer.elapsed() < 3);
    if (!db.commit()) {
        db.rollback();
        return;
    }
    if (next == cache.rows.size()) cache.indexed = true;
    else QTimer::singleShot(0,cache.driver,[generation,next] { buildIndex(generation,next); });
}
}

bool searchIndexReady()
{
    return cache.driver && cache.indexed;
}

QList<Record> read(QString &error)
{
    error.clear();
    auto db = DatabaseManager::getInstance().getDatabase();
    const auto before = stamp(db);
    if (cache.driver == db.driver() && !before.isEmpty() && cache.stamp == before)
        return cache.rows;
    if (cache.driver == db.driver() && cache.tracking && (cache.indexed || cache.rows.size() < 2000)
        && !before.isEmpty() && before.section('/',1) == cache.stamp.section('/',1)
        && refreshCollections(db,before,error)) {
        if (!cache.indexed && cache.rows.size() >= 2000)
            QTimer::singleShot(0,cache.driver,[generation=cache.generation] { buildIndex(generation,0); });
        return cache.rows;
    }
    const auto generation = cache.generation + 1;
    cache = {};
    cache.generation = generation;
    if (QSqlDatabase::contains(indexConnection)) QSqlDatabase::removeDatabase(indexConnection);
    auto rows = loadRows(error);
    if (!error.isEmpty() || before.isEmpty() || stamp(db) != before) return rows;
    cache.driver = db.driver();
    cache.rows = rows;
    cache.tracking = trackCollections(db);
    cache.stamp = stamp(db);
    if (cache.stamp.section('/',1) != before.section('/',1)) cache.stamp.clear();
    if (rows.size() >= 2000)
        QTimer::singleShot(0,cache.driver,[generation] { buildIndex(generation,0); });
    return rows;
}

QList<int> matching(const QList<Record> &rows, const QString &term, bool accents)
{
    QList<int> hits;
    const auto folded=term.normalized(QString::NormalizationForm_C).toCaseFolded();
    const QRegularExpression matcher(SearchText::pattern(term,accents));
    const auto matches = [&](const QString &value) {
        return accents ? matcher.match(value).hasMatch()
                       : value.normalized(QString::NormalizationForm_C).toCaseFolded().contains(folded);
    };
    if (!accents && rows.size() >= 2000 && folded.size() >= 3 && !term.contains(QChar::Null)
        && rows.constData() == cache.rows.constData() && cache.driver) {
        if (cache.indexed && folded.toUcs4().size() >= 3) {
            QSqlQuery q(QSqlDatabase::database(indexConnection));
            q.prepare("SELECT rowid FROM terms WHERE body MATCH ? ORDER BY rowid");
            // A short interior phrase avoids intersecting long runs of common
            // prefix/suffix trigrams. Check the full literal against each candidate.
            QString candidate = folded;
            const auto scalars = candidate.toUcs4();
            if (scalars.size() > 10)
                candidate = QString::fromUcs4(scalars.constData()+(scalars.size()-6)/2,6);
            q.addBindValue(QStringLiteral("\"") + candidate.replace("\"", "\"\"") + "\"");
            if (q.exec()) {
                while (q.next()) {
                    const auto key = q.value(0).toLongLong();
                    const auto hit = std::lower_bound(rows.cbegin(),rows.cend(),key,
                        [](const Record &row,qint64 id) { return documentId(row) < id; });
                    if (hit != rows.cend() && documentId(*hit) == key && matches(hit->search))
                        hits << int(hit-rows.cbegin());
                }
                if (!q.lastError().isValid()) return hits;
                hits.clear();
            }
        }
    }
    for (int i = 0; i < rows.size(); ++i)
        if (matches(rows.at(i).search)) hits << i;
    return hits;
}

static QString change(const QList<Record> &rows, bool grouping, QString remove, QString add, QList<Record> *undo = nullptr, bool restoring = false)
{
    auto db = DatabaseManager::getInstance().getDatabase();
    auto &meta = Meta::getInstance();
    if (!db.transaction())
        return db.lastError().text();
    auto fail = [&](const QString &reason) {
        db.rollback();
        return reason;
    };
    for (const auto &row : rows) {
        const int column = grouping ? row.groupColumn : row.tagColumn;
        if (!column || (grouping && !row.choices.contains(add)))
            return fail("Select records with a Tags text field or a valid board choice.");
        QString value = add;
        if (restoring) {
            value = row.tags;
        } else if (!grouping) {
            QStringList tags;
            bool found = false;
            for (const auto &part : row.tags.split(',', Qt::SkipEmptyParts)) {
                const QString tag = part.trimmed();
                if (!remove.isEmpty() && tag.compare(remove, Qt::CaseInsensitive) == 0) {
                    found = true;
                    if (!add.isEmpty() && !tags.contains(add, Qt::CaseInsensitive))
                        tags << add;
                } else if (!tag.isEmpty() && !tags.contains(tag, Qt::CaseInsensitive))
                    tags << tag;
            }
            if (!remove.isEmpty() && !found)
                continue;
            if (!add.isEmpty() && !tags.contains(add, Qt::CaseInsensitive))
                tags << add;
            value = tags.join(", ");
        }
        const auto edit = meta.getFieldProperties(Meta::EditProperty, column, row.collection);
        const auto display = meta.getFieldProperties(Meta::DisplayProperty, column, row.collection);
        const auto reason = FormWidgetValidator::strictError(meta.getFieldType(column, row.collection), value, edit, display);
        if (!reason.isEmpty())
            return fail(reason);
        if (value.isEmpty() && MetadataPropertiesParser(edit).getValue("noEmpty") == "1")
            return fail("A required field cannot be empty.");
        QString set = QString("\"%1\"=?").arg(column);
        if (row.modified)
            set += QString(", \"%1\"=?").arg(row.modified);
        QSqlQuery q(db);
        q.prepare(QString("UPDATE %1 SET %2 WHERE _id=? AND \"%3\" IS ?")
                  .arg(tableName(db, row.collection), set).arg(column));
        q.addBindValue(restoring ? row.originalTags : QVariant(value));
        if (row.modified)
            q.addBindValue(QDateTime::currentDateTime().toString(Qt::ISODateWithMs));
        q.addBindValue(row.id);
        q.addBindValue(grouping ? row.oldGroup : row.oldTags);
        if (!q.exec())
            return fail(q.lastError().text());
        if (q.numRowsAffected() != 1)
            return fail("A record changed. Reopen Explore and try again.");
        if (undo) {
            auto before = row;
            before.originalTags = row.oldTags;
            before.oldTags = value;
            undo->append(before);
        }
    }
    if (!db.commit())
        return fail(db.lastError().text());
    return {};
}

QString editTags(const QList<Record> &rows, QString remove, QString add, QList<Record> *undo)
{
    if ((remove.trimmed().isEmpty() && add.trimmed().isEmpty()) || remove.contains(',') || add.contains(','))
        return "Enter one tag at a time.";
    QList<Record> previous;
    const auto error = change(rows, false, remove.trimmed(), add.trimmed(), undo ? &previous : nullptr);
    if (error.isEmpty() && undo) *undo = previous;
    return error;
}

QString undoTags(const QList<Record> &rows)
{
    return change(rows, false, {}, {}, nullptr, true);
}

QString move(const Record &record, const QString &choice)
{
    return change({record}, true, {}, choice);
}

Analysis inspect(const QString &path)
{
    Analysis result;
    QFile file(path);
    const QFileInfo info(file);
    if (!info.isFile() || info.isSymLink() || !info.isReadable()) {
        result.description = "Unavailable";
        return result;
    }
    const auto identity = path.toUtf8() + ':' + QByteArray::number(info.size())
        + ':' + QByteArray::number(info.lastModified().toMSecsSinceEpoch());
    const QDir cacheDir(QStandardPaths::writableLocation(QStandardPaths::CacheLocation) + "/analysis-v1");
    const auto key = QCryptographicHash::hash(identity, QCryptographicHash::Sha256).toHex();
    const auto location = cacheDir.filePath(QString::fromLatin1(key));
    QFile cached(location);
    if (cached.open(QIODevice::ReadOnly) && cached.size() < 1024*1024) {
        QDataStream in(&cached);
        in >> result.digest >> result.bytes >> result.size >> result.preview >> result.description;
        if (in.status() == QDataStream::Ok && result.digest.size() == 32 && result.bytes == info.size())
            return result;
        result = {};
    }
    cached.close();
    QCryptographicHash hash(QCryptographicHash::Sha256);
    if (!QFileInfo(path).isFile() || file.symLinkTarget().size() || !file.open(QIODevice::ReadOnly)
            || !hash.addData(&file) || file.error() != QFile::NoError) {
        result.description = "Unavailable";
        return result;
    }
    result.digest = hash.result();
    result.bytes = file.size();
    result.description = QLocale().formattedDataSize(result.bytes);
    QImageReader reader(path);
    reader.setAutoTransform(true);
    result.size = reader.size();
    if (result.size.isValid()) {
        result.description += QString("  ·  %1  ·  %2 × %3").arg(QString::fromLatin1(reader.format()).toUpper())
                .arg(result.size.width()).arg(result.size.height());
        if (qint64(result.size.width()) * result.size.height() <= 64000000) {
            reader.setScaledSize(result.size.scaled(160, 160, Qt::KeepAspectRatio));
            result.preview = reader.read();
        }
    }
    QSaveFile output(location);
    if (QDir().mkpath(cacheDir.path()) && output.open(QIODevice::WriteOnly)) {
        QDataStream out(&output);
        out << result.digest << result.bytes << result.size << result.preview << result.description;
        if (out.status() == QDataStream::Ok) output.commit();
    }
    return result;
}

bool Analysis::similar(const Analysis &other) const
{
    if (preview.isNull() || other.preview.isNull())
        return false;
    const auto a = preview.scaled(12, 12, Qt::IgnoreAspectRatio, Qt::SmoothTransformation);
    const auto b = other.preview.scaled(12, 12, Qt::IgnoreAspectRatio, Qt::SmoothTransformation);
    int distance = 0;
    for (int y = 0; y < 12; ++y) {
        for (int x = 0; x < 12; ++x) {
            const auto p = a.pixel(x, y), q = b.pixel(x, y);
            distance += qAbs(qRed(p)-qRed(q)) + qAbs(qGreen(p)-qGreen(q)) +
                        qAbs(qBlue(p)-qBlue(q)) + qAbs(qAlpha(p)-qAlpha(q));
        }
    }
    return distance <= 12 * 12 * 3 * 22;
}
}

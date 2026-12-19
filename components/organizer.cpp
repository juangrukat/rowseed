#include "organizer.h"
#include "collectionpreferences.h"
#include "databasemanager.h"
#include "filemanager.h"
#include "metadataengine.h"
#include "../utils/cascadechoices.h"
#include "../utils/formwidgetvalidator.h"
#include "../utils/metadatapropertiesparser.h"

#include <QCryptographicHash>
#include <QFileInfo>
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

static QMap<QString, QString> choices(const QString &display)
{
    if (CascadeChoices::enabled(display))
        return CascadeChoices::paths(CascadeChoices::tree(display));
    QMap<QString, QString> labels;
    for (auto item : MetadataPropertiesParser(display).getValue("items").split(',', Qt::SkipEmptyParts)) {
        item.replace("\\comma", ",").replace("\\colon", ":").replace("\\semicolon", ";")
                .replace("\\doublequote", "\"").replace("\\singlequote", "'");
        labels.insert(QString::number(labels.size()), item);
    }
    return labels;
}

QList<Record> read(QString &error)
{
    error.clear();
    auto db = DatabaseManager::getInstance().getDatabase();
    auto &meta = Meta::getInstance();
    QList<Record> rows;
    QSqlQuery q(db);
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
    for (const auto &key : meta.getAllCollections()) {
        const int cid = key.toInt();
        Record base;
        base.collection = cid;
        base.name = meta.getCollectionName(cid);
        const auto roles = CollectionPreferences::load(cid, "library", "fields");
        const int count = meta.getFieldCount(cid);
        int title = 0, date = 0;
        QMap<int, QMap<QString, QString>> options;
        QVector<Meta::FieldType> types(count);
        for (int c = 1; c < count; ++c) {
            const auto type = types[c] = meta.getFieldType(c, cid);
            const auto name = meta.getFieldName(c, cid);
            if (type == Meta::TextType) {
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
                options[c] = choices(display);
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
                if (types[c] == Meta::ImageType)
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

static QString change(const QList<Record> &rows, bool grouping, QString remove, QString add)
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
        if (!grouping) {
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
        q.addBindValue(value);
        if (row.modified)
            q.addBindValue(QDateTime::currentDateTime().toString(Qt::ISODateWithMs));
        q.addBindValue(row.id);
        q.addBindValue(grouping ? row.oldGroup : row.oldTags);
        if (!q.exec())
            return fail(q.lastError().text());
        if (q.numRowsAffected() != 1)
            return fail("A record changed. Reopen Explore and try again.");
    }
    if (!db.commit())
        return fail(db.lastError().text());
    return {};
}

QString editTags(const QList<Record> &rows, QString remove, QString add)
{
    if ((remove.trimmed().isEmpty() && add.trimmed().isEmpty()) || remove.contains(',') || add.contains(','))
        return "Enter one tag at a time.";
    return change(rows, false, remove.trimmed(), add.trimmed());
}

QString move(const Record &record, const QString &choice)
{
    return change({record}, true, {}, choice);
}

Analysis inspect(const QString &path)
{
    Analysis result;
    QFile file(path);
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

#include "schemaviews.h"
#include "metadataengine.h"
#include "../utils/metadatapropertiesparser.h"

#include <QtCore/QSet>
#include <QtCore/QStringList>
#include <QtCore/QVariant>
#include <QtCore/QVector>
#include <QtSql/QSqlDatabase>
#include <QtSql/QSqlQuery>

namespace SchemaViews {

namespace {

constexpr const char *kAgentViewsInfoKey = "agent_views";
constexpr const char *kCollectionsView = "rowseed_collections";
constexpr const char *kFieldsView = "rowseed_fields";
constexpr const char *kSchemaDocsView = "rowseed_schema_docs";

QString sqlLiteral(const QString &value)
{
    QString clean = value;
    clean.remove(QChar('\0'));
    clean.replace(QLatin1Char('\''), QStringLiteral("''"));
    return QLatin1Char('\'') + clean + QLatin1Char('\'');
}

QString sqlIdent(const QString &name)
{
    QString clean = name;
    clean.remove(QChar('\0'));
    clean.replace(QLatin1Char('"'), QStringLiteral("\"\""));
    return QLatin1Char('"') + clean + QLatin1Char('"');
}

} // namespace

QString resolveFieldTypeName(int rawType, const QString &displayProps, const QString &editProps)
{
    const auto type = static_cast<MetadataEngine::FieldType>(rawType);
    MetadataPropertiesParser display(displayProps);
    MetadataPropertiesParser edit(editProps);

    switch (type) {
    case MetadataEngine::TextType:
        if (display.getValue("phone") == "1") return QStringLiteral("phone");
        if (display.getValue("markdown") == "1") return QStringLiteral("markdown");
        if (display.getValue("location") == "1") return QStringLiteral("location");
        if (display.getValue("section") == "1") return QStringLiteral("section");
        if (display.getValue("calc") == "1") return QStringLiteral("calculation");
        if (display.getValue("link") == "1") return QStringLiteral("link");
        if (display.getValue("duration") == "1") return QStringLiteral("duration");
        if (display.getValue("dateRange") == "1") return QStringLiteral("date_range");
        if (display.getValue("tags") == "1") return QStringLiteral("tags");
        if (display.getValue("color") == "1") return QStringLiteral("color");
        if (display.getValue("barcode") == "1") return QStringLiteral("barcode");
        if (display.getValue("code") == "1") return QStringLiteral("code");
        if (display.getValue("secret") == "1") return QStringLiteral("secret");
        if (display.getValue("uuid") == "1") return QStringLiteral("uuid");
        if (display.getValue("lookup") == "1") return QStringLiteral("lookup");
        if (display.getValue("rollup") == "1") return QStringLiteral("rollup");
        if (display.getValue("button") == "1") return QStringLiteral("button");
        if (display.getValue("subtable") == "1") return QStringLiteral("subtable");
        if (edit.getValue("autoInc") == "1") return QStringLiteral("autonumber");
        return QStringLiteral("text");
    case MetadataEngine::NumericType: {
        const QString mode = display.getValue("displayMode");
        if (mode == "currency") return QStringLiteral("currency");
        if (mode == "percentage") return QStringLiteral("percent");
        if (edit.getValue("autoInc") == "1") return QStringLiteral("autonumber");
        return QStringLiteral("number");
    }
    case MetadataEngine::DateType:
        return QStringLiteral("date");
    case MetadataEngine::CreationDateType:
        return QStringLiteral("created");
    case MetadataEngine::ModDateType:
        return QStringLiteral("modified");
    case MetadataEngine::CheckboxType:
        return QStringLiteral("checkbox");
    case MetadataEngine::ComboboxType:
        if (!display.getValue("cascade").isEmpty()) return QStringLiteral("cascade");
        if (display.getValue("multiSelect") == "1") return QStringLiteral("multi_choice");
        return QStringLiteral("choice");
    case MetadataEngine::ProgressType:
        return display.getValue("rating") == "1" ? QStringLiteral("rating") : QStringLiteral("progress");
    case MetadataEngine::ImageType:
        return display.getValue("signature") == "1" ? QStringLiteral("signature") : QStringLiteral("image");
    case MetadataEngine::FilesType:
        if (display.getValue("gallery") == "1") return QStringLiteral("gallery");
        if (display.getValue("audio") == "1") return QStringLiteral("audio");
        if (display.getValue("video") == "1") return QStringLiteral("video");
        return QStringLiteral("files");
    case MetadataEngine::URLTextType:
        return QStringLiteral("url");
    case MetadataEngine::EmailTextType:
        return QStringLiteral("email");
    }
    return QStringLiteral("unknown");
}

namespace {

struct FieldSpec {
    int columnIndex = 0;
    int stableFieldId = 0;
    QString fieldName;
    QString columnName;
    int rawType = 0;
    QString typeName;
    QString displayProps;
    QString editProps;
    QStringList choiceItems;
    bool multiSelect = false;
};

struct CollectionSpec {
    int id = 0;
    QString name;
    QString slug;
    QString viewName;
    QString tableName;
    int order = 0;
    QVector<FieldSpec> fields;
};

QSet<QString> existingTables(const QSqlDatabase &db)
{
    QSet<QString> tables;
    QSqlQuery query(db);
    if (query.exec(QStringLiteral("SELECT name FROM sqlite_master WHERE type='table'"))) {
        while (query.next())
            tables.insert(query.value(0).toString());
    }
    return tables;
}

QVector<CollectionSpec> loadCollections(const QSqlDatabase &db)
{
    QVector<CollectionSpec> result;
    const QSet<QString> tables = existingTables(db);
    if (!tables.contains(QStringLiteral("collections")))
        return result;

    QSqlQuery query(db);
    if (!query.exec(QStringLiteral(
            "SELECT _id, name, table_name, c_order FROM collections "
            "WHERE type=1 ORDER BY c_order ASC, _id ASC"))) {
        return result;
    }

    QSet<QString> usedViews;
    while (query.next()) {
        const int id = query.value(0).toInt();
        const QString name = query.value(1).toString();
        const QString table = query.value(2).toString();
        const int order = query.value(3).toInt();
        if (table.isEmpty() || !tables.contains(table) || !tables.contains(table + QStringLiteral("_metadata")))
            continue;

        QString slug = slugify(name, QStringLiteral("collection_%1").arg(id));
        QString viewName = QStringLiteral("v_") + slug;
        if (usedViews.contains(viewName)) {
            slug = QStringLiteral("%1_%2").arg(slug).arg(id);
            viewName = QStringLiteral("v_") + slug;
        }
        usedViews.insert(viewName);

        CollectionSpec spec;
        spec.id = id;
        spec.name = name;
        spec.slug = slug;
        spec.viewName = viewName;
        spec.tableName = table;
        spec.order = order;

        QHash<QString, QString> meta;
        QHash<QString, int> metaIds;
        QSqlQuery mq(db);
        if (mq.exec(QStringLiteral("SELECT _id, key, value FROM %1").arg(sqlIdent(table + QStringLiteral("_metadata"))))) {
            while (mq.next()) {
                const QString key = mq.value(1).toString();
                meta.insert(key, mq.value(2).toString());
                metaIds.insert(key, mq.value(0).toInt());
            }
        }

        const int columnCount = meta.value(QStringLiteral("column_count")).toInt();
        QSet<QString> usedColumns;
        usedColumns.insert(QStringLiteral("_id"));

        for (int col = 1; col < columnCount; ++col) {
            const QString prefix = QStringLiteral("col%1_").arg(col);
            const QString fieldName = meta.value(prefix + QStringLiteral("name"));
            const int rawType = meta.value(prefix + QStringLiteral("type")).toInt();
            const QString displayProps = meta.value(prefix + QStringLiteral("display"));
            const QString editProps = meta.value(prefix + QStringLiteral("edit"));

            QString colSlug = slugify(fieldName, QStringLiteral("col_%1").arg(col));
            if (!colSlug.isEmpty() && colSlug.at(0).isDigit())
                colSlug.prepend(QStringLiteral("f_"));
            if (usedColumns.contains(colSlug))
                colSlug = QStringLiteral("%1_%2").arg(colSlug).arg(col);
            usedColumns.insert(colSlug);

            FieldSpec field;
            field.columnIndex = col;
            field.stableFieldId = metaIds.value(prefix + QStringLiteral("type"), 0);
            field.fieldName = fieldName;
            field.columnName = colSlug;
            field.rawType = rawType;
            field.typeName = resolveFieldTypeName(rawType, displayProps, editProps);
            field.displayProps = displayProps;
            field.editProps = editProps;

            if (rawType == static_cast<int>(MetadataEngine::ComboboxType)) {
                MetadataPropertiesParser parser(displayProps);
                field.multiSelect = (parser.getValue("multiSelect") == "1");
                const QString items = parser.getValue("items");
                if (!items.isEmpty()) {
                    const QStringList rawItems = items.split(QLatin1Char(','), Qt::SkipEmptyParts);
                    for (QString label : rawItems) {
                        label.replace(QStringLiteral("\\comma"), QStringLiteral(","))
                             .replace(QStringLiteral("\\colon"), QStringLiteral(":"))
                             .replace(QStringLiteral("\\semicolon"), QStringLiteral(";"))
                             .replace(QStringLiteral("\\doublequote"), QStringLiteral("\""))
                             .replace(QStringLiteral("\\singlequote"), QStringLiteral("'"));
                        field.choiceItems.append(label);
                    }
                }
            }

            spec.fields.append(field);
        }

        result.append(spec);
    }

    return result;
}

QString buildCollectionViewSql(const CollectionSpec &spec)
{
    QStringList selectExprs;
    selectExprs.append(QStringLiteral("\"_id\""));

    for (const auto &field : spec.fields) {
        const QString rawCol = sqlIdent(QString::number(field.columnIndex));
        const QString alias = sqlIdent(field.columnName);
        if (field.typeName == "secret") {
            selectExprs.append(QStringLiteral("NULL AS %1").arg(alias));
        } else if (!field.multiSelect && !field.choiceItems.isEmpty()) {
            QString expr = QStringLiteral("CASE CAST(%1 AS TEXT)").arg(rawCol);
            for (int i = 0; i < field.choiceItems.size(); ++i) {
                expr += QStringLiteral(" WHEN '%1' THEN %2")
                            .arg(i)
                            .arg(sqlLiteral(field.choiceItems.at(i)));
            }
            expr += QStringLiteral(" ELSE CAST(%1 AS TEXT) END AS %2").arg(rawCol, alias);
            selectExprs.append(expr);
        } else {
            selectExprs.append(QStringLiteral("%1 AS %2").arg(rawCol, alias));
        }
    }

    return QStringLiteral("CREATE VIEW %1 AS SELECT %2 FROM %3")
        .arg(sqlIdent(spec.viewName), selectExprs.join(QStringLiteral(", ")), sqlIdent(spec.tableName));
}

QString buildCollectionsCatalogViewSql(const QVector<CollectionSpec> &collections)
{
    if (collections.isEmpty()) {
        return QStringLiteral(
            "CREATE VIEW \"rowseed_collections\" AS "
            "SELECT CAST(NULL AS INTEGER) AS collection_id, "
            "CAST(NULL AS TEXT) AS name, "
            "CAST(NULL AS TEXT) AS slug, "
            "CAST(NULL AS TEXT) AS view_name, "
            "CAST(NULL AS TEXT) AS table_name, "
            "CAST(NULL AS INTEGER) AS c_order, "
            "CAST(NULL AS INTEGER) AS field_count "
            "WHERE 0");
    }

    QStringList rows;
    for (const auto &c : collections) {
        rows.append(QStringLiteral(
            "SELECT %1 AS collection_id, %2 AS name, %3 AS slug, %4 AS view_name, "
            "%5 AS table_name, %6 AS c_order, %7 AS field_count")
                .arg(c.id)
                .arg(sqlLiteral(c.name))
                .arg(sqlLiteral(c.slug))
                .arg(sqlLiteral(c.viewName))
                .arg(sqlLiteral(c.tableName))
                .arg(c.order)
                .arg(c.fields.size()));
    }
    return QStringLiteral("CREATE VIEW \"rowseed_collections\" AS ") + rows.join(QStringLiteral(" UNION ALL "));
}

QString formatChoicesList(const QStringList &items)
{
    QStringList parts;
    for (int i = 0; i < items.size(); ++i)
        parts.append(QStringLiteral("%1=%2").arg(i).arg(items.at(i)));
    return parts.join(QStringLiteral(", "));
}

QString buildFieldsCatalogViewSql(const QVector<CollectionSpec> &collections)
{
    QStringList rows;
    for (const auto &c : collections) {
        for (const auto &f : c.fields) {
            const QString choicesSql = f.choiceItems.isEmpty()
                ? QStringLiteral("CAST(NULL AS TEXT)")
                : sqlLiteral(formatChoicesList(f.choiceItems));
            const QString displaySql = f.displayProps.isEmpty()
                ? QStringLiteral("CAST(NULL AS TEXT)")
                : sqlLiteral(f.displayProps);
            const QString editSql = f.typeName == "secret" || f.editProps.isEmpty()
                ? QStringLiteral("CAST(NULL AS TEXT)")
                : sqlLiteral(f.editProps);

            rows.append(QStringLiteral(
                "SELECT %1 AS collection_id, %2 AS collection_name, %3 AS view_name, "
                "%4 AS column_index, %5 AS field_id, %6 AS field_name, %7 AS column_name, "
                "%8 AS field_type, %9 AS sql_column, %10 AS choices, "
                "%11 AS display_properties, %12 AS edit_properties")
                    .arg(c.id)
                    .arg(sqlLiteral(c.name))
                    .arg(sqlLiteral(c.viewName))
                    .arg(f.columnIndex)
                    .arg(f.stableFieldId)
                    .arg(sqlLiteral(f.fieldName))
                    .arg(sqlLiteral(f.columnName))
                    .arg(sqlLiteral(f.typeName))
                    .arg(sqlLiteral(QString::number(f.columnIndex)))
                    .arg(choicesSql)
                    .arg(displaySql)
                    .arg(editSql));
        }
    }

    if (rows.isEmpty()) {
        return QStringLiteral(
            "CREATE VIEW \"rowseed_fields\" AS "
            "SELECT CAST(NULL AS INTEGER) AS collection_id, "
            "CAST(NULL AS TEXT) AS collection_name, "
            "CAST(NULL AS TEXT) AS view_name, "
            "CAST(NULL AS INTEGER) AS column_index, "
            "CAST(NULL AS INTEGER) AS field_id, "
            "CAST(NULL AS TEXT) AS field_name, "
            "CAST(NULL AS TEXT) AS column_name, "
            "CAST(NULL AS TEXT) AS field_type, "
            "CAST(NULL AS TEXT) AS sql_column, "
            "CAST(NULL AS TEXT) AS choices, "
            "CAST(NULL AS TEXT) AS display_properties, "
            "CAST(NULL AS TEXT) AS edit_properties "
            "WHERE 0");
    }

    return QStringLiteral("CREATE VIEW \"rowseed_fields\" AS ") + rows.join(QStringLiteral(" UNION ALL "));
}

QString buildSchemaDocsViewSql()
{
    struct DocRow {
        const char *topic;
        const char *summary;
        const char *exampleSql;
    };
    static const DocRow kDocs[] = {
        {
            "overview",
            "Rowseed stores each collection in a hex-named SQLite table with numbered columns (\"1\", \"2\", ...). "
            "Use the auto-synced human-readable v_<slug> views instead of raw hex tables.",
            "SELECT * FROM rowseed_collections;"
        },
        {
            "duckdb",
            "Always run SET sqlite_all_varchar=true; before querying collection views in DuckDB. "
            "SQLite dynamic typing allows floats and multi-select CSV strings inside INTEGER columns.",
            "SET sqlite_all_varchar=true; SELECT * FROM rowseed_collections;"
        },
        {
            "discover_fields",
            "Query rowseed_fields to inspect column_name, field_type, stable field_id, and 0-based choice mappings.",
            "SELECT view_name, column_name, field_type, choices FROM rowseed_fields ORDER BY collection_id, column_index;"
        },
        {
            "choices",
            "Single-select choice fields are decoded to human-readable labels in v_<slug>. "
            "Multi-select choice fields store comma-separated 0-based indexes; decode with rowseed_fields.choices.",
            "SELECT view_name, column_name, choices FROM rowseed_fields WHERE choices IS NOT NULL;"
        },
        {
            "files",
            "Image and file fields store _id references (or comma-separated IDs) into the files table. "
            "Actual attachment files live in the files/ directory next to data.db under files.hash_name.",
            "SELECT _id, name, hash_name, date_added FROM files ORDER BY _id;"
        },
        {
            "writes",
            "Use duckdb -readonly for read queries. Perform writes through Rowseed MCP tools so validation, "
            "formulas, revisions, views, and the live desktop UI stay in sync.",
            "SELECT name, view_name, field_count FROM rowseed_collections ORDER BY c_order;"
        }
    };

    QStringList rows;
    for (const auto &doc : kDocs) {
        rows.append(QStringLiteral("SELECT %1 AS topic, %2 AS summary, %3 AS example_sql")
                        .arg(sqlLiteral(QString::fromUtf8(doc.topic)),
                             sqlLiteral(QString::fromUtf8(doc.summary)),
                             sqlLiteral(QString::fromUtf8(doc.exampleSql))));
    }
    return QStringLiteral("CREATE VIEW \"rowseed_schema_docs\" AS ") + rows.join(QStringLiteral(" UNION ALL "));
}

} // namespace

QString slugify(const QString &name, const QString &fallbackPrefix)
{
    const QString decomposed = name.normalized(QString::NormalizationForm_KD);
    QString out;
    out.reserve(decomposed.size());
    bool lastUnderscore = true;

    for (const QChar ch : decomposed) {
        if (ch.category() == QChar::Mark_NonSpacing)
            continue;
        const QChar lower = ch.toLower();
        if ((lower >= QLatin1Char('a') && lower <= QLatin1Char('z')) ||
            (lower >= QLatin1Char('0') && lower <= QLatin1Char('9'))) {
            out.append(lower);
            lastUnderscore = false;
        } else if (!lastUnderscore) {
            out.append(QLatin1Char('_'));
            lastUnderscore = true;
        }
    }

    while (out.endsWith(QLatin1Char('_')))
        out.chop(1);

    if (out.isEmpty())
        return fallbackPrefix;
    return out;
}

QHash<int, QString> collectionViewNames(const QSqlDatabase &db)
{
    QHash<int, QString> map;
    if (!db.isOpen())
        return map;
    const auto specs = loadCollections(db);
    for (const auto &spec : specs)
        map.insert(spec.id, spec.viewName);
    return map;
}

bool sync(const QSqlDatabase &db)
{
    if (!db.isOpen())
        return false;

    const QSet<QString> tables = existingTables(db);
    if (!tables.contains(QStringLiteral("collections")) || !tables.contains(QStringLiteral("symphytum_info")))
        return false;

    QSqlDatabase mutableDb = db;
    const bool startedTx = mutableDb.transaction();
    QSqlQuery query(mutableDb);

    QSet<QString> viewsToDrop;
    viewsToDrop.insert(QString::fromLatin1(kCollectionsView));
    viewsToDrop.insert(QString::fromLatin1(kFieldsView));
    viewsToDrop.insert(QString::fromLatin1(kSchemaDocsView));

    query.prepare(QStringLiteral("SELECT value FROM symphytum_info WHERE key=?"));
    query.addBindValue(QString::fromLatin1(kAgentViewsInfoKey));
    if (query.exec() && query.next()) {
        const QStringList oldViews = query.value(0).toString().split(QLatin1Char(','), Qt::SkipEmptyParts);
        for (const QString &view : oldViews)
            viewsToDrop.insert(view.trimmed());
    }

    const QVector<CollectionSpec> collections = loadCollections(mutableDb);
    QStringList managedViews;
    for (const auto &c : collections) {
        viewsToDrop.insert(c.viewName);
        managedViews.append(c.viewName);
    }
    managedViews.append(QString::fromLatin1(kCollectionsView));
    managedViews.append(QString::fromLatin1(kFieldsView));
    managedViews.append(QString::fromLatin1(kSchemaDocsView));

    bool ok = true;
    for (const QString &view : viewsToDrop) {
        if (!view.isEmpty())
            ok &= query.exec(QStringLiteral("DROP VIEW IF EXISTS %1").arg(sqlIdent(view)));
    }

    for (const auto &c : collections)
        ok &= query.exec(buildCollectionViewSql(c));

    ok &= query.exec(buildCollectionsCatalogViewSql(collections));
    ok &= query.exec(buildFieldsCatalogViewSql(collections));
    ok &= query.exec(buildSchemaDocsViewSql());

    if (ok) {
        query.prepare(QStringLiteral("DELETE FROM symphytum_info WHERE key=?"));
        query.addBindValue(QString::fromLatin1(kAgentViewsInfoKey));
        ok &= query.exec();
    }
    if (ok) {
        query.prepare(QStringLiteral("INSERT INTO symphytum_info (key, value) VALUES (?, ?)"));
        query.addBindValue(QString::fromLatin1(kAgentViewsInfoKey));
        query.addBindValue(managedViews.join(QLatin1Char(',')));
        ok &= query.exec();
    }

    if (startedTx) {
        if (ok)
            return mutableDb.commit();
        mutableDb.rollback();
        return false;
    }
    return ok;
}

} // namespace SchemaViews

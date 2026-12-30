#ifndef SCHEMAVIEWS_H
#define SCHEMAVIEWS_H

#include <QtCore/QString>
#include <QtCore/QHash>

class QSqlDatabase;

namespace SchemaViews {
QString resolveFieldTypeName(int rawType, const QString &displayProps, const QString &editProps);

/**
 * Convert an arbitrary collection or field display name into a deterministic,
 * lowercase ASCII snake_case SQL identifier fragment.
 */
QString slugify(const QString &name, const QString &fallbackPrefix = QStringLiteral("item"));

/**
 * Rebuild all Rowseed-managed human-readable collection views (v_<slug>) and
 * schema catalog/documentation views (rowseed_collections, rowseed_fields,
 * rowseed_schema_docs) in the given SQLite database.
 *
 * Safe to call repeatedly; leaves non-Rowseed views untouched and never alters
 * user data tables or db_version.
 */
bool sync(const QSqlDatabase &db);

/**
 * Return a map of collection_id -> view_name (e.g. "v_movie_tv_watchlist")
 * for all standard collections currently present in the database.
 */
QHash<int, QString> collectionViewNames(const QSqlDatabase &db);

} // namespace SchemaViews

#endif // SCHEMAVIEWS_H

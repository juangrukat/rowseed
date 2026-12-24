# Agent Data Access Guide

Rowseed stores each workspace in a local SQLite database (`data.db`, by default at `~/Documents/Rowseed/data.db`) with attachments in the sibling `files/` directory.

Historically, Rowseed's underlying collection tables use random hex names (e.g. `cf51b84e8953c482abd2f0959daa5a7ca`) and numbered columns (`"1"`, `"2"`, ...), with field metadata in `<table_name>_metadata`.

To make read-only exploration and automation effortless for agents (via `duckdb`, `sqlite3`, or MCP), Rowseed automatically maintains **human-readable SQLite views and schema catalog views** inside `data.db` on startup and on every collection/field change.

## Quick start with DuckDB

Always open `data.db` with `-readonly` and enable `SET sqlite_all_varchar=true;` before querying collection views (SQLite's dynamic typing allows floats and multi-select CSV strings inside `INTEGER`-declared columns, which DuckDB's strict SQLite scanner rejects otherwise):

```bash
# 1. Discover collections and their stable view names
duckdb -readonly ~/Documents/Rowseed/data.db -list -c "
SELECT collection_id, name, view_name, field_count FROM rowseed_collections;
"

# 2. Inspect schema docs embedded directly in data.db
duckdb -readonly ~/Documents/Rowseed/data.db -list -c "
SELECT topic, summary, example_sql FROM rowseed_schema_docs;
"

# 3. Inspect columns, types, stable field IDs, and choice mappings
duckdb -readonly ~/Documents/Rowseed/data.db -list -c "
SELECT view_name, column_index, field_id, column_name, field_type, choices
FROM rowseed_fields
ORDER BY collection_id, column_index;
"

# 4. Query a collection by its human-readable view and column names
duckdb -readonly ~/Documents/Rowseed/data.db -list -c "
SET sqlite_all_varchar=true;
SELECT _id, title, type, year, status, my_rating
FROM v_movie_tv_watchlist
LIMIT 20;
"
```

## Managed views

| View | Purpose |
| --- | --- |
| `v_<slug>` | One human-readable view per collection. Single-select choice fields are automatically decoded from 0-based indexes to their display labels. |
| `rowseed_collections` | Catalog of all collections: `collection_id`, `name`, `slug`, `view_name`, `table_name`, `c_order`, `field_count`. |
| `rowseed_fields` | Catalog of all fields across collections: `collection_id`, `collection_name`, `view_name`, `column_index`, `field_id` (stable MCP ID), `field_name`, `column_name`, `field_type`, `sql_column`, `choices`, `display_properties`, `edit_properties`. |
| `rowseed_schema_docs` | Built-in usage notes and example SQL queries stored inside `data.db`. |

### Stable naming rules

- Collection view names: `v_` + lowercase ASCII `snake_case` slug of the collection name (accents stripped, non-alphanumeric runs collapsed to `_`). Collisions are disambiguated with `_<collection_id>`.
- Column names: lowercase ASCII `snake_case` slug of the field name. Leading digits are prefixed with `f_`; collisions within a collection are disambiguated with `_<column_index>`.
- Single-select choice fields decode 0-based indexes directly to labels (e.g. `0` -> `To Watch`).
- Multi-select choice fields retain their comma-separated 0-based index string (e.g. `0,1`); decode using `rowseed_fields.choices`.
- Image and file fields store `_id` references (or comma-separated IDs) into the `files` table, whose `hash_name` maps to files inside the sibling `files/` directory.
- Managed views are tracked in `symphytum_info` (`key = 'agent_views'`); any user-created custom views are left untouched.

## Reads vs. writes

- **Reads:** Use `duckdb -readonly ~/Documents/Rowseed/data.db -list -c "..."` (fast, zero UI dependency, works over SSH).
- **Writes:** Use the Rowseed MCP tools (`insert_record`, `update_record`, `batch_records`, `bulk_update`, `create_collection`, etc.) when Rowseed is running so field validation, formulas, revisions, managed views, and the live desktop UI stay in sync.
- **MCP alignment:** `list_collections` and `describe_collection` also return each collection's `view_name`.

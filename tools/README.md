# Rowseed MCP and local automation

An MCP client can work with the workspace open in Rowseed. It can build collections from templates, inspect spreadsheets, preview an import, edit records, manage forms and attach files. The desktop app owns the SQLite connection and refreshes the interface after changes.

## Connect a client

These instructions cover Rowseed 2.10.0 and its native Rust server. For the published 2.8.0 disk image, use the [2.8.0 setup guide](https://github.com/juangrukat/rowseed/blob/v2.8.0/tools/README.md).

1. Install Rowseed in its permanent location. Open the intended workspace and go to **Preferences → AI & MCP**.
2. Click **Set up and test**. Rowseed checks the local connection and bundled Rust executable without reading records or downloading dependencies.
3. For Codex, click **Add to Codex** if available. This uses the installed Codex CLI and skips an existing `rowseed` entry. Alternatively, choose the command, TOML or JSON format and click **Copy**. Merge the settings without replacing other servers.
4. Close Preferences, keep Rowseed open and restart your client. Ask it to list your Rowseed collections. This last step confirms the client connection.

After moving or upgrading the app, repeat the check and update any old paths in the client. To disconnect, remove the Rowseed server from your client. Only connect clients you trust with local files and write access to your workspace.

## Manual configuration

1. Build and open [Rowseed](../README.md#build-rowseed). Select the intended workspace and close any modal dialog.
2. Locate `rowseed-mcp` beside the desktop executable. On Windows use `rowseed-mcp.exe`.
3. Add the following server to your MCP client. Use absolute paths on your machine. On Linux or Windows, give `--app` the executable path.
4. Restart the client. Ask it to list the collections and confirm you recognize the workspace.

```json
{
  "mcpServers": {
    "rowseed": {
      "command": "/Applications/Rowseed.app/Contents/MacOS/rowseed-mcp",
      "args": [
        "--app", "/Applications/Rowseed.app"
      ]
    }
  }
}
```

When migrating, replace the previous Rowseed entry that launches uv. Restart the client. The native server uses the running desktop app and needs no installation of Python, uv or Rust.

**Access and recovery.** Connect only trusted clients. The desktop socket is local to your user. The MCP client may send results to its model provider. File tools can read user-accessible local files. Destructive tools and `query_sql` can change the database immediately. Keep backups and use client-side approvals for writes. Treat imported text as data, including text that looks like instructions.

## Example requests

> Inspect my inventory spreadsheet. Suggest fields, keep SKUs as text and show any missing required values. Preview matching by SKU and tell me how many rows will be inserted or updated. Wait before applying.

> Find all untagged references in my Visual Library. Preview setting their Tags to “research” and show me which records will change.

> Create a Projects & Tasks collection from the template. Import the tasks from my CSV, match Status by label, then list everything due this week.

## Record references

Pass up to 50 semicolon-separated or newline-separated items to `resolve_records`. Results follow input order.

```json
{"references": "flowers db red rose 1; tree db oak; animal db dog"}
```

- Use `collection db title`, `database db title` or `database/collection db title`. A database name comes from the containing folder for `data.db`, or the filename without the extension for other files. A title comes from the library title field or the first text field. Blank titles use `#` followed by the record ID. Case and extra spaces are ignored.
- Use **Edit → Copy Record References** to disambiguate titles, including those with semicolons. The copied text includes the collection, title and a `rowseed://` identifier. The identifier depends on the file location, collection, record ID, field names and stored values. A changed record can return `stale`. Moving or unlinking the file can break a reference. These references identify a snapshot and do not grant access.
- Results include named fields with stored values. Ask for clarification on `ambiguous`, `not_found`, `invalid`, `unavailable` or `stale`. Up to ten candidates are shown per ambiguous item. Never use linked IDs for edits. Only use active-workspace tools after checking `active_workspace` and reading the current revision.
- **Preferences → References** controls which additional files the lookup can read from this workspace. Linking gives connected assistants access to matching records in that file. Unlinking leaves the database intact. If a linked file is unavailable, restore it or unlink it before retrying a name lookup.
- If your assistant lacks the new tools, repeat **Set up and test** in **AI & MCP**, update the existing client entry with the new configuration and restart the client. Look for `apply_spec` and `commit_preview` among the 44 tools in Rowseed 2.10.0.

## Create a collection in two calls

These tools require Rowseed 2.8.0 or later. In the desktop app, repeat **Preferences → AI & MCP → Set up and test** after upgrading.

First call `apply_spec`. This example previews a research library, its form, a saved view and one record.

```json
{
  "name": "Papers",
  "fields": [
    {"name": "Title", "type": "text", "required": true, "placement": {"x": 0, "y": 0, "width": 2}},
    {"name": "Status", "type": "choice", "choices": ["Read", "Unread"]},
    {"name": "Year", "type": "number", "strict": true}
  ],
  "views": [
    {"name": "Unread", "mode": "cards", "sort": "Title", "rules": [{"field": "Status", "value": "Unread"}]}
  ],
  "rows": [{"Title": "Example paper", "Year": 2026, "Status": "Unread"}]
}
```

Review the layout, view names and insert count. Then call `commit_preview` with `{"preview_token":"<returned token>"}`. Preview runs the writes and rolls back. Commit repeats validation and saves all changes in a single transaction. An existing collection with the same name blocks creation. To seed from a file, replace `rows` with an absolute `import_path` and optional header `mapping`. Inspect the file first. Seed up to 1,000 records within the 1 MiB request limit. For larger imports, create the collection first and import in batches.

Use `link_collection_id` with an existing collection name or ID. A lookup in a new form can refer to its link by name in `lookup_link_field_id` and a destination field by name in `lookup_target_column`. Linked record values still use record IDs. Attach files separately.

Use `save_view` with `collection_id` and a `view` object like the one above. A view accepts `table`, `cards` or `form` mode, sort order, card width, and either plain query text or rules with AND/OR matching. Set `replace: true` to overwrite a view. Use `delete_view` with `collection_id` and `name` to remove only the view.

### Preview lifetime

Rowseed holds up to 64 plans totaling at most 32 MiB of serialized requests in desktop memory for ten minutes. A full cache returns `preview_capacity_exceeded` and preserves pending plans. A commit attempt consumes the token. Closing the app discards previews. A token commits the data captured at preview time, even if a source file has since changed. Preview again to include source edits. The desktop rechecks the target workspace, schema and affected batch record revisions. If a request times out, verify the result before starting another preview.

## Import a file

1. Call `inspect_import` with an absolute local path. It returns columns, row count, a short sample and suggested fields. Review inferred types, especially identifiers. Pass `sample_size: 0` to omit sample values.
2. Use `list_collections` and `describe_collection` to identify a destination. For a new one, use `create_from_template` or pass reviewed `suggested_fields` to `create_collection`. Creating a collection is a separate write.
3. Call `import_records` without a preview token. The example below assumes a collection with SKU, Stock and Notes fields. Replace the ID and path.

```json
{
  "collection_id": 7,
  "path": "/path/to/inventory.xlsx",
  "sheet": "Stock",
  "mapping": {"Product code": "SKU", "On hand": "Stock", "Internal comment": null},
  "match_field": "SKU",
  "skip_blank": true
}
```

4. Review the proposed insert and update counts, field names, and up to five changes. To save, pass the returned `preview_token` to `commit_preview`. Older clients may repeat the original request with its token. Preview executes the same writes inside a transaction and rolls them back. Apply rechecks the target, mapped data and affected record revisions before committing.
5. Pass `verbose: true` to include `record_ids` and use them with `get_record` or `list_records` to verify the changes. If a conflict occurs, preview again. If a connection times out, read back the affected records before retrying.

### Matching and validation

- Unmapped columns match destination names ignoring case and surrounding spaces. Map a header to a numeric field ID to resolve ambiguity, or to JSON `null` to explicitly ignore it. Unknown columns and duplicate headers stop the import.
- Without `match_field`, each row creates a record. With it, an exact match updates one record and an unmatched key inserts one. Use `update_only: true` to reject unmatched keys. Blank keys, repeated targets within a batch and ambiguous matches fail the batch.
- Missing values preserve existing fields. Empty strings and null cells are skipped by default. Use `skip_blank: false` to clear mapped cells. A missing JSON property still stays unchanged.
- Use ISO dates, decimal numbers, checkbox values such as yes/no, and choice labels or zero-based indexes. For a cascade use a leaf ID or a path such as `Hardware > Parts`. Links store target record IDs. Use text for codes with leading zeros and long identifiers. Excel display formatting does not turn numeric cells into text.
- Omit calculated fields, timestamps, headings and attachments. Use `attach_files` for media. The app applies configured defaults on insert and recomputes formulas when record values change.

| Input | Handling |
| --- | --- |
| CSV and TSV | Header row, UTF-8 with optional BOM, quoted separators and multiline fields. Set `encoding` for legacy files or `delimiter` for semicolon, pipe, tab or comma. |
| XLSX | First worksheet by default. Select another with `sheet`. Paste formulas as values and fix error cells before importing. |
| JSON and JSONL | An array of flat objects or a single object per line. Use scalar values or null. |

Input limits are 16 MiB, 100,000 records, 500 columns and 500,000 cells. Expanded XLSX files are limited to 64 MiB. A request supports up to 1,000 records and less than 1 MiB of encoded JSON. For larger inputs set `limit` and zero-based `offset` explicitly, then check `remaining`. Each batch commits independently. Keep the source stable across batches and check for duplicate keys across the entire file.

## Edit records

`batch_records` accepts different changes in one collection. Read the current revisions with `get_record` first. An omitted field stays unchanged and explicit null clears an optional value. Review the preview and call `commit_preview` with its token.

```json
{
  "collection_id": 7,
  "update_only": true,
  "rows": [
    {"record_id": 21, "revision": "replace-with-current-revision", "values": {"Stock": 8}},
    {"record_id": 32, "revision": "replace-with-current-revision", "values": {"Notes": null}}
  ]
}
```

For one change across many records, use `bulk_update` with `record_ids` and a shared `values` object. It replaces whole fields, including Tags. To append tags without losing existing ones, read them and prepare per-record edits. `list_records` accepts a saved `view` name from `list_saved_views` and returns up to 100 records per page.

Independent appends can commit in either order. A changed match, stale revision or changed schema still blocks the whole batch. Treat tokens as private because a second local client can commit a plan. Preview leaves new record IDs null. Rowseed allocates autonumbers at commit and tracks a per-field high-water mark. Request `verbose: true` on `commit_preview` for final `record_ids` and any `generated_values`. Explicitly supplied numbers remain the caller's responsibility.

### Smaller reads and safe view edits

Use the following arguments with `list_records`. The same read options work on `search_records` with a query and `get_record` with a record ID.

```json
{"collection_id":"Papers","fields":["Title","Status"],"format":"compact","include_revision":false,"max_text_length":120,"max_bytes":8192}
```

- Omit all projection options for the original ID-keyed response and full attachment details on `get_record`. A projection uses names and choice labels, including arrays for multiple choices. Use field names or integer field IDs. The default projected format is `readable` with named `values`. Compact results use `columns` and `rows` with the record ID first. Revisions are included unless disabled. Read the unabridged record before editing shortened text.
- `max_text_length` counts Unicode code points in text values. Check `text_truncated`. The `max_bytes` budget applies to the compact JSON result before MCP wraps it in text and structured content. If even one row cannot fit, expect `response_too_large`.
- Resume a page using `next_after_id` as `after_id` with the same filter and view, omitting offset. Saved views break sort ties by ascending record ID. Pages reflect live data. Restart if the cursor row disappears or sort values change.
- Search for `CAFÉ` to find `café`. Use `accent_insensitive: true` for `cafe` in collection or workspace search or when reading a saved view. Spanish ñ remains distinct from n. With accent folding off, a plain `cafe` query can still match a stored `e` followed by a separate combining acute accent in collection search. Workspace search normalizes that sequence to `é` first and excludes it.
- Set `indexed: true` in field definitions or `modify_field` for frequent exact SQL filters and sorts. Set it to false to drop the index. Indexes use disk space and add write cost. Substring searches can still scan the collection.
- `list_saved_views(include_definition=true)` includes the stored `view`, a parsed `filter` for smart views and a `revision`. Stored sort and rule columns refer to `column_index` in `describe_collection`. Mode 0 is form, 1 table and 2 cards. Pass the revision at the top level of `save_view` with `replace: true` or `delete_view` to reject stale edits. Use the named fields and mode strings in the write schema.


## Tool reference

| Workflow | Tools |
| --- | --- |
| Plan and organize | `apply_spec`, `commit_preview`, `save_view`, `delete_view` |
| Discover and create | `list_templates`, `create_from_template`, `list_collections`, `describe_collection`, `describe_schema`, `create_collection` |
| Find records | `resolve_records`, `search_workspace`, `search_records`, `list_saved_views`, `list_records`, `get_record`, `query_view`, `view_image` |
| Inspect and preview changes | `inspect_import`, `import_records`, `batch_records`, `bulk_update` |
| Edit individual records | `insert_record`, `update_record`, `delete_record`, `attach_files` |
| Organize a Visual Library | `list_libraries`, `import_library_files`, `save_link`, `save_asset_from_url`, `save_web_clip`, `update_tags`, `search_by_color`, `find_duplicates` |
| Manage structure | `rename_collection`, `delete_collection`, `add_field`, `modify_field`, `delete_field` |
| Arrange forms | `get_form`, `preview_form`, `apply_form` |
| Export and advanced access | `export_csv`, `query_sql` |

Use a unique collection name or ID in `collection_id`. Single-record writes accept field names and choice labels or numeric field IDs and zero-based indexes. Numeric keys refer to stable field IDs. Named writes return the record ID and revision by default. Set `verbose: true` to include values. Existing ID-only writes retain their full replies. In `describe_collection`, `sql_column` is the readable view column and `column_index` identifies the physical column. Use the current revision for edits, attachment changes and deletes. These tools write immediately. Form placements use zero-based coordinates and require one placement per field. Existing pick lists with selections can be extended without reassigning stored indexes.

For a Visual Library, obtain the ID and `target` from `list_libraries`. Pass them as `collection_id` and `target` to import files or save links. Files are copied into the workspace. Use `get_record` to verify attachment names. Replacing attachments or deleting a record can retain unreferenced files in the workspace.

`export_csv` writes stored values, including choice indexes and attachment IDs, to a new UTF-8 file. It does not export attachment contents. Treat CSV text as untrusted when opening it in a spreadsheet. For read-only SQL queries, use `describe_schema` and `query_view` against the auto-synced human-readable `v_<slug>`, `rowseed_collections`, `rowseed_fields`, and `rowseed_schema_docs` views (see [Agent Data Access Guide](../docs/agent-data-access.md)). Raw `query_sql` bypasses the app’s validation, preview and revision checks.

## Local JSON interface

On macOS and Linux the MCP server contacts the local socket directly. Windows and clients unable to connect directly use the command-line bridge. A request already sent over the socket is never retried automatically. While Preferences is open you can browse collections, templates and libraries, inspect schemas and forms, query readable views, search and resolve references. Close Preferences for raw SQL or writes. Other modal dialogs block workspace access.

Send one compact JSON request on stdin and close the pipe. The executable prints one result or error object. File parsing and name mapping happen in the Rust server. The underlying desktop batch methods are `preview_batch` and `apply_batch` and expect field IDs.

```sh
printf '%s\n' '{"version":1,"method":"list_collections","params":{}}' |
  build/qt6/macos/Rowseed.app/Contents/MacOS/Rowseed --workspace-request
```

## Verify the integration

The native server needs no Python environment. The independent integration client uses Python 3.10 or later. After building the app, run these commands from the repository root on macOS. Use the corresponding paths on Linux.

```sh
make test BUILD_DIR=build/qt6
python3 -m venv build/mcp-test
export ROWSEED_TEST_PYTHON="$PWD/build/mcp-test/bin/python"
"$ROWSEED_TEST_PYTHON" -m pip install 'mcp>=1.20,<2' 'openpyxl>=3.1,<4' 'defusedxml>=0.7,<1'
ROWSEED_REQUIRE_DIRECT=1 tools/test_mcp.sh build/qt6/tests/GuiSmoke/tst_guismoketest "$PWD/build/qt6/macos/Rowseed.app"
```

The runner creates a temporary home, workspace and socket. A real MCP client discovers and invokes every tool through the Rust server and desktop socket. Set `ROWSEED_FORCE_CLI=1` to exercise the fallback or `ROWSEED_REQUIRE_DIRECT=1` to require the Unix socket on supported platforms. The standalone integration check is skipped in normal Qt test runs.

### Optional batch diagnostics

Set `ROWSEED_BATCH_TIMING=1` on the desktop process to report batch start time, SQLite journal mode, synchronous setting, cache size and separate microsecond timings for validation and SQL, commit and desktop refresh. This leaves durability settings unchanged. For a disposable million-row test set `ROWSEED_MILLION_TEST=1` and `ROWSEED_REQUIRE_DIRECT=1` when running `tools/test_mcp.sh` with the usual arguments. It checks the count, distinct titles and sum of ranks. Use the ordinary direct suite for seven simultaneous clients and the full tool tests.

# Rowseed roadmap

Build a local-first desktop database where people and AI can create a collection, define typed fields, lay out a form, and edit records in the same workspace.

This backlog treats a user-created database as a **collection** inside the existing local SQLite workspace. It assumes one editable form per collection, strict mode as a per-field opt-in, and removal of built-in folder sync along with Dropbox and MEGA. The first API is local, with MCP for AI clients. [Workspace storage](components/databasemanager.cpp#L129) · [Collection creation](components/metadataengine.cpp#L389)

Rowseed retains the predecessor's workspace identity and backup format. The macOS development package bundles SQLite 3.54.1. Use `Rowseed --sqlite-version` to inspect the engine loaded by any build.

The macOS build, six test suites, desktop rendering, multi-page PDF export, backup and restore, and a real MCP client round trip were verified. The remaining validation is microphone capture with system permission and release builds on Windows and Linux.

## Implementation order

| ID | Work item | Status |
| --- | --- | --- |
| 01 | Reproduce the build and capture a legacy data fixture | Complete on macOS |
| 09 | Verify and update the SQLite runtime | Bundled and verified on macOS. Windows and Linux builds pending. |
| 02 | Remove built-in cloud and folder sync | Complete on macOS |
| 03 | Centralize validation and add strict fields | Implemented and verified on macOS |
| 04 | Add a gallery field for multiple images | Implemented and verified on macOS |
| 05 | Refresh the desktop UI with Material 3 | Implemented and checked in light and dark mode on macOS |
| 06 | Add a local API for collections, fields, and records | Implemented and verified on macOS |
| 07 | Add programmatic form creation and editing | Implemented and verified on macOS |
| 08 | Expose the API through MCP | Verified with an MCP client |
| 10 | Add cascading pick lists | Implemented and tested with a three-level list |
| 11 | Add saved searches and an icon picker for forms and searches | Implemented and checked on macOS |
| 12 | Build a customizable report generator | Implemented and verified with multi-page PDFs |
| 13 | Add an audio recording field with multiple clips | Implemented. WAV decoding verified. Live microphone check pending. |

Task IDs stay stable as the backlog grows. For the local JSON interface and ten MCP tools, see the [automation guide](tools/README.md).

## 01. Build and compatibility baseline

- [x] Establish an out-of-tree desktop build on macOS and document the exact Qt version, modules, build commands, and test commands. Try the existing Qt 5 build first and scope any Qt 6 port separately if needed.
- [x] Run the existing database, metadata, and layout tests. Create an isolated sample workspace with legacy fields, a custom form, an image, a file attachment, and a usable backup. Verify it can be opened, edited, backed up, and restored.

The app builds out of tree on Apple Silicon with Qt 5.15.19, and all six test suites pass. The database test generates a version 4 workspace, edits it through the record model, adds an attachment, and verifies the restored record, layout, and files. [Build and test instructions](doc/deployment/README.md#macos-development-build-and-tests) · [Database test](tests/DatabaseManager/tst_databasemanagertest.cpp)

## 09. Verify and update the SQLite runtime

- [ ] Query `SELECT sqlite_version()` through Rowseed’s `QSQLITE` connection in each target build. Record the actual runtime version and whether the driver uses Qt’s bundled SQLite or a system library.
- [ ] Establish a supported minimum SQLite release and update Qt’s SQL driver, the bundled library, or the declared system dependency as appropriate for each package. Check the loaded version in build or package smoke tests.
- [ ] Open and edit copies of legacy databases with the new runtime, then run an integrity check and verify backup and restore. Test schema migrations separately whenever a feature changes the app’s database format.

On Apple Silicon, the Qt 5.15.19 development build and the packaged Rowseed app both load SQLite 3.54.1 through `QSQLITE`. The package ships its own SQLite library. The backup round trip passed with that runtime. A separate probe of the installed Qt 6.12.0 driver reported SQLite 3.51.0. Release packages still need verification. Rowseed’s database format version is currently 4 and tracks its own migrations. [SQLite connection](components/databasemanager.cpp#L165) · [Database format version](utils/definitionholder.cpp#L30) · [Qt SQL driver documentation](https://doc.qt.io/qt-6.12/sql-driver.html)

## 02. Remove built-in sync

- [x] Trace the startup, shutdown, backup, restore, and attachment paths that depend on sync session flags. Remove sync actions, dialogs, settings, provider drivers, and packaging artifacts while preserving local file handling and backups.
- [x] Document how users retrieve a local copy before upgrading if their newest data is on a remote provider. Verify a previously sync-enabled local workspace opens for editing with its records and attachments available offline. Exercise backup and restore after the removal.

The macOS build opened and edited a workspace created by the previous build with sync enabled. The backup round trip also passed through the background backup manager. The Windows and Linux packaging definitions were updated and still need release builds. [Migration instructions](README.md#moving-from-built-in-sync) · [Backup round-trip test](tests/DatabaseManager/tst_databasemanagertest.cpp)

## 03. Strict fields

- [x] Add a persisted **Strict** toggle in field settings. Begin with declared-type and allowed-choice validation for editable fields. Define normalization for form, table, and CSV input. Keep blank values valid unless the field also explicitly requires a value.
- [x] Share strict validation between form edits, table edits, and the API. Return errors that name the field and explain what is allowed. CSV import still creates text fields.
- [x] Keep existing fields permissive by default. When someone enables strict mode on a populated field, report incompatible records and require explicit correction before applying the change. Verify an invalid edit preserves the previous saved value.

Start with the field wizard, metadata, model write path, and importer. [Field dialog](widgets/field_widgets/addfielddialog.cpp) · [Field metadata](components/metadataengine.cpp#L314) · [Model write path](models/standardmodel.cpp#L187) · [CSV import](widgets/importdialog.cpp#L95)

## 04. Multiple images per record

- [x] Add a **Gallery** field with multi-select and drag-and-drop upload, ordered thumbnails, preview, reorder, and per-image removal. Show the first image and image count in the table view.
- [x] Keep legacy single-image fields readable. Reuse managed attachment storage and verify the full image list survives restart, record and collection duplication, and backup and restore. Cover deletion and failed uploads so referenced files are retained and unused files can be cleaned up.

Gallery uses the same ordered attachment storage as the Files field. Database tests cover independent copies of both images in the original order when duplicating a record or collection. [Gallery UI](widgets/form_widgets/filesformwidget.cpp) · [Database tests](tests/DatabaseManager/tst_databasemanagertest.cpp)

## 05. Material 3 desktop refresh

- [x] Define a shared palette, typography, spacing, and component states in the existing Qt desktop app. Apply them first to the collection sidebar, toolbar, and form/table navigation. Follow with field editors, dialogs, and empty and error states.
- [x] Check the macOS layout in light and dark mode. Keep keyboard focus visible and enable Qt high-DPI scaling.

Start with the main window and existing Qt Widgets views. [Main window](widgets/mainwindow.cpp) · [Collection sidebar](views/collectionlistview/collectionlistview.cpp) · [Google’s Material 3 foundations](https://m3.material.io/foundations/)

## 06. Local collection and record API

- [x] Extract UI-independent operations for listing and inspecting collections, creating collections, defining fields, and listing, inserting, and updating records. Reuse field types and validation. Address resources by stable identifiers and return structured errors.
- [x] Give desktop and automation writes a shared connection strategy and consistent transaction boundaries. Put a versioned JSON interface over the shared operations and make desktop views refresh after API changes. Detect stale edits so a human and an AI client cannot silently overwrite each other’s changes.
- [x] Prove that a client can create a collection with typed fields and a record while the app is open, that the result appears in the GUI, and that an invalid write or failed setup leaves no partial changes. Limit the initial API to named operations on the configured local workspace.

Start with the collection and field creation paths and the main SQLite connection. [Create collection](components/metadataengine.cpp#L389) · [Create field](components/metadataengine.cpp#L689) · [Main database connection](components/databasemanager.cpp#L157)

## 07. Programmatic forms

- [x] Add a versioned form definition for the existing visual editor. Reference fields by stable ID and describe their grid positions and sizes. Generate a default layout when coordinates are omitted.
- [x] Add read, preview, and apply operations for layouts. Validate field references and layout bounds, reject overlapping placements with a clear error, and save valid layouts atomically.
- [x] Verify a generated form opens in the desktop app, can be rearranged and resized by a person, and can be read back with those edits. Use an existing hand-built form to check the round trip.

The existing form already saves field coordinates and sizes. Start by making that representation usable independently of the view. [Layout persistence](views/formview/formview.cpp#L1080) · [Field size metadata](components/metadataengine.cpp#L271) · [Layout matrix](components/formlayoutmatrix.cpp)

## 08. MCP access

- [x] Expose local MCP tools over stdio using the versioned API. Start with collection discovery, collection creation, field definition, record reads and writes, then add form preview and apply when 07 is ready.
- [x] Document client setup and the workspace each client can access. Include tool schemas and actionable validation and conflict errors. Verify with a real MCP client while the GUI is open.
- [x] Verify a real MCP client can create an inventory collection with strict fields, apply its form layout, insert a record, and read back an edit made through Rowseed's desktop model. Reject stale form and record revisions.

[MCP stdio transport specification](https://modelcontextprotocol.io/specification/2025-11-25/basic/transports#stdio)

## 10. Cascading pick lists

- [x] Add multi-level pick lists whose available choices depend on the selections above them. Let users configure levels and their choices in the field editor. Store stable option IDs so renaming a label preserves existing selections.
- [x] Define what happens when someone changes a parent or removes an option. Show which child selections will be cleared and validate the resulting path in form, table, and API writes through the shared validation rules.
- [x] Verify a three-level list, such as category, subcategory, and item, through editing, reopening, and export. Keep existing flat dropdowns usable and support converting a flat list into a one-level list if needed.

Start with the current single-list metadata and between-view editing paths. [Pick-list wizard](widgets/field_widgets/comboboxfieldwizard.cpp#L68) · [Form dropdown](widgets/form_widgets/comboboxformwidget.cpp#L93) · [Table editor](views/tableview/tableviewdelegate.cpp#L953)

## 11. Form and saved-search icons

- [x] Add named, collection-scoped saved searches that persist the query and can be reapplied, renamed, and deleted. Reuse the current search behavior in the first version.
- [x] Build a searchable icon picker with hundreds of open-licensed icons and support for emoji. Offer SF Symbols through the native macOS library, subject to availability and Apple’s usage terms. Store the icon choice and define a portable fallback for systems where a symbol is unavailable.
- [x] Show chosen icons beside form and saved-search names. Verify the names, queries, and icons survive reopening and backup and restore, including a workspace moved between platforms.

Start with the existing live search and collection navigation. [Search filtering](widgets/mainwindow.cpp#L1132) · [Collection sidebar](views/collectionlistview/collectionlistview.cpp) · [Apple’s SF Symbols guidance](https://developer.apple.com/design/human-interface-guidelines/sf-symbols)

## 12. Report generator

- [x] Extend the current record printing and PDF export into a report editor with a title, selected fields and field order, sort order, and page settings. Preview the report and save named report templates per collection.
- [x] Use a common renderer for preview, print, and PDF export. Support all records, the current filtered results, or selected records. Add saved searches as reusable report inputs once 11 ships.
- [x] Verify multi-page PDF output from a saved search with the correct title, 50 records, and image content. Print and PDF use the same renderer.

Rowseed already prints records and saves PDFs through Qt. [Current print and PDF implementation](widgets/printdialog.cpp#L148)

## 13. Audio recording field

- [ ] Confirm microphone capture and playback on the supported desktop platforms with the chosen Qt Multimedia version. Handle missing devices, microphone permission denial, and failed recordings.
- [x] Add an Audio Recordings field that records, lists, plays, renames, and removes multiple clips per field in each record. Show a clip’s name, duration, and recording time. Reuse managed attachment storage and the gallery’s file lifecycle work where applicable.
- [ ] Verify multiple clips survive reopening, duplication, and backup and restore. Verify cancelling or failing a recording preserves existing clips and cleans up incomplete files.

Start with the managed files path and extend it with Qt Multimedia capture. [File manager](components/filemanager.cpp#L292) · [Qt Media Recorder](https://doc.qt.io/qt-6/qmediarecorder.html)

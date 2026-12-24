# Rowseed

**A local-first desktop organizer for files, projects and personal records.** Keep photos, bookmarks, receipts and tasks in one searchable workspace. Rowseed stores your data in SQLite and your attachments in a regular folder. No account is required.

[Download Rowseed](https://github.com/juangrukat/rowseed/releases/latest) · [Build Rowseed](#build-rowseed) · [Try sample data](#try-sample-data) · [Browse templates](#templates-and-fields) · [Save browser links](tools/capture/README.md) · [Automate Rowseed](#automation)

<picture>
  <source media="(prefers-color-scheme: dark)" srcset="docs/screenshots/visual-library-dark.png">
  <img src="docs/screenshots/visual-library.png" alt="Visual Library with three botanical photo cards, favorites, ratings and saved views" width="100%">
</picture>

## Install Rowseed

Choose your installer under **Assets** on the [releases page](https://github.com/juangrukat/rowseed/releases/latest). Quit Rowseed and back up your workspace folder before upgrading.

| Platform | Installation |
| --- | --- |
| macOS 13 or later on Apple Silicon | Open the `.dmg` and drag Rowseed into Applications. |
| Windows x64 | Run the `.exe` installer and start Rowseed from the Start menu. |
| Ubuntu 24.04 x86-64 | Open a terminal in the download folder and run `sudo apt install ./Rowseed-*-ubuntu24.04-amd64.deb` with one version in that folder. |

The Mac app is locally signed and has no Apple notarization. The Windows installer is unsigned. Both systems may show a warning. Check the download against the release’s `SHA256SUMS` before opening it. On macOS, if you trust the download and macOS blocks it, look for **Open Anyway** in **System Settings → Privacy & Security** after attempting to open the app.

## Start a visual library

1. Choose **New from Template → Visual Library** and name the collection.
2. Drop files onto the card grid or choose **Add files**. Rowseed copies each file into the workspace and leaves the original in place.
3. Double-click a card or press **Space** to open its form. Add comma-separated tags, a rating, a source link or notes.
4. Press **F** to mark a favorite. Use **Favorites**, **Top rated** or **Untagged** in the sidebar to narrow the grid.

To keep your own combination of filters, sort order, layout and card size, choose **Saved → Save current view**. Reopen the view to see matching records.

The optional [Save to Rowseed extension](tools/capture/README.md) saves a reviewed page title, URL, tags and notes from Chrome or Brave on macOS. It stores a bookmark without downloading the page.

## Find records and compare files

Open **Explore** with **⌘ Shift F** on macOS or **Ctrl Shift F** on Windows and Linux. Search all collections by title, note, tag, choice label, link or filename. Double-click a result to open the original record.

<picture>
  <source media="(prefers-color-scheme: dark)" srcset="docs/screenshots/explore-files-dark.png">
  <img src="docs/screenshots/explore-files.png" alt="Explore showing four photos with dimensions, file sizes and workspace copy counts" width="100%">
</picture>

In **Files**, choose **Analyze files**. The **Copies** column counts identical files across the workspace, even when the current view shows only one collection. In the example, `calendula.jpg` and `Marigold.jpg` share the same content.

| Action | What happens |
| --- | --- |
| **Exact duplicates** | Shows files with matching SHA-256 digests. The scan leaves every copy in place. |
| **Similar images** | Compares the selected preview with other images by color and layout. Treat matches as suggestions. |
| **Suggest tags** | On macOS, Apple Vision suggests labels locally. Review a label before applying it. |
| **Add tag**, **Remove tag** or **Rename tag** | Select multiple records with a **Tags** text field to edit them together. Bulk changes require confirmation and cannot be undone. |

## Plan a project

Start with **Projects & Tasks**, add a few tasks with due dates, then open **Explore → Board**. Select a card and choose **Move selected** to update its status. Double-click a card to edit the full record.

<picture>
  <source media="(prefers-color-scheme: dark)" srcset="docs/screenshots/project-board-dark.png">
  <img src="docs/screenshots/project-board.png" alt="Eight project tasks grouped into To Do, In Progress, Waiting and Done" width="100%">
</picture>

The board uses a single-choice field, preferring **Status**. **Calendar** marks days with records. **Timeline** lists them in date order. Both use the first date field and fall back to a creation or modification timestamp.

## Templates and fields

Switch between **Form** for individual records, **Table** for editing and totals, and **Cards** for visual browsing. All three views share the same records.

<picture>
  <source media="(prefers-color-scheme: dark)" srcset="docs/screenshots/inventory-table-dark.png">
  <img src="docs/screenshots/inventory-table.png" alt="Home Inventory with five purchases and a summary of unit values and quantities" width="100%">
</picture>

| Template | Example |
| --- | --- |
| Visual Library | Collect references, tag photos and save source links. |
| Home Inventory | Track purchases, warranties and total value with `[Unit Value] * [Quantity]`. |
| Projects & Tasks | Group work by status and track due dates, progress and attachments. |
| Expense Tracker | Record amounts and categories alongside receipts. |
| Contacts | Keep phone numbers, email addresses, locations and portraits together. |
| Book Library | Record reading progress, ratings and notes. |
| Movies & TV | Collect posters, trailers, reviews and watch status. |
| Recipes | Store ingredients, steps, photos and preparation times. |
| Vehicle Maintenance | Log service history, mileage, repair costs and invoices. |

<details>
<summary>Build a custom collection with 23 field types</summary>

| Category | Field Types |
| :--- | :--- |
| **Text & Notes** | Text (single-line or multi-line, defaults & auto-increment), Markdown Note (with live Preview), Section Heading |
| **Numbers & Formulas** | Number (decimal, scientific, currency, percentage, defaults & auto-increment), Calculation (`[Price] * [Quantity]`, `$today`, `$now`), Progress bar, Rating (1–10 stars) |
| **Dates & Reminders** | Date & Time (with built-in calendar picker & reminders), Creation Date, Modification Date |
| **Choices & Relationships** | Checkbox, Pick List (optional color-coding & multi-select tags), Cascading Pick List (multi-level hierarchy), **Link to Collection** (pick a record from another collection & jump straight to it) |
| **Contact & Maps** | Phone Number (Call button), Email Address (Mail button), Web Link (Open button), Location (Maps button) |
| **Media & Attachments** | Image (single photo), Gallery (ordered photos with arrow-key Lightbox viewer), Video (ordered video clips with macOS thumbnails), File List (any documents/PDFs), Audio Recordings (record & play voice memos) |

</details>

## Build Rowseed

Rowseed uses **C++17 and Qt 6** with qmake. The macOS development build was tested on Apple Silicon with Qt 6.12.1. Qt 5.15 remains a compatibility option. Use separate build directories for each Qt version.

### macOS

Install Apple Command Line Tools and Homebrew, then run these commands from the repository root.

```sh
brew install qtbase qtsvg qtmultimedia qttools qtimageformats qt5compat
make macos BUILD_DIR=build/qt6
open build/qt6/macos/Rowseed.app
```

The build script bundles Qt and signs the app locally. To install this build, quit Rowseed and drag `build/qt6/macos/Rowseed.app` into Applications. Open the installed copy before configuring MCP so your client keeps working after a build cleanup. If Homebrew reports a Qt 5 conflict, see the [build and deployment notes](doc/deployment/README.md). The minimum macOS version depends on the installed Qt frameworks.

### Linux and Windows

Install Qt with Core, GUI, Widgets, SQL including QSQLITE, Network, SVG, Print Support, Multimedia, Concurrent, Qt Test and Core5Compat. Core5Compat supports legacy CSV encodings.

**Linux** builds the executable and desktop entry in `build/qt6/linux/`.

```sh
make linux BUILD_DIR=build/qt6
```

**Windows** builds `build\windows\dist\Rowseed.exe`. Run PowerShell in a developer environment and adjust the Qt path to your installation.

```powershell
.\scripts\build-windows.ps1 -QtBin "C:\Qt\6.12.1\msvc2022_64\bin"
```

## Try sample data

With Python 3 installed, create a separate workspace containing Home Inventory, Favorite Recipes, Projects & Tasks and Contacts.

```sh
python3 tools/create_showcase_db.py --out ~/Documents/Rowseed-Showcase
```

Choose **File → Switch Workspace → Open Workspace Folder** and select `Rowseed-Showcase`. The generator requires a new or empty destination. The screenshots also include a Visual Library and extra tasks added for the tour.

## Storage and backups

The default workspace is `~/Documents/Rowseed`. Change it in **Preferences → General → Database Directory** or switch between folders from the **File** menu.

| Path | Contents |
| --- | --- |
| `data.db` | SQLite database with collections, fields and records |
| `files/` | Imported files and media attachments |
| `backups/` | Rolling backups when automatic backups are enabled |

To move a workspace, close Rowseed and copy the entire folder so attachments travel with their records.

## Refer to records in an AI chat

In the 2.7.2 development build, connect your assistant using [AI & MCP](#automation). You can ask it a question like this.

> Compare flowers db red rose 1; tree db oak; animal db dog. Use resolve_records, flag missing or ambiguous matches, and show which record each fact came from.

The names before “db” identify collections or linked databases. The rest is the exact record title, ignoring case. For precise matches, select records, choose **Edit → Copy Record References** (⌘ Shift C on macOS, Ctrl Shift C elsewhere) and paste into chat. You can paste several selections on separate lines. If the record changes, copy a fresh reference.

For separate workspaces, go to **Preferences → References → Link database** and select the other workspace’s `data.db`. This enables [read-only reference lookup](tools/README.md#record-references) for that file.

## Automation

Open **Preferences → AI & MCP** and click **Set up and test**. If prompted, install [uv](https://docs.astral.sh/uv/getting-started/installation/) and retry. Select **Add to Codex** if available, or copy the configuration for your client. Close Preferences, leave Rowseed open and restart your client. Ask it to list your Rowseed collections.

The setup page is available in the 2.7.1 development build. The [2.7.0 release](https://github.com/juangrukat/rowseed/releases/tag/v2.7.0) uses [manual configuration](tools/README.md#manual-configuration).

The [MCP import guide](tools/README.md#import-a-file) covers CSV, TSV, Excel (.xlsx), JSON and JSONL. Inspect a file, map columns and preview inserts or updates before applying them. You can also edit records in batches, open saved views and add files or links to a Visual Library.

> Try asking your assistant to preview an inventory import matched by SKU, preserve existing notes when cells are blank and show the changes before saving.

The [MCP server](tools/rowseed_mcp.py) and local JSON API work with the workspace open in Rowseed. They can read, edit and delete records, change forms, attach files and execute SQL. Connect only trusted clients. The local socket stays on your machine. An external AI client may send information to its provider.

### Readable SQL views & DuckDB access

Rowseed automatically maintains human-readable SQLite views inside `data.db` on startup and whenever collections or fields change:

- `v_<slug>` — one view per collection with readable `snake_case` column names and single-select choice fields decoded to labels.
- `rowseed_collections`, `rowseed_fields`, and `rowseed_schema_docs` — self-describing catalog and usage docs views stored directly in `data.db`.

MCP clients can discover and query these views with `describe_schema`, `query_view`, `list_collections` (`view_name`), and `describe_collection`. For direct read-only CLI queries without opening the desktop app, use `duckdb -readonly data.db -list` with `SET sqlite_all_varchar=true;` (see [Agent Data Access Guide](docs/agent-data-access.md)).

[Configure an MCP client](tools/README.md) with Python 3.10+ and `uv`, or try this read-only request with the macOS build running.

```sh
printf '%s\n' '{"version":1,"method":"list_collections","params":{}}' |
  build/qt6/macos/Rowseed.app/Contents/MacOS/Rowseed --workspace-request
```

## Tests

From the repository root on macOS or Linux, run the Qt suites, sample workspace test and browser integration checks. The popup tests use simulated browser APIs.

```sh
make test BUILD_DIR=build/qt6
python3 tools/test_create_showcase_db.py
python3 tools/capture/test_capture.py
node --test tools/capture/test_popup.js
```

For sanitizers, run `make test-asan BUILD_DIR=build/qt6`. See [deployment notes](doc/deployment/README.md) for native messaging and image classification checks, and [upgrade research](docs/upgrade-research.md) for design decisions and known limits.

## License and credits

Rowseed is distributed under the [GNU Affero General Public License v3.0](LICENSE). Portions derive from Symphytum under the BSD 2-Clause License. See [NOTICE](NOTICE) for attribution.

The screenshots use [sample photographs](resources/images/sample/LICENSE) by Marcelo Corrêa, Bogdan Giuşcă and Agnieszka Kwiecień.

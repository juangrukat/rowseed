# Rowseed

A desktop database for things you want to keep, find and use again. Build a photo library, track a project or catalogue a collection with your own fields. Rowseed keeps records in SQLite and attachments in a folder on your computer. You can work offline without an account.

[Download for Mac](https://github.com/juangrukat/rowseed/releases/download/v2.9.0/Rowseed-2.9.0-macos-arm64.dmg) · [First collection](#your-first-collection) · [Backups](#protect-your-workspace) · [Automation](#automation) · [Build from source](#build-rowseed)

<picture>
  <source media="(prefers-color-scheme: dark)" srcset="docs/screenshots/visual-library-dark.png">
  <img src="docs/screenshots/visual-library.png" alt="Visual Library with three botanical photo cards, favorites, ratings and saved views" width="100%">
</picture>

## Install on macOS

The **Rowseed 2.9.0** disk image is for **Apple Silicon running macOS 27.2 or later**. The bundled Qt libraries set the minimum version. For earlier packages, see [all releases](https://github.com/juangrukat/rowseed/releases).

1. If you are upgrading, quit Rowseed and copy your entire workspace to a safe location.
2. Download `Rowseed-2.9.0-macos-arm64.dmg` and [SHA256SUMS](https://github.com/juangrukat/rowseed/releases/download/v2.9.0/SHA256SUMS) to the same folder. Run `shasum -a 256 -c SHA256SUMS` there and check that the image reports `OK`.
3. Open the disk image, drag **Rowseed** to **Applications**, then eject the image.
4. Launch Rowseed from Applications. This build is ad hoc signed and has no Apple notarization. If macOS blocks it, verify the source and checksum before using **System Settings → Privacy & Security → Open Anyway**.

## Your first collection

Choose **New from Template**. Each collection has its own fields and three views of the same records. Use **Cards** to browse, **Form** to edit one record, and **Table** to compare rows or check totals.

| Start with | Try this |
| --- | --- |
| Visual Library | Drop files on the grid. Rowseed copies them and leaves the originals in place. Press **F** to mark a favorite. |
| Projects & Tasks | Add a due date and status, then open **Explore → Board** to move tasks between stages. |
| Home Inventory | Attach receipts and calculate totals with `[Unit Value] * [Quantity]`. |
| Contacts, Books, Recipes or Vehicles | Adapt the template to your collection, or start with a blank form. |

Press **Space** in Cards or Table to browse attachments. Zoom photos, step through a gallery or play audio and video. PDFs open in your system viewer. Drag cards out to copy attachments into other apps.

Group collections under **Folders** using paths such as `Studio/Clients`. Choose **Saved → Save current view** to keep a filter, sort order and card size. Reopening the view shows the records that match now.

## Search across collections

Open **Explore** with **⌘ Shift F** on Mac or **Ctrl Shift F** on Windows and Linux. Search notes, titles, tags, choice labels and filenames. Double-click a result to open its record. Save frequent searches as smart folders.

<picture>
  <source media="(prefers-color-scheme: dark)" srcset="docs/screenshots/explore-files-dark.png">
  <img src="docs/screenshots/explore-files.png" alt="Explore showing four photos with dimensions, file sizes and workspace copy counts" width="100%">
</picture>

In **Files**, choose **Analyze files**. Filter by color, compare similar images or find identical copies by SHA-256. Similarity is a suggestion. Analysis leaves files in place. On macOS you can also review local Apple Vision tag suggestions. **Undo tags** reverses the last tag operation while Explore stays open.

Use **Board** to group records by a single-choice field, preferably Status. **Calendar** and **Timeline** use the first date field, falling back to a creation or modification timestamp.

<picture>
  <source media="(prefers-color-scheme: dark)" srcset="docs/screenshots/project-board-dark.png">
  <img src="docs/screenshots/project-board.png" alt="Eight project tasks grouped into To Do, In Progress, Waiting and Done" width="100%">
</picture>

## Design forms and edit records

Add text, Markdown, numbers, dates, reminders, ratings, barcodes, cascading choices, signatures and attachments. Use a link field to connect records, a lookup to display a related value or a rollup to summarize related rows. **View → Inspector** shows details and incoming links. Conditional fields can appear when another field matches a value.

<picture>
  <source media="(prefers-color-scheme: dark)" srcset="docs/screenshots/inventory-table-dark.png">
  <img src="docs/screenshots/inventory-table.png" alt="Home Inventory with five purchases and a summary of unit values and quantities" width="100%">
</picture>

Paste up to 1,000 tab-separated rows without headers using **Edit → Paste as New Records**. To update several records, copy one row and choose **Fill Selected Records from Clipboard**. Check the starting field and record count before confirming. Rowseed creates a recovery point before filling.

## Protect your workspace

The default workspace is `~/Documents/Rowseed`. It contains `data.db`, `files/` and local `backups/`. Quit Rowseed before moving the whole folder. Use **File → Switch Workspace → Open Workspace Folder** to reopen it.

| Goal | How to do it |
| --- | --- |
| Recover a deleted record | Open **File → Record Trash**. Restore keeps the original ID and reminders. A conflicting ID or changed schema stops restoration. |
| Protect against disk failure | Choose a different drive in **Preferences → General**. Automatic backups run on quit and every 24 hours while open. The default retention is five automatic snapshots. |
| Save a portable copy | Use **File → Backup** to export a self-contained archive. Automatic snapshots and recovery points share an adjacent `objects/` folder. Keep that directory with the snapshots. |
| Restore a workspace | Choose a backup in **File → Backup**. Rowseed validates the database and attachments and opens a separate `Restored-*` workspace. Older SYMP archives lack checksums. Older releases cannot read the new format. |
| Check for problems | **File → Check Workspace Health** checks database integrity, reports missing or detached files and verifies incremental snapshots. **Show Recovery Points** opens the local backup folder. |

**Masked fields are stored unencrypted** in the database, Trash and backups. Rowseed hides them in standard record responses, readable SQL views, reports, PDFs and CSV exports. Anyone with raw database access can read them.

## Automation

Rowseed 2.9.0 bundles a **native Rust MCP server** with 44 tools. You can connect a local AI client without installing Python, uv or Rust. Rowseed keeps control of database writes, revisions and recovery points.

1. Open the workspace you want to use and select **Preferences → AI & MCP → Set up and test**.
2. Copy the generated configuration into your client. If you are upgrading from 2.8.0, replace the old Rowseed entry that launches uv.
3. Restart the client with Rowseed open. Ask it to list your collections before making changes.

Try the [two-call collection workflow](tools/README.md#create-a-collection-in-two-calls). Preview the form, saved views and initial records together, then commit the reviewed plan with its one-use token.

- **Browser capture** saves links, screenshots and page images from Chrome or Brave on Mac. Start in **Preferences → Browser Capture** and follow the [extension guide](tools/capture/README.md).
- **Record references** let you point an assistant to specific rows. Select records and choose **Edit → Copy Record References**. Link other databases for read-only lookup under **Preferences → References**.
- **SQL tools** can query readable `v_<slug>` views. Discover collections and fields through `rowseed_collections`, `rowseed_fields` and `rowseed_schema_docs`. See the [SQLite and DuckDB guide](docs/agent-data-access.md).

Connect only trusted clients. The local API can modify records, delete collections and run SQL. An external client may send data to its provider.

## Try sample data

With Python 3 installed, create a separate workspace containing Home Inventory, Favorite Recipes, Projects & Tasks and Contacts.

```sh
python3 tools/create_showcase_db.py --out ~/Documents/Rowseed-Showcase
```

Choose **File → Switch Workspace → Open Workspace Folder** and select `Rowseed-Showcase`. The generator requires a new or empty destination. The screenshots also include a Visual Library and extra tasks added for the tour.

## Build Rowseed

Rowseed uses **C++17 and Qt 6** with qmake. Install stable Rust and Cargo to build the MCP helper on all platforms. The macOS development build was tested on Apple Silicon with Qt 6.12.1. Qt 5.15 remains a compatibility option. Use separate build directories for each Qt version.

### macOS

Install Apple Command Line Tools and Homebrew, then run these commands from the repository root.

```sh
brew install rust qtbase qtsvg qtmultimedia qttools qtimageformats qt5compat
make macos BUILD_DIR=build/qt6
./scripts/package-macos.sh build/qt6/macos/Rowseed.app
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

## Tests

From the repository root on macOS or Linux, run the Qt suites, sample workspace test and browser integration checks. The popup tests use simulated browser APIs.

```sh
make test BUILD_DIR=build/qt6
python3 tools/test_create_showcase_db.py
python3 tools/capture/test_capture.py
node --test tools/capture/test_popup.js
```

Run the DatabaseManager test binary with `ROWSEED_BENCHMARK=1` and `testLibraryScale` to compare indexed and linear searches on 100,000 synthetic records across 50 collections with 10,000 small files. Timings exclude UI rendering.

For sanitizers, run `make test-asan BUILD_DIR=build/qt6`. See [deployment notes](doc/deployment/README.md) for native messaging and image classification checks, and [upgrade research](docs/upgrade-research.md) for design decisions and known limits.

## License and credits

Rowseed is distributed under the [GNU Affero General Public License v3.0](LICENSE). Portions derive from Symphytum under the BSD 2-Clause License. See [NOTICE](NOTICE) for attribution.

The screenshots use [sample photographs](resources/images/sample/LICENSE) by Marcelo Corrêa, Bogdan Giuşcă and Agnieszka Kwiecień.

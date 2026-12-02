# Rowseed

[![License: AGPL v3](https://img.shields.io/badge/License-AGPL_v3-blue.svg)](LICENSE)
[![Platforms](https://img.shields.io/badge/Platforms-macOS%20%7C%20Linux%20%7C%20Windows-lightgrey.svg)](#build-from-source-macos-linux-windows)
[![Storage](https://img.shields.io/badge/Storage-Local%20SQLite-003B57.svg)](#where-your-files-live)
[![MCP Ready](https://img.shields.io/badge/AI--Ready-MCP%20Server-6f42c1.svg)](#supercharged-with-your-ai-assistant-mcp--local-api)

### The Free, Local-First Personal Database — In the Spirit of Bento & Tap Forms

**Organize everything in your life, your way — without subscriptions, cloud lock-in, or writing a single line of SQL.**

Remember how effortless **Mac Bento** made organizing recipes, home inventory, projects, and collections? Or love the power of **Tap Forms** — custom forms, calculated fields, linked collections, photo galleries, saved searches, and PDF reports — but want something **100% free, open-source, and stored in plain SQLite files you own forever**?

**Rowseed** brings the best of Bento and Tap Forms to a fast, native desktop app — and adds **built-in local AI assistant support (MCP)** so you can design forms, import data, or query your collections in plain English.

<p align="center">
  <img src="docs/screenshots/form-view.png" alt="Rowseed Form View — Home Inventory with star ratings, calculated totals, color-coded categories, photo gallery, and Markdown notes" width="100%" />
</p>

> **100% private & offline by default.** Zero accounts, zero telemetry, zero monthly fees. Everything lives in a clean, visible folder (`~/Documents/Rowseed`) powered by SQLite — back it up with Time Machine, copy it anywhere, or inspect it with any SQLite tool.

---

## Table of Contents
* [Visual Tour: Three Views for Every Collection](#visual-tour-three-views-for-every-collection)
* [Why Switch from Bento, Tap Forms, Airtable, or Spreadsheets?](#why-switch-from-bento-tap-forms-airtable-or-spreadsheets)
* [What You Can Organize (8 Built-In Templates)](#what-you-can-organize-8-built-in-templates)
* [23 Rich Field Types](#23-rich-field-types)
* [Supercharged With Your AI Assistant (MCP & Local API)](#supercharged-with-your-ai-assistant-mcp--local-api)
* [Try It in 60 Seconds (Example Showcase Database)](#try-it-in-60-seconds-example-showcase-database)
* [Where Your Files Live](#where-your-files-live)
* [Build from Source (macOS, Linux, Windows)](#build-from-source-macos-linux-windows)
* [License & Credits](#license--credits)

---

## Visual Tour: Three Views for Every Collection

Switch instantly with the **FORM | TABLE | CARDS** bar — every collection automatically gets all three views:

### Table View — Spreadsheet Speed + Live Totals
Sort by any column, edit inline, see color-coded categories and star ratings at a glance, and get live **Sum / Average / Min / Max** calculations in the footer bar.

<p align="center">
  <img src="docs/screenshots/table-view.png" alt="Rowseed Table View — Home Inventory with color-coded categories, star ratings, currency formatting, and live Sum footer bar" width="100%" />
</p>

### Card View — Visual Photo Grid
Browse movies, books, recipes, home inventory, or art collections as crisp visual cards with cover photos and key metadata.

<p align="center">
  <img src="docs/screenshots/card-view.png" alt="Rowseed Card View — Visual photo grid for collections" width="100%" />
</p>

---

## Why Switch from Bento, Tap Forms, Airtable, or Spreadsheets?

Spreadsheets break down the moment you add photos, receipts, long notes, or relationships. Cloud tools like Airtable and Notion lock your personal data behind subscriptions and internet connections. Rowseed gives you the full personal-database experience natively on your machine:

| What Bento & Tap Forms Users Love | How Rowseed Delivers It |
| :--- | :--- |
| **Visual Form Designer** | Drag, drop, and resize fields directly on your form canvas — plus **1-click Quick Add** for common fields. |
| **Form, Spreadsheet & Gallery Views** | Switch anytime with **FORM \| TABLE \| CARDS** — Master–Detail cards, sortable tables with live **Sum / Avg / Min / Max** footers, or a visual photo grid. |
| **Rich Media & Actionable Fields** | 23 field types: photo galleries with arrow-key lightbox, video clips with thumbnails, audio recordings, star ratings, Markdown notes, and clickable Call / Mail / Web / Maps buttons. |
| **Formulas & Linked Collections** | Auto-calculate totals (`[Unit Value] * [Quantity]`, `$today`, `$now`) and connect records across collections with **Link to Collection**. |
| **Smart Searches & Filtering** | Instant as-you-type search plus a visual **AND/OR Filter Builder** (`Filter: 2 rules (AND) ×`) that saves into reusable **Saved Searches** with custom icons. |
| **Print & PDF Reports** | Choose fields, sort order, and smart pagination (**Keep records together** or **One record per page**) to print or export clean PDFs. |
| **Easy Migration from Existing Apps** | **Smart CSV Import** auto-detects numbers, currency, dates, checkboxes, URLs, emails, and phone numbers from Bento, Tap Forms, Numbers, or Excel exports. |
| **Multiple Workspaces & Auto-Backups** | Keep *Personal*, *Work*, and *Client* databases completely separate, with **automatic rolling backups** (last 5) on quit. |
| **Price, Privacy & Openness** | **Free & open-source (AGPLv3) forever.** Plain SQLite (`data.db`) + a normal `files/` folder. Zero subscriptions, zero telemetry. |
| **AI-Native (MCP Built-In)** | Connect Claude, Cursor, or Antigravity over a private local socket to build collections, tidy forms, or fill in records live. |

---

## What You Can Organize (8 Built-In Templates)

Start from a blank canvas or click **New from Template...** to launch a polished collection in seconds:

* **Home Inventory** — items, rooms, purchase dates, currency values, automatic totals (`[Unit Value] * [Quantity]`), warranties, and photo galleries for insurance peace of mind
* **Contacts** — people, companies, clickable phone/email/website links, map addresses, color-coded tags, and portraits
* **Movies & TV** — posters, genre tags, watched checkboxes, 1–10 star ratings, trailers/video clips, and Markdown reviews
* **Book Library** — book covers, reading status, progress bars, star ratings, and reading notes
* **Recipes** — dish photos, prep + cook time auto-totals, ratings, source links, and Markdown ingredients & steps
* **Expense Tracker** — currency amounts, color-coded categories, receipt attachments, and live totals in Table View
* **Projects & Tasks** — priorities, statuses, due date reminders, progress bars, and project files
* **Vehicle Maintenance** — service history, mileage, costs, shop map locations, and receipt photos

---

## 23 Rich Field Types

| Category | Field Types |
| :--- | :--- |
| **Text & Notes** | Text (single-line or multi-line, defaults & auto-increment), Markdown Note (with live Preview), Section Heading |
| **Numbers & Formulas** | Number (decimal, scientific, currency, percentage, defaults & auto-increment), Calculation (`[Price] * [Quantity]`, `$today`, `$now`), Progress bar, Rating (1–10 stars) |
| **Dates & Reminders** | Date & Time (with built-in calendar picker & reminders), Creation Date, Modification Date |
| **Choices & Relationships** | Checkbox, Pick List (optional color-coding & multi-select tags), Cascading Pick List (multi-level hierarchy), **Link to Collection** (pick a record from another collection & jump straight to it) |
| **Contact & Maps** | Phone Number (Call button), Email Address (Mail button), Web Link (Open button), Location (Maps button) |
| **Media & Attachments** | Image (single photo), Gallery (ordered photos with arrow-key Lightbox viewer), Video (ordered video clips with macOS thumbnails), File List (any documents/PDFs), Audio Recordings (record & play voice memos) |

---

## Supercharged With Your AI Assistant (MCP & Local API)

Rowseed includes a built-in local workspace API and an MCP server ([tools/rowseed_mcp.py](tools/rowseed_mcp.py)) so your AI assistant can work directly inside your open Rowseed window — designing collections, arranging forms, adding/searching/updating records, attaching photos/videos/files, exporting CSV, or running SQL queries.

All communication stays strictly on your machine over a private per-user local socket (no network ports opened).

### MCP Client Setup

1. Open **Rowseed**.
2. Make sure **Python 3.10+** and [`uv`](https://docs.astral.sh/uv/) are installed.
3. Add this to your MCP client config (using your actual paths):

```json
{
  "mcpServers": {
    "rowseed": {
      "command": "uv",
      "args": [
        "run",
        "--script",
        "/absolute/path/to/rowseed/tools/rowseed_mcp.py",
        "--app",
        "/Users/yourname/Applications/Rowseed.app"
      ]
    }
  }
}
```

* Some clients need the full path to `uv` (e.g. `/opt/homebrew/bin/uv`).
* On Linux/Windows, pass the path to the `Rowseed` executable for `--app`.
* **19 MCP tools:** `list_collections`, `describe_collection`, `create_collection`, `rename_collection`, `delete_collection`, `add_field`, `modify_field`, `delete_field`, `list_records`, `search_records`, `insert_record`, `update_record`, `delete_record`, `attach_files`, `get_form`, `preview_form`, `apply_form`, `export_csv`, `query_sql`.

### Local JSON API

Scripts can also talk directly to the open Rowseed app by piping a compact JSON request to `--workspace-request`:

```sh
printf '%s\n' '{"version":1,"method":"list_collections","params":{}}' |
  ~/Applications/Rowseed.app/Contents/MacOS/Rowseed --workspace-request
```

See [tools/README.md](tools/README.md) for more examples.

---

## Try It in 60 Seconds (Example Showcase Database)

Want to see Rowseed in action with real sample data right away? Generate the bundled showcase workspace — pre-loaded with *Home Inventory*, *Favorite Recipes*, *Projects & Tasks*, and *Contacts* (the exact database shown in the screenshots above):

```sh
python3 tools/create_showcase_db.py --out ~/Documents/Rowseed-Showcase
```

Then in Rowseed, choose **File → Switch Workspace → Open Workspace Folder...** and select `~/Documents/Rowseed-Showcase`.

---

## Where Your Files Live

By default, Rowseed stores your workspace in a visible folder at `~/Documents/Rowseed`:
* `data.db` — standard SQLite database containing all collections in that workspace
* `files/` — all images, galleries, videos, audio recordings, and file attachments
* `backups/` — automatic rolling backups (last 5) created on quit when enabled

Change or reveal your workspace folder anytime from **Preferences → General → Database Directory** (**Reveal in Finder** / **Browse...**), or jump between separate workspaces via **File → Switch Workspace**. Each workspace folder keeps its own `data.db` and `files/` completely isolated.

---

## Build from Source (macOS, Linux, Windows)

Rowseed builds with **Qt 5.15** (Core, GUI, Widgets, SQL with `QSQLITE`, Network, SVG, Print Support, Multimedia, and Qt Test).

### macOS
```sh
make macos QMAKE=/path/to/qt5/bin/qmake
```
Produces a bundled, ad-hoc signed `build/macos/Rowseed.app` (using [scripts/build-macos.sh](scripts/build-macos.sh)).

### Linux
```sh
make linux
```
Produces `build/linux/rowseed` and `build/linux/rowseed.desktop` (using [scripts/build-linux.sh](scripts/build-linux.sh)).

### Windows (PowerShell)
```powershell
.\scripts\build-windows.ps1 -QtBin "C:\Qt\5.15.2\msvc2019_64\bin"
```
Produces a self-contained `build\windows\dist\Rowseed.exe` with Qt DLLs deployed via `windeployqt`.

### Run Tests
```sh
make test QMAKE=/path/to/qt5/bin/qmake
# Or with AddressSanitizer + UndefinedBehaviorSanitizer:
make test-asan QMAKE=/path/to/qt5/bin/qmake
```

See [doc/deployment/README.md](doc/deployment/README.md) for detailed packaging notes.

---

## License & Credits

Rowseed is licensed under the **GNU Affero General Public License v3.0 (AGPLv3)** — see [LICENSE](LICENSE).

Portions of Rowseed are derived from Symphytum (BSD 2-Clause License) — see [NOTICE](NOTICE) for full upstream attribution.

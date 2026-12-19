#!/usr/bin/env python3
"""Generate a rich Rowseed Showcase workspace demonstrating all key features."""

from __future__ import annotations

import argparse
import json
from pathlib import Path
import shutil
import sqlite3
import uuid

# FieldType enum values from components/metadataengine.h
TEXT = 1
NUMBER = 2
DATE = 3
CREATED = 4
MODIFIED = 5
CHECKBOX = 6
COMBOBOX = 7
PROGRESS = 8
IMAGE = 9
FILES = 10
URL = 11
EMAIL = 12


def sql_type_for(field_type: int) -> str:
    if field_type in (NUMBER,):
        return "REAL"
    if field_type in (CHECKBOX, COMBOBOX, PROGRESS, IMAGE):
        return "INTEGER"
    return "TEXT"


def create_collection(
    conn: sqlite3.Connection,
    order: int,
    name: str,
    icon_name: str,
    fields: list[dict],
    rows: list[list],
    saved_searches: list[tuple[str, str]] | None = None,
    report_templates: list[tuple[str, dict]] | None = None,
) -> int:
    table = "c" + uuid.uuid4().hex
    cur = conn.cursor()
    cur.execute(
        'INSERT INTO "collections" ("name", "type", "table_name", "c_order") VALUES (?, 1, ?, ?)',
        (name, table, order),
    )
    collection_id = cur.lastrowid

    col_defs = ['"_id" INTEGER PRIMARY KEY']
    for idx, f in enumerate(fields, start=1):
        col_defs.append(f'"{idx}" {sql_type_for(f["type"])}')
    cur.execute(f'CREATE TABLE "{table}" ({", ".join(col_defs)})')

    meta_table = f"{table}_metadata"
    cur.execute(f'CREATE TABLE "{meta_table}" ("_id" INTEGER PRIMARY KEY, "key" TEXT, "value" TEXT)')
    cur.executemany(
        f'INSERT INTO "{meta_table}" ("key", "value") VALUES (?, ?)',
        [("column_count", str(len(fields) + 1)), ("col0_name", "ID")],
    )

    for idx, f in enumerate(fields, start=1):
        x, y, w, h = f["pos"]
        entries = [
            (f"col{idx}_name", f["name"]),
            (f"col{idx}_type", str(f["type"])),
            (f"col{idx}_pos", f"{x};{y}"),
            (f"col{idx}_size", f"{w};{h}"),
            (f"col{idx}_display", f.get("display", "")),
            (f"col{idx}_edit", f.get("edit", "")),
            (f"col{idx}_trigger", f.get("trigger", "")),
        ]
        cur.executemany(f'INSERT INTO "{meta_table}" ("key", "value") VALUES (?, ?)', entries)

    # Collection icon preference
    cur.execute(
        f'INSERT INTO "{meta_table}" ("key", "value") VALUES (?, ?)',
        ("rowseed:icon:collection", json.dumps({"kind": "material", "value": icon_name})),
    )

    # Saved searches
    for s_name, s_query in (saved_searches or []):
        cur.execute(
            f'INSERT INTO "{meta_table}" ("key", "value") VALUES (?, ?)',
            (f"rowseed:search:{s_name}", json.dumps({"query": s_query})),
        )

    # Report templates
    for r_name, r_data in (report_templates or []):
        cur.execute(
            f'INSERT INTO "{meta_table}" ("key", "value") VALUES (?, ?)',
            (f"rowseed:reports:{r_name}", json.dumps(r_data)),
        )

    # Insert records
    if rows:
        col_names = ", ".join(f'"{i}"' for i in range(1, len(fields) + 1))
        placeholders = ", ".join("?" for _ in fields)
        cur.executemany(
            f'INSERT INTO "{table}" ({col_names}) VALUES ({placeholders})',
            rows,
        )

    return collection_id


def copy_sample_image(conn: sqlite3.Connection, src: Path, files_dir: Path, display_name: str) -> int:
    hash_name = str(uuid.uuid4())
    shutil.copy2(src, files_dir / hash_name)
    cur = conn.cursor()
    cur.execute(
        'INSERT INTO "files" ("name", "hash_name", "date_added", "original_dir_path") VALUES (?, ?, ?, ?)',
        (display_name, hash_name, "2026-12-01T10:00:00", str(src.parent)),
    )
    return cur.lastrowid


def build_showcase(output_dir: Path, repo_root: Path) -> None:
    output_dir.mkdir(parents=True, exist_ok=True)
    if any(output_dir.iterdir()):
        raise FileExistsError(f"Choose a new or empty workspace folder. {output_dir} contains files.")
    files_dir = output_dir / "files"
    files_dir.mkdir()

    db_path = output_dir / "data.db"
    conn = sqlite3.connect(db_path)
    cur = conn.cursor()

    cur.execute(
        'CREATE TABLE "collections" ("_id" INTEGER PRIMARY KEY, "name" TEXT, "type" INTEGER, "table_name" TEXT, "c_order" INTEGER)'
    )
    cur.execute('CREATE TABLE "symphytum_info" ("_id" INTEGER PRIMARY KEY, "key" TEXT, "value" TEXT)')
    cur.execute(
        'CREATE TABLE "files" ("_id" INTEGER PRIMARY KEY, "name" TEXT, "hash_name" TEXT, "date_added" TEXT, "original_dir_path" TEXT)'
    )
    cur.execute(
        'CREATE TABLE "alarms" ("_id" INTEGER PRIMARY KEY, "collection_id" INTEGER, "field_id" INTEGER, "record_id" INTEGER, "date_time" TEXT)'
    )
    cur.execute('INSERT INTO "symphytum_info" ("key", "value") VALUES ("db_version", "4")')

    sample_dir = repo_root / "resources" / "images" / "sample"
    img_sym = copy_sample_image(conn, sample_dir / "botanical.jpg", files_dir, "botanical-garden.jpg")
    img_cal = copy_sample_image(conn, sample_dir / "calendula.jpg", files_dir, "marigold-harvest.jpg")
    img_cof = copy_sample_image(conn, sample_dir / "coffea.jpg", files_dir, "espresso-beans.jpg")

    # 1. Contacts (created first so Projects can link to it!)
    contacts_id = create_collection(
        conn,
        order=4,
        name="Contacts",
        icon_name="contacts",
        fields=[
            {"name": "Full Name", "type": TEXT, "display": "markEmpty:1;", "edit": "noEmpty:1;", "pos": (0, 0, 2, 1)},
            {"name": "Photo", "type": IMAGE, "pos": (2, 0, 1, 2)},
            {"name": "Company / Role", "type": TEXT, "pos": (0, 1, 2, 1)},
            {"name": "Phone", "type": TEXT, "display": "phone:1;", "pos": (0, 2, 1, 1)},
            {"name": "Email", "type": EMAIL, "pos": (1, 2, 1, 1)},
            {"name": "Website", "type": URL, "pos": (2, 2, 1, 1)},
            {"name": "Location", "type": TEXT, "display": "location:1;", "pos": (0, 3, 2, 1)},
            {"name": "Tags", "type": COMBOBOX, "display": "items:Family,Friends,Work,Contractor;multiSelect:1;colorCoded:1;", "pos": (2, 3, 1, 1)},
            {"name": "Notes", "type": TEXT, "display": "markdown:1;", "pos": (0, 4, 3, 2)},
        ],
        rows=[
            [
                "Maya Lin", img_sym, "Studio Botanica — Landscape Architect",
                "+1 (415) 555-0142", "maya@studiobotanica.example", "https://example.com/maya",
                "San Francisco, CA", "1,2",
                "### Collaboration Notes\n- Great eye for **native drought-tolerant plants**\n- Prefers morning calls",
            ],
            [
                "David Park", img_cof, "Roast & Co. — Espresso Technician",
                "+1 (206) 555-0198", "david@roastco.example", "https://example.com/roastco",
                "Seattle, WA", "3",
                "### Service Info\n- Services espresso machines & grinders\n- Annual gasket tune-up every **October**",
            ],
            [
                "Elena Morales", img_cal, "Home Workshop — Woodworker",
                "+1 (503) 555-0174", "elena@woodshop.example", "https://example.com/elena",
                "Portland, OR", "1,3",
                "### Projects\n- Built the walnut dining table and floating kitchen shelves",
            ],
        ],
    )

    # 2. Home Inventory
    create_collection(
        conn,
        order=1,
        name="Home Inventory",
        icon_name="inventory_2",
        fields=[
            {"name": "Item", "type": TEXT, "display": "markEmpty:1;", "edit": "noEmpty:1;", "pos": (0, 0, 2, 1)},
            {"name": "Asset Tag", "type": TEXT, "edit": "autoInc:1;defaultValue:ITEM-;", "pos": (2, 0, 1, 1)},
            {"name": "Category", "type": COMBOBOX, "display": "items:Electronics,Kitchen,Furniture,Camera Gear,Garden;colorCoded:1;", "pos": (0, 1, 1, 1)},
            {"name": "Room", "type": TEXT, "pos": (1, 1, 1, 1)},
            {"name": "Purchase Date", "type": DATE, "pos": (2, 1, 1, 1)},
            {"name": "Unit Value", "type": NUMBER, "display": "displayMode:currency;currencySymbol:$;precision:2;", "pos": (0, 2, 1, 1)},
            {"name": "Quantity", "type": NUMBER, "display": "displayMode:decimal;precision:0;", "edit": "defaultValue:1;", "pos": (1, 2, 1, 1)},
            {"name": "Total Value", "type": TEXT, "display": "calc:1;formula:[Unit Value] * [Quantity];", "pos": (2, 2, 1, 1)},
            {"name": "Condition Rating", "type": PROGRESS, "display": "rating:1;max:5;", "pos": (0, 3, 2, 1)},
            {"name": "Warranty Active", "type": CHECKBOX, "pos": (2, 3, 1, 1)},
            {"name": "Photos", "type": FILES, "display": "gallery:1;", "pos": (0, 4, 2, 2)},
            {"name": "Notes", "type": TEXT, "display": "markdown:1;", "pos": (2, 4, 1, 2)},
        ],
        rows=[
            [
                "Breville Dual Boiler Espresso Machine", "ITEM-0001", 1, "Kitchen",
                "2025-10-12T00:00:00", 1699.00, 1, "1699", 5, 1, f"{img_cof},{img_cal}",
                "### Care\n- Descale every **90 days**\n- Serial: `BDB-88412`",
            ],
            [
                "MacBook Pro 14-inch", "ITEM-0002", 0, "Home Office",
                "2026-01-18T00:00:00", 1999.00, 1, "1999", 5, 1, f"{img_sym}",
                "AppleCare+ active through **Jan 2029**.",
            ],
            [
                "Walnut Dining Chairs", "ITEM-0003", 2, "Dining Room",
                "2024-06-05T00:00:00", 245.00, 6, "1470", 4, 0, f"{img_cal},{img_sym}",
                "Custom set of 6 oiled walnut chairs.",
            ],
            [
                "Mirrorless Camera + 35mm Lens", "ITEM-0004", 3, "Studio",
                "2025-04-22T00:00:00", 1250.00, 1, "1250", 5, 1, f"{img_sym},{img_cof}",
                "Stored in dry cabinet with 2 spare batteries.",
            ],
            [
                "Raised Cedar Herb Planters", "ITEM-0005", 4, "Back Patio",
                "2026-03-10T00:00:00", 140.00, 3, "420", 4, 0, f"{img_sym},{img_cal}",
                "Planted with rosemary, calendula, and basil.",
            ],
        ],
        saved_searches=[
            ("High Value ($500+)", 'smart:{"match":"AND","rules":[{"col":6,"op":"gte","val":"500"}]}'),
            ("Under Warranty", 'smart:{"match":"AND","rules":[{"col":10,"op":"eq","val":"1"}]}'),
        ],
        report_templates=[
            ("Insurance Summary", {
                "title": "Home Inventory — Insurance Summary",
                "fields": [1, 2, 3, 4, 6, 7, 8, 10],
                "sort": -6,
                "paper": 2,
                "orientation": 0,
                "pagination": "keep_together",
                "search": "",
            })
        ],
    )

    # 3. Favorite Recipes
    create_collection(
        conn,
        order=2,
        name="Favorite Recipes",
        icon_name="restaurant",
        fields=[
            {"name": "Dish Name", "type": TEXT, "display": "markEmpty:1;", "edit": "noEmpty:1;", "pos": (0, 0, 2, 1)},
            {"name": "Tags", "type": COMBOBOX, "display": "items:Quick,Vegetarian,Comfort Food,Coffee & Drinks,Dinner Party;multiSelect:1;colorCoded:1;", "pos": (2, 0, 1, 1)},
            {"name": "Timing & Rating", "type": TEXT, "display": "section:1;", "pos": (0, 1, 3, 1)},
            {"name": "Prep (min)", "type": NUMBER, "display": "displayMode:decimal;precision:0;", "pos": (0, 2, 1, 1)},
            {"name": "Cook (min)", "type": NUMBER, "display": "displayMode:decimal;precision:0;", "pos": (1, 2, 1, 1)},
            {"name": "Total (min)", "type": TEXT, "display": "calc:1;formula:[Prep (min)] + [Cook (min)];", "pos": (2, 2, 1, 1)},
            {"name": "Rating", "type": PROGRESS, "display": "rating:1;max:5;", "pos": (0, 3, 2, 1)},
            {"name": "Source URL", "type": URL, "pos": (2, 3, 1, 1)},
            {"name": "Photos", "type": FILES, "display": "gallery:1;", "pos": (0, 4, 1, 2)},
            {"name": "Ingredients & Steps", "type": TEXT, "display": "markdown:1;", "pos": (1, 4, 2, 2)},
        ],
        rows=[
            [
                "Honey Cardamom Iced Latte", "0,3", "", 5, 2, "7", 5, "https://example.com/cardamom-latte",
                f"{img_cof}",
                "### Ingredients\n- Double shot espresso\n- 1 tbsp raw honey + pinch of ground cardamom\n- Cold oat or whole milk over ice\n\n### Steps\n1. Pull espresso directly over honey & cardamom and stir.\n2. Pour over ice and top with cold milk.",
            ],
            [
                "Roasted Tomato & Basil Soup", "1,2", "", 15, 35, "50", 5, "https://example.com/tomato-soup",
                f"{img_cal},{img_sym}",
                "### Ingredients\n- 2 lbs Roma tomatoes, halved\n- 1 head garlic + 1 yellow onion\n- Fresh basil, olive oil, vegetable broth\n\n### Steps\n1. Roast tomatoes, onion, and garlic at **400°F** for 35 min.\n2. Blend smooth with broth and fresh basil.",
            ],
            [
                "Herbed Lemon Butter Pasta", "0,1,4", "", 10, 12, "22", 4, "https://example.com/lemon-pasta",
                f"{img_sym}",
                "### Ingredients\n- 12 oz spaghetti\n- Zest & juice of 2 lemons\n- 4 tbsp butter, parmesan, fresh parsley\n\n### Steps\n1. Boil pasta *al dente*, saving 1 cup pasta water.\n2. Toss with butter, lemon zest, parmesan, and splash of pasta water.",
            ],
        ],
        saved_searches=[
            ("5-Star Favorites", 'smart:{"match":"AND","rules":[{"col":7,"op":"gte","val":"5"}]}'),
            ("Under 30 Minutes", 'smart:{"match":"AND","rules":[{"col":6,"op":"lte","val":"30"}]}'),
        ],
    )

    # 4. Projects & Tasks (with Link to Collection -> Contacts!)
    create_collection(
        conn,
        order=3,
        name="Projects & Tasks",
        icon_name="check_circle",
        fields=[
            {"name": "Project", "type": TEXT, "display": "markEmpty:1;", "edit": "noEmpty:1;", "pos": (0, 0, 2, 1)},
            {"name": "Priority", "type": COMBOBOX, "display": "items:Low,Medium,High,Urgent;colorCoded:1;", "pos": (2, 0, 1, 1)},
            {"name": "Status", "type": COMBOBOX, "display": "items:To Do,In Progress,Waiting,Done;colorCoded:1;", "pos": (0, 1, 1, 1)},
            {"name": "Lead Contact", "type": TEXT, "display": f"link:1;linkCollection:{contacts_id};linkDisplayCol:1;", "pos": (1, 1, 1, 1)},
            {"name": "Due Date", "type": DATE, "pos": (2, 1, 1, 1)},
            {"name": "Progress", "type": PROGRESS, "display": "max:100;", "pos": (0, 2, 2, 1)},
            {"name": "Budget", "type": NUMBER, "display": "displayMode:currency;currencySymbol:$;precision:2;", "pos": (2, 2, 1, 1)},
            {"name": "Plan & Checklist", "type": TEXT, "display": "markdown:1;", "pos": (0, 3, 3, 2)},
        ],
        rows=[
            [
                "Back Patio Herb Garden", 2, 1, "1", "2026-12-20T00:00:00", 65, 850.00,
                "### Next Steps\n- Finish drip irrigation timer\n- Add mulch around cedar planters\n- Review plant spacing with **Maya Lin**",
            ],
            [
                "Espresso Bar Tune-Up", 1, 0, "2", "2026-12-15T00:00:00", 20, 180.00,
                "### Checklist\n- Replace group head gasket\n- Calibrate grinder burrs with **David Park**",
            ],
            [
                "Floating Kitchen Shelves", 2, 3, "3", "2026-11-10T00:00:00", 100, 620.00,
                "### Completed!\n- Installed 2 solid walnut shelves with concealed steel brackets.\n- Finished with matte beeswax oil.",
            ],
        ],
        saved_searches=[
            ("Active Projects", 'smart:{"match":"AND","rules":[{"col":3,"op":"neq","val":"3"}]}'),
        ],
    )

    conn.commit()
    conn.close()
    print(f"Created Rowseed Showcase workspace at: {output_dir}")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument(
        "--out",
        type=Path,
        default=Path.home() / "Documents" / "Rowseed-Showcase",
        help="Destination workspace folder",
    )
    args = parser.parse_args()
    repo_root = Path(__file__).resolve().parent.parent
    try:
        build_showcase(args.out.expanduser().resolve(), repo_root)
    except OSError as exc:
        parser.error(str(exc))

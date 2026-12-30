# /// script
# requires-python = ">=3.10"
# dependencies = ["mcp>=1.20,<2", "openpyxl>=3.1,<4", "defusedxml>=0.7,<1"]
# ///
"""Run only from GuiSmokeTest::testMcp against its temporary app and socket."""

import asyncio
import base64
import json
import os
import tempfile
import threading
from http.server import BaseHTTPRequestHandler, HTTPServer
from pathlib import Path

from mcp import ClientSession, StdioServerParameters
from mcp.client.stdio import stdio_client
from openpyxl import Workbook


async def exercise(client, folder):
    invoked = set()

    async def call(name, /, *, failure=None, **arguments):
        invoked.add(name)
        response = await client.call_tool(name, arguments)
        message = response.content[0].text
        if failure:
            assert response.isError and failure in message, (name, failure, message)
            return
        assert not response.isError, (name, message)
        assert response.structuredContent == json.loads(message), name
        return response.structuredContent

    await client.initialize()
    tools = {tool.name for tool in (await client.list_tools()).tools}
    assert {"inspect_import", "import_records", "batch_records", "get_record", "search_workspace"} <= tools, (
        tools
    )
    print(f"Discovered {len(tools)} MCP tools", flush=True)
    if os.getenv("ROWSEED_TEST_PREFERENCES"):
        for tool in ("list_collections", "list_templates", "list_libraries", "describe_schema"):
            await call(tool)
        await call("query_view", view_name="rowseed_fields")
        await call("search_workspace", query="Paper")
        await call("resolve_records", references="Papers db Test")
        await call("query_sql", sql="SELECT 1", failure="workspace_busy")
        await call("delete_collection", collection_id=1, failure="workspace_busy")
        await call("insert_record", collection_id=1, values={"1": "Test"}, failure="workspace_busy")
        print("Preferences read and write checks passed", flush=True)
        return
    fields = [
        {"name": "SKU", "type": "text", "required": True},
        {"name": "Stock", "type": "number", "strict": True},
        {"name": "Notes", "type": "text"},
        {"name": "State", "type": "choice", "choices": ["Open", "Done"]},
        {"name": "Ready", "type": "checkbox"},
        {"name": "Due", "type": "date"},
    ]
    schema = await call("create_collection", name="Inventory", fields=fields)
    assert [f["type"] for f in schema["fields"]] == [f["type"] for f in fields]
    assert schema["fields"][1]["sql_column"] == "stock"
    cid = schema["id"]
    keys = {f["name"]: str(f["id"]) for f in schema["fields"]}
    csv = folder / "orders.csv"
    csv.write_text(
        '\ufeffCode,Stock,Notes,State,Ready,Due\n001,2,"Café, blue\nsecond line",Open,yes,2026-12-19\n',
        encoding="utf-8",
    )
    data = {"path": str(csv), "collection_id": cid, "mapping": {"Code": "SKU"}, "match_field": "SKU"}
    inspection = await call("inspect_import", path=str(csv))
    assert inspection["row_count"] == 1 and inspection["sample"][0]["Code"] == "001"
    assert [f["type"] for f in inspection["suggested_fields"]] == [
        "text",
        "number",
        "text",
        "text",
        "checkbox",
        "date",
    ]
    await call("import_records", collection_id=cid, path=str(csv), failure="Code")
    bad = folder / "bad.csv"
    for content, reason in [
        ("SKU,sku\n1,2", "unique"),
        ('SKU,Stock\n"unfinished', "unexpected end"),
        ("SKU,Stock\n001", "cells"),
    ]:
        bad.write_text(content)
        await call("inspect_import", path=str(bad), failure=reason)
    legacy = folder / "legacy.csv"
    legacy.write_bytes("SKU;Title\n007;Café".encode("cp1252"))
    detected = await call("inspect_import", path=str(legacy), delimiter=";", encoding="windows-1252")
    assert detected["sample"] == [{"SKU": "007", "Title": "Café"}]
    duplicate = folder / "duplicate.jsonl"
    duplicate.write_text('{"Title":"A","Title":"B"}')
    await call("inspect_import", path=str(duplicate), failure="Duplicate JSON")
    competing = await call("import_records", **data)
    plan = await call("import_records", **data)
    assert plan["inserts"] == 1 and not plan["applied"]
    assert not (await call("list_records", collection_id=cid))["records"]
    saved = await call("import_records", **data, preview_token=plan["preview_token"])
    await call("commit_preview", preview_token=competing["preview_token"], failure="conflict")
    rid = saved["record_ids"][0]
    await call("import_records", **data, preview_token=plan["preview_token"], failure="conflict")
    first = await call("get_record", collection_id=cid, record_id=rid)
    assert first["values"][keys["SKU"]] == "001"
    assert first["values"][keys["Notes"]] == "Café, blue\nsecond line"
    assert int(first["values"][keys["Ready"]]) == 1
    assert int(first["values"][keys["State"]]) == 0
    assert (await call("search_workspace", query="Café"))["total"] == 1

    for query, accent, count in [("CAFÉ", False, 1), ("CAFE", False, 0), ("cafe", True, 1), ("cafe\u0301", False, 1)]:
        options = dict(query=query, accent_insensitive=accent)
        assert len((await call("search_records", collection_id=cid, **options))["records"]) == count, query
        assert (await call("search_workspace", **options))["total"] == count
    compact = await call("search_records", collection_id=cid, query="CAFÉ", fields=["SKU", int(keys["State"])],
                         include_revision=False, format="compact")
    assert compact["columns"] == ["id", "SKU", "State"] and compact["rows"] == [[rid, "001", "Open"]], compact
    short = await call("get_record", collection_id=cid, record_id=rid, fields=["Notes"], max_text_length=4)
    assert short["text_truncated"] and short["values"] == {"Notes": "Café"} and short["revision"] == first["revision"]
    await call("get_record", collection_id=cid, record_id=rid, fields=["Missing"], failure="invalid_field")
    await call("batch_records", collection_id=cid, rows=[{"values":{"State":"Unknown"}}], failure="Done")

    special = await call("insert_record", collection_id=cid,
                         values={"SKU":"niño 🧪","Notes":"Cafe\u0301 O'Brien" + "x"*100})
    # Both shortened row bodies fit. Including the envelope forces row two onto the next page.
    options = dict(collection_id=cid, fields=["Notes"], format="compact", include_revision=False,
                   max_text_length=72, max_bytes=144)
    page = await call("list_records", **options)
    assert page["rows"] == [[rid, first["values"][keys["Notes"]]]] and page["next_after_id"] == rid
    assert not page.get("text_truncated"), page
    resumed = await call("list_records", **dict(options, after_id=rid, max_bytes=256))
    assert resumed["text_truncated"] and resumed["rows"][0][0] == special["id"]
    await call("insert_record", collection_id=cid, values={keys["SKU"]:"check", keys["State"]:"bad%4"},
               failure="bad%4. Expected one of Open, Done (2 choices)")
    for query, count in [("nino",0), ("NIÑO",1), ("CAFÉ O'Brien",1), ("cafe o'brien",1)]:
        opts = dict(query=query, accent_insensitive=True)
        assert len((await call("search_records",collection_id=cid,**opts))["records"]) == count, query
        assert (await call("search_workspace",**opts))["total"] == count, query
    await call("delete_record",collection_id=cid,record_id=special["id"],revision=special["revision"])

    book = Workbook()
    book.active.append(["Code", "Stock", "Notes", "State"])
    book.active.append(["001", 8, None, "Done"])
    book.active.append(["002", 4, "new", "Open"])
    path = folder / "orders.xlsx"
    book.save(path)
    workbook_with_formulas = folder / "formula.xlsx"
    book.active.append(["003", "=1+4", None, "Open"])
    book.save(workbook_with_formulas)
    await call("inspect_import", path=str(workbook_with_formulas), failure="B4")
    sparse = Workbook()
    sparse.active["A1"] = "Code"
    sparse.active["ZZ100001"] = 1
    sparse_path = folder / "sparse.xlsx"
    sparse.save(sparse_path)
    await call("inspect_import", path=str(sparse_path), failure="smaller worksheet")
    data["path"] = str(path)
    plan = await call("import_records", **data)
    assert (plan["updates"], plan["inserts"]) == (1, 1)
    await call("import_records", **data, preview_token=plan["preview_token"])
    row = await call("get_record", collection_id=cid, record_id=rid)
    assert row["values"][keys["Notes"]] == first["values"][keys["Notes"]]
    assert int(row["values"][keys["Stock"]]) == 8
    assert int(row["values"][keys["State"]]) == 1
    patch = {
        "collection_id": cid,
        "rows": [{"record_id": rid, "revision": row["revision"], "values": {"Stock": 10, "Notes": None}}],
    }
    plan = await call("batch_records", **patch)
    await call("batch_records", **patch, preview_token=plan["preview_token"])
    updated = await call("get_record", collection_id=cid, record_id=rid)
    assert updated["values"][keys["Notes"]] is None and int(updated["values"][keys["Stock"]]) == 10
    await call("batch_records", **patch, failure="changed")
    for ext, content in [
        ("tsv", "Code\tStock\n003\t5"),
        ("json", '[{"Code":"004","Stock":6}]'),
        ("jsonl", '{"Code":"005","Stock":7}\n'),
    ]:
        path = folder / ("orders." + ext)
        path.write_text(content)
        data["path"] = str(path)
        plan = await call("import_records", **data)
        await call("import_records", **data, preview_token=plan["preview_token"])
    await call(
        "modify_field",
        collection_id=cid,
        field_id=int(keys["State"]),
        choices=["Done", "Open"],
        failure="conflict",
    )
    await call(
        "modify_field", collection_id=cid, field_id=int(keys["State"]), choices=["Open", "Done", "Paused"]
    )
    path.write_text('{"Code":"006","Stock":1}\n{"Code":"007","Stock":"invalid"}')
    await call("import_records", **data, failure="Stock")
    exported = folder / "output.csv"
    assert (await call("export_csv", collection_id=cid, output_path=str(exported)))["rows_exported"] == 5
    await call("export_csv", collection_id=cid, output_path=str(exported), failure="storage_error")

    await call("rename_collection", collection_id=cid, name="Warehouse")
    assert (await call("describe_collection", collection_id=cid))["name"] == "Warehouse"
    assert (await call("search_records", collection_id=cid, query="002"))["records"]
    first = await call("search_records", collection_id=cid, query="00", limit=1)
    cursor = first["next_after_id"]
    second = await call("search_records", collection_id=cid, query="00", limit=1, after_id=cursor)
    assert second["records"][0]["id"] > cursor
    await call("search_records", collection_id=cid, query="00", offset=1, after_id=cursor, failure="invalid_input")
    form = await call("get_form", collection_id=cid)
    layout = {"collection_id": cid, "placements": form["placements"]}
    assert (await call("preview_form", **layout))["valid"]
    await call("apply_form", **layout, revision=form["revision"])
    added = await call("add_field", collection_id=cid, field={"name": "Spare", "type": "text"})
    extra = added["added_field_id"]
    changed = await call("modify_field", collection_id=cid, field_id=extra, name="Shelf")
    assert any(field["name"] == "Shelf" for field in changed["fields"])
    async def indexes():
        return (await call("query_sql", sql="SELECT name FROM sqlite_master WHERE type='index' AND name GLOB 'rowseed_idx_*'"))["rows"]

    baseline = await indexes()
    plan = await call("batch_records", collection_id=cid, rows=[{"values": {"SKU":"schema-test"}}])
    await call("modify_field", collection_id=cid, field_id=extra, indexed=True)
    await call("commit_preview", preview_token=plan["preview_token"], failure="conflict")
    assert len(await indexes()) == len(baseline)+1
    await call("modify_field", collection_id=cid, field_id=extra, indexed=False)
    assert await indexes() == baseline
    await call("modify_field", collection_id=cid, field_id=int(keys["SKU"]), indexed=True)
    await call("delete_field", collection_id=cid, field_id=extra)
    one = await call("insert_record", collection_id=cid, values={keys["SKU"]: "temp"})
    two = await call(
        "update_record",
        collection_id=cid,
        record_id=one["id"],
        revision=one["revision"],
        values={keys["Stock"]: 7},
    )
    await call(
        "delete_record", collection_id=cid, record_id=one["id"], revision=one["revision"], failure="conflict"
    )
    await call("delete_record", collection_id=cid, record_id=one["id"], revision=two["revision"])
    assert (await call("query_sql", sql="SELECT 1"))["rows"] == [[1]]
    described = await call("describe_collection", collection_id=cid)
    assert described["view_name"] == "v_warehouse"
    assert len(await indexes()) == len(baseline)+1
    explain = await call("query_sql", sql="EXPLAIN QUERY PLAN SELECT * FROM v_warehouse WHERE sku='001'")
    assert "rowseed_idx_" in str(explain["rows"]), explain
    schema_overview = await call("describe_schema", collection_id=cid)
    assert any(c["view_name"] == "v_warehouse" for c in schema_overview["collections"])
    assert any(f["column_name"] == "state" and f["choices"] for f in schema_overview["fields"])
    assert any(d["topic"] == "duckdb" for d in schema_overview["docs"])
    view_rows = await call(
        "query_view",
        view_name="v_warehouse",
        columns=["sku", "state", "stock"],
        where="sku = '001'",
        order_by="_id ASC",
        limit=10,
    )
    assert view_rows["count"] == 1
    assert view_rows["rows"][0]["sku"] == "001"
    assert view_rows["rows"][0]["state"] == "Done"
    assert int(view_rows["rows"][0]["stock"]) == 10
    await call("query_view", view_name="sqlite_master", failure="Unknown readable view")
    assert len((await call("list_records", collection_id=cid))["records"]) == 5

    assert len((await call("list_templates"))["templates"]) == 9
    lib = await call("create_from_template", template="Visual Library", name="Reference")
    library = next(x for x in (await call("list_libraries"))["libraries"] if x["id"] == lib["id"])
    target = {"collection_id": lib["id"], "target": library["target"]}
    imported = await call("import_library_files", **target, paths=[str(csv)])
    details = await call("get_record", collection_id=lib["id"], record_id=imported["record_ids"][0])
    csv_att = next(a[0] for a in details["attachments"].values() if a and a[0]["name"] == csv.name)
    assert Path(csv_att["path"]).is_file()
    await call("view_image", collection_id=lib["id"], record_id=details["id"], failure="No supported image")
    await call(
        "view_image",
        collection_id=lib["id"],
        record_id=details["id"],
        attachment_id=csv_att["id"],
        failure="Unsupported image",
    )
    png_bytes = base64.b64decode(
        "iVBORw0KGgoAAAANSUhEUgAAAAEAAAABCAQAAAC1HAwCAAAAC0lEQVR42mP8/x8AAwMCAO+ip1sAAAAASUVORK5CYII="
    )
    pixel = folder / "pixel.png"
    pixel.write_bytes(png_bytes)
    file_id = next(field["id"] for field in lib["fields"] if field["type"] == "files")
    attached = await call(
        "attach_files",
        collection_id=lib["id"],
        field_id=file_id,
        record_id=details["id"],
        paths=[str(exported), str(pixel)],
        revision=details["revision"],
    )
    assert len(attached["attached_file_ids"]) == 2
    img_reply = await client.call_tool(
        "view_image", {"collection_id": lib["id"], "record_id": details["id"]}
    )
    assert not img_reply.isError and img_reply.content[0].type == "image"
    assert img_reply.content[0].mimeType == "image/png"
    assert base64.b64decode(img_reply.content[0].data) == png_bytes
    img_by_id = await client.call_tool(
        "view_image",
        {
            "collection_id": lib["id"],
            "record_id": details["id"],
            "attachment_id": attached["attached_file_ids"][1],
        },
    )
    assert not img_by_id.isError and base64.b64decode(img_by_id.content[0].data) == png_bytes
    await call(
        "view_image", collection_id=lib["id"], record_id=details["id"], attachment_id=999999, failure="not found"
    )
    bookmark = await call("save_link", **target, title="Example", url="https://example.org")
    assert bookmark["record_id"] != details["id"]
    assert len((await call("list_records", collection_id=lib["id"]))["records"]) == 2
    views = await call("list_saved_views", collection_id=lib["id"])
    assert "Untagged" in views["views"]
    untagged = {"collection_id": lib["id"], "view": "Untagged"}
    group = (await call("list_records", **untagged))["records"]
    assert len(group) == 2
    patch = {
        "collection_id": lib["id"],
        "record_ids": [item["id"] for item in group],
        "values": {"Tags": "research", "Rating": 4},
    }
    plan = await call("bulk_update", **patch)
    assert plan["updates"] == 2 and len((await call("list_records", **untagged))["records"]) == 2
    await call("bulk_update", **patch, preview_token=plan["preview_token"])
    assert not (await call("list_records", **untagged))["records"]
    assert len((await call("list_records", collection_id=lib["id"], view="Top rated"))["records"]) == 2
    await call("list_records", collection_id=lib["id"], view="missing", failure="not_found")
    await call("delete_collection", collection_id=cid)
    assert cid not in [item["id"] for item in (await call("list_collections"))["collections"]]
    assert (await call("describe_collection", collection_id=lib["id"]))["name"] == "Reference"
    inventory = await call("create_from_template", template="Home Inventory", name="Kitchen")
    inv = inventory["id"]
    by_name = {f["name"]: str(f["id"]) for f in inventory["fields"]}
    await call("modify_field", collection_id=inv, field_id=int(by_name["Quantity"]), strict=True)
    record = await call(
        "insert_record", collection_id=inv, values={by_name["Item"]: "Cup", by_name["Unit Value"]: 3}
    )
    assert int(record["values"][by_name["Quantity"]]) == 1
    assert float(record["values"][by_name["Total Value"]]) == 3
    edit = {"collection_id": inv, "rows": [{"record_id": record["id"], "values": {"Quantity": 4}}]}
    plan = await call("batch_records", **edit)
    await call("batch_records", **edit, preview_token=plan["preview_token"])
    changed = await call("get_record", collection_id=inv, record_id=record["id"])
    assert float(changed["values"][by_name["Total Value"]]) == 12
    await call("batch_records", collection_id=inv, rows=[{"values": {"Total Value": 1}}], failure="managed")
    await call(
        "batch_records",
        collection_id=lib["id"],
        rows=[{"values": {"Title": "Pot", "Rating": 6}}],
        failure="between",
    )
    many = folder / "many.csv"
    many.write_text("Code,Stock\n" + "".join(f"{n:05d},1\n" for n in range(1001)))
    data.update(
        path=str(many), collection_id=inv, mapping={"Code": "Item", "Stock": "Quantity"}, match_field="Item"
    )
    await call("import_records", **data, failure="1000")
    bound = await call("import_records", **data, limit=1000)
    assert bound["inserts"] == 1000 and bound["remaining"] == 1
    many.write_text(many.read_text().replace("00001,1", "00001,2"))
    await call("import_records", **data, limit=1000, preview_token=bound["preview_token"], failure="conflict")
    assert len((await call("list_records", collection_id=inv))["records"]) == 1
    fresh = await call("import_records", **data, limit=1000)
    assert (await call("import_records", **data, limit=1000, preview_token=fresh["preview_token"]))[
        "inserts"
    ] == 1000
    assert len((await call("list_records", collection_id=inv, offset=1000))["records"]) == 1
    await call("import_records", **data, limit=1, offset=1000, update_only=True, failure="No matching")
    large = folder / "large.json"
    large.write_text(json.dumps([{"Item": "A" * 1024 * 1024}]))
    await call("import_records", collection_id=inv, path=str(large), failure="1 MiB")
    for name, title in [("Flowers", "Red Rose 1"), ("Tree", "Oak"), ("Animal", "Dog")]:
        group = await call("create_collection", name=name, fields=[{"name": "Name", "type": "text"}])
        values = {str(group["fields"][0]["id"]): title}
        await call("insert_record", collection_id=group["id"], values=values)
    example = "flowers db red rose 1; tree db oak; animal db dog"
    results = (await call("resolve_records", references=example))["results"]
    assert [r["fields"][0]["value"] for r in results] == ["Red Rose 1", "Oak", "Dog"]
    assert len({r["collection_id"] for r in results}) == 3
    assert all(r["active_workspace"] and r["status"] == "resolved" for r in results)
    pasted = "\n".join(f'{r["collection"]} · {r["title"]} [{r["reference"]}]' for r in results)
    exact = (await call("resolve_records", references=pasted))["results"]
    assert [r["title"] for r in exact] == ["Red Rose 1", "Oak", "Dog"]
    await call("resolve_records", references="tree db oak;" * 51, failure="1 to 50")

    # Test new Phase 1 & Phase 2 field types
    ext_schema = await call(
        "create_collection",
        name="Assets & Projects",
        fields=[
            {"name": "Name", "type": "text", "required": True},
            {"name": "Budget", "type": "currency", "currency_symbol": "$", "precision": 2},
            {"name": "Margin", "type": "percent", "precision": 1},
            {"name": "Runtime", "type": "duration", "strict": True},
            {"name": "Span", "type": "date_range", "strict": True},
            {"name": "Seq", "type": "autonumber", "prefix": "AST-"},
            {"name": "Tags", "type": "tags"},
            {"name": "Color", "type": "color", "strict": True},
            {"name": "Code", "type": "barcode"},
            {"name": "Snippet", "type": "code"},
            {"name": "Key", "type": "secret"},
            {"name": "UID", "type": "uuid", "strict": True},
            {"name": "Sign", "type": "signature"},
            {"name": "Items", "type": "subtable", "subtable_columns": ["Part", "Qty"], "strict": True},
            {"name": "Run", "type": "button", "button_label": "Stamp", "button_action": "stamp_date"},
        ],
    )
    ext_id = ext_schema["id"]
    ef = {f["name"]: str(f["id"]) for f in ext_schema["fields"]}
    ext_rec = await call(
        "insert_record",
        collection_id=ext_id,
        values={
            ef["Name"]: "Hero Banner",
            ef["Budget"]: 125.5,
            ef["Margin"]: 42.5,
            ef["Runtime"]: "1h 30m",
            ef["Span"]: "2026-01-01..2026-01-15",
            ef["Tags"]: "design, web",
            ef["Color"]: "#FF0000, #00FF00",
            ef["Code"]: "978-0131103627",
            ef["Snippet"]: '{"ok": true}',
            ef["Key"]: "super-secret",
            ef["Items"]: '[{"Part":"Frame","Qty":"2"}]',
        },
    )
    assert ext_rec["values"][ef["Key"]] is None
    assert ext_rec["values"][ef["Seq"]] == "AST-0001"
    assert len(ext_rec["values"][ef["UID"]]) == 36
    await call(
        "insert_record",
        collection_id=ext_id,
        values={ef["Name"]: "BadColor", ef["Color"]: "not-a-color"},
        failure="hex color",
    )

    # Test lookup and rollup across linked collections
    child_schema = await call(
        "create_collection",
        name="Tasks",
        fields=[
            {"name": "Task", "type": "text", "required": True},
            {"name": "Project", "type": "link", "link_collection_id": ext_id, "link_display_column": 1},
            {"name": "Hours", "type": "number"},
        ],
    )
    child_id = child_schema["id"]
    cf = {f["name"]: str(f["id"]) for f in child_schema["fields"]}
    added_lookup = await call(
        "add_field",
        collection_id=child_id,
        field={
            "name": "Project Name",
            "type": "lookup",
            "lookup_link_field_id": int(cf["Project"]),
            "lookup_target_column": 1,
        },
    )
    lookup_fid = str(added_lookup["added_field_id"])
    t1 = await call(
        "insert_record",
        collection_id=child_id,
        values={cf["Task"]: "Mockup", cf["Project"]: str(ext_rec["id"]), cf["Hours"]: 3},
    )
    assert t1["values"][lookup_fid] == "Hero Banner"
    added_rollup = await call(
        "add_field",
        collection_id=ext_id,
        field={
            "name": "Total Hours",
            "type": "rollup",
            "rollup_collection_id": child_id,
            "rollup_link_column": 2,
            "rollup_target_column": 3,
            "rollup_op": "sum",
        },
    )
    rollup_fid = str(added_rollup["added_field_id"])
    live = await call("list_records", collection_id=ext_id)
    assert float(live["records"][0]["values"][rollup_fid]) == 3.0
    refreshed = await call(
        "update_record",
        collection_id=ext_id,
        record_id=ext_rec["id"],
        values={ef["Name"]: "Hero Banner"},
    )
    assert float(refreshed["values"][rollup_fid]) == 3.0

    # Test Eagle-style MCP tools (save_asset_from_url, save_web_clip, update_tags, search_by_color, find_duplicates)
    class _Handler(BaseHTTPRequestHandler):
        def do_GET(self):
            self.send_response(200)
            self.send_header("Content-Type", "image/png")
            self.end_headers()
            self.wfile.write(png_bytes)

        def log_message(self, *_):
            pass

    srv = HTTPServer(("127.0.0.1", 0), _Handler)
    srv_thread = threading.Thread(target=srv.serve_forever, daemon=True)
    srv_thread.start()
    try:
        img_url = f"http://127.0.0.1:{srv.server_port}/swatch.png"
        saved_asset = await call(
            "save_asset_from_url",
            collection_id=lib["id"],
            url=img_url,
            title="White Pixel",
            tags="ui, reference",
        )
        assert saved_asset["dimensions"] == "1x1" and saved_asset["dominant_colors"]
        clipped = await call(
            "save_web_clip",
            collection_id=lib["id"],
            title="Design Article",
            url="https://example.org/design",
            excerpt="Clean layout notes.",
            tags="article",
        )
        assert clipped["saved"]
        tagged = await call(
            "update_tags",
            collection_id=lib["id"],
            record_ids=[saved_asset["record_id"]],
            add=["eagle", "UI"],
            remove=["reference"],
        )
        assert tagged["records"][0]["tags"] == "ui, eagle"
        color_hits = await call(
            "search_by_color",
            collection_id=lib["id"],
            hex_color=saved_asset["dominant_colors"][0],
            tolerance=20,
        )
        assert any(m["record_id"] == saved_asset["record_id"] for m in color_hits["matches"])
        dups = await call("find_duplicates", collection_id=lib["id"])
        assert dups["count"] >= 1
    finally:
        srv.shutdown()
        srv.server_close()

    view = {
        "name": "Unread",
        "mode": "cards",
        "sort": "Title",
        "rules": [{"field": "Status", "value": "Unread"}],
    }
    papers = {
        "name": "Papers",
        "fields": [
            {
                "name": "Title",
                "type": "text",
                "required": True,
                "placement": {"x": 0, "y": 0, "width": 2},
            },
            {"name": "Status", "type": "choice", "choices": ["Read", "Unread"]},
            {"name": "Year", "type": "number", "strict": True, "indexed": True},
        ],
        "views": [view],
    }
    await call(
        "apply_spec",
        **papers,
        rows=[{"Title": "A"}, {"Year": 2025}],
        failure="invalid_row",
    )
    assert not any(
        c["name"] == "Papers" for c in (await call("list_collections"))["collections"]
    )
    plan = await call(
        "apply_spec", **papers, rows=[{"Title": "A", "Status": "Unread", "Year": 2020}]
    )
    assert plan["inserts"] == 1 and not plan["applied"]
    assert plan["form"]["placements"][0]["field"] == "Title"
    await call("describe_collection", collection_id="Papers", failure="Unknown")
    token = plan["preview_token"]
    done = await call("commit_preview", preview_token=token)
    assert done["applied"] and done["inserts"] == 1
    await call("commit_preview", preview_token=token, failure="conflict")
    await call("apply_spec", **papers, failure="conflict")
    assert (
        len(
            (await call("list_records", collection_id="Papers", view="Unread"))[
                "records"
            ]
        )
        == 1
    )
    record = await call(
        "insert_record", collection_id="Papers", values={"Title": "B", "Status": "Read"}
    )
    assert "values" not in record and record["revision"]
    changed = await call(
        "update_record",
        collection_id="Papers",
        record_id=record["id"],
        values={"Status": "Unread"},
        verbose=True,
    )
    assert "values" in changed
    assert (
        len(
            (await call("list_records", collection_id="Papers", view="Unread"))[
                "records"
            ]
        )
        == 2
    )
    detail = (await call("list_saved_views", collection_id="Papers", include_definition=True))["views"][0]
    assert detail["filter"]["rules"] and detail["view"]["mode"] == 2
    assert (await call("describe_collection", collection_id="Papers"))["fields"][2]["indexed"]
    await call("save_view", collection_id="Papers", view=view, failure="conflict")
    await call(
        "save_view", collection_id="Papers", view=dict(view, mode="table"), replace=True, revision=detail["revision"]
    )
    await call("delete_view", collection_id="Papers", name="Unread", revision=detail["revision"], failure="conflict")
    await call("delete_view", collection_id="Papers", name="Unread")
    assert not (await call("list_saved_views", collection_id="Papers"))["views"]
    stale = await call(
        "batch_records",
        collection_id="Papers",
        rows=[{"record_id": record["id"], "values": {"Title": "D"}}],
    )
    await call(
        "update_record",
        collection_id="Papers",
        record_id=record["id"],
        values={"Title": "C"},
    )
    await call(
        "commit_preview", preview_token=stale["preview_token"], failure="conflict"
    )
    for n in [1000, 1000, 639]:
        plan = await call(
            "batch_records",
            collection_id="Papers",
            rows=[{"values": {"Title": f"Paper {i}"}} for i in range(n)],
        )
        done = await call("commit_preview", preview_token=plan["preview_token"])
        assert done["inserts"] == n and "record_ids" not in done
        assert len(json.dumps({"preview_token": plan["preview_token"]})) < 100
        await call(
            "commit_preview", preview_token=plan["preview_token"], failure="conflict"
        )
    assert (
        len(
            (await call("list_records", collection_id="Papers", offset=2640))["records"]
        )
        == 1
    )
    for desc in (True, False):
        await call("save_view", collection_id="Papers", view={"name":"Sorted","sort":"Year","descending":desc}, replace=True)
        page = await call("list_records", collection_id="Papers", view="Sorted", fields=["Title"], format="compact",
                          include_revision=False, max_bytes=180)
        assert len(json.dumps(page, ensure_ascii=False, separators=(",",":")).encode()) <= 180
        more = await call("list_records", collection_id="Papers", view="Sorted", after_id=page["next_after_id"], limit=3)
        expected = await call("list_records", collection_id="Papers", view="Sorted", limit=len(page["rows"])+3)
        assert [r[0] for r in page["rows"]] + [r["id"] for r in more["records"]] == [r["id"] for r in expected["records"]]
        await call("list_records", collection_id="Papers", view="Sorted", after_id=9999999, failure="conflict")
    await call("list_records", collection_id="Papers", max_bytes=128, failure="response_too_large")
    import statistics
    import time

    for tool, kwargs in [
        ("list_collections", {}),
        ("query_view", {"view_name": "v_papers", "columns": ["title"], "limit": 5}),
    ]:
        timings = []
        for _ in range(15):
            start = time.perf_counter()
            await call(tool, **kwargs)
            timings.append((time.perf_counter() - start) * 1000)
        print(f"{tool} median {statistics.median(timings):.2f} ms", flush=True)
    years = await call("create_collection", name="Years", fields=[
        {"name": "Year", "type": "choice", "choices": ["2025", "2026"]},
        {"name": "Title", "type": "text"},
        {"name": "Tags", "type": "choice", "choices": ["A", "B"], "multi_select": True},
        {"name": "Topic", "type": "cascade", "choices": [{"label": "Books", "children": [{"label": "Art"}]}]},
    ])
    year, title, tags, topic = (str(f["id"]) for f in years["fields"])
    inserts, updates = [], []
    for i in range(15):
        start = time.perf_counter()
        row = await call("insert_record", collection_id=years["id"], values={year: "2026", title: str(i)})
        inserts.append((time.perf_counter() - start) * 1000)
        assert str(row["values"][year]) == "1", row
        start = time.perf_counter()
        edited = await call("update_record", collection_id=years["id"], record_id=row["id"],
                            revision=row["revision"], values={year: 0})
        updates.append((time.perf_counter() - start) * 1000)
        assert str(edited["values"][year]) == "0"
    print(f"ID insert/update medians {statistics.median(inserts):.2f}/{statistics.median(updates):.2f} ms", flush=True)
    selected = await call("insert_record", collection_id=years["id"],
                          values={tags: "B, a, B", topic: "Books > Art"})
    assert selected["values"][tags] == "1,0"
    assert selected["values"][topic] == years["fields"][3]["choices"][0]["children"][0]["id"]
    named = await call("insert_record", collection_id="Years", values={"Year": "2026"}, verbose=True)
    assert str(named["values"][year]) == "1"
    await call("insert_record", collection_id=years["id"], values={year: "2027"}, failure="invalid_value")
    await call("delete_collection", collection_id=years["id"])
    seed = folder / "reading.csv"
    seed.write_text("Paper,Category\n1,Books > Science\n")
    related = [
        {
            "name": "Paper",
            "type": "link",
            "link_collection_id": "Papers",
            "link_display_column": "Title",
        },
        {
            "name": "Paper Title",
            "type": "lookup",
            "lookup_link_field_id": "Paper",
            "lookup_target_column": "Title",
        },
        {
            "name": "Category",
            "type": "cascade",
            "choices": [{"label": "Books", "children": [{"label": "Science"}]}],
        },
    ]
    draft = await call(
        "apply_spec",
        name="Reading",
        fields=related,
        import_path=str(seed),
        views=[
            {
                "name": "Science",
                "rules": [{"field": "Category", "value": "Books > Science"}],
            }
        ],
    )
    await call("commit_preview", preview_token=draft["preview_token"])
    reading = await call("list_records", collection_id="Reading", view="Science")
    assert (
        len(reading["records"]) == 1 and "A" in reading["records"][0]["values"].values()
    ), reading
    await call("delete_collection", collection_id="Reading")
    kinds = ["text", "phone", "markdown", "location", "section", "calculation", "link", "duration", "date_range", "tags", "color", "barcode", "code", "secret", "uuid", "lookup", "rollup", "button", "subtable", "number", "currency", "percent", "autonumber", "date", "created", "modified", "checkbox", "choice", "cascade", "progress", "rating", "image", "signature", "files", "gallery", "audio", "video", "url", "email"]
    extras = {
        "choice": {"choices": ["A", "B"]},
        "link": {"link_collection_id": "Papers"},
        "lookup": {"lookup_link_field_id": "link"},
        "cascade": {"choices": [{"label": "Alpha"}]},
        "rollup": {"rollup_collection_id": "Papers", "rollup_link_column": "Year"},
    }
    all_types = await call(
        "create_collection",
        name="Field types",
        fields=[{"type": kind, "name": kind, **extras.get(kind, {})} for kind in kinds],
    )
    assert [f["type"] for f in all_types["fields"]] == kinds
    print(f"Verified {len(kinds)} field types", flush=True)
    await call("delete_collection", collection_id="Field types")
    await call("delete_collection", collection_id="Papers")
    for _ in range(2):
        await call("create_collection", name="Twin",fields=[{"name":"Label","type":"text"}])
    await call("delete_collection",collection_id="Twin",failure="ambiguous")
    assert len([c for c in (await call("list_collections"))["collections"] if c["name"]=="Twin"])==2
    assert tools == invoked, tools - invoked
    print(f"MCP integration passed for all {len(tools)} tools", flush=True)


async def concurrent_clients(server, client):
    async def invoke(session, tool, **args):
        result = await session.call_tool(tool, args)
        assert not result.isError, result.content
        return result.structuredContent

    collection = await invoke(client, "create_collection", name="Concurrent",
                              fields=[{"name": "Title", "type": "text"}, {"name":"Sequence","type":"autonumber","prefix":"R-"}])
    cid = collection["id"]
    key = str(collection["fields"][0]["id"])
    ready = asyncio.Event()
    started = 0

    async def writer(i):
        nonlocal started
        async with stdio_client(server) as streams, ClientSession(*streams) as session:
            await session.initialize()
            plan = await invoke(session, "batch_records", collection_id=cid,
                                rows=[{"values": {"Title": f"{i}-{n}"}} for n in range(10)])
            started += 1
            if started == 7:
                ready.set()
            await asyncio.wait_for(ready.wait(), 15)
            saved = await invoke(session, "commit_preview", preview_token=plan["preview_token"], verbose=True)
            assert len(saved["generated_values"]) == 10
            for n in range(10,20):
                await invoke(session, "insert_record", collection_id=cid, values={key: f"{i}-{n}"})

    await asyncio.gather(*(writer(i) for i in range(7)))
    rows = await invoke(client, "query_view", view_name=collection["view_name"], limit=200)
    assert rows["count"] == 140
    assert {r["title"] for r in rows["rows"]} == {f"{i}-{n}" for i in range(7) for n in range(20)}
    assert {r["sequence"] for r in rows["rows"]} == {f"R-{i:04}" for i in range(1,141)}
    highest = next(r for r in rows["rows"] if r["sequence"]=="R-0140")
    originals = await invoke(client,"list_records",collection_id=cid,offset=100)
    last = next(r for r in originals["records"] if r["values"][key]==highest["title"])
    await invoke(client,"delete_record",collection_id=cid,record_id=last["id"],revision=last["revision"])
    # Every writer must finish previewing before the first commit in each round.
    bulk = await invoke(client, "create_collection", name="Parallel",
                        fields=[{"name":"Title","type":"text"}])
    barriers = [asyncio.Event() for _ in range(10)]
    counts = [0]*10

    async def append(i):
        async with stdio_client(server) as streams, ClientSession(*streams) as session:
            await session.initialize()
            for n in range(10):
                plan = await invoke(session, "batch_records",collection_id=bulk["id"],
                                    rows=[{"values":{"Title":f"{i}-{n}-{k}"}} for k in range(500)])
                counts[n] += 1
                if counts[n] == 7:
                    barriers[n].set()
                await asyncio.wait_for(barriers[n].wait(), 20)
                result = await invoke(session, "commit_preview", preview_token=plan["preview_token"])
                assert result["inserts"] == 500

    await asyncio.gather(*(append(i) for i in range(7)))
    totals = await invoke(client,"query_sql",sql="SELECT count(*),count(distinct title) FROM v_parallel")
    assert totals["rows"] == [[35000,35000]]
    await invoke(client,"delete_collection",collection_id=bulk["id"])
    print("Seven clients committed 70 overlapping batches, 35000 distinct titles, zero retries",flush=True)

    long_rows = [{"values":{"Title":f"item-{i} "+"x"*600}} for i in range(50)]
    preview = await invoke(client,"batch_records",collection_id=cid,rows=long_rows)
    await invoke(client,"commit_preview",preview_token=preview["preview_token"])
    read = dict(collection_id=cid,query="item-")
    raw = await invoke(client,"search_records",**read)
    small = await invoke(client,"search_records",**read,fields=["Title"],format="compact",
                         max_text_length=32,include_revision=False)
    assert len(raw["records"]) == len(small["rows"]) == 50 and small["text_truncated"]
    sizes = [len(json.dumps(x,separators=(",",":")).encode()) for x in (raw,small)]
    assert sizes[1] < sizes[0]/10
    print("50-row JSON result bytes, full and compact",*sizes,flush=True)
    staged = []
    for i in range(65):
        response = await client.call_tool("batch_records", {"collection_id":cid,"rows":[{"values":{"Title":str(i)}}]})
        if response.isError:
            assert "preview_capacity_exceeded" in response.content[0].text
            break
        staged.append(response.structuredContent["preview_token"])
    assert 14 <= len(staged) <= 64
    added = await invoke(client,"commit_preview",preview_token=staged[0],verbose=True)
    assert "R-0191" in added["generated_values"][0]["values"].values()
    await invoke(client, "delete_collection", collection_id=cid)
    print("Seven concurrent writers verified, 140 unique rows", flush=True)


async def stress(client):
    """Optional isolated million-row benchmark, including preview and commit."""
    import statistics
    import time

    async def call(tool, **args):
        response = await client.call_tool(tool, args)
        assert not response.isError, response.content
        return response.structuredContent

    await client.initialize()
    collection = await call("create_collection", name="Stress", fields=[
        {"name":"Title","type":"text"}, {"name":"Rank","type":"number"},
        {"name":"Stage","type":"choice","choices":["New","Done"]}])
    cid = collection["id"]
    await call("save_view",collection_id=cid,view={"name":"New","sort":"Rank","descending":True,
                                                 "rules":[{"field":"Stage","value":"New"}]})
    times = []
    for batch in range(1000):
        rows = [{"values":{"Title":f"Paper {i}","Rank":i,"Stage":i%2}}
                for i in range(batch*1000,(batch+1)*1000)]
        start = time.perf_counter()
        plan = await call("batch_records",collection_id=cid,rows=rows)
        result = await call("commit_preview",preview_token=plan["preview_token"])
        times.append((time.perf_counter()-start)*1000)
        assert result["inserts"] == 1000
        if (batch+1)%100 == 0:
            print(f"Stress {batch+1}k last 100 batches {sum(times[-100:])/1000:.2f}s",flush=True)
    print(f"Stress median {statistics.median(times):.2f} ms p95 {sorted(times)[949]:.2f} ms "
          f"max {max(times):.2f} ms >100 ms {sum(t>100 for t in times)}",flush=True)
    totals = await call("query_sql",sql="SELECT count(*),sum(rank),count(distinct title) FROM v_stress")
    assert totals["rows"] == [[1000000,499999500000,1000000]], totals
    await call("delete_collection",collection_id=cid)


async def main():
    if not Path.home().name.startswith("rowseed-mcp-") or not os.environ.get("ROWSEED_TEST_MCP"):
        raise SystemExit("Use the isolated GuiSmoke MCP runner.")
    config = json.loads(os.environ["ROWSEED_TEST_CONFIG"])
    assert config["args"][-2:] == ["--app", os.environ["ROWSEED_TEST_MCP"]]
    assert Path(config["command"]).stem == "rowseed-mcp"
    assert len(config["args"]) == 2
    # The Python client is test infrastructure. The installed server must stand alone.
    server = StdioServerParameters(**config, env=dict(os.environ, PATH="/nonexistent"))
    with tempfile.TemporaryDirectory() as tmp:
        async with stdio_client(server) as (read, write), ClientSession(read, write) as client:
            if os.getenv("ROWSEED_MILLION_TEST") and not os.getenv("ROWSEED_TEST_PREFERENCES"):
                await stress(client)
                return
            await exercise(client, Path(tmp))
            if not os.getenv("ROWSEED_TEST_PREFERENCES") and os.getenv("ROWSEED_REQUIRE_DIRECT"):
                await concurrent_clients(server, client)


if __name__ == "__main__":
    asyncio.run(main())

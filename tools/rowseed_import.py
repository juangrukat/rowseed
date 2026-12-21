"""Local tabular input and field mapping for the Rowseed MCP server."""

from __future__ import annotations

import csv
import io
import json
import math
import re
from datetime import date, datetime, time
from pathlib import Path
from zipfile import BadZipFile, ZipFile

from mcp.server.fastmcp.exceptions import ToolError

MAX_BYTES = 16 * 1024 * 1024
MAX_ROWS = 100_000
MAX_CELLS = 500_000
READ_ONLY = {
    "created",
    "modified",
    "image",
    "signature",
    "gallery",
    "files",
    "video",
    "audio",
    "calculation",
    "lookup",
    "rollup",
    "button",
    "section",
}


def _object(pairs):
    obj = dict(pairs)
    if len(obj) != len(pairs):
        raise ToolError("Duplicate JSON keys. Give each column a unique name.")
    return obj


def _json_rows(text, lines):
    def parse(data):
        return json.loads(data, object_pairs_hook=_object)

    rows = [parse(line) for line in text.splitlines() if line.strip()] if lines else parse(text)
    if not isinstance(rows, list) or not rows or not all(isinstance(r, dict) for r in rows):
        raise ToolError("Use a JSON array of objects or one object per JSONL line.")
    return list(dict.fromkeys(k for row in rows for k in row)), rows


def _matrix(rows):
    headers = next(rows, None)
    if not headers:
        raise ToolError("The file needs a header row.")
    records = []
    for number, row in enumerate(rows, 2):
        if not row or all(v is None for v in row):
            continue
        if len(row) != len(headers):
            raise ToolError(f"Row {number} has {len(row)} cells, expected {len(headers)}.")
        if len(records) >= MAX_ROWS or (len(records) + 1) * len(headers) > MAX_CELLS:
            raise ToolError("Split the input into smaller files.")
        records.append(dict(zip(headers, row)))
    return headers, records


def _excel(data, sheet):
    from openpyxl import load_workbook

    with ZipFile(data) as archive:
        if sum(item.file_size for item in archive.infolist()) > 64 * 1024 * 1024:
            raise ToolError("The expanded workbook exceeds 64 MiB. Export one sheet to CSV.")
    book = load_workbook(data, read_only=True, data_only=False, keep_links=False)
    try:
        if sheet is not None and sheet not in book.sheetnames:
            raise ToolError(f"Choose a worksheet from {book.sheetnames}.")
        ws = book[sheet] if sheet else book.worksheets[0]
        if (ws.max_column or 0) > 500 or (ws.max_row or 0) > MAX_ROWS + 1:
            raise ToolError("Export a smaller worksheet.")

        def values():
            for row in ws.iter_rows():
                cells = []
                for cell in row:
                    if cell.data_type in {"f", "e"}:
                        raise ToolError(
                            f"Formula or error in {cell.coordinate}. Paste values before importing."
                        )
                    value = cell.value
                    cells.append(value.isoformat() if isinstance(value, (date, datetime, time)) else value)
                yield cells

        headers, rows = _matrix(values())
        return headers, rows, {"sheet": ws.title, "sheets": book.sheetnames}
    finally:
        book.close()


def read_source(path, sheet=None, delimiter=None, encoding="utf-8-sig"):
    file = Path(path).expanduser()
    if not file.is_absolute() or not file.is_file():
        raise ToolError("Choose an existing local file by absolute path.")
    suffix = file.suffix.lower()
    if sheet is not None and suffix != ".xlsx":
        raise ToolError("Only XLSX accepts a sheet name.")
    if delimiter is not None and (suffix not in {".csv", ".tsv"} or delimiter not in [",", ";", "\t", "|"]):
        raise ToolError("For CSV or TSV choose comma, semicolon, tab or pipe.")
    try:
        with file.open("rb") as stream:
            data = stream.read(MAX_BYTES + 1)
        if len(data) > MAX_BYTES:
            raise ToolError("Split the input into files of at most 16 MiB.")
        info = {}
        if suffix == ".xlsx":
            headers, rows, info = _excel(io.BytesIO(data), sheet)
        elif suffix in {".json", ".jsonl", ".ndjson"}:
            headers, rows = _json_rows(data.decode(encoding), suffix != ".json")
        elif suffix in {".csv", ".tsv"}:
            sep = delimiter or ("\t" if suffix == ".tsv" else ",")
            headers, rows = _matrix(
                csv.reader(io.StringIO(data.decode(encoding), newline=""), delimiter=sep, strict=True)
            )
            info["delimiter"] = sep
        else:
            raise ToolError("Choose CSV, TSV, XLSX, JSON or JSONL.")
    except (OSError, ValueError, LookupError, csv.Error, BadZipFile, TypeError) as exc:
        raise ToolError(f"Cannot read {file.name}: {exc}") from exc
    if not headers or not all(isinstance(h, str) and h.strip() for h in headers):
        raise ToolError("Use nonempty text headers.")
    if len({h.strip().casefold() for h in headers}) != len(headers):
        raise ToolError("Column names must be unique, ignoring case and surrounding spaces.")
    if len(headers) > 500 or len(rows) > MAX_ROWS or len(headers) * len(rows) > MAX_CELLS:
        raise ToolError("Split the input into smaller files.")
    for i, row in enumerate(rows, 1):
        for key, val in row.items():
            if isinstance(val, (dict, list)) or (isinstance(val, float) and not math.isfinite(val)):
                raise ToolError(f"Row {i}, {key}: use a scalar value or null.")
    return dict(info, columns=headers, row_count=len(rows)), rows


def profile(headers, rows):
    """Suggest conservative field types using all rows. Never cast identifiers."""
    suggestions = []
    for name in headers:
        values = [row.get(name) for row in rows if row.get(name) not in (None, "")]
        kind = "text"
        identifier = any(
            part in {"sku", "id", "zip", "phone", "code", "postal", "barcode"}
            for part in name.lower().replace("_", " ").split()
        )
        if values and not identifier:
            if all(str(v).lower() in {"yes", "no", "true", "false"} for v in values):
                kind = "checkbox"
            elif all(
                re.fullmatch(r"-?(?:0|[1-9][0-9]*)(?:\.[0-9]+)?", str(v)) and len(str(v)) <= 15
                for v in values
            ):
                kind = "number"
            elif all(re.match(r"^\d{4}-\d{2}-\d{2}", str(v)) for v in values):
                try:
                    for value in values:
                        _convert({"type": "date"}, value)
                    kind = "date"
                except ValueError:
                    pass
        suggestions.append({"name": name.strip(), "type": kind})
    return suggestions


def field_for(fields, name, *, allow_numeric_string=True):
    if isinstance(name, int):
        matches = [f for f in fields if f["id"] == name]
    else:
        matches = [f for f in fields if f["name"].strip().casefold() == name.strip().casefold()]
        if not matches and allow_numeric_string:
            matches = [f for f in fields if str(f["id"]) == name]
    if len(matches) != 1:
        raise ToolError(
            f"Unknown or ambiguous field {name!r}. Map it to a numeric field ID or explicitly ignore it."
        )
    field = matches[0]
    if field["type"] in READ_ONLY:
        raise ToolError(
            f"{field['name']} is managed by Rowseed. Omit it or use attach_files for attachments."
        )
    return field


def _choice(field, value):
    options = field["choices"]
    if isinstance(value, str):
        matches = [i for i, label in enumerate(options) if label.casefold() == value.strip().casefold()]
        if len(matches) == 1:
            return matches[0]
        if len(matches) > 1:
            raise ValueError("Ambiguous choice. Use its numeric index.")
    text = str(value).strip()
    if text.isdecimal() and int(text) < len(options):
        return int(text)
    raise ValueError(f"Expected one of {options} or a zero-based index.")


def _convert(field, value):
    kind = field["type"]
    if value is None:
        return None
    if isinstance(value, (list, dict)):
        raise TypeError("Use a scalar value or null.")
    text = str(value).strip()
    if kind == "checkbox":
        states = {"true": 1, "yes": 1, "1": 1, "false": 0, "no": 0, "0": 0}
        if text.lower() not in states:
            raise ValueError("Use true/false, yes/no or 1/0.")
        return states[text.lower()]
    if kind == "choice":
        if field.get("multi_select"):
            parts = [str(_choice(field, part)) for part in text.split(",")]
            return ",".join(dict.fromkeys(parts))
        return _choice(field, value)
    if kind == "cascade":

        def leaves(nodes, prefix):
            for node in nodes:
                path = prefix + [node["label"]]
                if node.get("children"):
                    yield from leaves(node["children"], path)
                elif text in (node["id"], " > ".join(path)):
                    yield node["id"]

        ids = list(leaves(field["choices"], []))
        if len(ids) != 1:
            raise ValueError("Use a leaf ID or a complete path separated by ' > '.")
        return ids[0]
    if kind in {"link", "rating", "progress"}:
        if not text.isdecimal():
            raise ValueError("Expected a nonnegative integer.")
        return int(text)
    if kind in {"number", "currency", "percent"}:
        if not math.isfinite(float(text)) or "_" in text:
            raise ValueError("Expected a finite number.")
        if text.lstrip("+-").isdigit() and abs(int(text)) > 2**53 - 1:
            raise ValueError("Import long identifiers into a text field to preserve digits.")
        return text
    if kind == "date":
        # Python 3.10 does not parse the UTC suffix.
        iso = text[:-1] + "+00:00" if text.endswith("Z") else text
        return datetime.fromisoformat(iso).isoformat()
    return str(value)


def prepare(fields, rows, mapping, match_field, skip_blank, offset=0, *, from_file=False):
    mapped = {}
    for header in dict.fromkeys(key for row in rows for key in row["values"]):
        dest = mapping.get(header, header)
        if dest is None:
            continue
        field = field_for(fields, dest, allow_numeric_string=not from_file or header in mapping)
        if any(other["id"] == field["id"] for other in mapped.values()):
            raise ToolError(f"Multiple columns map to {field['name']}.")
        mapped[header] = field
    match_id = field_for(fields, match_field)["id"] if match_field is not None else None
    output = []
    errors = []
    for i, row in enumerate(rows, offset + 1):
        converted = {}
        for header, value in row["values"].items():
            field = mapped.get(header)
            if not field or (skip_blank and (value is None or value == "")):
                continue
            try:
                converted[str(field["id"])] = _convert(field, value)
            except (TypeError, ValueError, OverflowError) as exc:
                errors.append(f"Row {i}, {header}: {exc}")
                if len(errors) == 10:
                    raise ToolError("\n".join(errors))
        if not converted and not errors:
            raise ToolError(f"Row {i}: no mapped values.")
        output.append(dict(row, values=converted))
    if errors:
        raise ToolError("\n".join(errors))
    return output, match_id

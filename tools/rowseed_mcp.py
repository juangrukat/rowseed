# /// script
# requires-python = ">=3.10"
# dependencies = ["mcp>=1.20,<2"]
# ///
"""Expose full control over the active Rowseed desktop workspace to a local MCP client."""

from __future__ import annotations

import argparse
import json
from pathlib import Path
import subprocess
from typing import Any, Literal

from mcp.server.fastmcp import FastMCP
from mcp.server.fastmcp.exceptions import ToolError
from pydantic import BaseModel, Field


app = FastMCP(
    "Rowseed",
    instructions="Open Rowseed first. Use list_collections and describe_collection to discover IDs. Revision parameters are optional.",
)


class Placement(BaseModel):
    x: int = Field(ge=0, description="Zero-based grid column")
    y: int = Field(ge=0, description="Zero-based grid row")
    width: int = Field(1, ge=1)
    height: int = Field(1, ge=1)


class FieldPlacement(Placement):
    field_id: int = Field(gt=0)


class NestedChoice(BaseModel):
    label: str
    children: list[NestedChoice] = Field(default_factory=list)


class FieldDefinition(BaseModel):
    name: str
    type: Literal[
        "text", "phone", "markdown", "location", "section", "calculation", "link",
        "number", "date", "created", "modified", "checkbox", "choice", "cascade",
        "progress", "rating", "image", "files", "gallery", "audio", "video", "url", "email",
    ]
    strict: bool = False
    required: bool = False
    formula: str | None = None
    choices: list[str] | list[NestedChoice] | None = None
    placement: Placement | None = None


def request(method: str, **params: Any) -> dict[str, Any]:
    clean_params = {k: v for k, v in params.items() if v is not None}
    payload = json.dumps({"version": 1, "method": method, "params": clean_params}, separators=(",", ":"))
    try:
        command = subprocess.run(
            [str(executable), "--workspace-request"],
            input=payload, text=True, capture_output=True, check=False, timeout=20,
        )
        reply = json.loads(command.stdout)
    except (OSError, subprocess.TimeoutExpired, ValueError) as exc:
        raise ToolError("Could not reach the open Rowseed desktop app.") from exc
    if "error" in reply:
        error = reply["error"]
        raise ToolError(f'{error["code"]}: {error["message"]}')
    return reply["result"]


@app.tool()
def list_collections() -> dict[str, Any]:
    """List collections in the open workspace."""
    return request("list_collections")


@app.tool()
def describe_collection(collection_id: int) -> dict[str, Any]:
    """Get field IDs, field types, choices, validation rules, and the saved form layout."""
    return request("describe_collection", collection_id=collection_id)


@app.tool()
def create_collection(name: str, fields: list[FieldDefinition]) -> dict[str, Any]:
    """Create a collection with typed fields and an editable form. Omitted positions are arranged automatically."""
    return request("create_collection", name=name,
                   fields=[field.model_dump(exclude_none=True) for field in fields])


@app.tool()
def rename_collection(collection_id: int, name: str) -> dict[str, Any]:
    """Rename an existing collection."""
    return request("rename_collection", collection_id=collection_id, name=name)


@app.tool()
def delete_collection(collection_id: int) -> dict[str, Any]:
    """Permanently delete a collection and its records."""
    return request("delete_collection", collection_id=collection_id)


@app.tool()
def add_field(collection_id: int, field: FieldDefinition, revision: str | None = None) -> dict[str, Any]:
    """Add a typed field to an existing collection. Revision is optional."""
    return request("add_field", collection_id=collection_id, revision=revision,
                   field=field.model_dump(exclude_none=True))


@app.tool()
def modify_field(
    collection_id: int,
    field_id: int,
    name: str | None = None,
    strict: bool | None = None,
    required: bool | None = None,
    choices: list[str] | list[NestedChoice] | None = None,
    revision: str | None = None,
) -> dict[str, Any]:
    """Modify an existing field's name, strict/required rules, or pick-list choices."""
    serialized_choices = None
    if choices is not None:
        serialized_choices = [
            c.model_dump(exclude_none=True) if isinstance(c, NestedChoice) else c
            for c in choices
        ]
    return request(
        "modify_field",
        collection_id=collection_id,
        field_id=field_id,
        name=name,
        strict=strict,
        required=required,
        choices=serialized_choices,
        revision=revision,
    )


@app.tool()
def delete_field(collection_id: int, field_id: int, revision: str | None = None) -> dict[str, Any]:
    """Delete a field from a collection. Revision is optional."""
    return request("delete_field", collection_id=collection_id, field_id=field_id, revision=revision)


@app.tool()
def list_records(collection_id: int, offset: int = 0, limit: int = 50) -> dict[str, Any]:
    """Read records and revisions, with each record's values keyed by field ID."""
    return request("list_records", collection_id=collection_id, offset=offset, limit=limit)


@app.tool()
def search_records(collection_id: int, query: str, offset: int = 0, limit: int = 50) -> dict[str, Any]:
    """Search records in a collection matching a text query."""
    return request("search_records", collection_id=collection_id, query=query, offset=offset, limit=limit)


@app.tool()
def insert_record(collection_id: int, values: dict[str, Any]) -> dict[str, Any]:
    """Insert a record. Key values by field ID. For a choice, provide its zero-based option index."""
    return request("insert_record", collection_id=collection_id, values=values)


@app.tool()
def update_record(
    collection_id: int,
    record_id: int,
    values: dict[str, Any],
    revision: str | None = None,
) -> dict[str, Any]:
    """Update named fields on a record. Revision is optional."""
    return request("update_record", collection_id=collection_id, record_id=record_id,
                   revision=revision, values=values)


@app.tool()
def delete_record(collection_id: int, record_id: int) -> dict[str, Any]:
    """Delete a record from a collection."""
    return request("delete_record", collection_id=collection_id, record_id=record_id)


@app.tool()
def attach_files(
    collection_id: int,
    record_id: int,
    field_id: int,
    paths: list[str],
    replace: bool = False,
) -> dict[str, Any]:
    """Import local files into Rowseed's files/ folder and attach them to an image, gallery, files, audio, or video field."""
    return request(
        "attach_files",
        collection_id=collection_id,
        record_id=record_id,
        field_id=field_id,
        paths=paths,
        replace=replace,
    )


@app.tool()
def get_form(collection_id: int) -> dict[str, Any]:
    """Read the current form layout and its revision."""
    return request("get_form", collection_id=collection_id)


@app.tool()
def preview_form(collection_id: int, placements: list[FieldPlacement]) -> dict[str, Any]:
    """Validate a complete proposed form layout without saving it."""
    return request("preview_form", collection_id=collection_id, version=1,
                   placements=[placement.model_dump() for placement in placements])


@app.tool()
def apply_form(
    collection_id: int,
    placements: list[FieldPlacement],
    revision: str | None = None,
) -> dict[str, Any]:
    """Save a complete form layout. Revision is optional."""
    return request("apply_form", collection_id=collection_id, revision=revision, version=1,
                   placements=[placement.model_dump() for placement in placements])


@app.tool()
def export_csv(collection_id: int, output_path: str) -> dict[str, Any]:
    """Export all records in a collection to a CSV file at output_path."""
    return request("export_csv", collection_id=collection_id, output_path=output_path)


@app.tool()
def query_sql(sql: str, limit: int = 500) -> dict[str, Any]:
    """Execute SQL directly against the open Rowseed SQLite workspace."""
    return request("query_sql", sql=sql, limit=limit)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--app", required=True, type=Path,
                        help="Path to the Rowseed binary or the Rowseed.app bundle")
    executable = parser.parse_args().app.expanduser().resolve()
    if executable.suffix == ".app":
        executable = executable / "Contents" / "MacOS" / "Rowseed"
    if not executable.is_file():
        parser.error(f"Rowseed executable not found at {executable}")
    app.run(transport="stdio")

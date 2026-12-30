#!/usr/bin/env bash
set -euo pipefail
# Requires the GuiSmoke test binary and a Rowseed CLI built from the same source.
gui="${1:?Supply the GuiSmoke test executable}"
binary="${2:?Supply the Rowseed executable or .app bundle}"
# Only the independent integration client needs Python.
client="${ROWSEED_TEST_PYTHON:-python3}"
"$client" -B -c 'import mcp, openpyxl, defusedxml' || {
    echo "Install the test client dependencies as described in tools/README.md." >&2
    exit 1
}
temp="$(mktemp -d /tmp/rowseed-mcp-XXXXXXXX)"
trap 'rm -rf "$temp"' EXIT
mkdir "$temp/codex"
CODEX_HOME="$temp/codex" HOME="$temp" TMPDIR="$temp" QT_QPA_PLATFORM=offscreen ROWSEED_TEST_PYTHON="$client" \
    ROWSEED_TEST_MCP="$binary" "$gui" testMcp -maxwarnings 0

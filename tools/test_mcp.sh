#!/usr/bin/env bash
set -euo pipefail
# Requires the GuiSmoke test binary and a Rowseed CLI built from the same source.
gui="${1:?Supply the GuiSmoke test executable}"
binary="${2:?Supply the Rowseed executable or .app bundle}"
cache="$(uv cache dir)"
temp="$(mktemp -d /tmp/rowseed-mcp-XXXXXXXX)"
trap 'rm -rf "$temp"' EXIT
mkdir "$temp/codex"
CODEX_HOME="$temp/codex" HOME="$temp" TMPDIR="$temp" QT_QPA_PLATFORM=offscreen UV_CACHE_DIR="$cache" \
    ROWSEED_TEST_MCP="$binary" "$gui" testMcp

#!/usr/bin/env bash
set -euo pipefail

ROOT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
QMAKE="${QMAKE:-$(command -v qmake6 || command -v qmake || true)}"
JOBS="${JOBS:-$(sysctl -n hw.ncpu 2>/dev/null || echo 4)}"
BUILD_DIR="${BUILD_DIR:-$ROOT_DIR/build/macos}"

if [[ -z "$QMAKE" || ! -x "$QMAKE" ]]; then
    echo "Error: Qt qmake not found. Install Qt 6 or set QMAKE." >&2
    exit 1
fi

QT_BIN_DIR="$(cd "$(dirname "$QMAKE")" && pwd)"
MACDEPLOYQT="$QT_BIN_DIR/macdeployqt"

mkdir -p "$BUILD_DIR"
cd "$BUILD_DIR"

args=(CONFIG+=release CONFIG+=sdk_no_version_check)
if [[ -n "${MACOSX_DEPLOYMENT_TARGET:-}" ]]; then
    args+=("QMAKE_MACOSX_DEPLOYMENT_TARGET=$MACOSX_DEPLOYMENT_TARGET")
fi
"$QMAKE" "$ROOT_DIR/Rowseed.pro" "${args[@]}"
# qmake omits dependencies on the version and deployment target for this file.
rm -f Rowseed.app/Contents/Info.plist
make -j"$JOBS"

APP="$PWD/Rowseed.app"
if [[ "${BUNDLE_QT:-1}" == "1" ]]; then
    if [[ ! -x "$MACDEPLOYQT" ]]; then
        echo "Missing $MACDEPLOYQT. Install Qt Tools or use BUNDLE_QT=0 for development." >&2
        exit 1
    fi
    "$MACDEPLOYQT" "$APP" -always-overwrite
fi

cargo build --locked --release --manifest-path "$ROOT_DIR/tools/mcp/Cargo.toml" --target-dir "$ROOT_DIR/tools/mcp/target"
install -m 755 "$ROOT_DIR/tools/mcp/target/release/rowseed-mcp" "$APP/Contents/MacOS/rowseed-mcp"

codesign --force --deep --sign - "$APP"
codesign --verify --deep --strict "$APP"

echo "Built macOS app bundle: $APP"
"$APP/Contents/MacOS/Rowseed" --sqlite-version

#!/usr/bin/env bash
set -euo pipefail

ROOT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
QMAKE="${QMAKE:-$(command -v qmake || true)}"
JOBS="${JOBS:-$(sysctl -n hw.ncpu 2>/dev/null || echo 4)}"
BUILD_DIR="${BUILD_DIR:-$ROOT_DIR/build/macos}"

if [[ -z "$QMAKE" || ! -x "$QMAKE" ]]; then
    echo "Error: Qt 5 qmake not found. Set QMAKE=/path/to/qt5/bin/qmake" >&2
    exit 1
fi

QT_BIN_DIR="$(cd "$(dirname "$QMAKE")" && pwd)"
MACDEPLOYQT="$QT_BIN_DIR/macdeployqt"

mkdir -p "$BUILD_DIR"
cd "$BUILD_DIR"

"$QMAKE" "$ROOT_DIR/Rowseed.pro" CONFIG+=release CONFIG+=sdk_no_version_check
make -j"$JOBS"

APP="$BUILD_DIR/Rowseed.app"
if [[ "${BUNDLE_QT:-1}" == "1" && -x "$MACDEPLOYQT" ]]; then
    "$MACDEPLOYQT" "$APP" -always-overwrite
fi

codesign --force --deep --sign - "$APP"
codesign --verify --deep --strict "$APP"

echo "Built macOS app bundle: $APP"
"$APP/Contents/MacOS/Rowseed" --sqlite-version

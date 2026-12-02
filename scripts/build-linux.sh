#!/usr/bin/env bash
set -euo pipefail

ROOT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
QMAKE="${QMAKE:-$(command -v qmake-qt5 || command -v qmake5 || command -v qmake || true)}"
JOBS="${JOBS:-$(nproc 2>/dev/null || echo 4)}"
BUILD_DIR="${BUILD_DIR:-$ROOT_DIR/build/linux}"
PREFIX="${PREFIX:-/usr/local}"

if [[ -z "$QMAKE" || ! -x "$QMAKE" ]]; then
    echo "Error: Qt 5 qmake not found. Install qt5-qmake / qtbase5-dev (and Qt5 SVG, SQL, SQLite, Multimedia, PrintSupport)." >&2
    exit 1
fi

mkdir -p "$BUILD_DIR"
cd "$BUILD_DIR"

"$QMAKE" "$ROOT_DIR/Rowseed.pro" CONFIG+=release
make -j"$JOBS"

cat > "$BUILD_DIR/rowseed.desktop" <<EOF
[Desktop Entry]
Type=Application
Name=Rowseed
Comment=Local-first personal database
Exec=${PREFIX}/bin/rowseed
Icon=rowseed
Categories=Office;Database;
Terminal=false
EOF

echo "Built Linux binary: $BUILD_DIR/rowseed"
echo "Desktop entry:      $BUILD_DIR/rowseed.desktop"

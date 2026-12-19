#!/usr/bin/env bash
set -euo pipefail
app="${1:?Pass the path to Rowseed.app}"
version=$(/usr/libexec/PlistBuddy -c 'Print :CFBundleVersion' "$app/Contents/Info.plist")
arch=$(lipo -archs "$app/Contents/MacOS/Rowseed")
stage=$(mktemp -d)
trap 'rm -rf "$stage"' EXIT
ditto "$app" "$stage/Rowseed.app"
# Qt includes optional SQL plugins that depend on external database clients.
drivers="$stage/Rowseed.app/Contents/PlugIns/sqldrivers"
test -f "$drivers/libqsqlite.dylib"
find "$drivers" -name '*.dylib' ! -name libqsqlite.dylib -delete
codesign --force --deep --sign - "$stage/Rowseed.app"
codesign --verify --deep --strict "$stage/Rowseed.app"
"$stage/Rowseed.app/Contents/MacOS/Rowseed" --sqlite-version
ln -s /Applications "$stage/Applications"
root="$(cd "$(dirname "$0")/.." && pwd)"
cp "$root/LICENSE" "$root/NOTICE" "$stage/"
image="Rowseed-$version-macos-${arch// /-}.dmg"
hdiutil create -volname Rowseed -srcfolder "$stage" -format UDZO "$image"
hdiutil verify "$image"

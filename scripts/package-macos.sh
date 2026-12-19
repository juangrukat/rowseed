#!/usr/bin/env bash
set -euo pipefail
app="${1:?Pass the path to Rowseed.app}"
version=$(/usr/libexec/PlistBuddy -c 'Print :CFBundleVersion' "$app/Contents/Info.plist")
arch=$(lipo -archs "$app/Contents/MacOS/Rowseed")
stage=$(mktemp -d)
trap 'rm -rf "$stage"' EXIT
ditto "$app" "$stage/Rowseed.app"
ln -s /Applications "$stage/Applications"
cp LICENSE NOTICE "$stage/"
image="Rowseed-$version-macos-${arch// /-}.dmg"
hdiutil create -volname Rowseed -srcfolder "$stage" -format UDZO "$image"
hdiutil verify "$image"

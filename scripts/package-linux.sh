#!/usr/bin/env bash
set -euo pipefail
root=build/deb
version=$(awk '/^ *VERSION = / {print $3; exit}' Rowseed.pro)
mkdir -p "$root"/{DEBIAN,usr/share/doc/rowseed} build/debian
install -Dm755 build/linux/rowseed "$root/usr/bin/rowseed"
install -Dm755 build/linux/rowseed-mcp "$root/usr/bin/rowseed-mcp"
install -Dm644 build/linux/rowseed.desktop "$root/usr/share/applications/rowseed.desktop"
install -Dm644 resources/images/icons/rowseed.png "$root/usr/share/pixmaps/rowseed.png"
cp LICENSE NOTICE "$root/usr/share/doc/rowseed/"
touch build/debian/control
deps=$(cd build && dpkg-shlibdeps -O linux/rowseed linux/rowseed-mcp | sed -n 's/^shlibs:Depends=//p')
test -n "$deps"
cat > "$root/DEBIAN/control" <<META
Package: rowseed
Version: $version
Architecture: $(dpkg --print-architecture)
Maintainer: Rowseed Contributors <juangrukat@users.noreply.github.com>
Depends: $deps, libqt6sql6-sqlite, qt6-qpa-plugins, libqt6svg6
Description: Local-first desktop organizer for files and records
META
dpkg-deb --root-owner-group --build "$root" "Rowseed-$version-ubuntu24.04-amd64.deb"

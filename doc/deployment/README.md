Deployment
==========

## Native MCP server

Use the platform build scripts with current stable Rust and Cargo. They build the locked crate at `tools/mcp` and install `rowseed-mcp` beside the desktop executable before packaging. A qmake-only build omits the helper. See the [MCP integration test](../../tools/README.md#verify-the-integration).

## macOS development build and tests

The development build uses Qt 6.12.1 on Apple Silicon. Install Apple Command Line Tools and the Homebrew modules below. Keep a separate build directory per toolchain. If Homebrew reports conflicting Qt 5 links, `brew unlink qt@5` leaves the Qt 5 installation available by absolute path.

```sh
brew install rust qtbase qtsvg qtmultimedia qttools qtimageformats qt5compat
qmake6 -v
make test BUILD_DIR=build/qt6
make macos BUILD_DIR=build/qt6
codesign --verify --deep --strict build/qt6/macos/Rowseed.app
build/qt6/macos/Rowseed.app/Contents/MacOS/Rowseed --sqlite-version
```

Check the minimum OS of the installed frameworks with `otool -l` before distributing. Some Homebrew bottles on the development Mac require macOS 27. Set `MACOSX_DEPLOYMENT_TARGET=27.0` before building with those bottles. Test the oldest intended macOS version with compatible Qt binaries before widening distribution. The build script signs locally. Public distribution requires a separate release process.

For the optional Qt 5 reference use `make test BUILD_DIR=build/check5 QMAKE="$(brew --prefix qt@5)/bin/qmake"`. For local image classification checks use `ROWSEED_TEST_VISION=1 make test BUILD_DIR=build/qt6`. After packaging, run the capture integration check in an isolated home from the repository root.

```sh
home="$(mktemp -d /tmp/rowseed-capture-XXXXXXXX)"
HOME="$home" TMPDIR="$home" QT_QPA_PLATFORM=offscreen \
  ROWSEED_TEST_CAPTURE="$PWD/build/qt6/macos/Rowseed.app/Contents/MacOS/Rowseed" \
  build/qt6/tests/GuiSmoke/tst_guismoketest testLibrary
```

The database tests use temporary workspaces and settings. The backup
round-trip test generates a version 4 sample workspace with a custom form,
an image, and an added attachment, then edits it and verifies the restored
records, layout, and files. Its `QSQLITE runtime` output reports the SQLite
version loaded by that Qt driver.

Build Rowseed:
----------------

1. Check and update translation files if needed
2. Check `DefinitionHolder`
3. Check authors description in about dialog, see AUTHORS file
4. Check and update `CHANGELOG` file
5. Create archive of last commit:
```
   git archive -o symphytum-1.0-src.tar.gz HEAD
```
6. Uncompress and open project with release config
7. Compile

Windows:
----------------
1. Open and compile `symphytum.iss` after review
2. The missing .DLL files can be copied from the Qt install or use `windeployqt`

Windows Portable:
----------------
1. Follow similar steps as above
2. Enable `DefinitionHolder::WIN_PORTABLE` before compiling to use local and portable storage directories
3. Instead of running installer, just create a zip

macOS:
----------------
1. Use `qmake -spec macx-clang Rowseed.pro` to generate Makefile
2. Use `macdeployqt`
3. Add the following to the `Info.plist` file inside the app bundle to force the light theme on mojave (10.14). This is required until Qt implements proper support for dark theme.
```
    <key>NSRequiresAquaSystemAppearance</key>
    <string>True</string>
```
4. Keep the Rowseed bundle identifier and microphone usage string from
   `resources/Rowseed-Info.plist` when signing or packaging the app.
5. Create a DMG follow this: http://mac101.net/content/how-to/how-to-create-dmg-art-for-fancy-application-installations/
   (alt link: https://web.archive.org/web/20150423212042/http://mac101.net/content/how-to/how-to-create-dmg-art-for-fancy-application-installations/)

Ubuntu:
----------------
1. Copy `deb` dir from `installers` dir
2. Update `DEBIAN/control` as needed
3. Copy executable to `usr/bin`
4. Create deb package
```
   sudo chown root:root -R deb/
   sudo chmod -R 0755 deb/
   dpkg -b deb/ symphytum-1.0-x86_64.deb
```

Arch Linux:
----------------
1. Adjust `PKGBUILD` script from the `installers` directory
2. copy source tarball to current build directory
3. run `updpkgsums` to update checksums for source tarball
4. `makepkg --printsrcinfo > .SRCINFO`
5. run `makepkg -i` to build pacman package and to install it

AppImage:
----------------
```
-> Use Ubuntu 16.04 LTS for the AppImage creation
-> Install missing deps:
   sudo apt install build-essential mesa-common-dev libglu1-mesa-dev libmysqlclient20 libpq5 libodbc1 libsybdb5
-> Download Qt installer from qt.io/download
-> Set APPIMAGE_LINUX to true in DefinitionHolder and then compile project in release mode
-> Download linuxdeployqt from https://github.com/probonopd/linuxdeployqt
-> Download AppImageKit from https://github.com/AppImage/AppImageKit:
   wget "https://github.com/AppImage/AppImageKit/releases/download/continuous/appimagetool-x86_64.AppImage"
   chmod a+x appimagetool-x86_64.AppImage
-> Create myappimg folder on desktop and place files from stuff/deb/ here:
   copy the compiled symphytum binary to myappimg/usr/bin
   copy the whole usr/share folder from stuff/deb to myappimg/usr/share
   remove DEBIAN folder from myappimg folder
-> Create the AppDir with:
   ./linuxdeployqt-continuous-x86_64.AppImage /home/user/Desktop/myappimg/usr/share/applications/symphytum.desktop  -bundle-non-qt-libs -no-translations -qmake=/home/user/Qt/5.9.2/gcc_64/bin/qmake
-> If you get an error about missing sql libs, try https://github.com/probonopd/linuxdeployqt/issues/70#issuecomment-293471028
-> This is no longer needed as of Qt 5.11.3: Patch the AppDir to fix an OpenSSL currently affecting Qt's SDK, see https://github.com/Subsurface-divelog/subsurface/issues/779
   sed -i -e 's|1.0.1e|1.0.0\x00|g' /home/user/Desktop/myappimg/usr/lib/libQt5Network.so.5
   for Qt 5.10.1 use: sed -i -e 's|1.0.2k|1.0.0\x00|g' /home/user/Desktop/myappimg/usr/lib/libQt5Network.so.5
   for future Qt versions, try to detect changes with: strings libQt5Network.so.5 | grep '1\.0\'.
-> Create the final AppImage with:
   ./appimagetool-x86_64.AppImage /home/user/Desktop/myappimg
```

Snap:
----------------
1. Use Ubuntu 18.04 or the latest supported LTS by snapcraft
2. Run snapcraft in the `stuff/installers/snap` directory after reviewing the yaml file
3. Upload new snap to snap store

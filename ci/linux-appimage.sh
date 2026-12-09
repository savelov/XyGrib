#!/usr/bin/env bash
# Packs a built XyGrib into an AppImage that runs on other distributions:
# Qt, its plugins and every non-system library travel inside.
#
#   ci/linux-appimage.sh <build dir> <output dir>
#
# Layout inside the AppImage: usr/bin/XyGrib and usr/data. XyGrib looks for
# data/maps + data/gis next to its executable and one or two levels up
# (Settings::initializeGribFilesDir), so usr/data is found from usr/bin.
#
# Build on the oldest distribution you want to support (CI: Ubuntu 24.04):
# the AppImage needs a glibc at least as new as the one it was built with.
set -euo pipefail

BUILD=$(realpath "$1")
OUT=$(realpath -m "$2")
SRC=$(cd "$(dirname "$0")/.." && pwd)
ARCH=$(uname -m)                                   # x86_64 or aarch64
VERSION=$(awk -F'[ )]' '/^set\(VERSION_(MAJOR|MINOR|PATCH) /{printf "%s%s", s, $2; s="."}' \
          "$SRC/CMakeLists.txt")
TOOLS=${TOOLS:-$PWD/appimage-tools}
APPDIR=$PWD/AppDir

mkdir -p "$TOOLS" "$OUT"
for t in linuxdeploy linuxdeploy-plugin-qt; do
    f="$TOOLS/$t-$ARCH.AppImage"
    if [ ! -x "$f" ]; then
        curl -fsSL -o "$f" \
            "https://github.com/linuxdeploy/$t/releases/download/continuous/$t-$ARCH.AppImage"
        chmod +x "$f"
    fi
done

rm -rf "$APPDIR"
mkdir -p "$APPDIR/usr/bin" "$APPDIR/usr/share/applications" \
         "$APPDIR/usr/share/icons/hicolor/32x32/apps"
install -m 755 "$BUILD/src/XyGrib" "$APPDIR/usr/bin/XyGrib"

# data: maps, colours, fonts, GIS, images, translations (.qm only)
cp -r "$SRC/data" "$APPDIR/usr/data"
find "$APPDIR/usr/data" \( -name CMakeLists.txt -o -name '*.ts' -o -name Thumbs.db \) -delete

cp "$SRC/debian/xygrib.png" "$APPDIR/usr/share/icons/hicolor/32x32/apps/xygrib.png"
cat > "$APPDIR/usr/share/applications/xygrib.desktop" <<'EOF'
[Desktop Entry]
Type=Application
Name=XyGrib
GenericName=GRIB file viewer
Comment=Weather forecast (GRIB) viewer
Exec=XyGrib
Icon=xygrib
Terminal=false
Categories=Science;Geoscience;Education;
EOF

# qmake tells the Qt plugin where Qt lives
export QMAKE=${QMAKE:-$(command -v qmake || echo /usr/lib/qt5/bin/qmake)}
export APPIMAGE_EXTRACT_AND_RUN=1           # no FUSE on CI runners / containers
export LDAI_OUTPUT="$OUT/XyGrib-$VERSION-linux-$ARCH.AppImage"
export PATH="$TOOLS:$PATH"
ln -sf "$TOOLS/linuxdeploy-plugin-qt-$ARCH.AppImage" "$TOOLS/linuxdeploy-plugin-qt"

# OpenSSL stays the host's: Qt 5 loads libssl.so.3 at run time with dlopen,
# so it is never bundled, but libcrypto.so.3 would be (libssh and libsasl2
# need it). A bundled libcrypto 3.0 next to a newer host libssl 3.x (e.g.
# Ubuntu 26.04, OpenSSL 3.5) fails to load ("version OPENSSL_3.x not found")
# and every download ends in "TLS initialization failed". OpenSSL 3 is
# ABI-stable and every distribution with a new enough glibc has it.
"$TOOLS/linuxdeploy-$ARCH.AppImage" --appdir "$APPDIR" \
    --desktop-file "$APPDIR/usr/share/applications/xygrib.desktop" \
    --icon-file "$APPDIR/usr/share/icons/hicolor/32x32/apps/xygrib.png" \
    --exclude-library 'libssl.so*' --exclude-library 'libcrypto.so*' \
    --plugin qt --output appimage

if ls "$APPDIR"/usr/lib | grep -E '^lib(ssl|crypto)\.so'; then
    echo "OpenSSL must not be bundled (see above)"; exit 1
fi

ls -l "$LDAI_OUTPUT"

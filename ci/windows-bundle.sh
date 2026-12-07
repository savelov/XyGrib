#!/usr/bin/env bash
# Collects a runnable XyGrib folder from an MSYS2 build and zips it.
# Runs in the MSYS2 shell (UCRT64 or CLANGARM64).
#
#   ci/windows-bundle.sh <build dir> <output dir> <zip suffix, e.g. x64>
#
# XyGrib.exe, data\ next to it (Settings.cpp looks there), the Qt plugins
# it loads, and every DLL from the MSYS2 prefix that the program or a plugin
# needs, found with ldd until nothing new turns up.
set -euo pipefail

BUILD=$(cd "$1" && pwd)
OUT=$(mkdir -p "$2" && cd "$2" && pwd)
SUFFIX=$3
SRC=$(cd "$(dirname "$0")/.." && pwd)
VERSION=$(awk -F'[ )]' '/^set\(VERSION_(MAJOR|MINOR|PATCH) /{printf "%s%s", s, $2; s="."}' \
          "$SRC/CMakeLists.txt")
P=${MINGW_PREFIX:?run in an MSYS2 MINGW shell}         # /ucrt64 or /clangarm64
NAME="XyGrib-$VERSION-windows-$SUFFIX"
DIST="$OUT/$NAME"

rm -rf "$DIST"
mkdir -p "$DIST"
cp "$BUILD/src/XyGrib.exe" "$DIST/"
cp -r "$SRC/data" "$DIST/data"
find "$DIST/data" \( -name CMakeLists.txt -o -name '*.ts' -o -name Thumbs.db \) -delete

# Qt plugins: Qt looks in <exe dir>\<category>
PLUG="$P/share/qt5/plugins"
[ -d "$PLUG" ] || PLUG="$P/lib/qt5/plugins"
for f in platforms/qwindows.dll styles/qwindowsvistastyle.dll \
         printsupport/windowsprintersupport.dll; do
    if [ -f "$PLUG/$f" ]; then
        mkdir -p "$DIST/$(dirname "$f")"; cp "$PLUG/$f" "$DIST/$f"
    else
        echo "warning: no $PLUG/$f"
    fi
done
mkdir -p "$DIST/imageformats"
cp "$PLUG"/imageformats/q{gif,ico,jpeg}.dll "$DIST/imageformats/" 2>/dev/null || true
[ -f "$DIST/platforms/qwindows.dll" ] || { echo "qwindows.dll is required"; exit 1; }

# DLLs from the MSYS2 prefix, transitively
for pass in 1 2 3 4 5 6; do
    new=0
    while read -r dll; do
        b=$(basename "$dll")
        if [ ! -f "$DIST/$b" ]; then cp "$dll" "$DIST/"; new=1; fi
    done < <(find "$DIST" -iname '*.exe' -o -iname '*.dll' | while read -r f; do
                 ldd "$f" 2>/dev/null | awk -v p="$P/" 'index($3, p)==1 {print $3}'
             done | sort -u)
    [ "$new" -eq 0 ] && break
done

# HTTPS (DWD, NOAA, ECMWF downloads): Qt 5 either links OpenSSL or loads it
# at run time by a fixed DLL name, which the ldd sweep would not see. Only
# the first is covered by this bundle, so check that Qt5Network imports it.
echo "== Qt5Network.dll imports:"
objdump -p "$DIST/Qt5Network.dll" | awk '/DLL Name/ {print "   " $3}'
objdump -p "$DIST/Qt5Network.dll" | grep -qiE 'DLL Name: *libssl' \
    || { echo "Qt5Network does not link OpenSSL: HTTPS would need OpenSSL DLLs by name"; exit 1; }
for f in $(objdump -p "$DIST/Qt5Network.dll" | awk '/DLL Name: *lib(ssl|crypto)/ {print $3}'); do
    [ -f "$DIST/$f" ] || { echo "missing $f"; exit 1; }
done

echo "== bundle:"; find "$DIST" -maxdepth 2 -iname '*.dll' | sed "s|$DIST/||" | sort | tr '\n' ' '; echo
(cd "$OUT" && rm -f "$NAME.zip" && zip -qr "$NAME.zip" "$NAME")
ls -l "$OUT/$NAME.zip"

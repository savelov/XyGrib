#!/usr/bin/env bash
# Makes the built XyGrib.app self-contained and packs it into a .dmg.
#
#   ci/macos-bundle.sh <build dir> <output dir>
#
# - data goes to XyGrib.app/Contents/Resources/data (Settings.cpp looks
#   there), the icon next to it;
# - macdeployqt copies the Qt frameworks and plugins and the other Homebrew
#   libraries, then a sweep catches what it misses (libraries pulled in by
#   other libraries) until nothing points into Homebrew;
# - the bundle is signed ad hoc: arm64 macOS does not run a binary whose
#   signature no longer matches, and rewriting install names breaks it.
# The script fails if anything in the bundle still loads from Homebrew.
set -euo pipefail

BUILD=$(cd "$1" && pwd)
OUT=$(mkdir -p "$2" && cd "$2" && pwd)
SRC=$(cd "$(dirname "$0")/.." && pwd)
ARCH=$(uname -m)
VERSION=$(awk -F'[ )]' '/^set\(VERSION_(MAJOR|MINOR|PATCH) /{printf "%s%s", s, $2; s="."}' \
          "$SRC/CMakeLists.txt")
BREW=$(brew --prefix)
QT=$(brew --prefix qt@5)

STAGE=$(mktemp -d)
APP="$STAGE/XyGrib.app"
cp -R "$BUILD/src/XyGrib.app" "$APP"

RES="$APP/Contents/Resources"
mkdir -p "$RES"
cp -R "$SRC/data" "$RES/data"
find "$RES/data" \( -name CMakeLists.txt -o -name '*.ts' -o -name Thumbs.db \) -delete
cp "$SRC/data/img/xyGrib.icns" "$RES/"

"$QT/bin/macdeployqt" "$APP" -verbose=1

# Plugins XyGrib never loads (on-screen keyboards for touch input)
rm -rf "$APP/Contents/PlugIns/virtualkeyboard" "$APP/Contents/PlugIns/platforminputcontexts"

# Libraries that still load from Homebrew: copy into Frameworks, repoint.
# Repeat, since a copied library may need others.
FW="$APP/Contents/Frameworks"
mkdir -p "$FW"
for pass in 1 2 3 4 5; do
    moved=0
    while IFS= read -r -d '' f; do
        file "$f" | grep -q 'Mach-O' || continue
        own=$(otool -D "$f" | sed -n 2p)
        for d in $(otool -L "$f" | awk -v b="$BREW" 'NR>1 && index($1, b"/")==1 {print $1}'); do
            [ "$d" = "$own" ] && continue
            base=$(basename "$d")
            if [ ! -f "$FW/$base" ]; then
                cp "$d" "$FW/$base"
                chmod u+w "$FW/$base"
                install_name_tool -id "@executable_path/../Frameworks/$base" "$FW/$base"
            fi
            install_name_tool -change "$d" "@executable_path/../Frameworks/$base" "$f"
            echo "  pass $pass: $base in $(basename "$f")"
            moved=1
        done
    done < <(find "$APP" -type f -print0)
    [ "$moved" -eq 0 ] && break
done

# A library's own install name (its id) may still say Homebrew: it is not
# used for loading, but set it to where the library now is.
while IFS= read -r -d '' f; do
    file "$f" | grep -q 'Mach-O.*dynamically linked shared library' || continue
    own=$(otool -D "$f" | sed -n 2p)
    case "$own" in "$BREW"/*|/usr/local/*)
        install_name_tool -id "@executable_path/../${f#"$APP"/Contents/}" "$f" ;;
    esac
done < <(find "$APP" -type f -print0)

codesign --force --deep --sign - "$APP"
codesign --verify --deep --strict "$APP"

# Nothing may still come from Homebrew (or /usr/local on Intel)
left=$(find "$APP" -type f -print0 | xargs -0 file | grep Mach-O | cut -d: -f1 \
       | while read -r f; do own=$(otool -D "$f" | sed -n 2p);
             otool -L "$f" | awk -v own="$own" 'NR>1 && $1 != own {print $1}' \
       | grep -E "^($BREW|/usr/local)/" | sed "s|^|$(basename "$f"): |"; done || true)
if [ -n "$left" ]; then
    echo "still loading from outside the bundle:"; echo "$left"; exit 1
fi

DMG="$OUT/XyGrib-$VERSION-macos-$ARCH.dmg"
ln -s /Applications "$STAGE/Applications"
hdiutil create -volname "XyGrib $VERSION" -srcfolder "$STAGE" -ov -format UDZO "$DMG"
rm -rf "$OUT/XyGrib.app" && cp -R "$APP" "$OUT/XyGrib.app"     # for the smoke test
ls -l "$DMG"

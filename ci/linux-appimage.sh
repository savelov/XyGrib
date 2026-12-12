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
# appimagetool (the maintained AppImage/appimagetool, not the retired
# AppImageKit) re-packs the AppDir after OpenSSL is stripped from it
f="$TOOLS/appimagetool-$ARCH.AppImage"
if [ ! -x "$f" ]; then
    curl -fsSL -o "$f" \
        "https://github.com/AppImage/appimagetool/releases/download/continuous/appimagetool-$ARCH.AppImage"
    chmod +x "$f"
fi

rm -rf "$APPDIR"
mkdir -p "$APPDIR/usr/bin" "$APPDIR/usr/share/applications" \
         "$APPDIR/usr/share/icons/hicolor/32x32/apps" \
         "$APPDIR/usr/share/icons/hicolor/48x48/apps" \
         "$APPDIR/usr/share/icons/hicolor/64x64/apps" \
         "$APPDIR/usr/share/icons/hicolor/128x128/apps" \
         "$APPDIR/usr/share/icons/hicolor/256x256/apps"
install -m 755 "$BUILD/src/XyGrib" "$APPDIR/usr/bin/XyGrib"

# data: maps, colours, fonts, GIS, images, translations (.qm only)
cp -r "$SRC/data" "$APPDIR/usr/data"
find "$APPDIR/usr/data" \( -name CMakeLists.txt -o -name '*.ts' -o -name Thumbs.db \) -delete

# Sun icon (same as Windows/macOS), not the older debian wind-barb png
cp "$SRC/data/img/xyGrib_sun.png" "$APPDIR/usr/share/icons/hicolor/32x32/apps/xygrib.png"
cp "$SRC/data/img/xyGrib_sun.png" "$APPDIR/usr/share/icons/hicolor/32x32/apps/xygrib-sun.png"
cp "$SRC/data/img/xyGrib_48.png"  "$APPDIR/usr/share/icons/hicolor/48x48/apps/xygrib.png"
cp "$SRC/data/img/xyGrib_48.png"  "$APPDIR/usr/share/icons/hicolor/48x48/apps/xygrib-sun.png"
cp "$SRC/data/img/xyGrib_64.png"  "$APPDIR/usr/share/icons/hicolor/64x64/apps/xygrib.png"
cp "$SRC/data/img/xyGrib_64.png"  "$APPDIR/usr/share/icons/hicolor/64x64/apps/xygrib-sun.png"
cp "$SRC/data/img/xyGrib_128.png"  "$APPDIR/usr/share/icons/hicolor/128x128/apps/xygrib.png"
cp "$SRC/data/img/xyGrib_128.png"  "$APPDIR/usr/share/icons/hicolor/128x128/apps/xygrib-sun.png"
cp "$SRC/data/img/xyGrib_256.png"  "$APPDIR/usr/share/icons/hicolor/256x256/apps/xygrib.png"
cp "$SRC/data/img/xyGrib_256.png"  "$APPDIR/usr/share/icons/hicolor/256x256/apps/xygrib-sun.png"
cat > "$APPDIR/usr/share/applications/org.opengribs.XyGrib.desktop" <<'EOF'
[Desktop Entry]
Type=Application
Name=XyGrib
GenericName=GRIB file viewer
Comment=Weather forecast (GRIB) viewer
Exec=XyGrib
Icon=xygrib-sun
Terminal=false
Categories=Science;Geoscience;Education;
StartupNotify=true
EOF

# qmake tells the Qt plugin where Qt lives
export QMAKE=${QMAKE:-$(command -v qmake6 || command -v qmake || echo /usr/lib/qt6/bin/qmake6)}

# Native Wayland: ship Qt's Wayland platform plugins (qt6-wayland at build
# time; the Qt plugin then also brings the shell-integration and decoration
# plugins they load) and prefer Wayland in a Wayland session, falling back
# to X11/XWayland where Wayland does not work. QT_QPA_PLATFORM set by the
# user still wins.
# Wayland platform plugins: only request ones that actually exist.
# Official Qt 6.12.1 no longer ships libqwayland-egl.so under platforms/
# (the EGL integration moved); requesting a missing file makes linuxdeploy
# abort. Distro packages (Ubuntu 24.04) still have the old layout.
QTPLUGINS=$("$QMAKE" -query QT_INSTALL_PLUGINS 2>/dev/null || true)
QTPLUGINS=${QTPLUGINS:-$(dirname "$(dirname "$(command -v qmake6 || command -v qmake || echo /usr/lib/qt6/bin/qmake6)")")/plugins}
WAYLAND_PLUGINS=""
for p in libqwayland-egl.so libqwayland-generic.so libqwayland.so; do
    if [ -f "$QTPLUGINS/platforms/$p" ]; then
        WAYLAND_PLUGINS="${WAYLAND_PLUGINS:+$WAYLAND_PLUGINS;}$p"
    fi
done
if [ -n "$WAYLAND_PLUGINS" ]; then
    export EXTRA_PLATFORM_PLUGINS="$WAYLAND_PLUGINS"
    echo "== Wayland platform plugins: $WAYLAND_PLUGINS"
else
    echo "warning: no Wayland platform plugins found under $QTPLUGINS/platforms"
fi
# Client buffer integration (old layout). Skip if absent.
if [ -f "$QTPLUGINS/wayland-graphics-integration-client/libqt-plugin-wayland-egl.so" ]; then
    mkdir -p "$APPDIR/usr/plugins/wayland-graphics-integration-client"
    cp "$QTPLUGINS/wayland-graphics-integration-client/libqt-plugin-wayland-egl.so" \
       "$APPDIR/usr/plugins/wayland-graphics-integration-client/"
fi

# TLS backend: Qt6 loads libqopensslbackend.so (or others) as a plugin.
# Without it QSslSocket reports "TLS initialization failed" even when the
# host has a working libssl.so.3. linuxdeploy-plugin-qt does not always
# deploy the tls/ category automatically.
if [ -d "$QTPLUGINS/tls" ]; then
    mkdir -p "$APPDIR/usr/plugins/tls"
    cp -a "$QTPLUGINS"/tls/*.so "$APPDIR/usr/plugins/tls/" 2>/dev/null || true
    echo "== TLS plugins staged:"
    ls -1 "$APPDIR/usr/plugins/tls" | sed 's/^/   /' || true
else
    echo "warning: no $QTPLUGINS/tls (HTTPS will fail)"
fi
mkdir -p "$APPDIR/apprun-hooks"
cat > "$APPDIR/apprun-hooks/xygrib-wayland.sh" <<'HOOK'
if [ -z "$QT_QPA_PLATFORM" ] && [ -n "$WAYLAND_DISPLAY" ]; then
    export QT_QPA_PLATFORM="wayland;xcb"
fi
# Harmless Qt Wayland noise: text-input-v3 warns when several top-level
# surfaces (main window + dialogs) compete for focus. Silence the category.
if [ -z "$QT_LOGGING_RULES" ]; then
    export QT_LOGGING_RULES="qt.qpa.wayland.textinput=false"
else
    export QT_LOGGING_RULES="$QT_LOGGING_RULES;qt.qpa.wayland.textinput=false"
fi
HOOK


export APPIMAGE_EXTRACT_AND_RUN=1           # no FUSE on CI runners / containers
export LDAI_OUTPUT="$OUT/XyGrib-$VERSION-linux-$ARCH.AppImage"
export PATH="$TOOLS:$PATH"
ln -sf "$TOOLS/linuxdeploy-plugin-qt-$ARCH.AppImage" "$TOOLS/linuxdeploy-plugin-qt"

# OpenSSL stays the host's: Qt loads libssl.so.3 at run time with dlopen,
# so it is never bundled, but libcrypto.so.3 would be (libssh and libsasl2
# need it). A bundled libcrypto 3.0 next to a newer host libssl 3.x (e.g.
# Ubuntu 26.04, OpenSSL 3.5) fails to load ("version OPENSSL_3.x not found")
# and every download ends in "TLS initialization failed". OpenSSL 3 is
# ABI-stable and every distribution with a new enough glibc has it.
# Deploy into AppDir only (no AppImage yet). --exclude-library is best-effort;
# the Qt plugin / libssh still often pull libcrypto.so.3 in.
# Build the linuxdeploy command. Only pass --deploy-deps-only for dirs we staged.
deploy_args=()
if [ -d "$APPDIR/usr/plugins/wayland-graphics-integration-client" ] && \
   ls "$APPDIR/usr/plugins/wayland-graphics-integration-client"/*.so >/dev/null 2>&1; then
    deploy_args+=(--deploy-deps-only "$APPDIR/usr/plugins/wayland-graphics-integration-client")
fi
if [ -d "$APPDIR/usr/plugins/tls" ] && ls "$APPDIR/usr/plugins/tls"/*.so >/dev/null 2>&1; then
    deploy_args+=(--deploy-deps-only "$APPDIR/usr/plugins/tls")
fi
"$TOOLS/linuxdeploy-$ARCH.AppImage" --appdir "$APPDIR" \
    --desktop-file "$APPDIR/usr/share/applications/org.opengribs.XyGrib.desktop" \
    --icon-file "$APPDIR/usr/share/icons/hicolor/256x256/apps/xygrib.png" \
    --exclude-library 'libssl.so*' --exclude-library 'libcrypto.so*' \
    "${deploy_args[@]}" \
    --plugin qt

# OpenSSL must stay the host's. A bundled libcrypto.so.3 (from the build host)
# next to a newer host libssl.so.3 fails to load ("version OPENSSL_3.x not found")
# and every download ends in "TLS initialization failed".
rm -f "$APPDIR"/usr/lib/libssl.so* "$APPDIR"/usr/lib/libcrypto.so* || true
if ls "$APPDIR"/usr/lib 2>/dev/null | grep -E '^lib(ssl|crypto)\.so'; then
    echo "OpenSSL must not be bundled (see above)"; exit 1
fi

# Now pack the cleaned AppDir into the final AppImage
export ARCH
"$TOOLS/appimagetool-$ARCH.AppImage" "$APPDIR" "$LDAI_OUTPUT"
chmod +x "$LDAI_OUTPUT"

ls -l "$LDAI_OUTPUT"

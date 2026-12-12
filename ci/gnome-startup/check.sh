#!/bin/bash
# Launch an AppImage from a headless GNOME Shell the way the dock does and
# report how long GNOME keeps the launch "pending" (busy cursor).
# usage: check.sh <AppImage> [seconds]
# Needs gnome-shell, dbus and a system bus (CI starts one).
set -u
APP=$(realpath "$1"); SECS=${2:-40}
HERE=$(cd "$(dirname "$0")" && pwd)
export HOME=$(mktemp -d) XDG_RUNTIME_DIR=$(mktemp -d)
chmod 700 "$XDG_RUNTIME_DIR"
export XDG_CONFIG_HOME=$HOME/.config XDG_DATA_HOME=$HOME/.local/share XDG_CACHE_HOME=$HOME/.cache
mkdir -p "$XDG_DATA_HOME/applications" "$XDG_DATA_HOME/gnome-shell/extensions"
cp -r "$HERE/sntest@xygrib" "$XDG_DATA_HOME/gnome-shell/extensions/"
LOG=$HOME/app.log
cat > "$HOME/launch.sh" <<EOF
#!/bin/sh
echo "XDG_ACTIVATION_TOKEN=\${XDG_ACTIVATION_TOKEN:-<unset>} DESKTOP_STARTUP_ID=\${DESKTOP_STARTUP_ID:-<unset>}" > "$LOG"
export APPIMAGE_EXTRACT_AND_RUN=1 WAYLAND_DEBUG=1
exec "$APP" -Ini:appLanguage=en $HERE/test.grib2 >> "$LOG" 2>&1
EOF
chmod +x "$HOME/launch.sh"
cat > "$XDG_DATA_HOME/applications/sntest-app.desktop" <<EOF
[Desktop Entry]
Type=Application
Name=XyGrib test
Exec=$HOME/launch.sh
StartupNotify=true
EOF
export SNTEST_DESKTOP=sntest-app.desktop
dbus-run-session -- bash -c "
gsettings set org.gnome.shell disable-user-extensions false
gsettings set org.gnome.shell enabled-extensions \"['sntest@xygrib']\"
timeout $SECS gnome-shell --headless --wayland --no-x11 --virtual-monitor 1280x800 --sm-disable
" > "$HOME/shell.log" 2>&1
cp "$HOME/shell.log" /tmp/gnome-startup-shell.log 2>/dev/null; cp "$LOG" /tmp/gnome-startup-app.log 2>/dev/null
echo "== GNOME Shell"
grep -E "\[sntest\]|JS ERROR|Extension sntest" "$HOME/shell.log"
echo "== application (environment, [startup] markers, Wayland activation and app id)"
# cursor shapes (wp_cursor_shape_device_v1): 1 default, 5 progress,
# 6 wait, 8 crosshair; set_cursor is a picture cursor (the map's cross)
grep -E "^XDG_ACTIVATION|\[startup\]|xdg_activation|set_app_id|wl_pointer@[0-9]+\.(enter|leave)|set_shape|wl_pointer@[0-9]+\.set_cursor|wp_cursor_shape_manager" "$LOG" \
    | grep -v "global(" | cut -c1-160 | head -120
grep -q "pending startup sequences: 0" "$HOME/shell.log"

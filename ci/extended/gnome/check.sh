#!/bin/bash
# Launch the AppImage from a headless GNOME Shell the way the dock does.
# usage: [MODE=...] check.sh <AppImage> [seconds]
#   MODE=startup        (default) open a GRIB file at start; fail if GNOME
#                       keeps the launch pending (busy cursor) too long
#   MODE=dialog         open a modal dialog; fail if GNOME will not move it
#   MODE=dialog-native  control: same with GNOME's own modal handling
#                       (XYGRIB_NATIVE_MODAL_DIALOGS=1); reports only
#   MODE=dialog-close   a modal dialog and a save dialog on top, closed at
#                       once (as after a GRIB download); fail if GNOME
#                       shows the busy cursor afterwards
#   MODE=menu-keys      open the first menu with a key press, then press
#                       Right Right Left; fail unless the menus follow
#   MODE=icon           start the AppImage file directly, twice (first run
#                       writes the launcher); fail unless GNOME shows the
#                       window as the XyGrib app with its own icon
# Needs gnome-shell, dbus and a system bus (CI runners have one).
set -u
APP=$(realpath "$1"); SECS=${2:-40}
MODE=${MODE:-startup}
HERE=$(cd "$(dirname "$0")" && pwd)
case "$MODE" in
  startup)       ARGS="$HERE/../../selftest/test.grib2"; EXTRA="" ;;
  dialog)        ARGS="-check-wayland-dialog"; EXTRA="" ;;
  dialog-native) ARGS="-check-wayland-dialog"; EXTRA="export XYGRIB_NATIVE_MODAL_DIALOGS=1" ;;
  icon)          ARGS=""; EXTRA="" ;;
  menu-keys)     ARGS="-check-menu-keys"; EXTRA="" ;;
  dialog-close)  ARGS="-check-dialog-close"; EXTRA="" ;;
  *) echo "unknown MODE $MODE"; exit 2 ;;
esac

export HOME=$(mktemp -d) XDG_RUNTIME_DIR=$(mktemp -d)
chmod 700 "$XDG_RUNTIME_DIR"
export XDG_CONFIG_HOME=$HOME/.config XDG_DATA_HOME=$HOME/.local/share XDG_CACHE_HOME=$HOME/.cache
mkdir -p "$XDG_DATA_HOME/applications" "$XDG_DATA_HOME/gnome-shell/extensions"
cp -r "$HERE/sntest@xygrib" "$XDG_DATA_HOME/gnome-shell/extensions/"
LOG=$HOME/app.log
{
    echo '#!/bin/sh'
    echo "echo \"XDG_ACTIVATION_TOKEN=\${XDG_ACTIVATION_TOKEN:-<unset>}\" > '$LOG'"
    echo 'export APPIMAGE_EXTRACT_AND_RUN=1 WAYLAND_DEBUG=1'
    echo "$EXTRA"
    echo "exec '$APP' -Ini:appLanguage=en $ARGS >> '$LOG' 2>&1"
} > "$HOME/launch.sh"
chmod +x "$HOME/launch.sh"
cat > "$XDG_DATA_HOME/applications/sntest-app.desktop" <<EOF
[Desktop Entry]
Type=Application
Name=XyGrib test
Exec=$HOME/launch.sh
StartupNotify=true
EOF
export SNTEST_DESKTOP=sntest-app.desktop
[ "$MODE" = icon ] && export SNTEST_SPAWN="$HOME/launch.sh"
[ "$MODE" = menu-keys ] && export SNTEST_KEYS="Down Right Right Left" SNTEST_CLICK="${SNTEST_CLICK:-}"
# A real GNOME session: GNOME's settings overrides (for instance
# org.gnome.mutter attach-modal-dialogs=true) apply only with this set.
export XDG_CURRENT_DESKTOP=GNOME XDG_SESSION_TYPE=wayland
# options that newer GNOME versions dropped (no X11 session any more)
SHELL_OPTS=""
for o in --no-x11 --sm-disable; do
    gnome-shell --help-all 2>/dev/null | grep -q -- "$o" && SHELL_OPTS="$SHELL_OPTS $o"
done
RUNS=1; [ "$MODE" = icon ] && RUNS=2
for run in $(seq $RUNS); do
[ $run -gt 1 ] && echo "---- launch $run" >> "$HOME/shell.log"
dbus-run-session -- bash -c "
gsettings set org.gnome.shell disable-user-extensions false
gsettings set org.gnome.shell enabled-extensions \"['sntest@xygrib']\"
echo attach-modal-dialogs=\$(gsettings get org.gnome.mutter attach-modal-dialogs)
timeout $SECS gnome-shell --headless --wayland $SHELL_OPTS --virtual-monitor 1280x800
" >> "$HOME/shell.log" 2>&1
done
cp "$HOME/shell.log" /tmp/gnome-startup-shell.log 2>/dev/null; cp "$LOG" /tmp/gnome-startup-app.log 2>/dev/null

echo "== GNOME Shell ($MODE)"
if ! grep -q "\[sntest\].*launching" "$HOME/shell.log"; then
    echo "-- GNOME Shell log (the probe extension did not run):"
    grep -vE "dbus-daemon|^\s*$" "$HOME/shell.log" | tail -40
fi
grep -E "\[sntest\]|JS ERROR|Extension sntest|^attach-modal-dialogs|^---- launch" "$HOME/shell.log" | grep -v "pointer at"
echo "== application (activation token, modal hint, dialog self-check)"
if ! grep -q "window-created" "$HOME/shell.log"; then
    echo "-- no window appeared; application output:"
    grep -v "^\[" "$LOG" 2>/dev/null | grep -v "^\s*$" | tail -30
    ldd "$HOME"/../appimage_extracted_*/usr/bin/XyGrib 2>/dev/null | grep "not found"
fi
grep -E "^XDG_ACTIVATION|dialog-close|wayland-dialog-check|wayland-save-check|menu-check|wl_pointer#[0-9]+\.(enter|button)|xdg_dialog|xdg_activation|xdg_popup|\.grab\(|popup_done|wl_keyboard#[0-9]+\.(enter|leave|key)" "$LOG" \
    | grep -v "global(" | cut -c1-160 | head -60

case "$MODE" in
menu-keys)
    n=$(grep -c 'menu-check: shown' "$LOG")
    echo "menus opened: $n (first menu, then one per Right/Left)"
    [ "$n" -ge 3 ] || { echo "FAIL: Left/Right do not move between menus"; exit 1; }
    echo "OK: Left/Right move between menus"
    exit 0 ;;
icon)
    echo "-- launcher written by the AppImage:"
    cat "$XDG_DATA_HOME/applications/org.opengribs.XyGrib.desktop" 2>/dev/null || echo "(none)"
    ls -R "$XDG_DATA_HOME/icons" 2>/dev/null | head -20
    last=$(grep "window app:" "$HOME/shell.log" | tail -1)
    echo "$last" | grep -q "id=org.opengribs.XyGrib.desktop" && echo "$last" | grep -q "window-backed=false" \
        || { echo "FAIL: GNOME does not show the window as the XyGrib app (dock shows a generic icon)"; exit 1; }
    first=$(sed -n '1,/^---- launch 2/p' "$HOME/shell.log" | grep "window app:" | tail -1)
    echo "$first" | grep -q "id=org.opengribs.XyGrib.desktop" \
        || echo "NOTE: on the very first start the window was not matched"
    echo "OK: the dock shows XyGrib with its own icon"
    exit 0 ;;
dialog)
    grep -q "attached=false" "$HOME/shell.log" && grep -q "dialog moved: yes" "$HOME/shell.log" \
        || { echo "FAIL: the modal dialog cannot be moved on GNOME"; exit 1; }
    grep -q "^wayland-dialog-check: .*: OK$" "$LOG" \
        || { echo "FAIL: dialog self-check"; exit 1; }
    grep -q "^wayland-save-check: .*: OK$" "$LOG" \
        || { echo "FAIL: typing a file name in the save dialog"; exit 1; }
    echo "OK: the modal dialog can be moved, input to the main window is blocked"
    exit 0 ;;
dialog-native)
    # GNOME 47+ attaches the natively modal dialog (it cannot be moved);
    # GNOME 46 does not know xdg_dialog_v1, so there it moves either way.
    echo "control (GNOME's modal handling): $(grep -o 'attached=[a-z]*' "$HOME/shell.log" | head -1)," \
         "$(grep -o 'dialog moved: [a-z]*' "$HOME/shell.log" | head -1)"
    if grep -q "set_modal" "$LOG" && ! grep -q "attached=true" "$HOME/shell.log"; then
        echo "FAIL: control: GNOME did not attach the modal dialog, the test proves nothing"; exit 1
    fi
    exit 0 ;;
esac

# GNOME shows the busy cursor while a launch is pending. Fail if it lasts
# longer than a normal start (GNOME's own timeout is 15 s).
LIMIT_MS=${LIMIT_MS:-8000}
awk -v limit="$LIMIT_MS" '
    /\[sntest\].*launching/ { t0 = $2 }
    /\[sntest\].*window-created/ { win = 1 }
    /\[sntest\].*pending startup sequences:/ { busy = ($NF != "0" && $0 ~ /busy/); if (!busy) tend = $2 }
    END {
        if (t0 == "") { print "FAIL: GNOME Shell did not launch the application"; exit 1 }
        if (!win)      { print "FAIL: the application did not open a window"; exit 1 }
        if (busy)      { print "FAIL: busy cursor still on when the test ended"; exit 1 }
        d = tend - t0
        printf "busy cursor for %d ms after launch (limit %d ms)\n", d, limit
        if (d > limit) { print "FAIL: a launch stayed pending (busy cursor) too long"; exit 1 }
    }' "$HOME/shell.log"

#!/bin/bash
# Menu check in a running Android emulator, with the APK installed
# (after emulator-selftest.sh): open "Sea", then "Earth" while Sea is open,
# then close Earth and open it again; once with touch taps, once with mouse
# clicks (as in DeX), then once switched by Qt itself while Sea is open
# (-menu-switch, as when the mouse moves along the menu bar).
# After each step a screenshot; a menu counts as visible when the pixels
# inside the geometry it logs differ from the screenshot before any menu.
#
#   ci/android/emulator-menus.sh <output dir>
#
# Exit code: 0 every opened menu was drawn, 1 one was not, 3 no data.
set -uo pipefail

OUT=$1
PKG=org.opengribs.xygrib
mkdir -p "$OUT"

adb shell am force-stop $PKG
# no "isn't responding" dialogs from the slow emulator over the app
adb shell settings put global hide_error_dialogs 1
# and close one still open (raised before, during the self-test)
adb shell am broadcast -a android.intent.action.CLOSE_SYSTEM_DIALOGS > /dev/null 2>&1 || true
adb logcat -c
adb shell "am start -W -n $PKG/org.qtproject.qt.android.bindings.QtActivity \
    -e applicationArguments '-Ini:appLanguage=en -log-menus'"
for i in $(seq 60); do
    adb logcat -d | grep -q "selftest: menus ready" && break
    sleep 1
done
sleep 2

# Qt's positions are relative to its window; where the window is on the
# screen (below the status bar) comes from Android's view hierarchy.
adb shell uiautomator dump /sdcard/ui.xml >/dev/null 2>&1
adb shell cat /sdcard/ui.xml > "$OUT/ui.xml" 2>/dev/null
read -r OX OY < <(python3 - "$OUT/ui.xml" "$PKG" <<'PY'
import re, sys
xml = open(sys.argv[1], errors="replace").read()
tops = [(int(m.group(1)), int(m.group(2)))
        for m in re.finditer(r'package="%s"[^>]*bounds="\[(\d+),(\d+)\]' % re.escape(sys.argv[2]), xml)]
print(*(min(tops, key=lambda t: t[1]) if tops else (0, 0)))
PY
)
# Qt places its window at the top of the screen but draws its contents
# below the status bar: add the status bar's height when the dump gives 0.
if [ "$OY" = 0 ]; then
    SB=$(adb shell dumpsys window | grep -o "type=statusBars frame=\[[0-9]*,[0-9]*\]\[[0-9]*,[0-9]*\]" \
         | head -1 | sed 's/.*\]\[[0-9]*,\([0-9]*\)\]/\1/')
    OY=${SB:-0}
fi
echo "XyGrib window at: $OX,$OY"
echo "$OX $OY" > "$OUT/offset.txt"
pos () {   # pos <menu name> -> "x y" on the screen
    adb logcat -d | grep -o "selftest: menubar: $1 [0-9]* [0-9]*" | tail -1 \
        | awk -v ox="$OX" -v oy="$OY" '{print $4 + ox, $5 + oy}'
}
SEA=$(pos Sea); EARTH=$(pos Earth)
echo "Sea at: $SEA, Earth at: $EARTH"
[ -n "$SEA" ] && [ -n "$EARTH" ] || { adb logcat -d | grep selftest; exit 3; }

shot () { adb exec-out screencap -p > "$OUT/$1.png"; }
shot 0-start
# touch taps (as on a phone), then the same with a mouse (as in DeX:
# Android delivers mouse clicks differently from touches)
for src in touch mouse; do
    tap () { if [ $src = mouse ]; then adb shell input mouse tap "$@"; else adb shell input tap "$@"; fi; }
    echo "-- $src"
    adb shell log -t selftest "selftest: phase $src"
    tap $SEA;   sleep 2; shot $src-1-sea
    tap $EARTH; sleep 2; shot $src-2-earth-from-sea
    tap $EARTH; sleep 2; shot $src-3-earth-closed
    tap $EARTH; sleep 2; shot $src-4-earth-again
    tap $EARTH; sleep 2          # close it again before the next phase
done
# Qt's own switch while a menu is open (as when the mouse moves along the
# menu bar): restart with -menu-switch, which opens Sea, then Earth.
adb shell log -t selftest "selftest: phase switch"
adb shell am force-stop $PKG
adb shell "am start -W -n $PKG/org.qtproject.qt.android.bindings.QtActivity \
    -e applicationArguments '-Ini:appLanguage=en -log-menus -menu-switch'"
for i in $(seq 60); do
    adb logcat -d | grep -q "selftest: switch: Earth" && break
    sleep 1
done
sleep 2; shot switch-earth
adb logcat -d -v time > "$OUT/logcat.txt"
grep -E "selftest: (phase|menu|switch|screen|font)" "$OUT/logcat.txt" | sed 's/^\([0-9-]* [0-9:.]*\).*selftest: /\1 /'

python3 - "$OUT" <<'EOF'
import re, sys
from PIL import Image, ImageChops
out = sys.argv[1]
ox, oy = map(int, open(f"{out}/offset.txt").read().split())
shown = [l for l in open(f"{out}/logcat.txt", errors="replace") if "selftest: menu shown:" in l]
geo = [re.search(r"menu shown: (\S+) visible=(\S+) (-?\d+) (-?\d+) (\d+) (\d+)", l).groups() for l in shown]
base = Image.open(f"{out}/0-start.png").convert("RGB")
# where each menu opens (the same every time; reopened menus log twice)
where = {g[0]: g for g in geo}
# the menu that should be open in each screenshot
expect = {"switch-earth": "Earth"}
for src in ("touch", "mouse"):
    expect.update({f"{src}-1-sea": "Sea", f"{src}-2-earth-from-sea": "Earth",
                   f"{src}-4-earth-again": "Earth"})
bad = 0
for shot, want in expect.items():
    if want not in where:
        print(f"{shot}: no 'menu shown' logged for {want}"); bad += 1; continue
    name, vis, x, y, w, h = where[want]
    x, y, w, h = map(int, (x, y, w, h))
    x, y = x + ox, y + oy
    img = Image.open(f"{out}/{shot}.png").convert("RGB")
    box = (max(x, 0), max(y, 0), min(x + w, img.width), min(y + h, img.height))
    diff = ImageChops.difference(base.crop(box), img.crop(box)).convert("L")
    changed = sum(1 for p in diff.getdata() if p > 24) / max(1, diff.width * diff.height)
    drawn = changed > 0.25
    print(f"{shot}: menu {name} visible={vis} at {box}: {changed:.0%} of its pixels changed -> {'drawn' if drawn else 'NOT DRAWN'}")
    bad += not drawn
sys.exit(1 if bad else 0)
EOF

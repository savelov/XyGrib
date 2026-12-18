#!/bin/bash
# Menu check in a running Android emulator, with the APK installed
# (after emulator-selftest.sh): open "Sea", then "Earth" while Sea is open,
# then close Earth and open it again, as a user does with a mouse in DeX.
# After each tap a screenshot; a menu counts as visible when the pixels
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
adb shell input tap $SEA;   sleep 2; shot 1-sea
adb shell input tap $EARTH; sleep 2; shot 2-earth-from-sea
adb shell input tap $EARTH; sleep 2; shot 3-earth-closed
adb shell input tap $EARTH; sleep 2; shot 4-earth-again
adb logcat -d > "$OUT/logcat.txt"
grep -E "selftest: (menu|screen|font)" "$OUT/logcat.txt" | sed 's/.*selftest: //'

python3 - "$OUT" <<'EOF'
import re, sys
from PIL import Image, ImageChops
out = sys.argv[1]
ox, oy = map(int, open(f"{out}/offset.txt").read().split())
shown = [l for l in open(f"{out}/logcat.txt", errors="replace") if "selftest: menu shown:" in l]
geo = [re.search(r"menu shown: (\S+) visible=(\S+) (-?\d+) (-?\d+) (\d+) (\d+)", l).groups() for l in shown]
base = Image.open(f"{out}/0-start.png").convert("RGB")
# the menus that should be open in each screenshot, in order of opening
expect = {"1-sea": 0, "2-earth-from-sea": 1, "4-earth-again": 2}
bad = 0
for shot, idx in expect.items():
    if idx >= len(geo):
        print(f"{shot}: no 'menu shown' logged"); bad += 1; continue
    name, vis, x, y, w, h = geo[idx]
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

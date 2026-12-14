#!/bin/bash
# Run XyGrib's self-test in a running Android emulator (adb connected).
#
#   ci/android/emulator-selftest.sh <debug APK> <output dir> [extra options]
#
# The APK must be debuggable (built with XYGRIB_ANDROID_BUILD_TYPE=Debug):
# the report is read from the app's private storage with run-as.
# Exit code: 0 all checks passed, 1 a check failed, 3 no report.
set -uo pipefail

APK=$1; OUT=$2; shift 2
EXTRA="$*"
PKG=org.opengribs.xygrib
FILES=/data/user/0/$PKG/files
HERE=$(cd "$(dirname "$0")" && pwd)
mkdir -p "$OUT"

adb wait-for-device
adb shell getprop ro.build.version.release | sed 's/^/Android /'
adb install -r "$APK" || exit 3

# the test GRIB file into the app's storage
adb push "$HERE/../selftest/test.grib2" /data/local/tmp/test.grib2 >/dev/null
adb shell chmod 644 /data/local/tmp/test.grib2
adb shell run-as $PKG mkdir -p files
adb shell run-as $PKG cp /data/local/tmp/test.grib2 files/test.grib2
adb shell run-as $PKG rm -rf files/selftest

adb logcat -c
# Qt passes the "applicationArguments" extra as the command line.
adb shell "am start -W -n $PKG/org.qtproject.qt.android.bindings.QtActivity \
    -e applicationArguments '-Ini:appLanguage=en -selftest:$FILES/selftest -selftest-grib:$FILES/test.grib2 $EXTRA'"

# wait for the report (the data is unpacked on first start; with
# -selftest-online the downloads take minutes)
for i in $(seq 600); do
    adb shell run-as $PKG test -f files/selftest/report.json && break
    sleep 2
done
sleep 3
adb logcat -d > "$OUT/logcat.txt"
grep -E "selftest|Android:|XyGrib|FATAL|AndroidRuntime" "$OUT/logcat.txt" | tail -60

if ! adb shell run-as $PKG test -f files/selftest/report.json; then
    echo "no report written"
    exit 3
fi
for f in $(adb shell run-as $PKG ls files/selftest | tr -d '\r'); do
    adb shell run-as $PKG cat "files/selftest/$f" > "$OUT/$f"
done
ls -la "$OUT"
python3 - "$OUT/report.json" <<'EOF'
import json, sys
r = json.load(open(sys.argv[1]))
env = r.get("environment", {})
print("environment:", {k: v for k, v in env.items() if not isinstance(v, (dict, list))})
print("TLS:", r.get("tls", {}).get("libraryVersion"), "supported:", r.get("tls", {}).get("supportsSsl"))
g = r.get("grib", {})
print("GRIB:", g.get("records"), "records, ok:", g.get("ok"), "| map:", r.get("render", {}).get("ok"),
      "| meteotable:", r.get("meteotable", {}).get("ok"))
for name, d in r.get("downloads", {}).items():
    print(f"download {name}: ok={d.get('ok')} bytes={d.get('bytes')} seconds={d.get('seconds')} {d.get('error', '')}")
f = r.get("failures", [])
print("self-test:", "all checks passed" if not f else f"{len(f)} failed")
for x in f:
    print("  FAIL", x)
sys.exit(1 if f else 0)
EOF

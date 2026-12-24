#!/bin/bash
# Runs inside an Android emulator on GitHub: install test build 1000, open it,
# let it find + download build 1001 from a fake release list, leave the app,
# and check Android really updated it (with a tap on older Android, like a user).
DIR="$1"
PKG=com.emobox.emobox_app
OUT=/tmp/emu_test; mkdir -p $OUT
API=$(adb shell getprop ro.build.version.sdk | tr -d '\r')
log() { echo "[api $API] $*"; }
ui_texts() {   # what is on screen right now (for the log)
  adb shell uiautomator dump /sdcard/ui.xml >/dev/null 2>&1 || { echo "   screen: (no dump)"; return 0; }
  adb pull /sdcard/ui.xml $OUT/ui_last.xml >/dev/null 2>&1 || return 0
  python3 - $OUT/ui_last.xml <<'PY'
import re, sys
x = open(sys.argv[1], encoding='utf-8', errors='ignore').read()
t = [a for a in re.findall(r' text="([^"]+)"', x)][:25]
print('   screen:', ' | '.join(t))
PY
}
fail() {
  log "FAIL: $*"
  ui_texts
  echo "---- updater log ----"; adb logcat -d -s EMOBOX-update:* | tail -40
  echo "---- crashes / installer ----"; adb logcat -d AndroidRuntime:E PackageInstaller:* PackageManager:W ActivityTaskManager:W ActivityManager:W '*:S' | grep -iE "emobox|install|FATAL|denied|blocked" | tail -40
  echo "---- http server ----"; cat $OUT/http.log | tail -20
  adb logcat -d > $OUT/logcat.txt; screencap fail; kill $HTTP 2>/dev/null; exit 1; }
screencap() { adb exec-out screencap -p > "$OUT/$1.png" 2>/dev/null; }
code() { adb shell dumpsys package $PKG | grep -m1 -o 'versionCode=[0-9]*' | cut -d= -f2; }
wait_log() {   # $1 regex, $2 seconds
  for i in $(seq 1 $2); do adb logcat -d -s EMOBOX-update:I | grep -qE "$1" && return 0; sleep 1; done; return 1; }
tap_text() {   # tap the first on-screen element whose text matches regex $1 (case-insensitive)
  adb shell uiautomator dump /sdcard/ui.xml >/dev/null 2>&1 || return 1
  adb pull /sdcard/ui.xml $OUT/ui.xml >/dev/null 2>&1 || return 1
  XY=$(python3 - "$1" $OUT/ui.xml <<'PY'
import re, sys
rx = re.compile(sys.argv[1], re.I); xml = open(sys.argv[2], encoding='utf-8', errors='ignore').read()
for m in re.finditer(r'<node [^>]*>', xml):
    n = m.group(0)
    t = re.search(r' text="([^"]*)"', n); d = re.search(r' content-desc="([^"]*)"', n)
    txt = (t.group(1) if t else '') or (d.group(1) if d else '')
    if txt and rx.search(txt):
        b = re.search(r'bounds="\[(\d+),(\d+)\]\[(\d+),(\d+)\]"', n)
        if b:
            x1, y1, x2, y2 = map(int, b.groups()); print((x1 + x2) // 2, (y1 + y2) // 2); break
PY
)
  [ -n "$XY" ] || return 1
  log "tap '$1' at $XY"; adb shell input tap $XY; return 0
}

cd "$DIR" || exit 1
log "waiting for the emulator's network"
for i in $(seq 1 60); do adb shell ping -c 1 -W 1 10.0.2.2 > /dev/null 2>&1 && break; sleep 2; done
python3 -m http.server 8000 --bind 0.0.0.0 > $OUT/http.log 2>&1 &
HTTP=$!
sleep 1

log "install build 1000"
adb install -r emobox-1000.apk > $OUT/install.txt 2>&1 || fail "adb install"
[ "$(code)" = "1000" ] || fail "build 1000 not installed"
adb shell appops set $PKG REQUEST_INSTALL_PACKAGES allow       # the one-time "Allow updates" switch
[ "$API" -ge 33 ] && adb shell pm grant $PKG android.permission.POST_NOTIFICATIONS
if [ "$API" -ge 31 ]; then
  adb shell pm grant $PKG android.permission.BLUETOOTH_SCAN; adb shell pm grant $PKG android.permission.BLUETOOTH_CONNECT
else
  adb shell pm grant $PKG android.permission.ACCESS_FINE_LOCATION
fi
dismiss_crash_dialogs() {   # the emulator's own System UI sometimes crashes; close that pop-up
  tap_text "^(close app|ok|wait)$" >/dev/null 2>&1 || true
}
dismiss_crash_dialogs
adb logcat -c

dismiss_crash_dialogs
log "open the app"
adb shell monkey -p $PKG -c android.intent.category.LAUNCHER 1 > /dev/null 2>&1
sleep 8; screencap 1_opened
adb shell pidof $PKG > /dev/null || fail "app is not running after start (crash?)"
wait_log "Update ready" 150 || fail "app did not download the update"
adb logcat -d -s EMOBOX-update:* | tail -8
grep -q "emobox-1001.apk" $OUT/http.log || fail "did not download the x86_64 file"
grep -q "missing-" $OUT/http.log && fail "downloaded the wrong processor's APK"
log "update downloaded while the app was open; it must NOT install under the user's finger"
sleep 5; [ "$(code)" = "1000" ] || fail "installed while the app was on screen"

adb logcat -d -s EMOBOX-update:W | grep -q "could not schedule" && fail "hourly background check could not be scheduled"
log "leave the app (HOME)"
adb shell input keyevent KEYCODE_HOME
if [ "$API" -ge 31 ]; then
  for i in $(seq 1 90); do [ "$(code)" = "1001" ] && break; sleep 1; done
  [ "$(code)" = "1001" ] || fail "Android $API: did not update itself without a tap"
  log "updated silently in ~${i}s"
else
  wait_log "tap the notification" 60 || fail "no 'tap to install' notification on Android $API"
  adb shell dumpsys notification --noredact 2>/dev/null | grep -q "Tap to install the update" || fail "notification not shown"
  log "open the notification like a user"
  adb shell cmd statusbar expand-notifications 2>/dev/null || adb shell input swipe 500 5 500 1200
  sleep 3; screencap 2_shade
  tap_text "Tap to install the update" || { sleep 3; tap_text "EMOBOX" ; } || fail "could not tap the notification"
  sleep 3; ui_texts
  for i in $(seq 1 60); do
    [ "$(code)" = "1001" ] && break
    tap_text "^(install|update|ok)$"
    sleep 2
    [ $((i % 5)) = 0 ] && ui_texts
  done
  screencap 3_after_install
  [ "$(code)" = "1001" ] || fail "update not installed after confirming"
  log "updated after one tap"
fi

wait_log "Updated to" 60 || fail "new version did not report the update (MY_PACKAGE_REPLACED)"
log "start the new version"
adb shell monkey -p $PKG -c android.intent.category.LAUNCHER 1 > /dev/null 2>&1
sleep 8; screencap 4_new_version
adb shell pidof $PKG > /dev/null || fail "new version is not running (crash?)"
adb logcat -d > $OUT/logcat.txt
grep -q "FATAL EXCEPTION" $OUT/logcat.txt && grep -A3 "FATAL EXCEPTION" $OUT/logcat.txt | grep -q "$PKG" && fail "a crash was logged"
kill $HTTP 2>/dev/null
log "PASS: build 1000 -> 1001 through the real updater"
exit 0

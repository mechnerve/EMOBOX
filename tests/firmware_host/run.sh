#!/bin/sh
# Runs the EMOBOX firmware (the real .ino) on a PC with simulated hardware:
# screen, servos, Bluetooth, flash, and the firmware-update path.
# Needs g++ and ArduinoJson 7 (path in $ARDUINOJSON, default ../../.deps/ArduinoJson/src).
set -e
HERE=$(cd "$(dirname "$0")" && pwd)
FW="$HERE/../../EMOBOX_Firmware"
AJ="${ARDUINOJSON:-$HERE/../../.deps/ArduinoJson/src}"
OUT="${OUT:-/tmp/emobox_host_test}"
cp "$FW/EMOBOX_Firmware.ino" "$HERE/fw.cpp"
g++ -std=gnu++17 -O1 -g -fsanitize=address,undefined -fno-omit-frame-pointer -Wall -Wno-unused-function -Wno-unused-variable \
    -Wno-misleading-indentation -I "$HERE/inc" -I "$FW" -I "$AJ" "$HERE/test_main.cpp" -o "$OUT"
rm -f "$HERE/fw.cpp"
mkdir -p /tmp/frames
fails=0
for seed in 7 1 2 3; do
  for mode in buffer nobuffer; do
    if ASAN_OPTIONS=detect_leaks=0 UBSAN_OPTIONS=halt_on_error=1 "$OUT" $seed $mode > "$OUT.$seed.$mode.log" 2>&1; then
      echo "seed $seed $mode: $(tail -1 "$OUT.$seed.$mode.log")"
    else
      echo "seed $seed $mode FAILED:"; grep -E "FAIL|ERROR|runtime error" "$OUT.$seed.$mode.log" | head -20; fails=1
    fi
  done
done
exit $fails

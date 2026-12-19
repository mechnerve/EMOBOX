# EMOBOX – firmware + phone app

```
emobox_code/
├── EMOBOX_Firmware/      ← open EMOBOX_Firmware.ino in Arduino IDE
├── emobox_app/           ← Flutter phone app (Android + iPhone)
└── .github/workflows/    ← optional: builds the .apk for you on GitHub
```

---

## 1. Wiring (this replaces the wiring table in the 3D-print README)

| From | To ESP32-C3 Super Mini |
|---|---|
| Display VCC | 3V3 |
| Display GND | GND |
| Display SCL | GPIO 4 |
| Display SDA | GPIO 6 |
| Display DC | GPIO 5 |
| Display CS | GPIO 7 |
| Display RST | **GPIO 0** |
| Servo left hip (signal) | GPIO 1 |
| Servo right hip | GPIO 10 |
| Servo left ankle | GPIO 20 |
| Servo right ankle | GPIO 21 |
| Battery + → 100 kΩ → **GPIO 3** → 100 kΩ → GND | battery level |
| (status LED) | built-in blue LED on the board (GPIO 8), no wiring needed |

- Servo red wires go to the **5 V boost output** (MT3608), not to the ESP32. Servo brown wires go to GND.
- All grounds are joined: ESP32, boost module, servos, display and the divider.
- Keep GPIO 2, 8 and 9 free. The board uses them while starting up.
- **Add to your shopping list:** 2 × 100 kΩ resistors for the battery divider.

**Status LED:** blinking = waiting for the phone. Solid = connected.

---

## 2. Upload the firmware (Arduino IDE)

1. **Install the board package.**
   - In File → Preferences → Additional boards URLs, add:
     `https://espressif.github.io/arduino-esp32/package_esp32_index.json`
   - In Boards Manager, install **esp32 by Espressif, version 3.x**. If version 4.x gives errors, choose 3.3.x.
2. **Install these libraries** in Library Manager:

   | Library | Author | Version |
   |---|---|---|
   | NimBLE-Arduino | h2zero | 2.x |
   | GFX Library for Arduino | Moon On Our Nation | — |
   | ESP32Servo | Kevin Harrington | — |
   | ArduinoJson | Benoit Blanchon | 7.x |

3. **Tools menu settings:**
   - Board: **ESP32C3 Dev Module**
   - USB CDC On Boot: **Enabled**
   - Partition Scheme: Default
4. Open `EMOBOX_Firmware/EMOBOX_Firmware.ino` and press Upload.
   - If upload doesn't start, hold **BOOT**, tap **RST**, then release BOOT.
5. Open Serial Monitor at 115200 to see what the robot is doing.

### First-power checks

| Problem | Fix |
|---|---|
| Colours look inverted (black background shows white) | In `EMOBOX_Firmware.ino`, change `new Arduino_GC9A01(bus, PIN_TFT_RST, 0, true)` so the last value is `false`. |
| A leg turns the wrong way when walking | In `config.h`, change that servo's `1` to `-1` in `SERVO_DIR`. The order is hip L, hip R, ankle L, ankle R. |
| A leg is not straight when standing | App → Settings → Servo calibration, then Save. |
| Right ankle jerks once at power-on | Normal (GPIO 21 is the boot log pin). Harmless. |
| Display shows coloured noise or stays black | RST must go to GPIO 0. Upload `EMOBOX_DisplayTest` first to check wiring. |

---

## 3. Get the app on your phone

### Option A – easiest: let GitHub build the APK (works from any computer)
1. Make a free GitHub account and create a new **private** repository.
2. Upload the **contents** of this `emobox_code` folder, including the hidden `.github` folder. If the web uploader skips `.github`, use GitHub Desktop.
3. Open the **Actions** tab → **Build EMOBOX APK** → **Run workflow**.
4. After about 8 minutes, open the finished run and download **EMOBOX-app** from Artifacts. It is a zip with `app-release.apk` inside.
5. Copy the APK to your phone and open it. Allow "install unknown apps" when asked.

### Option B – on your own PC (Android Studio + Flutter)
1. Install Flutter (flutter.dev → Get started) and Android Studio.
2. In a terminal:
   ```
   flutter create --org com.emobox --project-name emobox_app emobox_app_build
   ```
3. Copy these from `emobox_app/` into `emobox_app_build/`, overwriting:
   - `lib/`
   - `pubspec.yaml`
   - `android/`
4. Delete `emobox_app_build/test/`. Then open `emobox_app_build/android/app/build.gradle.kts`, find the line
   `compileSdk = flutter.compileSdkVersion` and change it to `compileSdk = 37`.
5. Build:
   ```
   cd emobox_app_build
   flutter pub get
   flutter build apk --release
   ```
6. The APK is in `build/app/outputs/flutter-apk/app-release.apk`. You can also plug in the phone with USB debugging on and run `flutter run`.

### iPhone
iPhone apps can only be built on a **Mac with Xcode**.
1. Follow Option B on the Mac.
2. Add this inside `<dict>` in `ios/Runner/Info.plist`:
   ```xml
   <key>NSBluetoothAlwaysUsageDescription</key>
   <string>EMOBOX uses Bluetooth to talk to your robot.</string>
   ```
3. Run `flutter run` with the iPhone plugged in. A free Apple ID works, but the app must be reinstalled every 7 days.

On iPhone everything works except forwarding notifications, which Apple doesn't allow.

---

## 4. Using the app

1. Switch the robot on. The LED blinks.
2. Open the app and tap **Connect**. Next time it reconnects by itself.

| Tab | What it does |
|---|---|
| **Face** | 8 moods, eye colour (presets or any colour), eye size, brightness, and a drag pad to make it look around |
| **Modes** | Pet / Clock / Dance / Sleep, walking pad (forward, back, turn), tricks (swing, tiptoe, shake, dance) |
| **Play** | Rock-paper-scissors against the robot with a score, plus quick reactions |
| **Alerts** | Show phone notifications on the robot's face, pick which apps, how long each shows, test button |
| **Settings** | Name, sleep timer, idle animations, move-by-itself, walking speed, servo calibration, battery and firmware info, restart, factory reset |

All settings are saved **on the robot**, so they stay after power-off.

**Notifications (Android) – work even when the app is closed:**
1. Connect to the robot once from the app (this saves which robot is yours).
2. Alerts tab → **Open settings** → switch on EMOBOX → come back.
3. Turn on **Forward**, tick the apps you want.
4. Tap **Battery settings** → Allow / No restrictions.
5. On Xiaomi/Redmi/Realme/Oppo/Vivo/iQOO phones, also switch on **Autostart** for EMOBOX.
   It's under Settings → Apps → EMOBOX.

After that you can close or swipe away the app.

- Android keeps EMOBOX's notification service running in the background, and starts it again after a phone restart.
- That service holds its own Bluetooth link to the robot and reconnects by itself whenever the robot is switched on and in range. The robot's LED stays solid.
- Notifications that arrive while the robot is off are not saved for later (only the last few seconds are kept).

---

## 5. Bluetooth protocol (for adding your own features)

**Bluetooth IDs:**
- Service `6e7b0001-5d1e-4c6a-9a43-454d4f424f58`
- Write commands to `…0002…`. Read and get updates from `…0003…`.

Every message is one JSON object, up to about 240 bytes.

**Phone → robot**
```
{"c":"get"}                                  send settings + state
{"c":"mood","v":"happy","ms":5000}           neutral happy sad angry sleepy surprised love excited
{"c":"look","x":0.5,"y":-0.3}                -1..1
{"c":"eyes","col":"#33E0FF","size":100,"bright":85}
{"c":"mode","v":"pet"}                       pet clock sleep dance play
{"c":"move","v":"fwd","n":4}                 fwd back left right swing tiptoe shake dance stop
{"c":"time","t":1734567890,"tz":330}         unix seconds, minutes from UTC
{"c":"notify","app":"WhatsApp","title":"Ravi","msg":"Hi","icon":"W"}
{"c":"rps","v":"rock"}                       rock paper scissors
{"c":"set","name":"EMOBOX","sleep":10,"idle":true,"auto":false,"notif":true,"nsec":8,"speed":2}
{"c":"trim","i":0,"v":5}  /  {"c":"trim","i":-1,"save":true}
{"c":"restart"}   {"c":"factory"}
```

**Robot → phone**
```
{"t":"state","bat":87,"mv":4012,"mode":"pet","mood":"happy","move":"none","fw":"1.0.0"}   every 5 s
{"t":"cfg","name":"EMOBOX","col":"#33E0FF","size":100,...,"trim":[0,0,0,0]}             after every change
{"t":"ev","e":"rps","bot":"paper","res":"win"}                                          res = from your side
```

---

## Notes

- The app uses the flutter_blue_plus Bluetooth library. It is free for personal, non-commercial use.
- This code could not be compiled in my workspace, because the ESP32 and Flutter toolchains can't be downloaded here.
  - The firmware was syntax-checked against the real ArduinoJson library and the real NimBLE API.
  - The app was checked by hand against the library sources.
  - If anything fails to build, send me the error text and I'll fix it.

---

## Firmware 1.1.0 – what changed
- **Fixed the robot looking frozen and ignoring the app.** With no battery reading on GPIO 3 (USB power, or the divider not soldered), the robot thought its battery was empty. It put itself to sleep right after every command. Now a battery only counts when the readings are steady and in the normal Li-ion range. An empty battery puts the robot to sleep only once; if you wake it from the app, it stays awake.
- No battery fitted → the app shows no battery level. Set `BATTERY_SENSE 0` in config.h to switch battery reading off completely.
- Livelier eyes: gentle breathing, small eye movements, occasional double blinks.
- After rock-paper-scissors, the robot goes back to pet mode after 1 minute without a game.
- Bluetooth starts before the screen (more memory free for Bluetooth). Serial Monitor shows every command received and every connect/disconnect.

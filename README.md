# EMOBOX – firmware 2.0 + phone app 2.0

```
EMOBOX/
├── EMOBOX_Firmware/      ← open EMOBOX_Firmware.ino in Arduino IDE
├── EMOBOX_DisplayTest/   ← quick display-only test sketch
├── emobox_app/           ← Flutter phone app (Android + iPhone)
└── .github/workflows/    ← GitHub builds: the app (.apk) and a real ESP32 compile check
```

Every push is compiled on GitHub: the firmware with the real Espressif compiler on
ESP32 core 3.3.13 **and** 4.0.0, the app with `flutter analyze` + a release build.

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

### Option A – easiest: let GitHub build the APK
1. In the repository open **Actions** → **Build EMOBOX APK** → **Run workflow** (it also runs by itself after every change).
2. After about 8 minutes open the finished run and download **EMOBOX-app** from Artifacts (a zip with `app-release.apk`).
3. Install it (see "Installing" below).

### One-time: the permanent signing key
The app is signed with a permanent EMOBOX key so every new version installs over the old one
and Android sees the same, trusted developer each time. **The key is never stored in this
repository** (it is public). It lives in two GitHub secrets:

1. Repository → **Settings** → **Secrets and variables** → **Actions** → **New repository secret**.
2. Name `EMOBOX_KEYSTORE_B64` – value: the whole text of `keystore_base64.txt`.
3. Name `EMOBOX_KEY_PASSWORD` – value: the password from `password.txt`.
4. Keep both files somewhere safe (not in the repo). If they are lost, future updates must be
   installed fresh.

Without the secrets the build still works but uses a temporary key (a warning shows in the build log).

### Installing
- Switching from an older EMOBOX build to the signed one: **uninstall the old app once** first (different key).
- Best: install from a PC with `adb install app-release.apk` (no Play Protect block, no "restricted setting").
- From WhatsApp / Files: Play Protect may block it because the app reads notifications. See Notes.

### Automatic updates (Android)
After you install EMOBOX once, new versions install **by themselves**:
- Every build on GitHub is published as a Release (`releases/latest`).
- The app checks every 6 hours (from its background service – the app does not need to be open),
  downloads a newer build and installs it. On Android 12+ no tap is needed.
- If you are using the app at that moment it waits and shows "Update ready – Install".
- One time: Settings → App updates → **Allow updates** (lets EMOBOX install its own updates).
- Needs the permanent signing key (the two secrets above): Android only accepts updates signed
  with the same key. Some phones (e.g. Xiaomi) may still ask "Update?" once per update.

Direct download of the newest version: `https://github.com/mechnerve/EMOBOX/releases/latest`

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

1. Switch the robot on. The blue LED blinks while it waits for the phone.
2. Open the app – it finds your robot and connects. Next time it reconnects by itself.
   If the robot goes out of reach, the app shows "Reconnecting…" and comes back on its own.

| Tab | What it does |
|---|---|
| **Home** | Live preview of the robot's face, mode (Pet / Clock / Dance / Sleep), quick moods, notification status |
| **Face** | 8 moods, eye colour (presets + colour slider), eye size, brightness, drag pad to make it look around – all live |
| **Move** | Hold an arrow to walk, let go to stop; tricks (swing, tiptoe, shake, dance); speed |
| **Play** | Rock-paper-scissors with a score, quick reactions |
| **Settings** | Name, sleep timer, lively eyes, move-by-itself, notifications, leg calibration (live, with Save/Undo), robot info, restart, forget, factory reset |

All robot settings are saved **on the robot** (written to flash 1.5 s after the last change).

Safety: while you hold an arrow the app repeats "keep walking" every 1.5 s. If the robot stops
hearing it (phone out of range, app closed) it stops by itself after 4 s.

**Notifications (Android) – work even when the app is closed:**
1. Connect to the robot once from the app (this saves which robot is yours).
2. Settings → **Phone notifications** → follow the 3 steps (allow access, turn on, background).
3. Tick the apps you want and tap **Send a test notification**.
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

Every message is one JSON object, up to about 240 bytes. Commands with an `"id"` get a receipt
`{"t":"ack","id":..}`. From firmware 2.6.3 the robot asks the phone for big packets itself, and
a message longer than one packet comes in pieces: `0x02` + part … `0x03` + last part (a packet
starting with `{` is a whole message). `{"c":"ping","id":N}` checks the link without waking the robot.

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
{"c":"ota_begin","size":N,"crc":CRC32}       start a firmware update (then data on characteristic ...0004)
{"c":"ota_status"} / {"c":"ota_end"} / {"c":"ota_abort"}
{"c":"rps","v":"rock"}                       rock paper scissors (hand icons on screen)
{"c":"clock","style":1,"h24":false,"sec":true,"date":true,"col":"#FFD23F","show":true}
                                             clock: style 0 digital, 1 classic, 2 minimal, 3 ring; col "" = eye colour
{"c":"set","name":"EMOBOX","sleep":10,"idle":true,"auto":false,"notif":true,"nsec":8,"speed":2}
{"c":"trim","i":0,"v":5}  /  {"c":"trim","i":-1,"save":true}
{"c":"restart"}   {"c":"factory"}
```

**Robot → phone**
```
{"t":"state","bat":87,"mv":4012,"mode":"pet","mood":"happy","move":"none","fw":"1.0.0"}   every 5 s
{"t":"cfg","name":"EMOBOX","col":"#33E0FF","size":100,...,"trim":[0,0,0,0]}             after every change
{"t":"ota","s":"ready|done|error","ok":N,"msg":".."}                                   firmware update progress
{"t":"clk","style":1,"h24":false,"sec":true,"date":true,"col":""}                         clock options (on connect / after change)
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

## Firmware 2.6.3 / app 2.5.1 – Bluetooth and notification fixes
- **Fixed "The robot is not confirming commands. Move closer" with the phone right beside the
  robot.** On some phones the link stayed at the smallest Bluetooth packet (20 bytes). Every
  receipt for command number 100 and up is longer than that and arrived cut off, so the app
  wrongly thought the robot was out of range; the robot's settings and status were cut off too.
  The robot now asks for big packets itself and splits long messages; the app joins them.
- The robot's command queue holds 20 instead of 8, so a fast slider plus a notification never
  loses a command. Printing to the USB serial port can no longer stall it.
- App: the warning only appears after two receipts in a row go missing, the app asks for big
  packets again if the first try failed, and a link that stops answering is reopened by itself.
- Notifications (Android): the background link waits for the robot in the background and
  connects as soon as it is in range (no more one-minute waits), drops notifications older
  than 2 minutes instead of showing them late, reopens a stuck link, uses the newest line of
  chat apps' message threads, and restarts the notification listener if Android stopped it.

## Version 2.0 – what changed
**Firmware 2.0**
- Smoother face: only the band of rows around the eyes is sent to the screen each frame (about
  2.4x faster), eased blinks, mood changes hidden behind a blink, springy eye movement. Clock,
  notification and game screens are drawn once and only redrawn when they change.
- Bluetooth: every command gets a receipt (`{"t":"ack","id":..}`), advertising restarts itself if
  it ever stops, state updates are batched.
- Walking: every servo is speed-limited (no jerks), moves fade in and out, calibration glides,
  legs glide back to standing; hold-to-walk with automatic safety stop.
- Settings are written to flash shortly after the last change instead of on every slider step.

**App 2.0**
- New dark design with the robot's glowing face as a live preview; new tabs and layout.
- Auto-reconnect, command receipts with a clear warning if the robot stops answering, smooth sliders.
- Privacy explanation before asking for notification access; permanent signing key; app icon.

## Firmware 1.1.0 – what changed
- **Fixed the robot looking frozen and ignoring the app.** With no battery reading on GPIO 3 (USB power, or the divider not soldered), the robot thought its battery was empty. It put itself to sleep right after every command. Now a battery only counts when the readings are steady and in the normal Li-ion range. An empty battery puts the robot to sleep only once; if you wake it from the app, it stays awake.
- No battery fitted → the app shows no battery level. Set `BATTERY_SENSE 0` in config.h to switch battery reading off completely.
- Livelier eyes: gentle breathing, small eye movements, occasional double blinks.
- After rock-paper-scissors, the robot goes back to pet mode after 1 minute without a game.
- Bluetooth starts before the screen (more memory free for Bluetooth). Serial Monitor shows every command received and every connect/disconnect.


## Updating the robot from the app (firmware 2.2+)

Settings > **Robot software** shows the robot's version and the newest one on GitHub
(release `fw-<version>-build-<N>`, built by the "Build EMOBOX firmware" workflow).
Tap **Update robot**: the app downloads the file, checks it (size, SHA-256, ESP32-C3,
EMOBOX version marker), sends it over Bluetooth in 4 KB steps with resend on loss,
and the robot checks a CRC-32 plus the image's own SHA-256 before switching.
The new firmware must run 10 s with Bluetooth working, otherwise the robot goes
back to the previous one by itself.

**One time only:** a robot running 2.1 or older must get 2.2 by USB first, flashed with
Arduino IDE > Tools > Partition Scheme > *Default 4MB with spiffs (1.2MB APP/1.5MB SPIFFS)*
(the default). Schemes marked "No OTA" have no room for updates.

## App signing (required for automatic app updates)

Android only installs an update that is signed with the **same key** as the app on the
phone. The GitHub build signs with the permanent EMOBOX key from two repository secrets
and **refuses to publish** any APK that does not carry it (certificate SHA-256
`12:00:C8:2C:E2:4A:DE:CF:C3:86:98:3D:ED:CC:27:AB:E7:E9:19:40:8B:42:7E:06:2D:ED:07:5D:75:94:6B:C1`).

GitHub > Settings > Secrets and variables > Actions > New repository secret:

| Name | Value |
|---|---|
| `EMOBOX_KEYSTORE_B64` | contents of `keystore_base64.txt` |
| `EMOBOX_KEY_PASSWORD` | contents of `password.txt` |

Keep `emobox-release.jks` and its password safe and private: never commit them.

## Start-up logo

At power-on the robot plays the MechNerve Solutions sequence (~4 s, `EMOBOX_Firmware/splash.h`),
generated from `assets/mechnerve_logo.png` by `python3 tools/make_splash.py`.
It can be switched off in the app: Settings > Start-up logo.

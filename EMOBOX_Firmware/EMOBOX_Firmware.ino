// ============================================================================
//  EMOBOX firmware  v2.0.0
//  ESP32-C3 Super Mini + 1.28" GC9A01 round display + 4 x MG90S + 18650
//
//  Arduino IDE setup (see README):
//    Board package : "esp32" by Espressif (3.x)
//    Board         : "ESP32C3 Dev Module"
//    USB CDC On Boot: Enabled          (so Serial Monitor works over USB-C)
//    Libraries     : NimBLE-Arduino (2.x), GFX Library for Arduino (Arduino_GFX),
//                    ESP32Servo, ArduinoJson (7.x)
// ============================================================================
#include <Arduino.h>
#include <ArduinoJson.h>
#include <Arduino_GFX_Library.h>
#include <time.h>
#include <esp_random.h>
#include <esp_system.h>
#include "config.h"
#include "settings.h"
#include "motion.h"
#include "eyes.h"
#include "ble_link.h"
#include "ota.h"
#include "splash.h"

// ---------------- hardware objects ------------------------------------------
Arduino_DataBus* bus = new Arduino_ESP32SPI(PIN_TFT_DC, PIN_TFT_CS, PIN_TFT_SCK, PIN_TFT_MOSI, GFX_NOT_DEFINED);
Arduino_GFX*     panel = new Arduino_GC9A01(bus, PIN_TFT_RST, DISPLAY_ROTATION, true /*IPS*/);
// 8-bit screen buffer: 57.6 KB instead of 115 KB, so it fits next to Bluetooth
Arduino_Canvas_Indexed* canvas = new Arduino_Canvas_Indexed(SCREEN_W, SCREEN_H, panel);
Arduino_GFX*     gfx = nullptr;           // what the face is drawn on (buffer, or the panel itself)
bool             screenBuffered = false;

Settings      S;
SettingsStore store;
Motion        motion;
Eyes          eyes;
Link          ble;           // not called 'link': that name is taken by the C library
Ota           ota;           // firmware update from the app

// ---------------- clock background picture (sent from the app) --------------
// 240 x 240 RGB565, stored in the flash file system. The clock is drawn over it.
static const char*    BG_PATH  = "/clockbg.bin";
static const char*    BG_TMP   = "/clockbg.tmp";
static const uint32_t BG_BYTES = 240UL * 240UL * 2UL;
bool fsOk = false;                    // flash file system mounted
bool bgReady() { return fsOk && S.clkBg && LittleFS.exists(BG_PATH); }

// ---------------- safe updates: keep the new firmware only if it works -------------
// The bootloader keeps a just-updated firmware "on trial". We confirm it after it
// has run 10 s with Bluetooth up; if it crashes or resets before that, the robot
// goes back to the previous firmware by itself.
extern "C" bool verifyRollbackLater() { return true; }   // we confirm it ourselves
RTC_NOINIT_ATTR static uint32_t rtcMagic;
RTC_NOINIT_ATTR static uint32_t rtcCrashes;
bool     bootConfirmed = false;
uint32_t restartAt = 0;          // restart after a finished update
uint32_t otaScreenUntil = 0;     // keep the "updated / failed" screen up a moment
bool     bleStarted = false;

static bool otaFresh() {         // set when an update was just installed
  Preferences p; if (!p.begin("emobox", true)) return false;
  bool f = p.getBool("otanew", false); p.end(); return f;
}
static void setOtaFresh(bool on) {
  Preferences p; if (!p.begin("emobox", false)) return;
  if (on) p.putBool("otanew", true); else p.remove("otanew");
  p.end();
}

// Backup for phones' updates if the bootloader can't roll back by itself:
// three crashes in a row right after an update -> start the previous firmware.
void bootGuard() {
  esp_reset_reason_t r = esp_reset_reason();
  if (rtcMagic != 0x454D4F42u || r == ESP_RST_POWERON) { rtcMagic = 0x454D4F42u; rtcCrashes = 0; }
  bool crash = r == ESP_RST_PANIC || r == ESP_RST_INT_WDT || r == ESP_RST_TASK_WDT || r == ESP_RST_WDT;
  rtcCrashes = crash ? rtcCrashes + 1 : 0;
  if (rtcCrashes >= 3 && otaFresh()) {
    const esp_partition_t* other = esp_ota_get_next_update_partition(nullptr);
    esp_app_desc_t desc;
    if (other && esp_ota_get_partition_description(other, &desc) == ESP_OK) {
      Serial.println("[update] new firmware keeps crashing - going back to the previous one");
      rtcCrashes = 0; setOtaFresh(false);
      if (esp_ota_set_boot_partition(other) == ESP_OK) { delay(100); esp_restart(); }
    }
  }
}

// called from loop: once the new firmware has run 10 s with Bluetooth working
void confirmBoot() {
  if (bootConfirmed || millis() < 10000 || !bleStarted) return;
  bootConfirmed = true; rtcCrashes = 0;
  const esp_partition_t* run = esp_ota_get_running_partition();
  esp_ota_img_states_t st;
  if (run && esp_ota_get_state_partition(run, &st) == ESP_OK && st == ESP_OTA_IMG_PENDING_VERIFY) {
    esp_ota_mark_app_valid_cancel_rollback();
    Serial.println("[update] new firmware confirmed");
  }
  if (otaFresh()) setOtaFresh(false);
}

void otaPacket(const uint8_t* d, size_t n) { ota.onPacket(d, n); }   // Bluetooth task

// ---------------- modes -----------------------------------------------------
enum Mode : uint8_t { MODE_PET, MODE_CLOCK, MODE_SLEEP, MODE_DANCE, MODE_PLAY };
static const char* const MODE_NAMES[] = {"pet", "clock", "sleep", "dance", "play"};
Mode mode = MODE_PET, modeBeforeSleep = MODE_PET;

uint32_t lastActivity = 0, lastFrame = 0, lastStateSent = 0, nextAutoMove = 0, lastGame = 0, lastTick = 0;
uint32_t saveDue = 0;          // settings are written to flash shortly after the last change
bool     stateDirty = false;   // send a state update soon (batched, max ~8 per second)
uint32_t notifSeq = 0;         // changes whenever a new notification arrives
uint16_t frames = 0;           // for the frames-per-second figure in Serial Monitor
uint32_t holdUntil = 0;        // "hold to walk": stops by itself if the app stops repeating
// forward declarations (Arduino IDE would add most of these, but default arguments need them)
void setMode(Mode m);
void sendState();
void sendConfig();
void sendClock();
void sendLegs();
void sendEvent(const char* name, const char* a = nullptr, const char* av = nullptr,
               const char* b = nullptr, const char* bv = nullptr);
void scheduleAutoMove();

// notification shown on screen
char     nApp[24] = "", nTitle[40] = "", nMsg[120] = "";
char     nIcon = '!';
uint32_t notifUntil = 0;

// rock-paper-scissors result shown on screen
char     rpsBot[12] = "", rpsYou[12] = "", rpsRes[8] = "";
bool     redrawAll = false;   // a setting changed: redraw the current still screen
uint32_t rpsUntil = 0, rpsStart = 0;

// time from the phone
bool     timeSynced = false;
int64_t  epochAtSync = 0;
uint32_t millisAtSync = 0;

// ---------------- helpers ---------------------------------------------------
void touch() {                       // any activity resets the sleep timer
  lastActivity = millis();
  if (mode == MODE_SLEEP) {
    // wake up into the mode it was in (games and dances don't resume)
    Mode back = (modeBeforeSleep == MODE_CLOCK) ? MODE_CLOCK : MODE_PET;
    setMode(back);
  }
}

void applyLook() {
  eyes.setColor(S.eyeColor);
  eyes.setSize(S.eyeSize);
  eyes.setBrightness(S.bright);
  eyes.setIdle(S.idleAnim);
}

void setMode(Mode m) {
  if (m == MODE_SLEEP && mode != MODE_SLEEP) { modeBeforeSleep = mode; motion.stop(); }
  if (m == MODE_DANCE && !S.legsOk) {            // dancing waits for the leg check
    ble.send("{\"t\":\"ev\",\"e\":\"legcheck\"}");
    setMode(MODE_PET);
    eyes.setMood(M_SURPRISED, 1200);
    return;
  }
  mode = m;
  if (m == MODE_DANCE) { eyes.setMood(M_EXCITED); motion.dance(S.walkSpeed); }
  if (m == MODE_PET)   { eyes.setMood(M_NEUTRAL); scheduleAutoMove(); }
  if (m == MODE_PLAY)  { eyes.setMood(M_HAPPY, 1500); lastGame = millis(); }
  sendState();
}

void scheduleAutoMove() { nextAutoMove = millis() + random(45000, 120000); }

void colorToHex(uint32_t c, char* out) { snprintf(out, 8, "#%06lX", (unsigned long)(c & 0xFFFFFF)); }
uint32_t hexToColor(const char* s) { if (*s == '#') s++; return strtoul(s, nullptr, 16) & 0xFFFFFF; }

// ---------------- messages to the phone -------------------------------------
void sendState() {
  if (!ble.connected()) return;
  JsonDocument d;
  d["t"] = "state";
  d["bat"] = -1;                              // battery monitoring not fitted yet
  d["mode"] = MODE_NAMES[mode];
  d["mood"] = MOOD_NAMES[eyes.mood()];
  d["move"] = motion.walking();
  d["up"] = millis() / 1000;
  d["fw"] = FW_VERSION;
  char buf[Link::MAX_MSG];
  serializeJson(d, buf, sizeof(buf));
  ble.send(buf);
  lastStateSent = millis();
}

void sendConfig() {
  if (!ble.connected()) return;
  JsonDocument d;
  char col[8]; colorToHex(S.eyeColor, col);
  d["t"] = "cfg";
  d["name"] = S.name;
  d["col"] = col;
  d["size"] = S.eyeSize;
  d["bright"] = S.bright;
  d["sleep"] = S.sleepMin;
  d["idle"] = S.idleAnim;
  d["boot"] = S.bootLogo;
  d["auto"] = S.autoMove;
  d["notif"] = S.notifOn;
  d["nsec"] = S.notifSec;
  d["speed"] = S.walkSpeed;
  d["ota"] = Ota::slotSize();          // 0 = can't update over Bluetooth (USB once)
  JsonArray tr = d["trim"].to<JsonArray>();
  for (int i = 0; i < 4; i++) tr.add(S.trim[i]);
  char buf[Link::MAX_MSG];
  serializeJson(d, buf, sizeof(buf));
  ble.send(buf);
}

// clock options go in their own message (the config one is close to the size limit)
// leg check state: which servos are reversed, whether the check passed, what is being tested
void sendLegs() {
  if (!ble.connected()) return;
  char buf[96];
  snprintf(buf, sizeof buf, "{\"t\":\"legs\",\"rev\":[%d,%d,%d,%d],\"ok\":%s,\"test\":%d}",
           S.servoRev & 1, (S.servoRev >> 1) & 1, (S.servoRev >> 2) & 1, (S.servoRev >> 3) & 1,
           S.legsOk ? "true" : "false", motion.testing());
  ble.send(buf);
}

void sendClock() {
  if (!ble.connected()) return;
  JsonDocument d;
  char col[8]; colorToHex(S.clkCol, col);
  d["t"] = "clk";
  d["style"] = S.clkStyle;
  d["h24"] = S.clk24;
  d["sec"] = S.clkSec;
  d["date"] = S.clkDate;
  d["col"] = S.clkCol ? col : "";
  d["bg"] = bgReady();                 // a picture is behind the clock
  d["bgok"] = fsOk;                    // this robot can store a picture
  char buf[Link::MAX_MSG];
  serializeJson(d, buf, sizeof(buf));
  ble.send(buf);
}

// firmware update progress / result to the phone
void sendOta(const char* s, const char* msg = nullptr) {
  if (!ble.connected()) return;
  JsonDocument d;
  d["t"] = "ota";
  if (s) d["s"] = s;
  d["ok"] = ota.written();
  d["size"] = ota.total();
  if (!s && ota.lastGap() >= 0) d["gap"] = ota.lastGap();   // "resend from ok": packet at 'gap' was out of order
  if (msg) d["msg"] = msg;
  char buf[Link::MAX_MSG];
  serializeJson(d, buf, sizeof(buf));
  ble.send(buf);
}

void sendEvent(const char* name, const char* a, const char* av, const char* b, const char* bv) {
  if (!ble.connected()) return;
  JsonDocument d;
  d["t"] = "ev"; d["e"] = name;
  if (a) d[a] = av;
  if (b) d[b] = bv;
  char buf[Link::MAX_MSG];
  serializeJson(d, buf, sizeof(buf));
  ble.send(buf);
}

// ---------------- commands from the phone -----------------------------------
// Every command is one JSON object with "c" = command name. See README for the list.
void handleCommand(const char* msg) {
  JsonDocument d;
  if (deserializeJson(d, msg)) { Serial.printf("[cmd] bad json: %s\n", msg); return; }
  const char* c = d["c"] | "";
  if (strncmp(c, "ota_", 4) != 0 && strcmp(c, "look") && strcmp(c, "ping")) Serial.printf("[cmd] %s\n", msg);
  bool ping = !strcmp(c, "ping");           // app's link check: confirm, but don't count as activity
  if (!ping) touch();
  bool saveCfg = false;
  // receipt so the app knows the command arrived
  if (!d["id"].isNull() && ble.connected()) {
    char ack[40]; snprintf(ack, sizeof(ack), "{\"t\":\"ack\",\"id\":%lu}", (unsigned long)d["id"].as<uint32_t>());
    ble.send(ack);
  }
  if (ping) return;
  // ---- firmware update ----
  if (!strcmp(c, "ota_begin")) {
    uint32_t size = d["size"] | 0u, crc = d["crc"] | 0u;
    Serial.printf("[update] starting: %u bytes\n", (unsigned)size);
    motion.stop(); holdUntil = 0; notifUntil = 0; rpsUntil = 0;
    if (ota.begin(size, crc)) sendOta("ready");
    else { Serial.printf("[update] can't start: %s\n", ota.error()); sendOta("error", ota.error()); otaScreenUntil = millis() + 6000; }
    return;
  }
  if (!strcmp(c, "ota_status")) {
    if (ota.active()) ota.requestAck();
    else sendOta(ota.state() == Ota::DONE ? "done" : ota.state() == Ota::FAILED ? "error" : "idle",
                 ota.state() == Ota::FAILED ? ota.error() : nullptr);
    return;
  }
  // ---- clock background picture: same transfer as a firmware update, into a file
  if (!strcmp(c, "bg_begin")) {
    uint32_t size = d["size"] | 0u, crc = d["crc"] | 0u;
    holdUntil = 0; motion.stop();
    if (!fsOk) sendOta("error", "no storage space: flash once with Partition Scheme 'Default 4MB with spiffs'");
    else if (size != BG_BYTES) sendOta("error", "picture must be 240 x 240");
    else if (ota.beginFile(BG_TMP, BG_PATH, size, crc)) sendOta("ready");
    else sendOta("error", ota.error());
    return;
  }
  if (!strcmp(c, "bg_end")) {
    if (ota.kind() == Ota::FILE_DATA && ota.finish()) {
      Serial.println("[clock] new background picture saved");
      S.clkBg = true; saveDue = millis() + 300;
      sendOta("done");
      setMode(MODE_CLOCK); redrawAll = true; sendClock();
    } else {
      sendOta("error", ota.error()); otaScreenUntil = millis() + 4000;
    }
    return;
  }
  if (!strcmp(c, "bg_clear")) {
    if (fsOk) LittleFS.remove(BG_PATH);
    S.clkBg = false; saveDue = millis() + 300;
    redrawAll = true; sendClock();
    return;
  }
  if (!strcmp(c, "ota_end")) {
    if (ota.kind() != Ota::FIRMWARE) { sendOta("error", "no firmware update running"); return; }
    if (ota.finish()) {
      Serial.println("[update] done - restarting into the new firmware");
      setOtaFresh(true);
      sendOta("done");
      restartAt = millis() + 1500;
    } else {
      Serial.printf("[update] failed: %s\n", ota.error());
      sendOta("error", ota.error());
      otaScreenUntil = millis() + 6000;
    }
    return;
  }
  if (!strcmp(c, "ota_abort")) {
    if (ota.active()) { ota.abort("cancelled in the app"); otaScreenUntil = millis() + 3000; }
    sendOta("error", "cancelled");
    return;
  }
  if (ota.active() || restartAt) {               // nothing else while updating
    if (!strcmp(c, "get")) { sendConfig(); sendState(); }
    return;
  }

  if (!strcmp(c, "get")) { sendConfig(); sendClock(); sendState(); sendLegs(); }

  else if (!strcmp(c, "mood")) {
    eyes.setMood(moodFromName(d["v"] | "neutral"), d["ms"] | 0);
  }
  else if (!strcmp(c, "look")) { eyes.lookAt(d["x"] | 0.0f, d["y"] | 0.0f); }

  else if (!strcmp(c, "eyes")) {
    if (d["col"].is<const char*>()) S.eyeColor = hexToColor(d["col"]);
    if (d["size"].is<int>())   S.eyeSize = constrain((int)d["size"], 60, 130);
    if (d["bright"].is<int>()) S.bright = constrain((int)d["bright"], 10, 100);
    applyLook(); saveCfg = true; redrawAll = true;
  }

  else if (!strcmp(c, "mode")) {
    const char* v = d["v"] | "pet";
    for (int i = 0; i < 5; i++) if (!strcmp(v, MODE_NAMES[i])) setMode((Mode)i);
  }

  else if (!strcmp(c, "move")) {
    const char* v = d["v"] | "stop";
    int n = d["n"] | 4;
    bool hold = d["hold"] | false;
    Gait g = !strcmp(v, "fwd") ? G_WALK_F : !strcmp(v, "back") ? G_WALK_B :
             !strcmp(v, "left") ? G_TURN_L : !strcmp(v, "right") ? G_TURN_R : G_NONE;
    bool big = g != G_NONE || !strcmp(v, "dance") || !strcmp(v, "sway") || !strcmp(v, "twist") || !strcmp(v, "rock");
    if (big && !S.legsOk) {
      // Walking and dancing wait for the leg check: with a servo turning the
      // wrong way the robot walks in circles and the dance tips it over.
      motion.stop();
      eyes.setMood(M_SURPRISED, 1200);
      ble.send("{\"t\":\"ev\",\"e\":\"legcheck\"}");
    }
    else if (g != G_NONE && hold) {
      // finger still on the button: keep going (a repeat does not restart the step)
      holdUntil = millis() + 4000;
      if (motion.gait() != g) motion.start(g, n, S.walkSpeed);
    }
    else if (g != G_NONE)          { holdUntil = 0; motion.start(g, n, S.walkSpeed); }
    else if (!strcmp(v, "swing"))  motion.start(G_SWING, n, S.walkSpeed);
    else if (!strcmp(v, "sway"))   motion.start(G_SWAY, n, S.walkSpeed);
    else if (!strcmp(v, "twist"))  motion.start(G_TWIST, n, S.walkSpeed);
    else if (!strcmp(v, "rock"))   motion.start(G_ROCK, n, S.walkSpeed);
    else if (!strcmp(v, "tiptoe")) motion.start(G_TIPTOE, n, S.walkSpeed);
    else if (!strcmp(v, "shake"))  motion.start(G_SHAKE, n, S.walkSpeed);
    else if (!strcmp(v, "dance"))  { eyes.setMood(M_EXCITED, 27000); motion.dance(S.walkSpeed); }   // whole dance
    else                           { holdUntil = 0; motion.stop(); }
  }

  else if (!strcmp(c, "time")) {
    epochAtSync = (int64_t)d["t"].as<uint32_t>();      // seconds since 1970 (UTC)
    if (d["tz"].is<int>()) { S.tzMin = d["tz"]; saveCfg = true; }
    millisAtSync = millis();
    timeSynced = epochAtSync > 1600000000LL;
    redrawAll = true;
  }

  else if (!strcmp(c, "notify")) {
    if (S.notifOn) {
      notifSeq++;
      strlcpy(nApp, d["app"] | "", sizeof(nApp));
      strlcpy(nTitle, d["title"] | "", sizeof(nTitle));
      strlcpy(nMsg, d["msg"] | "", sizeof(nMsg));
      const char* ic = d["icon"] | "";
      nIcon = ic[0] ? ic[0] : (nApp[0] ? toupper(nApp[0]) : '!');
      notifUntil = millis() + S.notifSec * 1000UL;
      eyes.setMood(M_SURPRISED, 700);
      if (mode == MODE_PET && !motion.busy()) motion.start(G_SHAKE, 1, 2);   // little "oh!" wiggle
    }
  }

  else if (!strcmp(c, "rps")) {                   // rock-paper-scissors
    static const char* picks[] = {"rock", "paper", "scissors"};
    const char* you = d["v"] | "rock";
    int y = 0; for (int i = 0; i < 3; i++) if (!strcmp(you, picks[i])) y = i;
    int b = random(3);
    const char* res = (y == b) ? "draw" : ((y - b + 3) % 3 == 1) ? "win" : "lose";
    strlcpy(rpsBot, picks[b], sizeof(rpsBot));
    strlcpy(rpsYou, picks[y], sizeof(rpsYou));
    strlcpy(rpsRes, res, sizeof(rpsRes));
    rpsStart = millis();
    rpsUntil = rpsStart + Eyes::RPS_LENGTH;         // pump x3, flip reveal, react (animated throughout)
    if (!motion.busy()) motion.start(G_PUMP, 3, 2); // body bobs with the three beats
    lastGame = millis();
    eyes.setMood(!strcmp(res, "lose") ? M_HAPPY : !strcmp(res, "win") ? M_SAD : M_SURPRISED, 7000);
    if (mode != MODE_PLAY) setMode(MODE_PLAY);
    sendEvent("rps", "bot", rpsBot, "res", rpsRes);
  }

  else if (!strcmp(c, "set")) {
    if (d["name"].is<const char*>()) { strlcpy(S.name, d["name"], sizeof(S.name)); }
    if (d["sleep"].is<int>())  S.sleepMin = constrain((int)d["sleep"], 0, 120);
    if (d["idle"].is<bool>())  S.idleAnim = d["idle"];
    if (d["boot"].is<bool>())  S.bootLogo = d["boot"];
    if (d["auto"].is<bool>())  { S.autoMove = d["auto"]; scheduleAutoMove(); }
    if (d["notif"].is<bool>()) S.notifOn = d["notif"];
    if (d["nsec"].is<int>())   S.notifSec = constrain((int)d["nsec"], 3, 30);
    if (d["speed"].is<int>())  S.walkSpeed = constrain((int)d["speed"], 1, 3);
    applyLook(); saveCfg = true;
  }

  else if (!strcmp(c, "clock")) {                  // clock screen options
    if (d["style"].is<int>()) S.clkStyle = constrain((int)d["style"], 0, Eyes::CLOCK_STYLES - 1);
    if (d["h24"].is<bool>())  S.clk24 = d["h24"];
    if (d["sec"].is<bool>())  S.clkSec = d["sec"];
    if (d["date"].is<bool>()) S.clkDate = d["date"];
    if (d["col"].is<const char*>()) {
      const char* h = d["col"];
      S.clkCol = (h[0] == '#' && strlen(h) == 7) ? (uint32_t)strtoul(h + 1, nullptr, 16) : 0;
    }
    if (d["show"] | false) setMode(MODE_CLOCK);     // jump to the clock to see the change
    redrawAll = true; saveCfg = true;
    sendClock();
  }

  else if (!strcmp(c, "trim")) {                   // live servo calibration
    int i = d["i"] | -1, v = d["v"] | 0;
    if (i >= 0 && i < 4) { S.trim[i] = constrain(v, -30, 30); motion.setTrim(i, S.trim[i]); }
    if (d["save"] | false) { saveCfg = true; motion.stop(); }
  }

  // ---- leg check (app: Settings > Leg check) ----
  else if (!strcmp(c, "legtest")) {                 // i 0..5 = joint test, 6 = two test steps forward
    int i = d["i"] | -1;
    if (mode != MODE_PET) setMode(MODE_PET);
    if (i >= 0 && i <= 5) motion.testJoint(i, d["deg"] | 20);
    else if (i == 6) motion.start(G_WALK_F, 2, 1);
    else motion.home(true);
    sendLegs();
  }
  else if (!strcmp(c, "servodir")) {                // a servo turns the other way round
    int i = d["i"] | -1;
    if (i >= 0 && i < 4) {
      bool rev = d["rev"] | false;
      S.servoRev = rev ? (S.servoRev | (1 << i)) : (S.servoRev & ~(1 << i));
      motion.setDir(i, rev);
      motion.home(true);
      saveDue = millis() + 500;
    }
    sendLegs();
  }
  else if (!strcmp(c, "legok")) {                   // check passed (or reset)
    S.legsOk = d["v"] | false;
    saveDue = millis() + 500;
    sendLegs();
  }

  else if (!strcmp(c, "restart")) { if (saveDue) store.save(S); delay(300); ESP.restart(); }
  else if (!strcmp(c, "factory")) { saveDue = 0; store.factoryReset(); delay(300); ESP.restart(); }

  if (saveCfg) { saveDue = millis() + 1500; sendConfig(); }   // flash write batched (sliders send many)
  stateDirty = true;

}

// ---------------- behaviour while idle (pet mode) ---------------------------
void petBehaviour() {               // called once per second
  uint32_t now = millis();
  if (S.idleAnim && random(25) == 0 && eyes.mood() == M_NEUTRAL) {   // a little mood about every 25 s
    static const Mood m[] = {M_HAPPY, M_SURPRISED, M_LOVE, M_HAPPY};
    eyes.setMood(m[random(4)], 1800);
  }
  if (S.autoMove && !motion.busy() && now > nextAutoMove) {
    static const Gait g[] = {G_SWING, G_TIPTOE, G_SHAKE};
    motion.start(g[random(3)], 2, 2);
    scheduleAutoMove();
  }
}

void checkSleep() {
  uint32_t now = millis();
  if (mode != MODE_SLEEP && S.sleepMin > 0 && !motion.busy() &&
      now - lastActivity > S.sleepMin * 60000UL) {
    setMode(MODE_SLEEP);
  }
}

// ---------------- drawing ---------------------------------------------------
// Only what changed is sent to the screen: the face sends just the band of rows
// around the eyes, and still screens (clock, notification, game) are drawn once
// and then only when their content changes.
enum Screen : uint8_t { SCR_NONE, SCR_FACE, SCR_NOTIF, SCR_RPS, SCR_SLEEP, SCR_CLOCK, SCR_OTA, SCR_LEGS };
Screen   lastScreen = SCR_NONE;
uint32_t lastKey = 0;
int      prevTop = 0, prevBottom = SCREEN_H - 1;

// Sends the clock with the user's picture behind it: every pixel the clock left
// black shows the picture instead. The picture is read from flash 8 rows at a time.
bool flushClockOverPicture() {
  File f = LittleFS.open(BG_PATH, "r");
  if (!f) return false;
  if (f.size() != BG_BYTES) { f.close(); return false; }
  static uint16_t rows[SCREEN_W * 8];
  const uint8_t* fb = canvas->getFramebuffer();
  const uint16_t* pal = canvas->getColorIndex();
  for (int y = 0; y < SCREEN_H; y += 8) {
    const size_t want = sizeof(rows);
    if (f.read((uint8_t*)rows, want) != want) { f.close(); return false; }
    const uint8_t* src = fb + (size_t)y * SCREEN_W;
    for (int i = 0; i < SCREEN_W * 8; i++) { uint16_t c = pal[src[i]]; if (c) rows[i] = c; }
    panel->draw16bitRGBBitmap(0, y, rows, SCREEN_W, 8);
  }
  f.close();
  return true;
}

void flushRows(int y0, int y1) {
  if (!screenBuffered) return;
  y0 = constrain(y0, 0, SCREEN_H - 1); y1 = constrain(y1, y0, SCREEN_H - 1);
  panel->drawIndexedBitmap(0, y0, canvas->getFramebuffer() + (size_t)y0 * SCREEN_W,
                           canvas->getColorIndex(), SCREEN_W, y1 - y0 + 1);
}

// returns false if nothing needed redrawing
bool drawFrame() {
  uint32_t now = millis();
  Screen scr; uint32_t key = 0;
  if (ota.active() || restartAt || (otaScreenUntil && now < otaScreenUntil)) {
    scr = SCR_OTA; key = ota.percent() + 1000u * (uint32_t)ota.state() + (restartAt ? 7000u : 0u);
  }
  else if (motion.testing() >= 0)          { scr = SCR_LEGS; key = now / 40; }      // leg check
  else if (notifUntil && now < notifUntil) { scr = SCR_NOTIF; key = notifSeq; }
  else if (rpsUntil && now < rpsUntil)     { scr = SCR_RPS;                     // animated, ~25 fps
    key = (now - rpsStart) / 40; }
  else if (mode == MODE_SLEEP)             { scr = SCR_SLEEP; key = now / 80; }      // ~12 fps is plenty
  else if (mode == MODE_CLOCK)             { scr = SCR_CLOCK; key = timeSynced ? (millis() - millisAtSync) / (S.clkSec ? 1000 : 10000) : 0; }
  else                                     { scr = SCR_FACE; }
  bool changed = scr != lastScreen || redrawAll;
  redrawAll = false;
  if (scr != SCR_FACE && !changed && key == lastKey) return false;
  lastKey = key;

  if (scr == SCR_OTA) {
    int phase = restartAt || ota.state() == Ota::DONE ? 1 : ota.state() == Ota::FAILED ? 2 : 0;
    eyes.drawOta(ota.percent(), phase, phase == 2 ? ota.error() : "", ota.kind() == Ota::FILE_DATA);
  }
  else if (scr == SCR_NOTIF) { eyes.drawNotification(nApp, nTitle, nMsg, nIcon); }
  else if (scr == SCR_RPS) { eyes.drawRps(rpsBot, rpsRes, now - rpsStart); }
  else if (scr == SCR_SLEEP) { eyes.drawSleep(); }
  else if (scr == SCR_LEGS) {
    int j = motion.testing();
    eyes.drawLegTest(j, motion.angle(j < 4 ? j : (j == 4 ? 0 : 2)));
  }
  else if (scr == SCR_CLOCK) {
    int hh = 0, mm = 0, ss = 0; char date[24] = "";
    if (timeSynced) {
      time_t t = (time_t)(epochAtSync + (millis() - millisAtSync) / 1000 + S.tzMin * 60);
      struct tm tmv; gmtime_r(&t, &tmv);
      hh = tmv.tm_hour; mm = tmv.tm_min; ss = tmv.tm_sec;
      static const char* days[] = {"SUN", "MON", "TUE", "WED", "THU", "FRI", "SAT"};
      static const char* mon[] = {"JAN", "FEB", "MAR", "APR", "MAY", "JUN", "JUL", "AUG", "SEP", "OCT", "NOV", "DEC"};
      snprintf(date, sizeof(date), "%s %d %s", days[tmv.tm_wday], tmv.tm_mday, mon[tmv.tm_mon]);
    }
    Eyes::ClockOpts o;
    o.style = S.clkStyle; o.h24 = S.clk24; o.sec = S.clkSec; o.date = S.clkDate; o.rgb = S.clkCol;
    eyes.drawClock(hh, mm, ss, date, timeSynced, o);
    if (screenBuffered && bgReady() && flushClockOverPicture()) { lastScreen = scr; return true; }
  }
  else {
    eyes.setDance(motion.danceBeat(), motion.lean());
    eyes.drawFace();
    int top = eyes.bandTop(), bottom = eyes.bandBottom();
    lastScreen = scr;
    if (changed) { flushRows(0, SCREEN_H - 1); }
    else { flushRows(min(top, prevTop), max(bottom, prevBottom)); }   // old + new eye area
    prevTop = top; prevBottom = bottom;
    return true;
  }
  lastScreen = scr;
  if (screenBuffered) canvas->flush();
  return true;
}

void updateLed() {
  uint32_t now = millis();
  bool on = ble.connected() ? true : ((now / 500) % 4 == 0);   // solid = connected, blink = waiting
  if (mode == MODE_SLEEP) on = (now / 1000) % 6 == 0;
#ifdef LED_IS_RGB
  static int8_t last = -1;                      // RGB LED: only send when it changes
  if ((int8_t)on != last) { last = on; rgbLedWrite(PIN_LED, 0, on ? 24 : 0, on ? 40 : 0); }
#else
  digitalWrite(PIN_LED, LED_ACTIVE_LOW ? !on : on);
#endif
}

// ---------------- setup / loop ----------------------------------------------
void setup() {
  Serial.begin(115200);
#if ARDUINO_USB_CDC_ON_BOOT && ARDUINO_USB_MODE
  // USB plugged into a computer with no Serial Monitor open: never wait for it
  // (printing used to stall the program long enough to miss Bluetooth commands)
  Serial.setTxTimeoutMs(0);
#endif
#ifndef LED_IS_RGB
  pinMode(PIN_LED, OUTPUT);
#endif
#ifdef PIN_TFT_BL
  pinMode(PIN_TFT_BL, OUTPUT); digitalWrite(PIN_TFT_BL, HIGH);   // display backlight on
#endif
#ifdef SERVO_PCA9685
  // rev D brain board: the PCA9685 also holds the screen reset, amp and camera lines
  Wire.begin(PIN_SDA, PIN_SCL, 400000);
  if (pca().begin(0x40, 50.0f)) {
    pca().digital(PCA_AMP_SD, false);              // speaker amp off until sound is used
    pca().digital(PCA_CAM_PWDN, true);             // camera powered down until used
    pca().digital(PCA_CAM_RST, true);
    pca().digital(PCA_LCD_RST, false); delay(20);  // screen reset pulse
    pca().digital(PCA_LCD_RST, true);  delay(120);
  } else {
    Serial.println("!! PCA9685 servo chip not found on I2C (0x40)");
  }
#endif
  randomSeed(esp_random());

  delay(800);                                   // time for Serial Monitor to attach
  Serial.printf("\nEMOBOX %s starting\n", FW_VERSION);
  Serial.println("EMOBOX-FW:" FW_VERSION);     // marker the app looks for in update files
  bootGuard();
  int rr = (int)esp_reset_reason();
  Serial.printf("[boot] reset reason %d%s\n", rr,
                rr == ESP_RST_BROWNOUT ? "  << POWER DIP: servos are pulling too much current from USB" :
                rr == ESP_RST_PANIC    ? "  << the program crashed last time" : "");
  store.load(S);

  // Bluetooth first: it needs a big block of memory, the screen buffer comes after
  fsOk = LittleFS.begin(true);                  // flash storage for the clock picture
  Serial.printf("[storage] %s\n", fsOk ? "ready" : "not available (partition scheme without spiffs)");
  bleStarted = ble.begin(S.name);
  if (!bleStarted) Serial.println("!! Bluetooth did not start - the phone will not find the robot");
  ble.setOtaSink(otaPacket);

  Serial.printf("[screen] starting (free %u bytes, largest block %u bytes)\n",
                (unsigned)ESP.getFreeHeap(), (unsigned)ESP.getMaxAllocHeap());
  bool panelOk = panel->begin(TFT_SPI_HZ);
  if (!panelOk) Serial.println("[screen] display did not start - check wiring");
  else if (S.bootLogo) {
    splash::play(panel, S.bright);              // MechNerve start-up sequence (~4 s)
    Serial.println("[screen] start-up logo shown");
  }
  if (canvas->begin(GFX_SKIP_OUTPUT_BEGIN)) {     // only reserves the buffer memory
    gfx = canvas; screenBuffered = true;
    Serial.println("[screen] OK");
  } else {
    // not enough memory for a buffer: draw straight on the screen (a bit of flicker,
    // but everything keeps working). Never stop the program here.
    gfx = panel; screenBuffered = false;
    Serial.println("[screen] no memory for a buffer - drawing directly (may flicker)");
  }
  gfx->fillScreen(0x0000);
  eyes.begin(gfx);
  applyLook();
  eyes.setMood(M_HAPPY, 2000);

#if ENABLE_SERVOS
  Serial.println("[servo] starting (one at a time)");
  for (int i = 0; i < 4; i++) motion.setDir(i, S.servoRev & (1 << i));
  motion.begin(S.trim);
#else
  Serial.println("[servo] disabled in config.h");
#endif

  lastActivity = millis();
  scheduleAutoMove();
  Serial.printf("EMOBOX ready as \"%s\" (free memory %u bytes)\n", S.name, (unsigned)ESP.getFreeHeap());
}

void loop() {
  char msg[Link::MAX_MSG];
  while (ble.poll(msg)) handleCommand(msg);

  // ---- firmware update in progress: only this, as fast as possible ----
  if (ota.active() || restartAt) {
    bool wasActive = ota.active();
    if (ota.service()) {
      if (ota.active()) sendOta(nullptr);                       // progress: next 4 KB please
      else { sendOta("error", ota.error()); otaScreenUntil = millis() + 6000; }
    } else if (wasActive && !ota.active()) { sendOta("error", ota.error()); otaScreenUntil = millis() + 6000; }
    if (ble.takeJustDisconnected() && ota.active() && ble.links() == 0) {
      ota.abort("phone disconnected"); otaScreenUntil = millis() + 6000;
    }
    ble.takeJustConnected();
    motion.update();                                           // lets the legs finish stopping
    if (restartAt && (int32_t)(millis() - restartAt) >= 0) { Serial.flush(); ESP.restart(); }
    uint32_t n2 = millis();
    if (n2 - lastFrame >= 250) { lastFrame = n2; drawFrame(); } // progress screen, 4x a second
    return;
  }
  confirmBoot();

  if (ble.takeJustConnected()) {
    Serial.printf("[BLE] phone connected (%u link%s)\n", ble.links(), ble.links() == 1 ? "" : "s");
    eyes.setMood(M_HAPPY, 1500);
    sendConfig(); sendClock(); sendState(); sendLegs();
  }
  if (ble.takeJustDisconnected()) Serial.printf("[BLE] phone disconnected (%u left)\n", ble.links());
  if (uint16_t m = ble.takeMtu()) Serial.printf("[BLE] packet size %u\n", m);
  if (uint32_t d = ble.takeDropped()) Serial.printf("[BLE] %lu commands dropped (queue full)\n", (unsigned long)d);

  if (holdUntil && (int32_t)(millis() - holdUntil) >= 0) {   // app went quiet mid-walk: stop safely
    holdUntil = 0; motion.stop(); Serial.println("[move] hold timed out - stopped");
  }
  motion.update();
  if (mode == MODE_DANCE && !motion.busy()) setMode(MODE_PET);
  uint32_t t = millis();
  if (t - lastTick >= 1000) {                 // once-per-second jobs
    lastTick = t;
    if (mode == MODE_PET) petBehaviour();
    if (mode == MODE_PLAY && t - lastGame > 60000) setMode(MODE_PET);   // game over after 1 min
    checkSleep();
    ble.maintain();                           // restart advertising if it ever stopped
  }
  updateLed();

  uint32_t now = millis();
  if (ble.connected() && (now - lastStateSent > 5000 || (stateDirty && now - lastStateSent > 120))) {
    stateDirty = false; sendState();
  }
  if (saveDue && (int32_t)(now - saveDue) >= 0) { saveDue = 0; store.save(S); Serial.println("[settings] saved"); }

  uint32_t frameMs = screenBuffered ? FRAME_MS : 120;   // slower when drawing directly (less flicker)
  if (now - lastFrame >= frameMs) { lastFrame = now; if (drawFrame()) frames++; }

  static uint32_t lastAlive = 0;               // heartbeat in Serial Monitor
  if (now - lastAlive > 10000) {
    Serial.printf("[alive] mode=%s mood=%s phone=%s fps=%u free=%u\n", MODE_NAMES[mode], MOOD_NAMES[eyes.mood()],
                  ble.connected() ? "connected" : "waiting", (unsigned)(frames * 1000UL / max(1UL, (unsigned long)(now - lastAlive))),
                  (unsigned)ESP.getFreeHeap());
    lastAlive = now; frames = 0;
  }
}

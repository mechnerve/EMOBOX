// ============================================================================
//  EMOBOX firmware  v1.0.0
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
#include "config.h"
#include "settings.h"
#include "power.h"
#include "motion.h"
#include "eyes.h"
#include "ble_link.h"

// ---------------- hardware objects ------------------------------------------
Arduino_DataBus* bus = new Arduino_ESP32SPI(PIN_TFT_DC, PIN_TFT_CS, PIN_TFT_SCK, PIN_TFT_MOSI, GFX_NOT_DEFINED);
Arduino_GFX*     panel = new Arduino_GC9A01(bus, PIN_TFT_RST, 0 /*rotation*/, true /*IPS*/);
Arduino_Canvas*  canvas = new Arduino_Canvas(SCREEN_W, SCREEN_H, panel);

Settings      S;
SettingsStore store;
Power         power;
Motion        motion;
Eyes          eyes;
Link          ble;           // not called 'link': that name is taken by the C library

// ---------------- modes -----------------------------------------------------
enum Mode : uint8_t { MODE_PET, MODE_CLOCK, MODE_SLEEP, MODE_DANCE, MODE_PLAY };
static const char* const MODE_NAMES[] = {"pet", "clock", "sleep", "dance", "play"};
Mode mode = MODE_PET, modeBeforeSleep = MODE_PET;

uint32_t lastActivity = 0, lastFrame = 0, lastStateSent = 0, nextAutoMove = 0;
// forward declarations (Arduino IDE would add most of these, but default arguments need them)
void setMode(Mode m);
void sendState();
void sendConfig();
void sendEvent(const char* name, const char* a = nullptr, const char* av = nullptr,
               const char* b = nullptr, const char* bv = nullptr);
void scheduleAutoMove();

// notification shown on screen
char     nApp[24] = "", nTitle[40] = "", nMsg[120] = "";
char     nIcon = '!';
uint32_t notifUntil = 0;

// rock-paper-scissors result shown on screen
char     rpsBot[12] = "", rpsRes[8] = "";
uint32_t rpsUntil = 0;

// time from the phone
bool     timeSynced = false;
int64_t  epochAtSync = 0;
uint32_t millisAtSync = 0;

// ---------------- helpers ---------------------------------------------------
void touch() {                       // any activity resets the sleep timer
  lastActivity = millis();
  if (mode == MODE_SLEEP) setMode(modeBeforeSleep == MODE_SLEEP ? MODE_PET : modeBeforeSleep);
}

void applyLook() {
  eyes.setColor(S.eyeColor);
  eyes.setSize(S.eyeSize);
  eyes.setBrightness(S.bright);
  eyes.setIdle(S.idleAnim);
}

void setMode(Mode m) {
  if (m == MODE_SLEEP && mode != MODE_SLEEP) { modeBeforeSleep = mode; motion.stop(); }
  mode = m;
  if (m == MODE_DANCE) { eyes.setMood(M_EXCITED); motion.dance(S.walkSpeed); }
  if (m == MODE_PET)   { eyes.setMood(M_NEUTRAL); scheduleAutoMove(); }
  if (m == MODE_PLAY)  { eyes.setMood(M_HAPPY, 1500); }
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
  d["bat"] = power.present() ? power.percent() : -1;
  d["mv"] = power.millivolts();
  d["mode"] = MODE_NAMES[mode];
  d["mood"] = MOOD_NAMES[eyes.mood()];
  d["move"] = motion.busy();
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
  d["auto"] = S.autoMove;
  d["notif"] = S.notifOn;
  d["nsec"] = S.notifSec;
  d["speed"] = S.walkSpeed;
  JsonArray tr = d["trim"].to<JsonArray>();
  for (int i = 0; i < 4; i++) tr.add(S.trim[i]);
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
  if (deserializeJson(d, msg)) { Serial.printf("bad json: %s\n", msg); return; }
  const char* c = d["c"] | "";
  touch();
  bool saveCfg = false;

  if (!strcmp(c, "get")) { sendConfig(); sendState(); }

  else if (!strcmp(c, "mood")) {
    eyes.setMood(moodFromName(d["v"] | "neutral"), d["ms"] | 0);
  }
  else if (!strcmp(c, "look")) { eyes.lookAt(d["x"] | 0.0f, d["y"] | 0.0f); }

  else if (!strcmp(c, "eyes")) {
    if (d["col"].is<const char*>()) S.eyeColor = hexToColor(d["col"]);
    if (d["size"].is<int>())   S.eyeSize = constrain((int)d["size"], 60, 130);
    if (d["bright"].is<int>()) S.bright = constrain((int)d["bright"], 10, 100);
    applyLook(); saveCfg = true;
  }

  else if (!strcmp(c, "mode")) {
    const char* v = d["v"] | "pet";
    for (int i = 0; i < 5; i++) if (!strcmp(v, MODE_NAMES[i])) setMode((Mode)i);
  }

  else if (!strcmp(c, "move")) {
    const char* v = d["v"] | "stop";
    int n = d["n"] | 4;
    if      (!strcmp(v, "fwd"))    motion.start(G_WALK_F, n, S.walkSpeed);
    else if (!strcmp(v, "back"))   motion.start(G_WALK_B, n, S.walkSpeed);
    else if (!strcmp(v, "left"))   motion.start(G_TURN_L, n, S.walkSpeed);
    else if (!strcmp(v, "right"))  motion.start(G_TURN_R, n, S.walkSpeed);
    else if (!strcmp(v, "swing"))  motion.start(G_SWING, n, S.walkSpeed);
    else if (!strcmp(v, "tiptoe")) motion.start(G_TIPTOE, n, S.walkSpeed);
    else if (!strcmp(v, "shake"))  motion.start(G_SHAKE, n, S.walkSpeed);
    else if (!strcmp(v, "dance"))  { eyes.setMood(M_EXCITED, 8000); motion.dance(S.walkSpeed); }
    else                           motion.stop();
  }

  else if (!strcmp(c, "time")) {
    epochAtSync = (int64_t)d["t"].as<uint32_t>();      // seconds since 1970 (UTC)
    if (d["tz"].is<int>()) { S.tzMin = d["tz"]; saveCfg = true; }
    millisAtSync = millis();
    timeSynced = epochAtSync > 1600000000LL;
  }

  else if (!strcmp(c, "notify")) {
    if (S.notifOn) {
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
    strlcpy(rpsRes, res, sizeof(rpsRes));
    rpsUntil = millis() + 3500;
    eyes.setMood(!strcmp(res, "lose") ? M_HAPPY : !strcmp(res, "win") ? M_SAD : M_SURPRISED, 3500);
    if (mode != MODE_PLAY) setMode(MODE_PLAY);
    sendEvent("rps", "bot", rpsBot, "res", rpsRes);
  }

  else if (!strcmp(c, "set")) {
    if (d["name"].is<const char*>()) { strlcpy(S.name, d["name"], sizeof(S.name)); }
    if (d["sleep"].is<int>())  S.sleepMin = constrain((int)d["sleep"], 0, 120);
    if (d["idle"].is<bool>())  S.idleAnim = d["idle"];
    if (d["auto"].is<bool>())  { S.autoMove = d["auto"]; scheduleAutoMove(); }
    if (d["notif"].is<bool>()) S.notifOn = d["notif"];
    if (d["nsec"].is<int>())   S.notifSec = constrain((int)d["nsec"], 3, 30);
    if (d["speed"].is<int>())  S.walkSpeed = constrain((int)d["speed"], 1, 3);
    applyLook(); saveCfg = true;
  }

  else if (!strcmp(c, "trim")) {                   // live servo calibration
    int i = d["i"] | -1, v = d["v"] | 0;
    if (i >= 0 && i < 4) { S.trim[i] = constrain(v, -30, 30); motion.setTrim(i, S.trim[i]); }
    if (d["save"] | false) { saveCfg = true; motion.stop(); }
  }

  else if (!strcmp(c, "restart")) { delay(300); ESP.restart(); }
  else if (!strcmp(c, "factory")) { store.factoryReset(); delay(300); ESP.restart(); }

  if (saveCfg) { store.save(S); sendConfig(); }
  sendState();
}

// ---------------- behaviour while idle (pet mode) ---------------------------
void petBehaviour() {
  uint32_t now = millis();
  if (S.idleAnim && random(1000) == 0 && eyes.mood() == M_NEUTRAL) {
    static const Mood m[] = {M_HAPPY, M_SURPRISED, M_LOVE, M_HAPPY};
    eyes.setMood(m[random(4)], 1800);
  }
  if (S.autoMove && !motion.busy() && now > nextAutoMove && power.percent() > 20) {
    static const Gait g[] = {G_SWING, G_TIPTOE, G_SHAKE};
    motion.start(g[random(3)], 2, 2);
    scheduleAutoMove();
  }
}

void checkSleepAndBattery() {
  uint32_t now = millis();
  if (mode != MODE_SLEEP && S.sleepMin > 0 && !motion.busy() &&
      now - lastActivity > S.sleepMin * 60000UL) {
    setMode(MODE_SLEEP);
  }
  if (power.present()) {
    int p = power.percent();
    if (p <= BATT_EMPTY_PCT && mode != MODE_SLEEP) { sendEvent("battery", "level", "empty"); setMode(MODE_SLEEP); }
    else if (p <= BATT_LOW_PCT && mode == MODE_PET && eyes.mood() == M_NEUTRAL) eyes.setMood(M_SLEEPY);
  }
}

// ---------------- drawing ---------------------------------------------------
void drawFrame() {
  uint32_t now = millis();
  if (notifUntil && now < notifUntil) { eyes.drawNotification(nApp, nTitle, nMsg, nIcon); }
  else if (rpsUntil && now < rpsUntil) { eyes.drawRps(rpsBot, rpsRes); }
  else if (mode == MODE_SLEEP) { eyes.drawSleep(); }
  else if (mode == MODE_CLOCK) {
    int hh = 0, mm = 0, ss = 0; char date[24] = "";
    if (timeSynced) {
      time_t t = (time_t)(epochAtSync + (millis() - millisAtSync) / 1000 + S.tzMin * 60);
      struct tm tmv; gmtime_r(&t, &tmv);
      hh = tmv.tm_hour; mm = tmv.tm_min; ss = tmv.tm_sec;
      static const char* days[] = {"SUN", "MON", "TUE", "WED", "THU", "FRI", "SAT"};
      static const char* mon[] = {"JAN", "FEB", "MAR", "APR", "MAY", "JUN", "JUL", "AUG", "SEP", "OCT", "NOV", "DEC"};
      snprintf(date, sizeof(date), "%s %d %s", days[tmv.tm_wday], tmv.tm_mday, mon[tmv.tm_mon]);
    }
    eyes.drawClock(hh, mm, ss, date, timeSynced);
  }
  else { eyes.drawFace(); }
  canvas->flush();
}

void updateLed() {
  uint32_t now = millis();
  bool on = ble.connected() ? true : ((now / 500) % 4 == 0);   // solid = connected, blink = waiting
  if (mode == MODE_SLEEP) on = (now / 1000) % 6 == 0;
  digitalWrite(PIN_LED, on);
}

// ---------------- setup / loop ----------------------------------------------
void setup() {
  Serial.begin(115200);
  pinMode(PIN_LED, OUTPUT);
  randomSeed(esp_random());

  store.load(S);
  power.begin();

  if (!canvas->begin(40000000)) Serial.println("display init failed");
  canvas->fillScreen(0x0000);
  eyes.begin(canvas);
  applyLook();
  eyes.setMood(M_HAPPY, 2000);

  motion.begin(S.trim);
  ble.begin(S.name);

  lastActivity = millis();
  scheduleAutoMove();
  Serial.printf("EMOBOX %s ready as \"%s\"\n", FW_VERSION, S.name);
}

void loop() {
  char msg[Link::MAX_MSG];
  while (ble.poll(msg)) handleCommand(msg);

  if (ble.takeJustConnected()) { eyes.setMood(M_HAPPY, 1500); delay(300); sendConfig(); sendState(); }

  motion.update();
  if (mode == MODE_DANCE && !motion.busy()) setMode(MODE_PET);
  power.update(motion.busy());
  if (mode == MODE_PET) petBehaviour();
  checkSleepAndBattery();
  updateLed();

  uint32_t now = millis();
  if (ble.connected() && now - lastStateSent > 5000) sendState();
  if (now - lastFrame >= FRAME_MS) { lastFrame = now; drawFrame(); }
}

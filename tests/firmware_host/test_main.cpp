// Host test bench for EMOBOX firmware: runs the real .ino logic with simulated hardware.
#include "fw.cpp"   // the firmware sketch, copied in by the build script

uint32_t g_ms = 0;
int g_pins[64];
SerialSim Serial;
EspSim ESP;
std::vector<std::string> g_frames;
std::string g_ops;
std::vector<uint8_t> g_flashImage; bool g_updateEndOk = true; int g_updateWriteFailAt = -1; UpdateClass Update;
uint32_t g_slotSize = 0x140000; esp_ota_img_states_t g_runState = ESP_OTA_IMG_VALID; int g_markedValid = 0, g_bootSwitched = 0; bool g_otherValid = true;
esp_reset_reason_t g_resetReason = ESP_RST_POWERON;
std::map<std::string, std::vector<uint8_t>> g_files; bool g_fsMountOk = true; LittleFSSim LittleFS;
uint16_t g_panelFB[240 * 240]; void (*g_panelFrameHook)() = nullptr;
// start-up logo recording (frames written to /tmp/splash/ as raw RGB565 when SPLASH_DUMP is set)
static int g_splashFrames = 0; static uint32_t g_splashFirst = 0, g_splashLast = 0;
static void splashHook() {
  if (!g_splashFrames) g_splashFirst = millis();
  g_splashLast = millis(); g_splashFrames++;
  if (getenv("SPLASH_DUMP")) {
    char nm[64]; snprintf(nm, sizeof nm, "/tmp/splash/f%04u.raw", (unsigned)(millis() - g_splashFirst));
    FILE* f = fopen(nm, "wb"); if (f) { fwrite(g_panelFB, 2, 240 * 240, f); fclose(f); }
  }
}
bool g_gfxBeginOk = true; std::pair<int,int> g_lastBand; bool g_bufferOk = true; bool g_directDraw = false;
int g_servo[4] = {90, 90, 90, 90}, g_servoAttached = 0, g_servoWrites = 0;
int g_servoUs[4] = {1450, 1450, 1450, 1450};
std::map<std::string, std::vector<uint8_t>> g_nvs;
std::vector<std::string> g_sent;
int g_conns = 0;
std::vector<uint16_t> g_handles; std::map<uint16_t, uint16_t> g_mtu;
std::vector<std::pair<uint16_t, std::string>> g_rawFrames;
int g_mtuRequests = 0; bool g_phoneAnswersMtu = true;
static uint16_t g_nextHandle = 1;
static std::map<uint16_t, std::string> g_partial;
// the phone app's side: whole JSON messages, put back together from split packets
// (0x02 = more follows, 0x03 = last piece). Only the oldest link is logged in g_sent
// (both links belong to the same phone); every link's messages are in g_rx.
static std::map<uint16_t, std::vector<std::string>> g_rx;
void g_deliver(uint16_t h, const std::string& f) {
  std::string whole; bool done = false;
  if (!f.empty() && (uint8_t)f[0] == 0x02) g_partial[h] += f.substr(1);
  else if (!f.empty() && (uint8_t)f[0] == 0x03) { whole = g_partial[h] + f.substr(1); g_partial[h].clear(); done = true; }
  else { whole = f; g_partial[h].clear(); done = true; }
  if (!done) return;
  g_rx[h].push_back(whole);
  if (!g_handles.empty() && h == g_handles.front()) g_sent.push_back(whole);
}
std::string g_advName;
bool g_advertising = false;
std::vector<NimBLECharacteristic*> g_chars;
NimBLEServer* g_server = nullptr;

// ---- battery pin scenarios ----
static int adcMode = 0;            // 0 floating, 1 battery 3.9 V, 2 battery 3.3 V (empty), 3 grounded
static uint32_t adcFloating(uint8_t) { return rand() % 1600; }   // jumpy, like a pin with nothing on it
static uint32_t adcFn(uint8_t p) {
  switch (adcMode) {
    case 0: return adcFloating(p);
    case 1: return 1950 + rand() % 8;           // 3.90 V / 2
    case 2: return 1640 + rand() % 8;           // 3.28 V / 2
    default: return rand() % 3;
  }
}
uint32_t (*g_adc)(uint8_t) = adcFn;

// ---- helpers ----
static int fails = 0, passes = 0;
#define CHECK(cond, msg) do { if (cond) { passes++; printf("  PASS  %s\n", msg); } else { fails++; printf("  FAIL  %s\n", msg); } } while (0)

static void run(uint32_t ms) {                  // run loop() for ms of simulated time
  uint32_t end = g_ms + ms;
  while (g_ms < end) { loop(); g_ms += 4; }
}
static NimBLECharacteristic* chr(const char* uuid) { for (auto c : g_chars) if (c->uuid == uuid) return c; return nullptr; }
// a phone link; mtu = packet size the phone agreed before the robot asks (23 = Bluetooth minimum)
static uint16_t phoneConnect(uint16_t mtu = 247) {
  uint16_t h = g_nextHandle++; g_handles.push_back(h); g_mtu[h] = mtu; g_conns++;
  NimBLEConnInfo i; i.h = h; g_server->cb->onConnect(g_server, i); return h;
}
static void phoneDisconnect(uint16_t h = 0) {
  if (g_handles.empty()) return;
  if (!h) h = g_handles.back();
  for (size_t k = 0; k < g_handles.size(); k++) if (g_handles[k] == h) { g_handles.erase(g_handles.begin() + k); break; }
  g_conns--; g_mtu.erase(h); g_partial.erase(h);
  NimBLEConnInfo i; i.h = h; g_server->cb->onDisconnect(g_server, i, 0x13);
}
static void phoneWrite(const char* json) {
  auto c = chr(BLE_CMD_UUID); c->value = json; NimBLEConnInfo i; c->cb->onWrite(c, i);
}
static JsonDocument lastOf(const char* t) {     // most recent message of type t sent to the phone
  JsonDocument d;
  for (int i = (int)g_sent.size() - 1; i >= 0; i--) {
    JsonDocument x; if (deserializeJson(x, g_sent[i])) continue;
    if (x["t"] == t) return x;
  }
  return d;
}
static int distinctFrames(size_t from) {
  std::vector<std::string> v(g_frames.begin() + from, g_frames.end());
  std::sort(v.begin(), v.end()); return (int)(std::unique(v.begin(), v.end()) - v.begin());
}


// ---- firmware update: a simulated phone app (same protocol as lib/ota_transfer.dart) ----
static int g_gapAnswers = 0;
static uint32_t crcOf(const std::vector<uint8_t>& v) { return crc32Update(0, v.data(), v.size()); }
static std::vector<uint8_t> makeImage(size_t n, unsigned seed) {
  std::vector<uint8_t> v(n); srand(seed); for (auto& b : v) b = rand() & 255; v[0] = 0xE9;
  const char* mark = "EMOBOX-FW:9.9.9"; memcpy(v.data() + 300, mark, strlen(mark)); return v;
}
static void otaWrite(const uint8_t* d, size_t n) {
  auto c = chr(BLE_OTA_UUID); c->value.assign((const char*)d, n); NimBLEConnInfo i; c->cb->onWrite(c, i);
}
static JsonDocument lastOta(size_t from) {
  JsonDocument d;
  for (size_t i = from; i < g_sent.size(); i++) { JsonDocument x; if (!deserializeJson(x, g_sent[i]) && x["t"] == "ota") d = x; }
  return d;
}
// returns the final "s" from the robot ("done" / "error" / "timeout")
static std::string phoneSendsFirmware(const std::vector<uint8_t>& img, int lossPct, int dupPct, int payload = 240,
                                      uint32_t crc = 0xFFFFFFFF, int* resends = nullptr, const char* kind = "ota") {
  size_t mark = g_sent.size();
  char cmd[96]; snprintf(cmd, sizeof cmd, "{\"c\":\"%s_begin\",\"size\":%zu,\"crc\":%u}", kind, img.size(), crc == 0xFFFFFFFF ? crcOf(img) : crc);
  phoneWrite(cmd); run(20);
  JsonDocument r = lastOta(mark);
  if (r["s"] != "ready") return std::string("error:") + (const char*)(r["msg"] | "");
  uint32_t ok = 0; int stalls = 0;
  while (ok < img.size()) {
    uint32_t end = std::min<uint32_t>(ok + 4096, img.size());
    size_t m2 = g_sent.size();                         // listen from the start of the window
    for (uint32_t off = ok; off < end; off += payload) {
      size_t n = std::min<size_t>(payload, end - off);
      std::vector<uint8_t> pkt(4 + n);
      pkt[0] = off; pkt[1] = off >> 8; pkt[2] = off >> 16; pkt[3] = off >> 24;
      memcpy(pkt.data() + 4, img.data() + off, n);
      if (rand() % 100 < lossPct) { if (resends) (*resends)++; continue; }    // lost on the air
      otaWrite(pkt.data(), pkt.size());
      if (rand() % 100 < dupPct) otaWrite(pkt.data(), pkt.size());           // sent twice
      if (rand() % 4 == 0) run(4);                                           // robot loop runs in between
    }
    uint32_t waited = 0; bool got = false;
    while (waited < 6000) {
      run(8); waited += 8;
      // same rule as the app: progress past 'ok', or a gap caused by a packet of this window
      for (size_t i = m2; i < g_sent.size() && !got; i++) {
        JsonDocument a; if (deserializeJson(a, g_sent[i]) || a["t"] != "ota") continue;
        if (a["s"] == "error") return std::string("error:") + (const char*)(a["msg"] | "");
        if (a["ok"].isNull()) continue;
        uint32_t o = a["ok"];
        bool gapHere = !a["gap"].isNull() && (uint32_t)a["gap"] >= ok && (uint32_t)a["gap"] < end;
        if (o > ok || gapHere) { if (gapHere) g_gapAnswers++; ok = o; got = true; }
      }
      if (got) break;
      m2 = g_sent.size();
    }
    if (!got) {                                                              // like the app: ask for status
      if (++stalls > 20) return "timeout";
      size_t m3 = g_sent.size(); phoneWrite("{\"c\":\"ota_status\"}"); run(50);
      JsonDocument a = lastOta(m3);
      if (!a.isNull() && a["s"] == "error") return std::string("error:") + (const char*)(a["msg"] | "");
      if (!a.isNull()) ok = a["ok"] | ok;
    }
  }
  size_t m4 = g_sent.size();
  { char e[40]; snprintf(e, sizeof e, "{\"c\":\"%s_end\"}", kind); phoneWrite(e); } run(50);
  JsonDocument e = lastOta(m4);
  if (e["s"] == "done") return "done";
  return std::string("error:") + (const char*)(e["msg"] | "");
}

int main(int argc, char** argv) {
  srand(argc > 1 ? atoi(argv[1]) : 7);
  if (argc > 2 && !strcmp(argv[2], "nobuffer")) { g_bufferOk = false; g_directDraw = true; printf("** simulating: NOT enough memory for the screen buffer\n"); }
  printf("== boot\n");
  adcMode = 0;
  g_panelFrameHook = splashHook;
  setup();
  g_panelFrameHook = nullptr;
  CHECK(g_advertising && g_advName == "EMOBOX", "Bluetooth advertising as \"EMOBOX\"");
  run(90000);
  CHECK(mode == MODE_PET, "stays awake (no battery logic any more)");
  if (getenv("FACE_DUMP")) { for (int k = 0; k < 6; k++) { run(700); char nm[64]; snprintf(nm, sizeof nm, "/tmp/frames/boot_face_%d.txt", k);
    FILE* o = fopen(nm, "w"); if (o) { fputs((g_directDraw ? g_ops : g_frames.back()).c_str(), o); fclose(o); } } }
  size_t f0 = g_frames.size(); run(6000);
  CHECK(distinctFrames(f0) >= 30, "eyes keep moving: 30+ different pictures in 6 s");
  printf("     (%d different frames out of %zu)\n", distinctFrames(f0), g_frames.size() - f0);

  printf("== phone connects\n");
  g_sent.clear(); phoneConnect(); run(200);
  CHECK(!lastOf("cfg").isNull() && !lastOf("state").isNull(), "robot sends settings + state on connect");
  CHECK(lastOf("state")["bat"] == -1, "state reports bat = -1 (no battery reading)");

  printf("== app commands\n");
  phoneWrite("{\"c\":\"time\",\"t\":1766150000,\"tz\":330}");
  phoneWrite("{\"c\":\"get\"}"); run(100);
  CHECK(timeSynced, "time sync accepted");
  phoneWrite("{\"c\":\"eyes\",\"col\":\"#FF5AA0\"}"); run(100);
  CHECK(S.eyeColor == 0xFF5AA0 && lastOf("cfg")["col"] == "#FF5AA0", "eye colour changes and is echoed back");
  phoneWrite("{\"c\":\"eyes\",\"size\":120,\"bright\":50}"); run(100);
  CHECK(S.eyeSize == 120 && S.bright == 50 && lastOf("cfg")["size"] == 120, "eye size + brightness change");
  phoneWrite("{\"c\":\"mood\",\"v\":\"happy\",\"ms\":15000}"); run(100);
  CHECK(lastOf("state")["mood"] == "happy", "mood -> happy");
  phoneWrite("{\"c\":\"mood\",\"v\":\"love\",\"ms\":3000}"); run(250);
  CHECK((g_frames.back() + g_ops).find(";C") != std::string::npos, "love mood draws hearts");
  run(3500);
  CHECK(eyes.mood() == M_NEUTRAL, "timed mood returns to neutral");
  phoneWrite("{\"c\":\"mode\",\"v\":\"clock\"}"); run(200);
  CHECK(lastOf("state")["mode"] == "clock" && (g_frames.back()+g_ops).find("txt:") != std::string::npos, "clock mode shows the time");
  phoneWrite("{\"c\":\"mode\",\"v\":\"pet\"}"); run(100);

  // ---- leg check: walking/dancing locked until it passes ----
  {
    printf("== leg check\n");
    auto ang = [](int i) { return (g_servoUs[i] - 500) * 180.0 / 1900.0 - 90 - S.trim[i]; };
    JsonDocument lg = lastOf("legs");
    CHECK(!lg.isNull() && lg["ok"] == false, "fresh robot reports the leg check as not done");
    size_t m0 = g_sent.size();
    phoneWrite("{\"c\":\"move\",\"v\":\"fwd\",\"n\":2}"); run(600);
    bool told = false; for (size_t k = m0; k < g_sent.size(); k++) if (g_sent[k].find("legcheck") != std::string::npos) told = true;
    CHECK(!motion.busy() && fabs(ang(0)) < 0.2 && fabs(ang(2)) < 0.2 && told, "walk refused before the leg check, app told why");
    phoneWrite("{\"c\":\"move\",\"v\":\"dance\"}"); run(600);
    CHECK(!motion.busy() && fabs(ang(1)) < 0.2, "dance refused before the leg check");
    phoneWrite("{\"c\":\"mode\",\"v\":\"dance\"}"); run(300);
    CHECK(lastOf("state")["mode"] == "pet" && !motion.busy(), "dance mode refused before the leg check");
    // each joint alone
    for (int j = 0; j < 4; j++) {
      char cmd[64]; snprintf(cmd, sizeof cmd, "{\"c\":\"legtest\",\"i\":%d,\"deg\":20}", j);
      phoneWrite(cmd);
      double mx[4] = {0, 0, 0, 0};
      for (int k = 0; k < 190; k++) { run(20); for (int i = 0; i < 4; i++) mx[i] = std::max(mx[i], fabs(ang(i))); }
      bool alone = mx[j] > 15; for (int i = 0; i < 4; i++) if (i != j && mx[i] > 0.3) alone = false;
      char msg[80]; snprintf(msg, sizeof msg, "leg check moves joint %d ALONE (%.0f deg), others still", j, mx[j]);
      CHECK(alone, msg);
    }
    phoneWrite("{\"c\":\"legtest\",\"i\":0}"); run(500);
    CHECK((g_frames.back() + g_ops).find("txt:LEG CHECK") != std::string::npos &&
          (g_frames.back() + g_ops).find("txt:LEFT HIP") != std::string::npos, "screen shows LEG CHECK and the joint name");
    run(4000);
    CHECK(!motion.busy() && motion.testing() < 0, "joint test ends and the robot stands straight");
    // reverse the right hip: both-hips test must now turn them opposite ways in servo terms
    phoneWrite("{\"c\":\"servodir\",\"i\":1,\"rev\":true}"); run(200);
    CHECK(S.servoRev == 2 && lastOf("legs")["rev"][1] == 1, "right hip set to reversed, reported to the app");
    phoneWrite("{\"c\":\"legtest\",\"i\":4,\"deg\":20}"); run(1800);
    CHECK(ang(0) > 15 && ang(1) < -15, "reversed servo is driven the other way");
    run(2500);
    phoneWrite("{\"c\":\"servodir\",\"i\":1,\"rev\":false}"); run(200);
    CHECK(S.servoRev == 0, "reverse can be undone");
    phoneWrite("{\"c\":\"legok\",\"v\":true}"); run(2000);
    Settings chk; store.load(chk);
    CHECK(S.legsOk && lastOf("legs")["ok"] == true && chk.legsOk, "leg check passed: saved on the robot and reported");
  }

  int writes0 = g_servoWrites;
  phoneWrite("{\"c\":\"move\",\"v\":\"fwd\",\"n\":2}"); run(500);
  CHECK(motion.busy() && g_servoWrites > writes0 && g_servoAttached == 4, "walk forward drives all 4 servos");
  run(4000);
  CHECK(!motion.busy(), "walk finishes by itself");
  run(2000);
  CHECK(g_servoAttached == 4, "legs keep holding the standing pose after moving (no sagging)");
  run(60000);
  CHECK(g_servoAttached == 4, "still holding a minute later");
  CHECK(g_servo[0] == 90 + S.trim[0] && g_servo[1] == 90 + S.trim[1] && g_servo[2] == 90 + S.trim[2] && g_servo[3] == 90 + S.trim[3],
        "after a move every leg is back at exactly straight (90 deg + trim)");
  phoneWrite("{\"c\":\"move\",\"v\":\"dance\"}"); run(300);
  CHECK(motion.busy(), "dance starts");
  phoneWrite("{\"c\":\"move\",\"v\":\"stop\"}"); run(100);
  CHECK(!motion.walking(), "stop works (legs then glide back to standing)");

  phoneWrite("{\"c\":\"notify\",\"app\":\"WhatsApp\",\"title\":\"Ravi\",\"msg\":\"Are you coming to the lab today?\",\"icon\":\"W\"}");
  run(300);
  CHECK((g_frames.back()+g_ops).find("txt:Ravi") != std::string::npos, "notification appears on screen");
  run(9000);
  CHECK(g_frames.back().find("txt:Ravi") == std::string::npos, "notification goes away after 8 s");

  g_sent.clear();
  phoneWrite("{\"c\":\"rps\",\"v\":\"rock\"}"); run(200);
  JsonDocument ev; for (auto& s : g_sent) { JsonDocument x; deserializeJson(x, s); if (x["t"] == "ev") ev = x; }
  CHECK(ev["e"] == "rps" && !ev["bot"].isNull() && !ev["res"].isNull(), "rock-paper-scissors answers with result");
  { // shaking phase: the fist moves (many different pictures), no words at all
    size_t f0 = g_frames.size(); run(1000);
    CHECK(distinctFrames(f0) >= (g_directDraw ? 6 : 12), "game: robot's fist shakes (animated)");
    run(1700);   // flipped, revealed, face shown (t ~ 2.9 s)
    std::string f = g_directDraw ? g_ops : g_frames.back();
    CHECK(f.find("txt:") == std::string::npos, "game shows only the robot's hand: no words, no player hand");
    int tris = 0; for (size_t q = 0; (q = f.find(";T", q)) != std::string::npos; q++) tris++;
    CHECK(tris >= 10, "the robot's pick is a drawn hand icon");
    size_t f1 = g_frames.size(); run(1000);
    CHECK(distinctFrames(f1) >= (g_directDraw ? 4 : 8), "after the reveal the hand keeps floating (screen never freezes)");
    run(2500);
    bool home = true; for (int i = 0; i < 4; i++) if (g_servo[i] != 90 + S.trim[i]) home = false;
    CHECK(home && !motion.busy(), "body bob during the game finishes standing straight"); }
  run(4000);

  phoneWrite("{\"c\":\"set\",\"sleep\":2,\"idle\":true,\"auto\":false,\"speed\":3,\"nsec\":5}"); run(100);
  CHECK(S.sleepMin == 2 && S.walkSpeed == 3 && S.notifSec == 5 && lastOf("cfg")["sleep"] == 2, "settings change and are echoed");
  phoneWrite("{\"c\":\"trim\",\"i\":0,\"v\":7}"); run(20);
  CHECK(g_servo[0] < 97, "trim glides (no jump)");
  run(300);
  CHECK(g_servo[0] == 97, "trim reaches 90 + 7 smoothly");
  phoneWrite("{\"c\":\"trim\",\"i\":-1,\"save\":true}"); run(50);
  { Settings t; store.load(t); CHECK(t.trim[0] != 7, "flash write is delayed (sliders don't hammer flash)"); }
  run(1600);
  { Settings t; store.load(t); CHECK(t.trim[0] == 7 && t.sleepMin == 2 && t.eyeColor == 0xFF5AA0, "settings saved to flash (survive power off)"); }

  printf("== hold to walk\n");
  phoneWrite("{\"c\":\"move\",\"v\":\"fwd\",\"n\":30,\"hold\":true}"); run(1500);
  phoneWrite("{\"c\":\"move\",\"v\":\"fwd\",\"n\":30,\"hold\":true}"); run(1500);
  CHECK(motion.walking(), "keeps walking while the app repeats 'hold'");
  run(4500);
  CHECK(!motion.walking(), "stops by itself 4 s after the app goes quiet (safety)");
  run(3000);
  printf("== receipts and partial screen updates\n");
  g_sent.clear(); phoneWrite("{\"c\":\"get\",\"id\":42}"); run(100);
  { bool acked=false; for (auto& m : g_sent) if (m.find("\"ack\"") != std::string::npos && m.find("42") != std::string::npos) acked=true;
    CHECK(acked, "command with id gets a receipt (ack)"); }
  run(500);
  CHECK(g_lastBand.second - g_lastBand.first < 200, "face updates only the eye band, not the whole screen");
  printf("     (band rows %d..%d)\n", g_lastBand.first, g_lastBand.second);
  phoneWrite("{\"c\":\"mode\",\"v\":\"clock\"}"); run(100);
  size_t fc = g_frames.size(); run(3000);
  CHECK(g_frames.size() - fc <= 4, "clock redraws once per second, not 30 times");
  phoneWrite("{\"c\":\"mode\",\"v\":\"pet\"}"); run(100);
  phoneWrite("{\"c\":\"mood\",\"v\":\"angry\",\"ms\":5000}"); run(40);
  CHECK(eyes.mood() == M_ANGRY, "new mood reported straight away");
  printf("== sleep timer (2 min) and wake-up\n");
  run(125000);
  CHECK(mode == MODE_SLEEP, "falls asleep after 2 min without commands");
  CHECK(g_frames.back().find("txt:z") != std::string::npos, "sleeping face shown");
  phoneWrite("{\"c\":\"mood\",\"v\":\"happy\"}"); run(200);
  CHECK(mode == MODE_PET, "any app command wakes it up");
  phoneWrite("{\"c\":\"set\",\"sleep\":10}"); run(50);

  printf("== bad / odd input\n");
  phoneWrite("not json"); phoneWrite("{\"c\":\"nope\"}"); phoneWrite("{\"c\":\"eyes\",\"size\":999}"); run(100);
  CHECK(S.eyeSize == 130, "out-of-range values are clamped, junk ignored");
  for (int i = 0; i < 20; i++) phoneWrite("{\"c\":\"look\",\"x\":0.5,\"y\":0.2}");
  run(100);
  CHECK(true, "20 commands in a burst do not crash");

  printf("== message sizes\n");
  bool allOk = true; size_t biggest = 0;
  for (auto& s : g_sent) { JsonDocument x; if (deserializeJson(x, s)) allOk = false; biggest = std::max(biggest, s.size()); }
  CHECK(allOk, "every message to the phone is valid JSON");
  CHECK(biggest <= 240, "every message fits in one Bluetooth packet");
  printf("     (largest %zu bytes)\n", biggest);

  printf("== two links (app + background notification service), one disconnects\n");
  phoneConnect(); run(100); phoneDisconnect(); run(100);
  CHECK(ble.connected(), "robot stays connected while the other link is still up");
  phoneDisconnect(); run(100);
  CHECK(!ble.connected(), "fully disconnected after both links close");

  // ---- Bluetooth link in bad conditions: the "not confirming, move closer" bug ----
  // A link where the phone never agreed bigger packets has room for only 20 bytes per
  // notification. Receipts for command numbers >= 100 are 21+ bytes and used to arrive cut
  // off, so the app thought the robot was out of range while it was right next to it.
  auto acksOn = [](uint16_t h, std::vector<uint32_t> ids) {
    std::vector<uint32_t> got;
    for (auto& m : g_rx[h]) { JsonDocument x; if (!deserializeJson(x, m) && x["t"] == "ack") got.push_back(x["id"].as<uint32_t>()); }
    for (auto id : ids) if (std::find(got.begin(), got.end(), id) == got.end()) return false;
    return true;
  };
  auto allJson = [](uint16_t h) {
    for (auto& m : g_rx[h]) { JsonDocument x; if (deserializeJson(x, m)) { printf("     bad: %.40s\n", m.c_str()); return false; } }
    return !g_rx[h].empty();
  };
  auto framesFit = [](uint16_t h, size_t room) {
    for (auto& f : g_rawFrames) if (f.first == h && f.second.size() > room) return false;
    return true;
  };
  printf("== small Bluetooth packets (phone kept the 23-byte minimum)\n");
  {
    g_phoneAnswersMtu = false; g_rawFrames.clear();
    uint16_t h = phoneConnect(23); run(300);
    CHECK(g_mtuRequests > 0, "robot asks the phone for bigger packets itself");
    CHECK(allJson(h), "config/state/legs arrive whole even at 20 bytes per packet (split and joined)");
    CHECK(framesFit(h, 20), "no packet is longer than the link allows");
    g_rx[h].clear();
    phoneWrite("{\"c\":\"get\",\"id\":7}"); phoneWrite("{\"c\":\"mood\",\"v\":\"happy\",\"id\":150}");
    phoneWrite("{\"c\":\"mood\",\"v\":\"sad\",\"id\":123456}"); run(200);
    CHECK(acksOn(h, {7, 150, 123456}), "receipts for command numbers 7, 150 and 123456 all arrive readable");
    CHECK(allJson(h), "every message on the small-packet link is valid JSON");
    phoneDisconnect(h); run(100);
    g_phoneAnswersMtu = true;
  }
  printf("== phone agrees bigger packets when the robot asks\n");
  {
    uint16_t h = phoneConnect(23); run(300);
    CHECK(g_mtu[h] == 247, "packet size goes up to 247 after the robot's request");
    g_rx[h].clear(); phoneWrite("{\"c\":\"get\",\"id\":9001}"); run(200);
    CHECK(acksOn(h, {9001}) && allJson(h), "receipt and full config arrive");
    phoneDisconnect(h); run(100);
  }
  printf("== two links with different packet sizes (app + background service)\n");
  {
    g_phoneAnswersMtu = false;
    uint16_t a = phoneConnect(247), b = phoneConnect(23); run(300);
    g_rx[a].clear(); g_rx[b].clear();
    phoneWrite("{\"c\":\"get\",\"id\":321}"); run(200);
    CHECK(acksOn(a, {321}) && acksOn(b, {321}), "both links get the receipt");
    CHECK(allJson(a) && allJson(b), "both links get whole messages");
    CHECK(framesFit(b, 20) && framesFit(a, 244), "each link's packets fit its own size");
    phoneDisconnect(b); phoneDisconnect(a); run(100);
    g_phoneAnswersMtu = true;
  }
  printf("== burst of commands (fast slider) - none lost\n");
  {
    uint16_t h = phoneConnect(); run(200); g_rx[h].clear();
    std::vector<uint32_t> ids;
    for (int i = 0; i < 18; i++) { char m[80]; snprintf(m, sizeof m, "{\"c\":\"look\",\"x\":0.%d,\"y\":0.1,\"id\":%d}", i % 9, 500 + i); phoneWrite(m); ids.push_back(500 + i); }
    run(300);
    CHECK(acksOn(h, ids), "18 commands sent at once: every one confirmed");
    printf("== notifications in every robot mode\n");
    auto notif = [&](const char* title) {
      char m[200]; snprintf(m, sizeof m, "{\"c\":\"notify\",\"app\":\"WhatsApp\",\"title\":\"%s\",\"msg\":\"hello\",\"icon\":\"W\",\"id\":%u}", title, (unsigned)(700 + g_ms % 1000));
      phoneWrite(m); run(200);
      return (g_frames.back() + g_ops).find(std::string("txt:") + title) != std::string::npos;
    };
    phoneWrite("{\"c\":\"mode\",\"v\":\"clock\"}"); run(200);
    CHECK(notif("Anu"), "shown over the clock");
    run(9000); CHECK(mode == MODE_CLOCK, "clock comes back after the notification");
    phoneWrite("{\"c\":\"set\",\"sleep\":1}"); phoneWrite("{\"c\":\"mode\",\"v\":\"pet\"}"); run(62000);
    CHECK(mode == MODE_SLEEP, "robot asleep");
    CHECK(notif("Ravi"), "a notification wakes it and is shown");
    phoneWrite("{\"c\":\"move\",\"v\":\"fwd\",\"n\":4}"); run(300);
    CHECK(notif("Mom"), "shown while walking");
    run(9000);
    phoneWrite("{\"c\":\"set\",\"notif\":false}"); run(100); g_rx[h].clear();
    size_t fr = g_frames.size(); phoneWrite("{\"c\":\"notify\",\"app\":\"X\",\"title\":\"Hidden\",\"msg\":\"m\",\"id\":42424}"); run(300);
    bool shown = false; for (size_t k = fr; k < g_frames.size(); k++) if (g_frames[k].find("Hidden") != std::string::npos) shown = true;
    CHECK(!shown && acksOn(h, {42424}), "notifications switched off on the robot: not shown, still confirmed");
    phoneWrite("{\"c\":\"set\",\"notif\":true,\"sleep\":10}"); run(100);
    printf("== link check (ping) does not keep the robot awake\n");
    phoneWrite("{\"c\":\"set\",\"sleep\":1}"); run(62000);
    CHECK(mode == MODE_SLEEP, "asleep again");
    g_rx[h].clear(); phoneWrite("{\"c\":\"ping\",\"id\":31337}"); run(200);
    CHECK(acksOn(h, {31337}) && mode == MODE_SLEEP, "ping is confirmed and the robot stays asleep");
    phoneWrite("{\"c\":\"set\",\"sleep\":10}"); run(100);
    printf("== connect / disconnect 30 times\n");
    phoneDisconnect(h); run(50);
    bool okAll = true;
    for (int i = 0; i < 30; i++) {
      uint16_t k = phoneConnect(i % 3 == 0 ? 23 : 247); run(120);
      char m[60]; snprintf(m, sizeof m, "{\"c\":\"get\",\"id\":%d}", 1000 + i); phoneWrite(m); run(120);
      if (!acksOn(k, {(uint32_t)(1000 + i)}) || !allJson(k)) okAll = false;
      phoneDisconnect(k); run(60);
    }
    CHECK(okAll && !ble.connected() && g_advertising, "every reconnect works, robot visible again afterwards");
    phoneConnect(); run(200);
  }

  printf("== factory reset\n");
  phoneWrite("{\"c\":\"factory\"}"); run(50);
  { Settings t; store.load(t); CHECK(ESP.restarted && t.eyeColor == 0x33E0FF, "factory reset clears settings and restarts"); }


  // ---- clock options ----
  {
    printf("== clock styles\n");
    phoneConnect(); run(300);
    phoneWrite("{\"c\":\"eyes\",\"col\":\"#33E0FF\",\"bright\":85}"); run(100);
    phoneWrite("{\"c\":\"time\",\"t\":1766584800,\"tz\":330}"); run(100);   // 24 Dec 2025 19:30 IST
    const char* styles[] = {"digital", "classic", "minimal", "ring", "eyes", "rings", "flip", "roman"};
    for (int st = 0; st < 8; st++) {
      char cmd[96]; snprintf(cmd, sizeof cmd, "{\"c\":\"clock\",\"style\":%d,\"show\":true}", st);
      phoneWrite(cmd); run(300);
      std::string f = g_directDraw ? g_ops : g_frames.back();
      char nm[64]; snprintf(nm, sizeof nm, "/tmp/frames/clock_%d_%s.txt", st, styles[st]);
      FILE* o = fopen(nm, "w"); if (o) { fputs(f.c_str(), o); fclose(o); }
      char msg[80]; snprintf(msg, sizeof msg, "clock style %d (%s) draws", st, styles[st]);
      bool ok = mode == MODE_CLOCK && f.size() > 50;
      if (st == 1) ok = ok && f.find("txt:12") != std::string::npos;               // classic has numerals
      if (st == 0) ok = ok && f.find("txt:7:30") != std::string::npos && f.find("txt:PM") != std::string::npos;
      if (st == 4 || st == 6) ok = ok && f.find("txt:07") != std::string::npos && f.find("txt:30") != std::string::npos;
      if (st == 5) ok = ok && f.find("txt:07:30") != std::string::npos;
      if (st == 7) ok = ok && f.find("txt:XII") != std::string::npos && f.find("txt:VI") != std::string::npos;
      CHECK(ok, msg);
    }
    JsonDocument k = lastOf("clk");
    CHECK(k["style"] == 7, "robot reports clock options back to the app");
    phoneWrite("{\"c\":\"clock\",\"style\":0,\"h24\":true,\"sec\":false,\"date\":false,\"col\":\"#FFD23F\"}"); run(300);
    { std::string f = g_directDraw ? g_ops : g_frames.back();
      CHECK(f.find("txt:19:30") != std::string::npos && f.find("txt:PM") == std::string::npos && f.find("DEC") == std::string::npos, "24-hour, no seconds, no date respected"); }
    size_t fc = g_frames.size(); run(30000);
    CHECK(g_frames.size() - fc <= 4, "without seconds the clock redraws only every 10 s");
    run(2000);
    Settings t2; store.load(t2);
    CHECK(t2.clkStyle == 0 && t2.clk24 && !t2.clkSec && !t2.clkDate && t2.clkCol == 0xFFD23F, "clock options saved in flash");
    phoneWrite("{\"c\":\"clock\",\"col\":\"\"}"); run(2000); store.load(t2);
    CHECK(t2.clkCol == 0, "clock colour can go back to eye colour");
    phoneWrite("{\"c\":\"clock\",\"style\":9}"); run(100);
    CHECK(S.clkStyle == 7, "bad style number is clamped");
    // game frames for the preview pictures
    const char* picks[] = {"rock", "paper", "scissors"};
    for (int i = 0; i < 3; i++) {
      char cmd[64]; snprintf(cmd, sizeof cmd, "{\"c\":\"rps\",\"v\":\"%s\"}", picks[i]);
      int sw0 = g_servoWrites;
      phoneWrite(cmd); run(220);
      if (i == 0) CHECK(g_servoWrites > sw0, "robot's body bobs along with the game beats");
      { char nm[64]; snprintf(nm, sizeof nm, "/tmp/frames/rpsanim_shake_%d.txt", i);
        FILE* o = fopen(nm, "w"); if (o) { fputs((g_directDraw ? g_ops : g_frames.back()).c_str(), o); fclose(o); } }
      run(1880);   // mid flip
      { char nm[64]; snprintf(nm, sizeof nm, "/tmp/frames/rpsanim_pop_%d.txt", i);
        FILE* o = fopen(nm, "w"); if (o) { fputs((g_directDraw ? g_ops : g_frames.back()).c_str(), o); fclose(o); } }
      run(800);
      char nm[64]; snprintf(nm, sizeof nm, "/tmp/frames/rpsanim_final_%s_%s.txt", rpsBot, rpsRes);
      FILE* o = fopen(nm, "w"); if (o) { fputs((g_directDraw ? g_ops : g_frames.back()).c_str(), o); fclose(o); }
      run(3500);
    }
    phoneWrite("{\"c\":\"clock\",\"style\":1,\"h24\":false,\"sec\":true,\"date\":true}"); run(2000);
  }

  // ---- firmware update over Bluetooth ----
  {
    printf("== firmware update from the app\n");
    if (!ble.connected()) { phoneConnect(); run(200); }
    { phoneWrite("{\"c\":\"get\"}"); run(50); JsonDocument c = lastOf("cfg");
      CHECK(c["ota"] == 0x140000, "robot tells the app it can be updated (update slot size)"); }
    CHECK(chr(BLE_OTA_UUID) != nullptr, "update data channel exists");
    phoneWrite("{\"c\":\"ota_status\",\"id\":777}"); run(20);
    CHECK(lastOf("ack")["id"] == 777, "update commands get a receipt too (no false 'link problem')");

    auto img = makeImage(612345, 3);
    ESP.restarted = false;
    std::string r = phoneSendsFirmware(img, 0, 0);
    printf("     result: %s, flash %zu of %zu bytes\n", r.c_str(), g_flashImage.size(), img.size());
    CHECK(r == "done" && g_flashImage == img, "clean update: every byte arrives in flash in order");
    CHECK(otaFresh(), "robot remembers it was just updated (for the safety check)");
    run(300);
    { std::string f = g_directDraw ? g_ops : g_frames.back();
      CHECK(f.find("txt:UPDATED") != std::string::npos, "screen shows UPDATED"); }
    run(2000);
    CHECK(ESP.restarted, "robot restarts into the new firmware");
    restartAt = 0; ESP.restarted = false; run(100);

    int lost = 0;
    auto img2 = makeImage(250000, 9);
    r = phoneSendsFirmware(img2, 3, 3, 240, 0xFFFFFFFF, &lost);
    CHECK(r == "done" && g_flashImage == img2, "3% packets lost + 3% doubled: still a perfect copy");
    printf("     (%d packets were dropped and resent, %d gap answers)\n", lost, g_gapAnswers);
    CHECK(g_gapAnswers > 0, "robot answers a gap at once, tagged with the packet that showed it");
    restartAt = 0; run(100);

    auto img3 = makeImage(80000, 4);
    r = phoneSendsFirmware(img3, 0, 0, 16);                     // phone stuck at the smallest packet size
    CHECK(r == "done" && g_flashImage == img3, "works with tiny 20-byte Bluetooth packets too");
    restartAt = 0; run(100);

    ESP.restarted = false;
    r = phoneSendsFirmware(img3, 0, 0, 240, 12345);
    CHECK(r.rfind("error:checksum", 0) == 0 && !restartAt, "damaged file (wrong checksum) is refused, old firmware kept");
    run(300);
    { std::string f = g_directDraw ? g_ops : g_frames.back(); CHECK(f.find("UPDATE FAILED") != std::string::npos, "screen says UPDATE FAILED"); }
    run(7000);

    auto bad = img3; bad[0] = 0x00;
    r = phoneSendsFirmware(bad, 0, 0);
    CHECK(r.rfind("error:", 0) == 0 && !restartAt, "file that is not ESP32 firmware is refused");
    run(7000);

    r = phoneSendsFirmware(makeImage(0x140000 + 1, 5), 0, 0);
    CHECK(r.rfind("error:", 0) == 0, "file bigger than the update slot is refused before sending");

    g_updateWriteFailAt = 30000;
    r = phoneSendsFirmware(img3, 0, 0);
    CHECK(r.rfind("error:", 0) == 0 && !restartAt, "flash write error is reported, no restart");
    g_updateWriteFailAt = -1; run(7000);

    // phone goes quiet in the middle
    { size_t m = g_sent.size();
      char cmd[80]; snprintf(cmd, sizeof cmd, "{\"c\":\"ota_begin\",\"size\":%zu,\"crc\":%u}", img3.size(), crcOf(img3));
      phoneWrite(cmd); run(20);
      std::vector<uint8_t> pkt(244, 0); pkt[4] = 0xE9; otaWrite(pkt.data(), pkt.size()); run(100);
      phoneWrite("{\"c\":\"mood\",\"v\":\"angry\"}"); run(50);
      CHECK(ota.active() && eyes.mood() != M_ANGRY, "other commands are ignored while updating");
      run(31000);
      JsonDocument a = lastOta(m);
      CHECK(!ota.active() && a["s"] == "error", "update gives up after 30 s of silence and says why"); }
    run(7000);

    // phone disconnects in the middle
    { char cmd[80]; snprintf(cmd, sizeof cmd, "{\"c\":\"ota_begin\",\"size\":%zu,\"crc\":%u}", img3.size(), crcOf(img3));
      phoneWrite(cmd); run(20);
      while (g_conns > 0) phoneDisconnect();
      run(100);
      CHECK(!ota.active() && !restartAt, "update is cancelled if the phone disconnects (old firmware kept)");
      phoneConnect(); run(7000); }

    // no update slot (flashed with a 'no OTA' partition scheme)
    g_slotSize = 0;
    r = phoneSendsFirmware(img3, 0, 0);
    CHECK(r.find("USB") != std::string::npos, "no update slot: app is told to flash once by USB");
    g_slotSize = 0x140000; run(7000);

    // safety after an update
    bootConfirmed = false; g_runState = ESP_OTA_IMG_PENDING_VERIFY; g_markedValid = 0; setOtaFresh(true);
    run(200);
    CHECK(g_markedValid == 1 && !otaFresh(), "new firmware is confirmed once it runs fine with Bluetooth");
    setOtaFresh(true); g_bootSwitched = 0; ESP.restarted = false; rtcMagic = 0;
    g_resetReason = ESP_RST_PANIC; bootGuard(); bootGuard();
    CHECK(g_bootSwitched == 0, "one or two crashes: no rollback yet");
    bootGuard();
    CHECK(g_bootSwitched == 1 && ESP.restarted, "3 crashes in a row after an update: goes back to the old firmware");
    setOtaFresh(false); g_bootSwitched = 0; ESP.restarted = false; rtcCrashes = 0;
    bootGuard(); bootGuard(); bootGuard();
    CHECK(g_bootSwitched == 0, "crashes without a recent update never switch firmware");
    g_resetReason = ESP_RST_POWERON; rtcCrashes = 0;
    phoneWrite("{\"c\":\"mood\",\"v\":\"happy\"}"); run(100);
    CHECK(eyes.mood() == M_HAPPY, "robot works normally again after the update tests");
  }

  // ---- MechNerve start-up logo ----
  {
    printf("== start-up logo\n");
    printf("     %d frames in %u ms (%.0f fps)\n", g_splashFrames, (unsigned)(g_splashLast - g_splashFirst),
           g_splashFrames * 1000.0 / std::max<uint32_t>(1, g_splashLast - g_splashFirst));
    CHECK(g_splashFrames >= 60, "start-up logo plays as a smooth animation (60+ frames)");
    CHECK(g_splashLast - g_splashFirst >= 3800 && g_splashLast - g_splashFirst <= 4300, "start-up logo lasts about 4 seconds");
    bool black = true; for (int i = 0; i < 240 * 240; i++) if (g_panelFB[i]) { black = false; break; }
    CHECK(black, "start-up logo ends on a black screen (no left-over pixels before the eyes)");
    // render the middle of the sequence directly and look for the logo's colours
    uint16_t row[240]; int gear = 0, nerve = 0, text = 0;
    splash::Frame f = splash::frameAt(2900, 100);
    for (int y = 0; y < 240; y++) { splash::renderRow(f, y, row);
      for (int x = 0; x < 240; x++) { uint16_t c = row[x]; int r = c >> 11, g = (c >> 5) & 63, b = c & 31;
        if (y < 154 && c && b > r + 8) nerve++; else if (y < 154 && c) gear++; else if (y >= 160 && c) text++; } }
    printf("     at 2.9 s: %d metal, %d cyan, %d text pixels\n", gear, nerve, text);
    CHECK(gear > 2000 && nerve > 1500 && text > 300, "logo, nerves and MECHNERVE / SOLUTIONS all visible at 2.9 s");
    phoneWrite("{\"c\":\"set\",\"boot\":false}"); run(2000);
    Settings t3; store.load(t3);
    CHECK(!t3.bootLogo && lastOf("cfg")["boot"] == false, "start-up logo can be switched off from the app (saved)");
    phoneWrite("{\"c\":\"set\",\"boot\":true}"); run(2000);
  }

  // ---- dance: on the beat, full size, balanced, smooth ----
  {
    printf("== dance balance\n");
    phoneWrite("{\"c\":\"mode\",\"v\":\"pet\"}"); run(3000);
    phoneWrite("{\"c\":\"move\",\"v\":\"dance\"}"); run(20);
    auto deg = [](int i) { return (g_servoUs[i] - 500) * 180.0 / 1900.0 - 90 - S.trim[i]; };   // exact angle
    double prev[4]; for (int i = 0; i < 4; i++) prev[i] = deg(i);
    double maxStep = 0, maxHip = 0, maxAnk = 0, maxSlide = 0, maxBob = 0, hipDiff = 0;
    double loop = 0, loopAbs = 0;   // hip/ankle loop area: it is what makes the robot travel
    int ms = 0, big = 0, n = 0, holds = 0; bool still = false;
    FILE* dump = getenv("DANCE_DUMP") ? fopen("/tmp/dance.csv", "w") : nullptr;
    while (motion.busy() && ms < 60000) {
      run(20); ms += 20; n++;
      double d[4], step = 0;
      double slidePrev = (prev[2] + prev[3]) / 2;
      for (int i = 0; i < 4; i++) { d[i] = deg(i); step = std::max(step, fabs(d[i] - prev[i])); prev[i] = d[i]; }
      double dl = (d[0] + d[1]) / 2 * ((d[2] + d[3]) / 2 - slidePrev);   // turn x change of slide
      loop += dl; loopAbs += fabs(dl);
      maxStep = std::max(maxStep, step);
      maxHip = std::max(maxHip, std::max(fabs(d[0]), fabs(d[1])));
      maxAnk = std::max(maxAnk, std::max(fabs(d[2]), fabs(d[3])));
      maxSlide = std::max(maxSlide, fabs(d[2] + d[3]) / 2);      // ankles together: body slides sideways
      maxBob = std::max(maxBob, fabs(d[2] - d[3]) / 2);          // ankles mirrored: body bobs up
      hipDiff = std::max(hipDiff, fabs(d[0] - d[1]));
      if (std::max(std::max(fabs(d[0]), fabs(d[1])), std::max(fabs(d[2]), fabs(d[3]))) >= 7) big++;
      bool nowStill = step < 0.05 && std::max(fabs(d[0]), fabs(d[2])) > 5;   // holding a pose
      if (nowStill && !still) holds++;
      still = nowStill;
      if (dump) fprintf(dump, "%d,%.2f,%.2f,%.2f,%.2f\n", ms, d[0], d[1], d[2], d[3]);
    }
    if (dump) fclose(dump);
    printf("     dance %.1f s: biggest step %.1f deg/20 ms, hips %.1f, ankles %.1f (slide %.1f, bob %.1f), "
           "full-size %d%% of the time, %d held poses\n", ms / 1000.0, maxStep, maxHip, maxAnk, maxSlide, maxBob,
           100 * big / std::max(1, n), holds);
    printf("     travel: net loop %.0f of %.0f total (0 = ends where it started)\n", loop, loopAbs);
    CHECK(fabs(loop) < 0.05 * loopAbs, "dance ends where it started: every travelling step is walked back");
    CHECK(ms > 15000 && ms < 40000, "dance plays to the end and stops by itself");
    CHECK(maxStep <= 4.2, "dance is smooth: no servo moves more than 4 deg in 20 ms (200 deg/s cap, eased)");
    CHECK(maxAnk <= 13.5 && maxSlide <= 13.5 && maxBob <= 12.5, "ankles stay small: feet stay flat on the floor");
    CHECK(maxHip <= 18.5 && hipDiff < 0.5, "hips always turn together (weight stays between the feet)");
    CHECK(100 * big / std::max(1, n) >= 60, "moves run at full size most of the time (2.4 faded them to half)");
    CHECK(holds >= 15, "moves hit a pose on the beat and hold it (not one mushy sine)");
    bool home = true; for (int i = 0; i < 4; i++) if (g_servo[i] != 90 + S.trim[i]) home = false;
    CHECK(home && g_servoAttached == 4, "after the dance he stands straight and keeps holding");
  }

  // ---- clock background picture ----
  {
    printf("== clock background picture\n");
    phoneWrite("{\"c\":\"get\"}"); run(50);
    CHECK(lastOf("clk")["bgok"] == true && lastOf("clk")["bg"] == false, "robot says it can store a clock picture (none yet)");
    std::vector<uint8_t> pic(240 * 240 * 2);
    for (size_t i = 0; i < pic.size(); i += 2) { uint16_t c = (uint16_t)(0x1234 + i * 7); pic[i] = c & 255; pic[i + 1] = c >> 8; }
    ESP.restarted = false;
    std::string r = phoneSendsFirmware(pic, 2, 2, 240, 0xFFFFFFFF, nullptr, "bg");
    CHECK(r == "done" && g_files["/clockbg.bin"] == pic, "240x240 picture arrives intact (2% packets lost) and is saved");
    CHECK(!g_files.count("/clockbg.tmp"), "no temporary file left behind");
    run(400);
    CHECK(!ESP.restarted && !restartAt, "a picture never restarts the robot");
    CHECK(mode == MODE_CLOCK && lastOf("clk")["bg"] == true, "robot jumps to the clock with the new picture");
    Settings t4; run(500); store.load(t4);
    CHECK(t4.clkBg, "picture setting saved (survives power off)");
    // the clock is drawn OVER the picture: a clock pixel wins, an empty pixel shows the picture
    canvas->getFramebuffer()[0] = 0; canvas->getFramebuffer()[240 * 120 + 120] = 7; canvas->getColorIndex()[7] = 0xF800;
    redrawAll = true; run(1100);
    uint16_t want0 = pic[0] | (pic[1] << 8);
    CHECK(g_directDraw || (g_panelFB[0] == want0 && g_panelFB[240 * 120 + 120] == 0xF800),
          "screen = clock on top of the picture (plain clock if there is no screen buffer)");
    canvas->getFramebuffer()[240 * 120 + 120] = 0;
    // refused: wrong size, damaged data (old picture kept)
    r = phoneSendsFirmware(std::vector<uint8_t>(1000, 1), 0, 0, 240, 0xFFFFFFFF, nullptr, "bg");
    CHECK(r.find("240") != std::string::npos, "picture of the wrong size is refused");
    run(5000);
    r = phoneSendsFirmware(pic, 0, 0, 240, 777, nullptr, "bg");
    CHECK(r.rfind("error:checksum", 0) == 0 && g_files["/clockbg.bin"] == pic && !g_files.count("/clockbg.tmp"),
          "damaged picture refused, the previous picture is kept");
    run(5000);
    phoneWrite("{\"c\":\"bg_clear\"}"); run(600);
    store.load(t4);
    CHECK(!g_files.count("/clockbg.bin") && !t4.clkBg && lastOf("clk")["bg"] == false, "picture can be removed (plain clock again)");
    g_fsMountOk = false;   // (only checks the message; fsOk was decided at start-up)
    auto fw = makeImage(50000, 21);
    r = phoneSendsFirmware(fw, 0, 0);
    CHECK(r == "done" && g_flashImage == fw, "firmware updates still work after picture transfers");
    restartAt = 0; ESP.restarted = false; run(100);
    phoneWrite("{\"c\":\"mode\",\"v\":\"pet\"}"); run(200);
  }

  if (getenv("RPS_DUMP")) {    // frames for a preview video of the game animation
    phoneWrite("{\"c\":\"mode\",\"v\":\"pet\"}"); run(500);
    phoneWrite("{\"c\":\"rps\",\"v\":\"rock\"}");
    for (int k = 0; k < 135; k++) { run(40); char nm[64]; snprintf(nm, sizeof nm, "/tmp/rpsvid/f%03d.txt", k);
      FILE* o = fopen(nm, "w"); if (o) { fputs((g_directDraw ? g_ops : g_frames.back()).c_str(), o); fclose(o); } }
  }

  if (getenv("LEGS_DUMP")) {   // leg check screens
    for (int j = 0; j < 6; j++) { char cmd[64]; snprintf(cmd, sizeof cmd, "{\"c\":\"legtest\",\"i\":%d,\"deg\":20}", j);
      phoneWrite(cmd); run(1300); char nm[64]; snprintf(nm, sizeof nm, "/tmp/legs%d.txt", j);
      FILE* o = fopen(nm, "w"); if (o) { fputs((g_directDraw ? g_ops : g_frames.back()).c_str(), o); fclose(o); } run(3000); }
  }

  if (getenv("DANCEFACE_DUMP")) {   // the dancing face, for a quick look
    phoneWrite("{\"c\":\"mode\",\"v\":\"pet\"}"); run(3000);
    phoneWrite("{\"c\":\"move\",\"v\":\"dance\"}");
    for (int k = 0; k < 400; k++) { run(40); char nm[64]; snprintf(nm, sizeof nm, "/tmp/dancevid/f%03d.txt", k);
      FILE* o = fopen(nm, "w"); if (o) { fputs((g_directDraw ? g_ops : g_frames.back()).c_str(), o); fclose(o); } }
  }

  if (getenv("WALK_DUMP")) {   // servo angles while walking, for a preview video
    FILE* o = fopen("/tmp/walk.csv", "w");
    phoneWrite("{\"c\":\"mode\",\"v\":\"pet\"}"); run(3000);
    const char* moves[] = {"{\"c\":\"move\",\"v\":\"fwd\",\"n\":4}", "{\"c\":\"move\",\"v\":\"left\",\"n\":2}",
                           "{\"c\":\"move\",\"v\":\"right\",\"n\":2}", "{\"c\":\"move\",\"v\":\"back\",\"n\":2}"};
    const char* names[] = {"walk forward", "turn left", "turn right", "walk back"};
    uint32_t t = 0;
    for (int m = 0; m < 4; m++) {
      phoneWrite(moves[m]);
      int quiet = 0;
      for (int k = 0; k < 3000 && quiet < 15; k++) {
        run(20); t += 20;
        fprintf(o, "%u,%s,%d,%d,%d,%d\n", t, names[m], g_servo[0] - 90 - S.trim[0], g_servo[1] - 90 - S.trim[1],
                g_servo[2] - 90 - S.trim[2], g_servo[3] - 90 - S.trim[3]);
        quiet = motion.busy() ? 0 : quiet + 1;
      }
    }
    fclose(o);
  }
  printf("\n%d passed, %d failed\n", passes, fails);
  return fails ? 1 : 0;
}

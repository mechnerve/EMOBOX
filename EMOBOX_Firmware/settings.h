// ============================================================================
//  EMOBOX - settings saved in flash (survive power off)
// ============================================================================
#pragma once
#include <Arduino.h>
#include <Preferences.h>

struct Settings {
  char     name[21]  = "EMOBOX";
  uint32_t eyeColor  = 0x33E0FF;   // RGB
  uint8_t  eyeSize   = 100;        // 60..130 %
  uint8_t  bright    = 85;         // 10..100 %
  uint8_t  sleepMin  = 10;         // minutes without activity before sleep, 0 = never
  bool     idleAnim  = true;       // look around, blink, little moods on its own
  bool     autoMove  = false;      // small wiggles on its own while in pet mode
  bool     notifOn   = true;       // show phone notifications
  uint8_t  notifSec  = 8;          // how long a notification stays on screen
  uint8_t  walkSpeed = 2;          // 1 slow, 2 normal, 3 fast
  int16_t  tzMin     = 330;        // time-zone offset from UTC in minutes (India = 330)
  int8_t   trim[4]   = {0, 0, 0, 0};  // servo trims, degrees (-30..30)
  // clock screen
  uint8_t  clkStyle  = 1;          // 0 digital, 1 classic, 2 minimal, 3 ring, 4 eyes, 5 rings, 6 flip, 7 roman
  bool     clk24     = false;      // 24-hour time (digital styles)
  bool     clkSec    = true;       // show seconds
  bool     clkDate   = true;       // show the date
  uint32_t clkCol    = 0;          // clock colour RGB, 0 = same as the eyes
  bool     bootLogo  = true;       // MechNerve start-up animation
  bool     clkBg     = false;      // show the user's picture behind the clock
  uint8_t  servoRev  = 0;          // bit i: servo i turns the other way (set by the leg check)
  bool     legsOk    = false;      // leg check passed: walking and dancing allowed
};

class SettingsStore {
 public:
  void load(Settings& s) {
    Preferences p;
    if (!p.begin("emobox", true)) return;          // first boot: keep defaults
    String n = p.getString("name", s.name);
    strlcpy(s.name, n.c_str(), sizeof(s.name));
    s.eyeColor  = p.getUInt("col", s.eyeColor);
    s.eyeSize   = p.getUChar("size", s.eyeSize);
    s.bright    = p.getUChar("bright", s.bright);
    s.sleepMin  = p.getUChar("sleep", s.sleepMin);
    s.idleAnim  = p.getBool("idle", s.idleAnim);
    s.autoMove  = p.getBool("auto", s.autoMove);
    s.notifOn   = p.getBool("notif", s.notifOn);
    s.notifSec  = p.getUChar("nsec", s.notifSec);
    s.walkSpeed = p.getUChar("speed", s.walkSpeed);
    s.tzMin     = p.getShort("tz", s.tzMin);
    s.clkStyle  = min<uint8_t>(p.getUChar("cst", s.clkStyle), 7);
    s.clk24     = p.getBool("c24", s.clk24);
    s.clkSec    = p.getBool("csec", s.clkSec);
    s.clkDate   = p.getBool("cdate", s.clkDate);
    s.clkCol    = p.getUInt("ccol", s.clkCol);
    s.bootLogo  = p.getBool("boot", s.bootLogo);
    s.clkBg     = p.getBool("cbg", s.clkBg);
    s.servoRev  = p.getUChar("srev", s.servoRev) & 0x0F;
    s.legsOk    = p.getBool("legok", s.legsOk);
    if (p.getBytesLength("trim") == sizeof(s.trim)) p.getBytes("trim", s.trim, sizeof(s.trim));
    p.end();
  }

  void save(const Settings& s) {
    Preferences p;
    if (!p.begin("emobox", false)) return;
    p.putString("name", s.name);
    p.putUInt("col", s.eyeColor);
    p.putUChar("size", s.eyeSize);
    p.putUChar("bright", s.bright);
    p.putUChar("sleep", s.sleepMin);
    p.putBool("idle", s.idleAnim);
    p.putBool("auto", s.autoMove);
    p.putBool("notif", s.notifOn);
    p.putUChar("nsec", s.notifSec);
    p.putUChar("speed", s.walkSpeed);
    p.putShort("tz", s.tzMin);
    p.putBytes("trim", s.trim, sizeof(s.trim));
    p.putUChar("cst", s.clkStyle);
    p.putBool("c24", s.clk24);
    p.putBool("csec", s.clkSec);
    p.putBool("cdate", s.clkDate);
    p.putUInt("ccol", s.clkCol);
    p.putBool("boot", s.bootLogo);
    p.putBool("cbg", s.clkBg);
    p.putUChar("srev", s.servoRev);
    p.putBool("legok", s.legsOk);
    p.end();
  }

  void factoryReset() {
    Preferences p;
    if (p.begin("emobox", false)) { p.clear(); p.end(); }
  }
};

// ============================================================================
//  EMOBOX - MechNerve Solutions start-up sequence (about 4 seconds)
//
//   0.0 s  power-on: a light ring opens from the centre to the edge of the screen
//   0.35 s the metal gear slides in from the left, the nerve circuit from the right
//   1.3 s  a signal pulse runs along the nerve lines, a glint sweeps over the gear
//   2.0 s  "MECHNERVE" is revealed left to right, then "SOLUTIONS" fades in
//   3.5 s  everything fades out and the robot opens its eyes
//
//  Drawn straight on the panel, 4 rows at a time (no screen buffer, ~2 KB of
//  stack), integer maths only (the ESP32-C3 has no floating-point unit), so it
//  runs at ~25 frames per second. The artwork is in splash_data.h, generated
//  from assets/mechnerve_logo.png by tools/make_splash.py.
// ============================================================================
#pragma once
#include <Arduino.h>
#include <Arduino_GFX_Library.h>
#include "splash_data.h"

namespace splash {

static const uint32_t DURATION = 3950;          // ms
static const int SCREEN = 240;
static const int LX = (SCREEN - LOGO_W) / 2, LY = 24;          // logo position
static const int WX = (SCREEN - WORD_W) / 2, WY = 164;         // "MECHNERVE"
static const int SX = (SCREEN - SUB_W) / 2,  SY = 189;         // "SOLUTIONS"
static const uint16_t CYAN = ((56 >> 3) << 11) | ((214 >> 2) << 5) | (248 >> 3);

// colour helpers (RGB565): scale by k/256, then mix towards white by w/256
static inline uint16_t shade(uint16_t c, int k, int w) {
  int r = (c >> 11) & 31, g = (c >> 5) & 63, b = c & 31;
  if (k < 256) { r = r * k >> 8; g = g * k >> 8; b = b * k >> 8; }
  if (w > 0) { r += (31 - r) * w >> 8; g += (63 - g) * w >> 8; b += (31 - b) * w >> 8; }
  return (uint16_t)((r << 11) | (g << 5) | b);
}
static inline uint16_t add(uint16_t a, uint16_t c) {
  int r = ((a >> 11) & 31) + ((c >> 11) & 31), g = ((a >> 5) & 63) + ((c >> 5) & 63), b = (a & 31) + (c & 31);
  return (uint16_t)((r > 31 ? 31 : r) << 11 | (g > 63 ? 63 : g) << 5 | (b > 31 ? 31 : b));
}
static inline int lum(uint16_t c) { return ((c >> 11) & 31) * 2 + ((c >> 5) & 63) + (c & 31) * 2; }
// 0..256 progress of t between a and b, and an ease-out curve of it
static inline int prog(uint32_t t, uint32_t a, uint32_t b) {
  return t <= a ? 0 : t >= b ? 256 : (int)((t - a) * 256 / (b - a));
}
static inline int easeOut(int p) {           // 1 - (1-p)^3, all in /256
  int q = 256 - p;
  return 256 - (q * q / 256) * q / 256;
}

struct Frame {
  int ringR, ringA, bezelA;                    // ring radius (px*16), brightness
  int gearDx, gearK, nerveDx, nerveK;          // slide offsets (px), brightness /256
  int pulse; bool pulseOn;                     // signal front, in nerve-distance units
  int glint; bool glintOn;                     // glint band position (x + y)
  int wipe, subK, globalK, bright;             // wordmark reveal x, sub/overall brightness
};

static Frame frameAt(uint32_t t, int brightPct) {
  Frame f;
  int e = easeOut(prog(t, 0, 700));
  f.ringR = e * 116 * 16 / 256;
  f.ringA = 255 - prog(t, 450, 900);           // the opening ring fades at the edge...
  f.bezelA = prog(t, 500, 900) * 70 / 256;     // ...leaving a faint ring around the screen
  int g = easeOut(prog(t, 350, 1250)), n = easeOut(prog(t, 480, 1380));
  f.gearDx = -46 * (256 - g) / 256;  f.gearK = g;
  f.nerveDx = 46 * (256 - n) / 256;  f.nerveK = n;
  f.pulseOn = t >= 1300 && t < 2250;
  f.pulse = prog(t, 1300, 2150) * (NERVE_REACH + 40) / 256 - 10;
  f.glintOn = t >= 1550 && t < 2300;
  f.glint = prog(t, 1550, 2250) * (LOGO_W + LOGO_H + 40) / 256 - 20;
  f.wipe = prog(t, 2000, 2650) * (WORD_W + 24) / 256 - 12;
  f.subK = prog(t, 2450, 2900);
  f.globalK = 256 - prog(t, 3480, DURATION);
  f.bright = constrain(brightPct, 10, 100) * 256 / 100;
  return f;
}

// One row of the picture at time-frame f.
static void renderRow(const Frame& f, int y, uint16_t* out) {
  const int dy = y - 120;
  const int R = f.ringR;                       // ring radius in px*16
  for (int x = 0; x < SCREEN; x++) {
    uint16_t c = 0;
    const int dx = x - 120;
    const int d2 = dx * dx + dy * dy;          // distance^2 in px^2
    // ---- opening ring and the faint edge ring (no square roots: the distance to
    //      the ring is (d2 - r^2) / 2r, close enough for a few pixels each side)
    if (f.ringA > 0 && R > 16) {
      int r2 = (R * R) >> 8;                   // px^2
      int diff16 = ((d2 - r2) * 128) / R;      // (d2-r2)/(2r), in px*16
      if (diff16 < 0) diff16 = -diff16;
      if (diff16 < 40) {                       // within 2.5 px
        int a = f.ringA * (40 - diff16) / 40;
        c = add(c, shade(CYAN, a, diff16 < 12 ? 120 : 0));
      }
    }
    if (f.bezelA > 0) {
      int diff16 = ((d2 - 117 * 117) * 8) / 117;
      if (diff16 < 0) diff16 = -diff16;
      if (diff16 < 24) c = add(c, shade(CYAN, f.bezelA * (24 - diff16) / 24, 0));
    }
    // ---- logo: gear and nerve halves slide in separately
    const int ly = y - LY;
    if (ly >= 0 && ly < LOGO_H) {
      int gx = x - LX - f.gearDx;
      if (f.gearK > 0 && gx >= 0 && gx < LOGO_W) {
        int i = ly * LOGO_W + gx;
        if (logoKind[i] == 1) {
          int w = 0;
          if (f.glintOn) {                     // diagonal shine across the metal
            int d = gx + ly - f.glint; if (d < 0) d = -d;
            if (d < 10) w = (10 - d) * 11;
          }
          c = shade(logo[i], f.gearK, w);
        }
      }
      int nx = x - LX - f.nerveDx;
      if (f.nerveK > 0 && nx >= 0 && nx < LOGO_W) {
        int i = ly * LOGO_W + nx;
        if (logoKind[i] == 2) {
          int w = 0;
          if (f.pulseOn) {                     // the signal travelling along the nerves
            int d = nerveDist[i] - f.pulse; if (d < 0) d = -d;
            if (d < 10) w = (10 - d) * 20;
          }
          uint16_t n = shade(logo[i], f.nerveK, w);
          // while both halves are still sliding they can overlap: keep the brighter one
          if (!c || lum(n) >= lum(c)) c = n;
        }
      }
    }
    // ---- wordmark, revealed left to right with a soft bright edge
    const int wy = y - WY;
    if (wy >= 0 && wy < WORD_H && f.wipe > -12) {
      int wx = x - WX;
      if (wx >= 0 && wx < WORD_W) {
        int ahead = f.wipe - wx;               // >0: already revealed
        if (ahead > -12) {
          int k = ahead >= 0 ? 256 : (12 + ahead) * 256 / 12;
          int w = (ahead > -12 && ahead < 6 && f.wipe < WORD_W + 6) ? 90 : 0;
          uint16_t p = word[wy * WORD_W + wx];
          if (p) c = shade(p, k, w);
        }
      }
    }
    const int sy = y - SY;
    if (sy >= 0 && sy < SUB_H && f.subK > 0) {
      int sx = x - SX;
      if (sx >= 0 && sx < SUB_W) { uint16_t p = sub[sy * SUB_W + sx]; if (p) c = shade(p, f.subK, 0); }
    }
    // ---- overall fade and the user's brightness setting
    int k = f.globalK * f.bright >> 8;
    out[x] = (k >= 256 || c == 0) ? c : shade(c, k, 0);
  }
}

// Plays the whole sequence on the panel. Returns after DURATION ms.
static void play(Arduino_GFX* out, int brightPct) {
  static const int BAND = 4;
  uint16_t buf[SCREEN * BAND];
  uint32_t t0 = millis();
  while (true) {
    uint32_t t = millis() - t0;
    if (t > DURATION) t = DURATION;
    Frame f = frameAt(t, brightPct);
    for (int y = 0; y < SCREEN; y += BAND) {
      for (int r = 0; r < BAND; r++) renderRow(f, y + r, buf + r * SCREEN);
      out->draw16bitRGBBitmap(0, y, buf, SCREEN, BAND);
    }
    if (t >= DURATION) break;
    delay(1);                                  // let the idle task run (watchdog)
  }
  out->fillScreen(0x0000);
}

}  // namespace splash

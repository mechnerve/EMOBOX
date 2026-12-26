// ============================================================================
//  EMOBOX - face renderer for the 240x240 round GC9A01 screen
//  Draws into an off-screen canvas (no flicker). Moods, blinking, looking around.
//  Mood changes happen behind a quick blink, eyes move with a soft spring, and
//  drawFace() reports which rows it touched so only that band is sent to the screen.
// ============================================================================
#pragma once
#include <Arduino.h>
#include <Arduino_GFX_Library.h>
#include "config.h"

enum Mood : uint8_t { M_NEUTRAL, M_HAPPY, M_SAD, M_ANGRY, M_SLEEPY, M_SURPRISED, M_LOVE, M_EXCITED, M_COUNT };
static const char* const MOOD_NAMES[M_COUNT] = {"neutral", "happy", "sad", "angry", "sleepy", "surprised", "love", "excited"};

inline Mood moodFromName(const char* n) {
  for (int i = 0; i < M_COUNT; i++) if (strcmp(n, MOOD_NAMES[i]) == 0) return (Mood)i;
  return M_NEUTRAL;
}

class Eyes {
 public:
  void begin(Arduino_GFX* canvas) { c_ = canvas; nextBlink_ = millis() + 2000; nextLook_ = millis() + 1500; }

  void setColor(uint32_t rgb) { rgb_ = rgb; }
  void setSize(uint8_t pct) { size_ = constrain(pct, 60, 130); }
  void setBrightness(uint8_t pct) { bright_ = constrain(pct, 10, 100); }
  void setMood(Mood m, uint32_t holdMs = 0) {
    uint32_t now = millis();
    moodUntil_ = holdMs ? now + holdMs : 0;
    if (m == target()) return;
    // change mood behind a quick blink: eyes close, swap, open again
    pending_ = m; hasPending_ = true; swapAt_ = now + 85;
    if (now - blinkStart_ > 220) blinkStart_ = now;
  }
  Mood mood() const { return target(); }
  // rows touched by the last drawFace() (inclusive)
  int bandTop() const { return bandY0_; }
  int bandBottom() const { return bandY1_; }
  void setIdle(bool on) { idle_ = on; }
  void lookAt(float x, float y) { tx_ = constrain(x, -1.f, 1.f); ty_ = constrain(y, -1.f, 1.f); nextLook_ = millis() + 2500; }
  void blink() { blinkStart_ = millis(); }
  // While dancing: beat position (beats since the start, -1 = not dancing) and
  // how far the body is slid sideways (-1..1). The eyes hop to the beat.
  void setDance(float beat, float lean) { beat_ = beat; lean_ = lean; }

  uint16_t color(uint32_t rgb, int pctExtra = 100) const {
    int k = bright_ * pctExtra / 100;
    return c_->color565(((rgb >> 16) & 255) * k / 100, ((rgb >> 8) & 255) * k / 100, (rgb & 255) * k / 100);
  }

  // ---- main face ----------------------------------------------------------
  void drawFace() {
    uint32_t now = millis();
    if (moodUntil_ && now > moodUntil_) { moodUntil_ = 0; setMood(M_NEUTRAL); }
    if (hasPending_ && (int32_t)(now - swapAt_) >= 0) { mood_ = pending_; hasPending_ = false; }

    // automatic blinking (sometimes a double blink) and looking around
    if (now > nextBlink_) {
      blinkStart_ = now;
      nextBlink_ = (random(5) == 0) ? now + 260 : now + random(2200, 6000);
    }
    if (idle_ && now > nextLook_) {
      tx_ = random(-100, 101) / 100.0f; ty_ = random(-60, 61) / 100.0f;
      if (random(3) == 0) { tx_ = 0; ty_ = 0; }
      nextLook_ = now + random(1200, 4000);
    }
    if (beat_ >= 0) { tx_ = 0; ty_ = 0; }       // dancing: look straight ahead
    // soft spring: quick glance, small overshoot, settle
    vx_ = vx_ * 0.55f + (tx_ - gx_) * 0.28f;  vy_ = vy_ * 0.55f + (ty_ - gy_) * 0.28f;
    gx_ += vx_; gy_ += vy_;
    // tiny random flicks so the eyes never look frozen
    float jx = idle_ ? sinf(now / 730.0f) * 0.09f : 0, jy = idle_ ? sinf(now / 1130.0f) * 0.08f : 0;
    // slow "breathing" of the eye height (about 4 s per breath)
    float breath = 1.0f + sinf(now / 640.0f) * 0.06f;

    float blinkK = 1.0f;                       // 1 open .. 0 closed, eased
    uint32_t bt = now - blinkStart_;
    if (bt < 85)       blinkK = 0.5f + 0.5f * cosf(PI * bt / 85.0f);
    else if (bt < 205) blinkK = 0.5f - 0.5f * cosf(PI * (bt - 85) / 120.0f);
    blinkK = max(blinkK, 0.06f);

    c_->fillScreen(0x0000);
    float s = size_ / 100.0f;
    int w = int(58 * s), h = int(72 * s * breath), r = int(20 * s);
    int gap = int(22 * s);
    int ox = int((gx_ + jx) * 22), oy = int((gy_ + jy) * 16);
    int bounce = (mood_ == M_EXCITED) ? int(sinf(now / 90.0f) * 6) : 0;
    bool dancing = beat_ >= 0;
    float bu = dancing ? beat_ - floorf(beat_) : 0;
    if (dancing) {
      // hop up between beats, land ON the beat with a little squash, lean with the body
      bounce = -int(12 * sinf(PI * bu));
      float sq = bu < 0.22f ? 1.0f - bu / 0.22f : 0.0f;
      sq = sq * sq;
      h = int(h * (1.0f - 0.22f * sq)); w = int(w * (1.0f + 0.10f * sq));
      ox += int(lean_ * 10);
      blinkK = 1.0f;                           // no blinking mid-dance
    }
    if (mood_ == M_SURPRISED) { w = int(w * 1.15f); h = int(h * 1.15f); r = w / 2; }
    if (mood_ == M_SLEEPY) blinkK = min(blinkK, 0.45f);

    uint16_t col = color(rgb_);
    bandY0_ = SCREEN_H; bandY1_ = 0;
    for (int side = -1; side <= 1; side += 2) {
      int cx = SCREEN_W / 2 + side * (w / 2 + gap / 2) + ox;
      int cy = SCREEN_H / 2 + oy + bounce;
      if (mood_ == M_LOVE) {
        int hr = int(30 * s);
        drawHeart(cx, cy, hr, c_->color565(255 * bright_ / 100, 40 * bright_ / 100, 110 * bright_ / 100));
        markBand(cy - hr - 8, cy + hr + 10);
        continue;
      }
      int eh = max(4, int(h * blinkK));
      int x0 = cx - w / 2, y0 = cy - eh / 2;
      markBand(y0 - 3, y0 + eh + 3);
      c_->fillRoundRect(x0, y0, w, eh, min(r, eh / 2), col);
      // mood "eyelids" are black shapes drawn over the eye
      switch (mood_) {
        case M_HAPPY: case M_EXCITED:
          c_->fillEllipse(cx, y0 + eh + int(h * 0.18f), int(w * 0.75f), int(h * 0.5f), 0x0000); break;
        case M_SAD:      // droops towards the outside
          c_->fillTriangle(x0 - 2, y0 - 2, x0 + w + 2, y0 - 2, side < 0 ? x0 - 2 : x0 + w + 2, y0 + int(eh * 0.5f), 0x0000); break;
        case M_ANGRY:    // slants towards the middle
          c_->fillTriangle(x0 - 2, y0 - 2, x0 + w + 2, y0 - 2, side < 0 ? x0 + w + 2 : x0 - 2, y0 + int(eh * 0.5f), 0x0000); break;
        default: break;
      }
    }
    if (dancing) drawNotes(col, bandY0_);
  }

  // Two music notes that float up and fade, a new one every two beats.
  void drawNotes(uint16_t col, int eyeTop) {
    for (int k = 0; k < 2; k++) {
      float b = beat_ / 2.0f + k * 0.5f;
      int n = (int)floorf(b); float u = b - n;               // u: 0..1 life of this note
      int side = k ? 1 : -1;                                   // left and right take turns
      int x = SCREEN_W / 2 + side * (50 + int(6 * sinf(u * 6.0f))) - 5;   // above the eyes
      int y = eyeTop - 4 - int(u * 40);
      int k100 = int(100 * (u < 0.15f ? u / 0.15f : u > 0.7f ? (1 - u) / 0.3f : 1));
      if (k100 <= 3) continue;
      uint16_t c = color(rgb_, k100 * 80 / 100);
      c_->fillEllipse(x, y, 6, 5, c);                       // head
      c_->fillRoundRect(x + 4, y - 20, 3, 20, 1, c);        // stem
      c_->fillTriangle(x + 6, y - 20, x + 15, y - 12, x + 6, y - 13, c);   // flag
      markBand(y - 23, y + 7);
    }
  }

  // ---- sleeping face: closed eyes + floating z ------------------------------
  void drawSleep() {
    uint32_t now = millis();
    c_->fillScreen(0x0000);
    uint16_t col = color(rgb_, 45);
    float s = size_ / 100.0f;
    int w = int(58 * s), gap = int(22 * s);
    for (int side = -1; side <= 1; side += 2) {
      int cx = SCREEN_W / 2 + side * (w / 2 + gap / 2);
      c_->fillRoundRect(cx - w / 2, SCREEN_H / 2 + 6, w, 6, 3, col);
    }
    int k = (now / 40) % 100;
    c_->setTextColor(color(rgb_, 60));
    c_->setTextSize(2 + k / 50);
    c_->setCursor(150 + k / 4, 80 - k / 2);
    c_->print("z");
  }

  // ---- leg check -----------------------------------------------------------
  // The robot drawn from the front, as you see it when it faces you: its LEFT
  // leg is on YOUR right. The leg being tested glows and moves like the real one
  // should. j: 0 left hip, 1 right hip, 2 left ankle, 3 right ankle,
  // 4 both hips, 5 both ankles. a: that joint's angle now (degrees).
  void drawLegTest(int j, float a) {
    c_->fillScreen(0x0000);
    uint16_t acc = color(rgb_), dim = color(0xFFFFFF, 22), muted = color(0xFFFFFF, 55), body = color(0xFFFFFF, 14);
    centerText("LEG CHECK", 34, 2, muted);
    c_->fillRoundRect(78, 56, 84, 46, 12, body);                       // body
    c_->fillRoundRect(98, 66, 44, 26, 8, color(rgb_, 30));              // screen
    for (int leg = 0; leg < 2; leg++) {                                 // leg 0 = robot's left = your right
      int cx = leg == 0 ? 148 : 92;
      bool hip = (j == leg) || j == 4, ank = (j == leg + 2) || j == 5;
      uint16_t lc = (hip || ank) ? acc : dim;
      c_->fillRoundRect(cx - 9, 102, 18, 48, 5, hip ? acc : dim);       // leg
      // foot: tilts with the ankle; turns (gets narrower, seen from the front) with the hip
      float tilt = ank ? a * PI / 180 : 0;
      float half = hip ? 13 * fabsf(cosf(a * PI / 180 * 2.2f)) + 5 : 18;
      float ca = cosf(tilt), sa = sinf(tilt);
      auto P = [&](float x, float y, float& ox, float& oy) { ox = cx + x * ca - y * sa; oy = 156 + x * sa + y * ca; };
      float x1, y1, x2, y2, x3, y3, x4, y4;
      P(-half, -6, x1, y1); P(half, -6, x2, y2); P(half, 6, x3, y3); P(-half, 6, x4, y4);
      quad(x1, y1, x2, y2, x3, y3, x4, y4, ank ? acc : lc);
      if (hip) {                                                        // turning arrows under the foot
        for (int s = -1; s <= 1; s += 2) {
          int ax = cx + s * 22;
          c_->fillRoundRect(min(cx, ax), 172, abs(ax - cx), 3, 1, acc);
          c_->fillTriangle(ax + s * 6, 173, ax - s * 2, 167, ax - s * 2, 179, acc);
        }
      }
      if (ank) {                                                        // tilting arrows above the foot
        c_->fillTriangle(cx - 25, 128, cx - 31, 139, cx - 19, 139, acc);              // one side up
        c_->fillTriangle(cx + 25, 139, cx + 19, 128, cx + 31, 128, acc);              // the other down
      }
    }
    static const char* names[] = {"LEFT HIP", "RIGHT HIP", "LEFT ANKLE", "RIGHT ANKLE", "BOTH HIPS", "BOTH ANKLES"};
    centerText(names[constrain(j, 0, 5)], 196, 2, acc);
    centerText(j < 4 ? "robot's own side" : "together", 218, 1, muted);
  }

  // ---- clock ---------------------------------------------------------------
  // style 0 digital, 1 classic analog, 2 minimal analog, 3 ring (digital + seconds ring),
  //       4 eyes (hours / minutes inside two robot eyes), 5 rings (hour + minute arcs),
  //       6 flip cards, 7 roman numerals
  static const uint8_t CLOCK_STYLES = 8;
  struct ClockOpts { uint8_t style = 1; bool h24 = false, sec = true, date = true; uint32_t rgb = 0; };

  void drawClock(int hh, int mm, int ss, const char* dateLine, bool synced, const ClockOpts& o) {
    c_->fillScreen(0x0000);
    uint32_t base = o.rgb ? o.rgb : rgb_;
    uint16_t acc = color(base), dim = color(base, 28), white = color(0xFFFFFF), muted = color(0xFFFFFF, 55);
    if (!synced) {
      centerText("--:--", 96, 6, acc);
      centerText("open the app", 160, 2, muted);
      return;
    }
    if (o.style == 1 || o.style == 2 || o.style == 7) { drawAnalog(hh, mm, ss, dateLine, o, acc, dim, white, muted); return; }
    if (o.style >= 4 && o.style <= 6) { drawFancyClock(hh, mm, ss, dateLine, o, base, acc, dim, white, muted); return; }

    // digital and ring
    char buf[8], ap[3] = "";
    int h = hh;
    if (!o.h24) { strcpy(ap, hh < 12 ? "AM" : "PM"); h = hh % 12; if (h == 0) h = 12; }
    snprintf(buf, sizeof(buf), o.h24 ? "%02d:%02d" : "%d:%02d", h, mm);
    if (o.style == 3) {
      int lit = o.sec ? ss : mm;                       // ring fills with seconds (or minutes)
      for (int i = 0; i < 60; i++) {
        float a = i * (TWO_PI / 60) - HALF_PI;
        bool big = i % 5 == 0;
        spoke(a, big ? 100 : 104, 114, big ? 2.6f : 1.6f, i <= lit ? acc : dim);
      }
      centerText(buf, 92, 5, white);
    } else {
      centerText(buf, 94, 6, acc);
      if (o.sec) {                                     // seconds dot running round the edge
        float a = (ss / 60.0f) * TWO_PI - HALF_PI;
        c_->fillCircle(120 + int(cosf(a) * 108), 120 + int(sinf(a) * 108), 5, color(base, 70));
      }
    }
    if (ap[0]) centerText(ap, 66, 2, muted);
    if (o.date) centerText(dateLine, 158, 2, muted);
  }

  // ---- firmware update ------------------------------------------------------
  // phase 0 = receiving (ring fills up), 1 = done / restarting, 2 = failed
  void drawOta(uint8_t pct, int phase, const char* why, bool picture = false) {
    c_->fillScreen(0x0000);
    uint16_t acc = color(phase == 2 ? 0xFF5A5A : phase == 1 ? 0x46FF8C : rgb_);
    uint16_t dim = color(phase == 2 ? 0xFF5A5A : phase == 1 ? 0x46FF8C : rgb_, 22);
    int lit = phase == 1 ? 60 : pct * 60 / 100;
    for (int i = 0; i < 60; i++) {
      float a = i * (TWO_PI / 60) - HALF_PI;
      spoke(a, 100, 114, 3.0f, i < lit ? acc : dim);
    }
    uint16_t white = color(0xFFFFFF), muted = color(0xFFFFFF, 60);
    if (phase == 0) {
      char b[8]; snprintf(b, sizeof(b), "%u%%", (unsigned)pct);
      centerText(picture ? "PICTURE" : "UPDATING", 64, 2, muted);
      centerText(b, 96, 5, white);
      centerText(picture ? "for the clock" : "keep me on", 160, 2, muted);
    } else if (phase == 1) {
      centerText("UPDATED", 92, 3, acc);
      centerText("restarting...", 134, 2, muted);
    } else {
      centerText(picture ? "PICTURE FAILED" : "UPDATE FAILED", 70, 2, acc);
      wrapText(why && why[0] ? why : "try again", 100, 2, white, 3);
      centerText(picture ? "old picture kept" : "old version kept", 170, 1, muted);
    }
  }

  // ---- notification card ---------------------------------------------------
  void drawNotification(const char* app, const char* title, const char* msg, char icon) {
    c_->fillScreen(0x0000);
    uint16_t accent = color(rgb_);
    c_->fillCircle(120, 52, 22, accent);
    char ic[2] = {icon, 0};
    c_->setTextColor(0x0000);
    c_->setTextSize(3);
    int16_t x1, y1; uint16_t tw, th;
    c_->getTextBounds(ic, 0, 0, &x1, &y1, &tw, &th);
    c_->setCursor(120 - tw / 2, 52 - th / 2);
    c_->print(ic);
    centerText(app, 84, 1, color(0xFFFFFF, 70));
    centerText(title, 102, 2, color(0xFFFFFF));
    wrapText(msg, 128, 2, color(0xFFFFFF, 80), 3);
  }

  // ---- game: rock / paper / scissors ---------------------------------------
  // Played like the real EMO, only the robot's hand, always moving:
  //   0 - 1.8 s   the fist pumps hard three times (squash at the bottom of each
  //               beat, motion trail behind it, a beat dot pops on every hit)
  //   1.8 s       the hand flips round like a card into its pick + burst of light
  //   2.2 s on    the hand keeps floating and glowing; the robot's face pops in
  static int rpsIndex(const char* n) { return !strcmp(n, "paper") ? 1 : !strcmp(n, "scissors") ? 2 : 0; }
  static const uint32_t RPS_BEAT = 600, RPS_REVEAL = 1800, RPS_FLIP = 360, RPS_SETTLED = 2160, RPS_FACE = 2400,
                        RPS_LENGTH = 5200;

  // fist height and squash during the pumping beats (y offset, vertical scale factor)
  static void rpsPump(uint32_t t, float& y, float& sq) {
    float p = (t % RPS_BEAT) / (float)RPS_BEAT;
    sq = 1.0f;
    if (p < 0.55f) { float k = p / 0.55f; y = -34 + 52 * k * k; }                 // speeds up going down
    else if (p < 0.70f) { y = 18; sq = 0.80f + 0.20f * fabsf((p - 0.625f) / 0.075f); }  // squash on the hit
    else { float k = (p - 0.70f) / 0.30f; y = 18 - 52 * (1 - (1 - k) * (1 - k)); }   // springs back up
  }

  void drawRps(const char* botPick, const char* result, uint32_t t) {
    c_->fillScreen(0x0000);
    uint16_t skin = color(0xFFCC4D), edge = color(0xB86A00);
    const int cx = 120, cy = 104;
    const float S = 1.4f;
    bool lose = !strcmp(result, "lose"), win = !strcmp(result, "win");   // from the PLAYER's side
    if (t < RPS_REVEAL) {
      float y, sq; rpsPump(t, y, sq);
      c_->fillCircle(cx, cy + 6, 64, color(rgb_, 12));
      // motion trail: two fading copies where the fist just was (only while it moves fast)
      for (int g = 2; g >= 1; g--) {
        if (t < (uint32_t)g * 45) continue;
        float gy, gs; rpsPump(t - g * 45, gy, gs);
        if (fabsf(gy - y) > 6) drawHandIcon(0, cx, cy + (int)gy, S, false, color(0xFFCC4D, 22 - g * 7), color(0xB86A00, 22 - g * 7), S * gs);
      }
      drawHandIcon(0, cx, cy + (int)y, S * (2 - sq) * 0.5f + S * 0.5f, false, skin, edge, S * sq);
      int beat = t / RPS_BEAT;                                 // 0, 1, 2
      float p = (t % RPS_BEAT) / (float)RPS_BEAT;
      for (int i = 0; i < 3; i++) {
        bool hit = i < beat || (i == beat && p >= 0.55f);
        int r = hit ? ((i == beat && p < 0.8f) ? 10 : 7) : 5;  // pops on the hit
        c_->fillCircle(cx - 28 + i * 28, 210, r, hit ? color(rgb_) : color(rgb_, 22));
      }
      return;
    }
    uint32_t r = t - RPS_REVEAL;
    uint32_t glowC = lose ? 0x2BD46A : win ? 0xFF5A5A : 0xFFB020;   // robot won: green
    if (r < RPS_FLIP) {                                        // flip like a card
      float k = r / (float)RPS_FLIP;
      float sx = fabsf(cosf(k * PI)) * S;
      int kind = k < 0.5f ? 0 : rpsIndex(botPick);
      c_->fillCircle(cx, cy + 6, 64, color(glowC, (int)(22 * k)));
      if (sx > 0.06f) drawHandIcon(kind, cx, cy, sx, false, skin, edge, S * (1.0f + 0.12f * sinf(k * PI)));
    } else {
      uint32_t q = r - RPS_FLIP;
      float pulse = sinf(q / 260.0f);
      c_->fillCircle(cx, cy + 6, 64 + (int)(4 * pulse), color(glowC, 22 + (int)(6 * pulse)));
      float pop = q < 220 ? 1.0f + 0.14f * sinf(q / 220.0f * PI) : 1.0f;   // small overshoot after the flip
      int fy = (int)(sinf(q / 330.0f) * 5);                    // keeps floating
      drawHandIcon(rpsIndex(botPick), cx, cy + fy, S * pop, false, skin, edge);
    }
    if (r < 460) {                                             // burst of light at the reveal
      int a = 255 - r * 255 / 460;
      for (int i = 0; i < 12; i++) {
        float ang = i * (TWO_PI / 12) + 0.26f;
        float r0 = 72 + r * 0.06f, r1 = r0 + 16;
        float dx = cosf(ang), dy = sinf(ang);
        quad(cx + dx * r0 - dy * 2, cy + dy * r0 + dx * 2, cx + dx * r1 - dy * 2, cy + dy * r1 + dx * 2,
             cx + dx * r1 + dy * 2, cy + dy * r1 - dx * 2, cx + dx * r0 + dy * 2, cy + dy * r0 - dx * 2,
             color(glowC, a * 100 / 255));
      }
    }
    if (t >= RPS_FACE) {                                       // the ROBOT's reaction pops in
      uint32_t f = t - RPS_FACE;
      int fr = f < 200 ? (int)(18 * (0.4f + 0.6f * f / 200.0f) + 4 * sinf(f / 200.0f * PI)) : 18;
      drawFaceIcon(cx, 210, fr, lose ? 0 : win ? 2 : 1);
    }
  }

  void centerTextAt(const char* t, int cx, int y, int size, uint16_t col) {
    c_->setTextSize(size);
    c_->setTextColor(col);
    int16_t x1, y1; uint16_t tw, th;
    c_->getTextBounds(t, 0, 0, &x1, &y1, &tw, &th);
    c_->setCursor(cx - (int)tw / 2, y);
    c_->print(t);
  }

  void centerText(const char* t, int y, int size, uint16_t col) {
    c_->setTextSize(size);
    c_->setTextColor(col);
    int16_t x1, y1; uint16_t tw, th;
    c_->getTextBounds(t, 0, 0, &x1, &y1, &tw, &th);
    c_->setCursor((SCREEN_W - (int)tw) / 2, y);
    c_->print(t);
  }

  // word wrap inside the round screen, up to maxLines lines (6 px * size per char)
  void wrapText(const char* t, int y, int size, uint16_t col, int maxLines) {
    const int maxChars = 180 / (6 * size);
    char line[32];
    int len = strlen(t), pos = 0;
    for (int ln = 0; ln < maxLines && pos < len; ln++) {
      while (pos < len && t[pos] == ' ') pos++;
      int n = min(maxChars, len - pos);
      if (pos + n < len) {                        // break at a space if we can
        int cut = n;
        while (cut > 0 && t[pos + cut] != ' ') cut--;
        if (cut > maxChars / 2) n = cut;
      }
      if (ln == maxLines - 1 && pos + n < len && n >= 2) { memcpy(line, t + pos, n - 2); strcpy(line + n - 2, ".."); }
      else { memcpy(line, t + pos, n); line[n] = 0; }
      centerText(line, y + ln * (8 * size + 4), size, col);
      pos += n;
    }
  }

 private:
  void drawHeart(int cx, int cy, int r, uint16_t col) {
    int b = int(sinf(millis() / 160.0f) * 3);
    r += b;
    c_->fillCircle(cx - r / 2, cy - r / 4, r / 2 + 2, col);
    c_->fillCircle(cx + r / 2, cy - r / 4, r / 2 + 2, col);
    c_->fillTriangle(cx - r - 1, cy, cx + r + 1, cy, cx, cy + r + 4, col);
  }

  // ---- shape helpers (clock hands, hand icons) -------------------------------
  void quad(float x0, float y0, float x1, float y1, float x2, float y2, float x3, float y3, uint16_t col) {
    c_->fillTriangle(lroundf(x0), lroundf(y0), lroundf(x1), lroundf(y1), lroundf(x2), lroundf(y2), col);
    c_->fillTriangle(lroundf(x0), lroundf(y0), lroundf(x2), lroundf(y2), lroundf(x3), lroundf(y3), col);
  }
  // radial bar from radius r0 to r1 at angle a (0 = 3 o'clock, clockwise), width w
  void spoke(float a, float r0, float r1, float w, uint16_t col) {
    float dx = cosf(a), dy = sinf(a), px = -dy * w / 2, py = dx * w / 2;
    quad(120 + dx * r0 + px, 120 + dy * r0 + py, 120 + dx * r1 + px, 120 + dy * r1 + py,
         120 + dx * r1 - px, 120 + dy * r1 - py, 120 + dx * r0 - px, 120 + dy * r0 - py, col);
  }
  // tapered watch hand: wide at the centre, narrow rounded tip, short tail
  void hand(float a, float len, float tail, float w, uint16_t col) {
    float dx = cosf(a), dy = sinf(a), px = -dy, py = dx, wt = max(1.0f, w * 0.4f);
    quad(120 - dx * tail + px * w / 2, 120 - dy * tail + py * w / 2, 120 + dx * len + px * wt / 2, 120 + dy * len + py * wt / 2,
         120 + dx * len - px * wt / 2, 120 + dy * len - py * wt / 2, 120 - dx * tail - px * w / 2, 120 - dy * tail - py * w / 2, col);
    c_->fillCircle(lroundf(120 + dx * len), lroundf(120 + dy * len), max(0, int(wt / 2)), col);
  }
  void capsule(float x0, float y0, float x1, float y1, float r, uint16_t col) {
    float dx = x1 - x0, dy = y1 - y0, l = sqrtf(dx * dx + dy * dy);
    if (l > 0.5f) { float px = -dy / l * r, py = dx / l * r; quad(x0 + px, y0 + py, x1 + px, y1 + py, x1 - px, y1 - py, x0 - px, y0 - py, col); }
    c_->fillCircle(lroundf(x0), lroundf(y0), lroundf(r), col);
    c_->fillCircle(lroundf(x1), lroundf(y1), lroundf(r), col);
  }

  // arc between angles a0..a1 (radians, 0 = 3 o'clock, clockwise), radii r0..r1
  void arc(float a0, float a1, float r0, float r1, uint16_t col) {
    const float step = 0.055f;                                 // ~3 degrees per piece
    for (float a = a0; a < a1; a += step) {
      float b = min(a1, a + step + 0.01f);
      float ca = cosf(a), sa = sinf(a), cb = cosf(b), sb = sinf(b);
      quad(120 + ca * r0, 120 + sa * r0, 120 + ca * r1, 120 + sa * r1, 120 + cb * r1, 120 + sb * r1, 120 + cb * r0, 120 + sb * r0, col);
    }
  }

  void drawFancyClock(int hh, int mm, int ss, const char* dateLine, const ClockOpts& o, uint32_t base,
                      uint16_t acc, uint16_t dim, uint16_t white, uint16_t muted) {
    char hs[4], ms[4], ap[3] = "";
    int h = hh;
    if (!o.h24) { strcpy(ap, hh < 12 ? "AM" : "PM"); h = hh % 12; if (h == 0) h = 12; }
    snprintf(hs, sizeof(hs), "%02d", h);
    snprintf(ms, sizeof(ms), "%02d", mm);
    const float Q = HALF_PI;
    if (o.style == 4) {                                        // ---- EYES
      const int w = 80, eh = 98, r = 28, gap = 12, cy = 112;
      int lx = 120 - gap / 2 - w, rx = 120 + gap / 2;
      c_->fillRoundRect(lx, cy - eh / 2, w, eh, r, acc);
      c_->fillRoundRect(rx, cy - eh / 2, w, eh, r, acc);
      centerTextAt(hs, lx + w / 2, cy - 20, 5, 0x0000);
      centerTextAt(ms, rx + w / 2, cy - 20, 5, 0x0000);
      if (o.sec && (ss % 2 == 0)) { c_->fillCircle(120, cy - 14, 3, white); c_->fillCircle(120, cy + 10, 3, white); }
      if (ap[0]) centerText(ap, 44, 2, muted);
      if (o.date) centerText(dateLine, 178, 2, muted);
    } else if (o.style == 5) {                                 // ---- RINGS
      float mA = (mm + (o.sec ? ss / 60.0f : 0)) / 60.0f, hA = ((hh % 12) + mm / 60.0f) / 12.0f;
      arc(-Q, -Q + TWO_PI, 101, 113, dim);
      arc(-Q, -Q + TWO_PI, 84, 94, color(base, 14));
      if (mA > 0.003f) arc(-Q, -Q + mA * TWO_PI, 101, 113, acc);
      if (hA > 0.003f) arc(-Q, -Q + hA * TWO_PI, 84, 94, white);
      if (o.sec) {
        float a = ss * (TWO_PI / 60) - Q;
        c_->fillCircle(lroundf(120 + cosf(a) * 107), lroundf(120 + sinf(a) * 107), 5, white);
      }
      char t[8]; snprintf(t, sizeof(t), "%s:%s", hs, ms);
      centerText(t, 100, 4, white);
      if (ap[0]) centerText(ap, 74, 2, muted);
      if (o.date) centerText(dateLine, 142, 1, muted);
    } else {                                                   // ---- FLIP CARDS
      uint16_t card = color(0x2A3240), hinge = color(0x11151C);
      const int cw = 90, ch = 104, cy = 120;
      int lx = 120 - 6 - cw, rx = 120 + 6;
      for (int k = 0; k < 2; k++) {
        int x = k ? rx : lx;
        c_->fillRoundRect(x, cy - ch / 2, cw, ch, 12, card);
        centerTextAt(k ? ms : hs, x + cw / 2, cy - 24, 6, white);
        c_->fillRoundRect(x, cy - 1, cw, 3, 0, hinge);          // the split line
        c_->fillCircle(x + 3, cy, 3, hinge); c_->fillCircle(x + cw - 4, cy, 3, hinge);
      }
      if (ap[0]) centerText(ap, 46, 2, muted);
      if (o.sec) {                                              // thin seconds bar
        c_->fillRoundRect(60, 182, 120, 4, 2, dim);
        c_->fillRoundRect(60, 182, max(4, 120 * ss / 59), 4, 2, acc);
      }
      if (o.date) centerText(dateLine, o.sec ? 194 : 184, 2, muted);
    }
  }

  void drawAnalog(int hh, int mm, int ss, const char* dateLine, const ClockOpts& o,
                  uint16_t acc, uint16_t dim, uint16_t white, uint16_t muted) {
    const float Q = HALF_PI;
    bool roman = o.style == 7;
    bool classic = o.style == 1 || roman;
    for (int i = 0; i < 60; i++) {
      float a = i * (TWO_PI / 60) - Q;
      if (i % 5 == 0) {
        bool quarter = i % 15 == 0;
        if (classic) spoke(a, quarter ? 94 : 99, 113, quarter ? 5.0f : 3.0f, acc);
        else c_->fillCircle(lroundf(120 + cosf(a) * 106), lroundf(120 + sinf(a) * 106), quarter ? 5 : 3, acc);
      } else if (classic) {
        c_->fillCircle(lroundf(120 + cosf(a) * 108), lroundf(120 + sinf(a) * 108), 1, dim);
      }
    }
    if (roman) {
      static const char* const R[12] = {"XII", "I", "II", "III", "IIII", "V", "VI", "VII", "VIII", "IX", "X", "XI"};
      for (int i = 0; i < 12; i++) {
        float a = i * (TWO_PI / 12) - Q;
        int big = (i % 3 == 0) ? 2 : 1;
        float rad = big == 2 ? 70 : 80;                        // the wide ones sit further in
        centerTextAt(R[i], lroundf(120 + cosf(a) * rad), lroundf(120 + sinf(a) * rad) - 4 * big, big, i % 3 == 0 ? white : muted);
      }
    } else if (classic) {
      centerTextAt("12", 120, 30, 3, white);
      centerTextAt("6", 120, 190, 3, white);
      centerTextAt("3", 196, 109, 3, white);
      centerTextAt("9", 44, 109, 3, white);
    }
    if (o.date) {                                     // date window in the lower half
      int ds = roman ? 1 : 2;
      c_->setTextSize(ds);
      int16_t x1, y1; uint16_t tw, th;
      c_->getTextBounds(dateLine, 0, 0, &x1, &y1, &tw, &th);
      int y = roman ? 146 : classic ? 150 : 152;
      c_->fillRoundRect(120 - (int)tw / 2 - 6, y - 5, tw + 12, ds == 2 ? 24 : 16, 6, color(0xFFFFFF, 10));
      centerText(dateLine, y, ds, muted);
    }
    float ha = ((hh % 12) + mm / 60.0f) * (TWO_PI / 12) - Q;
    float ma = (mm + ss / 60.0f) * (TWO_PI / 60) - Q;
    uint16_t hc = classic ? white : acc, mc = classic ? white : acc;
    hand(ha, 56, 10, 9, hc);
    hand(ma, 88, 12, 7, mc);
    if (o.sec) {
      float sa = ss * (TWO_PI / 60) - Q;
      if (classic) { hand(sa, 100, 22, 2.5f, acc); }
      else c_->fillCircle(lroundf(120 + cosf(sa) * 92), lroundf(120 + sinf(sa) * 92), 4, white);
    }
    c_->fillCircle(120, 120, 7, acc);
    c_->fillCircle(120, 120, 3, 0x0000);
  }

  // Emoji-style hand: 0 rock (fist), 1 paper (open hand), 2 scissors (V).
  // Drawn in a ~80x86 box around (cx, cy); every part gets a dark outline so the
  // fingers stay separate. mirror = facing left.
  // sy: separate vertical scale (squash / stretch); 0 = same as s
  void drawHandIcon(int kind, int cx, int cy, float s, bool mirror, uint16_t fill, uint16_t edge, float sy = 0) {
    const float E = 2.6f;                             // outline thickness, px
    if (sy <= 0) sy = s;
    const float rs = min(s, sy);                      // round parts scale with the smaller side
    auto X = [&](float x) { return cx + (mirror ? -x : x) * s; };
    auto Y = [&](float y) { return cy + y * sy; };
    auto cap = [&](float x0, float y0, float x1, float y1, float r) {
      capsule(X(x0), Y(y0), X(x1), Y(y1), r * rs + E, edge);
      capsule(X(x0), Y(y0), X(x1), Y(y1), r * rs, fill);
    };
    auto blob = [&](float x0, float y0, float x1, float y1, float r) {
      float a = min(X(x0), X(x1)), b = max(X(x0), X(x1));
      c_->fillRoundRect(lroundf(a - E), lroundf(Y(y0) - E), lroundf(b - a + 2 * E), lroundf(Y(y1) - Y(y0) + 2 * E), lroundf(r * rs + E), edge);
      c_->fillRoundRect(lroundf(a), lroundf(Y(y0)), lroundf(b - a), lroundf(Y(y1) - Y(y0)), lroundf(r * rs), fill);
    };
    if (kind == 0) {                                  // fist: palm, four rounded knuckles, thumb across
      blob(-26, -6, 26, 38, 15);
      cap(-19, -14, -19, 0, 8.0f);
      cap(-6, -18, -6, 0, 8.0f);
      cap(7, -18, 7, 0, 8.0f);
      cap(20, -14, 20, 0, 7.5f);
      cap(-26, 12, 8, 8, 8.5f);
    } else if (kind == 1) {                           // open hand: four spread fingers, palm, thumb
      cap(-12, 8, -21, -27, 5.5f);
      cap(-3, 6, -5, -39, 5.8f);
      cap(8, 6, 11, -36, 5.8f);
      cap(17, 10, 26, -21, 5.2f);
      blob(-21, 2, 24, 42, 15);
      cap(-19, 30, -38, 8, 6.0f);
    } else {                                          // scissors / victory: two fingers in a V
      cap(-5, 8, -18, -38, 6.0f);
      cap(6, 8, 18, -38, 6.0f);
      blob(-21, 2, 22, 42, 14);
      cap(-2, 12, 16, 12, 6.5f);
      cap(-23, 24, 0, 20, 6.5f);
    }
  }

  void drawCrown(int cx, int cy, uint16_t fill, uint16_t edge) {
    for (int pass = 0; pass < 2; pass++) {
      int g = pass ? 0 : 2; uint16_t col = pass ? fill : edge;
      c_->fillRoundRect(cx - 16 - g, cy + 2 - g, 32 + 2 * g, 9 + 2 * g, 2, col);
      c_->fillTriangle(cx - 16 - g, cy + 4, cx - 16 - g, cy - 12 - g, cx - 4 + g, cy + 4, col);
      c_->fillTriangle(cx - 8 - g, cy + 4, cx, cy - 16 - g, cx + 8 + g, cy + 4, col);
      c_->fillTriangle(cx + 16 + g, cy + 4, cx + 16 + g, cy - 12 - g, cx + 4 - g, cy + 4, col);
    }
    c_->fillCircle(cx, cy + 6, 2, color(0xFF4060));
  }

  // round emoji face: 0 happy (you won), 1 neutral (draw), 2 sad with a tear (you lost)
  void drawFaceIcon(int cx, int cy, int r, int kind) {
    uint16_t face = color(0xFFCC4D), edge = color(0xB86A00), ink = color(0x3A2200);
    c_->fillCircle(cx, cy, r + 2, edge);
    c_->fillCircle(cx, cy, r, face);
    c_->fillEllipse(cx - r * 2 / 5, cy - r / 4, max(2, r / 8), max(3, r / 5), ink);
    c_->fillEllipse(cx + r * 2 / 5, cy - r / 4, max(2, r / 8), max(3, r / 5), ink);
    int mw = r / 2, my = cy + r / 3;
    if (kind == 0) {                                  // big open smile
      c_->fillEllipse(cx, my - 1, mw, r / 3, ink);
      c_->fillRoundRect(cx - mw - 1, my - r / 3 - 2, 2 * mw + 2, r / 3 + 1, 0, face);
    } else if (kind == 2) {                           // frown + tear
      c_->fillEllipse(cx, my + r / 6, mw - 1, r / 4, ink);
      c_->fillEllipse(cx, my + r / 6 + 3, mw - 1, r / 4, face);
      c_->fillCircle(cx + r * 2 / 5 + 1, cy + r / 6 + 2, 3, color(0x4FB4FF));
      c_->fillTriangle(cx + r * 2 / 5 - 2, cy + r / 6 + 1, cx + r * 2 / 5 + 4, cy + r / 6 + 1, cx + r * 2 / 5 + 1, cy - r / 6, color(0x4FB4FF));
    } else {
      c_->fillRoundRect(cx - mw, my, 2 * mw, max(2, r / 8), 1, ink);
    }
  }

  Mood target() const { return hasPending_ ? pending_ : mood_; }
  void markBand(int a, int b) { bandY0_ = constrain(min(bandY0_, a), 0, SCREEN_H - 1); bandY1_ = constrain(max(bandY1_, b), 0, SCREEN_H - 1); }

  float beat_ = -1, lean_ = 0;
  Arduino_GFX* c_ = nullptr;
  uint32_t rgb_ = 0x33E0FF;
  uint8_t  size_ = 100, bright_ = 85;
  Mood     mood_ = M_NEUTRAL, pending_ = M_NEUTRAL;
  bool     hasPending_ = false;
  uint32_t swapAt_ = 0;
  int      bandY0_ = 0, bandY1_ = SCREEN_H - 1;
  uint32_t moodUntil_ = 0, nextBlink_ = 0, nextLook_ = 0, blinkStart_ = 0;
  bool     idle_ = true;
  float    gx_ = 0, gy_ = 0, tx_ = 0, ty_ = 0, vx_ = 0, vy_ = 0;
};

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

  // ---- clock ---------------------------------------------------------------
  void drawClock(int hh, int mm, int ss, const char* dateLine, bool synced) {
    c_->fillScreen(0x0000);
    char buf[8];
    if (synced) snprintf(buf, sizeof(buf), "%02d:%02d", hh, mm); else strcpy(buf, "--:--");
    centerText(buf, 96, 6, color(rgb_));
    if (synced) {
      // seconds ring dot around the edge
      float a = (ss / 60.0f) * TWO_PI - HALF_PI;
      c_->fillCircle(120 + int(cosf(a) * 108), 120 + int(sinf(a) * 108), 5, color(rgb_, 70));
      centerText(dateLine, 160, 2, color(0xFFFFFF, 60));
    } else {
      centerText("open the app", 160, 2, color(0xFFFFFF, 60));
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
  void drawRps(const char* botPick, const char* result) {
    c_->fillScreen(0x0000);
    centerText("I pick", 54, 2, color(0xFFFFFF, 70));
    String p = botPick; p.toUpperCase();
    centerText(p.c_str(), 86, 4, color(rgb_));
    const char* t = strcmp(result, "win") == 0 ? "YOU WIN!" : strcmp(result, "lose") == 0 ? "I WIN!" : "DRAW";
    centerText(t, 150, 3, color(0xFFFFFF));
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

  Mood target() const { return hasPending_ ? pending_ : mood_; }
  void markBand(int a, int b) { bandY0_ = constrain(min(bandY0_, a), 0, SCREEN_H - 1); bandY1_ = constrain(max(bandY1_, b), 0, SCREEN_H - 1); }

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

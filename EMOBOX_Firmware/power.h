// ============================================================================
//  EMOBOX - battery voltage and percentage (18650 Li-ion)
//  Wiring: battery + (after protection board) -> 100k -> GPIO3 -> 100k -> GND
//
//  The battery is only treated as "present" when the readings are steady AND in
//  the normal Li-ion range. A pin with nothing on it (divider not soldered, or
//  running from USB only) gives jumpy or out-of-range readings and is ignored,
//  so the robot never falls asleep because of a fake "empty battery".
// ============================================================================
#pragma once
#include <Arduino.h>
#include "config.h"

class Power {
 public:
  void begin() {
#if BATTERY_SENSE
    analogReadResolution(12);
    analogSetPinAttenuation(PIN_BATT, ADC_11db);
    for (int i = 0; i < 3; i++) sample();       // decide quickly at power-on
    last_ = millis();
#endif
  }

  // Call often. Only samples when the servos are quiet (they pull the voltage down).
  void update(bool motorsBusy) {
#if BATTERY_SENSE
    uint32_t now = millis();
    if (motorsBusy || now - last_ < 2000) return;
    last_ = now;
    sample();
#else
    (void)motorsBusy;
#endif
  }

  bool present() const { return present_; }
  int  millivolts() const { return present_ ? (int)mv_ : 0; }

  // 0..100, or -1 when no battery reading is available
  int percent() const {
    if (!present_) return -1;
    static const int16_t tbl[][2] = {
      {4180, 100}, {4100, 92}, {4000, 82}, {3900, 68}, {3800, 52},
      {3750, 42}, {3700, 32}, {3650, 22}, {3600, 14}, {3500, 6}, {3300, 0}};
    int v = (int)mv_;
    if (v >= tbl[0][0]) return 100;
    for (unsigned i = 1; i < sizeof(tbl) / sizeof(tbl[0]); i++) {
      if (v >= tbl[i][0]) {
        float f = float(v - tbl[i][0]) / float(tbl[i - 1][0] - tbl[i][0]);
        return tbl[i][1] + (int)(f * (tbl[i - 1][1] - tbl[i][1]) + 0.5f);
      }
    }
    return 0;
  }

 private:
  void sample() {
    uint32_t sum = 0, lo = 0xFFFFFFFF, hi = 0;
    for (int i = 0; i < 16; i++) {
      uint32_t r = analogReadMilliVolts(PIN_BATT);
      sum += r; lo = min(lo, r); hi = max(hi, r);
    }
    float v = (sum / 16.0f) * BATT_DIVIDER;
    float spread = (hi - lo) * BATT_DIVIDER;
    bool plausible = v > 2900 && v < 4450 && spread < 200;

    if (plausible) {
      mv_ = (goodCount_ == 0) ? v : mv_ * 0.8f + v * 0.2f;   // smooth
      if (goodCount_ < 3) goodCount_++;
      badCount_ = 0;
    } else {
      if (badCount_ < 3) badCount_++;
      goodCount_ = 0;
    }
    if (goodCount_ >= 2) present_ = true;          // 2 steady readings in a row
    if (badCount_ >= 2)  present_ = false;
  }

  float    mv_ = 0;
  uint32_t last_ = 0;
  uint8_t  goodCount_ = 0, badCount_ = 0;
  bool     present_ = false;
};

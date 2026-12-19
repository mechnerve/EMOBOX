// ============================================================================
//  EMOBOX - battery voltage and percentage (18650 Li-ion)
//  Wiring: battery + (after protection board) -> 100k -> GPIO3 -> 100k -> GND
// ============================================================================
#pragma once
#include <Arduino.h>
#include "config.h"

class Power {
 public:
  void begin() {
    analogReadResolution(12);
    analogSetPinAttenuation(PIN_BATT, ADC_11db);
    mv_ = readRawMv();
  }

  // Call often. Only samples when the servos are quiet (they pull the voltage down).
  void update(bool motorsBusy) {
    uint32_t now = millis();
    if (motorsBusy || now - last_ < 2000) return;
    last_ = now;
    float v = readRawMv();
    mv_ = (mv_ < 1000) ? v : mv_ * 0.8f + v * 0.2f;   // smooth
  }

  int millivolts() const { return (int)mv_; }

  int percent() const {
    // typical 18650 resting curve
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

  bool present() const { return mv_ > 2500; }   // false if the divider is not fitted

 private:
  float readRawMv() {
    uint32_t sum = 0;
    for (int i = 0; i < 16; i++) sum += analogReadMilliVolts(PIN_BATT);
    return (sum / 16.0f) * BATT_DIVIDER;
  }
  float    mv_   = 0;
  uint32_t last_ = 0;
};

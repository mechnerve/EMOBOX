// ============================================================================
//  EMOBOX - legs: 4 servos (2 hips that twist, 2 ankles that tilt)
//  Gaits use sine-wave oscillators (same idea as the open-source Otto robot).
// ============================================================================
#pragma once
#include <Arduino.h>
#include <ESP32Servo.h>
#include "config.h"

enum Gait : uint8_t { G_NONE, G_WALK_F, G_WALK_B, G_TURN_L, G_TURN_R, G_SWING, G_TIPTOE, G_SHAKE };

class Motion {
 public:
  void begin(const int8_t* trims) {
    setTrims(trims);
    ESP32PWM::allocateTimer(0);
    ESP32PWM::allocateTimer(1);
    for (int i = 0; i < 4; i++) s_[i].setPeriodHertz(50);
    // Start the servos ONE AT A TIME: all four jumping at once can pull the
    // supply down and reset the board. Then let them rest.
    const int pins[4] = {PIN_HIP_L, PIN_HIP_R, PIN_ANKLE_L, PIN_ANKLE_R};
    for (int i = 0; i < 4; i++) {
      s_[i].attach(pins[i], 500, 2400);
      writeServo(i, 0);
      delay(250);
    }
    attached_ = true;
    gait_ = G_NONE; queueLen_ = 0;
    holdPower_ = false;
    idleSince_ = millis();
    ready_ = true;
  }

  void setTrims(const int8_t* t) { for (int i = 0; i < 4; i++) trim_[i] = t[i]; }
  void setTrim(int i, int v) { if (i >= 0 && i < 4) { trim_[i] = constrain(v, -30, 30); home(true); } }

  // Stand straight. keepPowered=true keeps the servos holding (used while trimming).
  void home(bool keepPowered = false) {
    gait_ = G_NONE; queueLen_ = 0;
    if (!ready_) return;
    attachAll();
    for (int i = 0; i < 4; i++) writeServo(i, 0);
    idleSince_ = millis();
    holdPower_ = keepPowered;
  }

  void stop() { home(); }

  // Start a movement: steps = number of cycles. speed 1..3
  void start(Gait g, int steps, uint8_t speed) {
    if (!ready_) return;
    queueLen_ = 0;
    begin_(g, steps, speed);
  }

  // A little dance made of several moves.
  void dance(uint8_t speed) {
    if (!ready_) return;
    queueLen_ = 0;
    const Gait seq[] = {G_SWING, G_TIPTOE, G_TURN_L, G_SHAKE, G_TURN_R, G_SWING};
    const uint8_t n[] = {3, 2, 2, 2, 2, 3};
    for (int i = 1; i < 6; i++) { queue_[queueLen_] = seq[i]; queueN_[queueLen_] = n[i]; queueLen_++; }
    speed_ = speed;
    begin_(seq[0], n[0], speed);
  }

  bool busy() const { return gait_ != G_NONE; }

  void update() {
    uint32_t now = millis();
    if (gait_ == G_NONE) {
      // let the servos rest (no buzzing, saves battery) a moment after the last move
      if (!holdPower_ && attached_ && now - idleSince_ > 1500) detachAll();
      return;
    }
    float t = float(now - t0_) / float(T_);
    if (t >= steps_) {
      if (queueLen_ > 0) {
        Gait g = queue_[0]; uint8_t n = queueN_[0];
        for (int i = 1; i < queueLen_; i++) { queue_[i - 1] = queue_[i]; queueN_[i - 1] = queueN_[i]; }
        queueLen_--;
        begin_(g, n, speed_);
      } else {
        home();
      }
      return;
    }
    float ph = t * TWO_PI;
    for (int i = 0; i < 4; i++) writeServo(i, O_[i] + A_[i] * sinf(ph + P_[i]));
  }

 private:
  void begin_(Gait g, int steps, uint8_t speed) {
    attachAll();
    holdPower_ = false;
    speed_ = speed;
    static const uint16_t periods[] = {1600, 1600, 1200, 900};
    T_ = periods[constrain(speed, 1, 3)];
    steps_ = max(1, steps);
    const float D = PI / 180.0f;
    for (int i = 0; i < 4; i++) { A_[i] = 0; O_[i] = 0; P_[i] = 0; }
    switch (g) {
      case G_WALK_F: case G_WALK_B: case G_TURN_L: case G_TURN_R: {
        float dir = (g == G_WALK_B) ? 1 : -1;
        A_[0] = 30; A_[1] = 30; A_[2] = 20; A_[3] = 20;
        O_[2] = 4;  O_[3] = -4;
        P_[2] = dir * 90 * D; P_[3] = dir * 90 * D;
        if (g == G_TURN_L) { A_[0] = 30; A_[1] = 10; }
        if (g == G_TURN_R) { A_[0] = 10; A_[1] = 30; }
        break;
      }
      case G_SWING:  A_[2] = 20; A_[3] = 20; O_[2] = 10; O_[3] = -10; break;
      case G_TIPTOE: A_[2] = 20; A_[3] = 20; O_[2] = 20; O_[3] = -20; P_[2] = -90 * D; P_[3] = 90 * D; T_ = T_ * 2 / 3; break;
      case G_SHAKE:  A_[0] = 25; A_[1] = 25; P_[1] = 180 * D; T_ = 500; break;
      default: home(); return;
    }
    gait_ = g;
    t0_ = millis();
  }

  void writeServo(int i, float offsetDeg) {
    int a = 90 + trim_[i] + (int)(SERVO_DIR[i] * offsetDeg);
    s_[i].write(constrain(a, 10, 170));
  }

  void attachAll() {
    if (attached_) return;
    const int pins[4] = {PIN_HIP_L, PIN_HIP_R, PIN_ANKLE_L, PIN_ANKLE_R};
    for (int i = 0; i < 4; i++) s_[i].attach(pins[i], 500, 2400);
    attached_ = true;
  }

  void detachAll() {
    if (!attached_) return;
    for (int i = 0; i < 4; i++) s_[i].detach();
    attached_ = false;
  }

  Servo    s_[4];
  int8_t   trim_[4] = {0, 0, 0, 0};
  float    A_[4], O_[4], P_[4];
  uint32_t T_ = 1200, t0_ = 0, idleSince_ = 0;
  int      steps_ = 0;
  Gait     gait_ = G_NONE;
  uint8_t  speed_ = 2;
  bool     attached_ = false, holdPower_ = false, ready_ = false;
  Gait     queue_[8];
  uint8_t  queueN_[8];
  uint8_t  queueLen_ = 0;
};

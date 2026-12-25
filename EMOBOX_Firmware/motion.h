// ============================================================================
//  EMOBOX - legs: 4 servos (2 hips that twist, 2 ankles that tilt)
//
//  Gaits are sine-wave oscillators (the idea used by the open-source Otto robot),
//  made gentle for a small robot:
//   * every servo moves at a capped speed, so nothing ever jumps or jerks
//   * each move fades in over the first half step and out over the last
//   * after moving, the legs glide back to standing and KEEP HOLDING it: an
//     unpowered MG90S has no holding force, so the robot's own weight would
//     fold the ankles (the "collapsed feet" pose seen after moves before 2.3.1)
// ============================================================================
#pragma once
#include <Arduino.h>
#include <ESP32Servo.h>
#include "config.h"

enum Gait : uint8_t { G_NONE, G_WALK_F, G_WALK_B, G_TURN_L, G_TURN_R, G_SWING, G_TIPTOE, G_SHAKE,
                     G_SWAY, G_TWIST, G_ROCK,     // balanced dance moves
                     G_PUMP };                    // small body bob in time with the game's beats

class Motion {
 public:
  void begin(const int8_t* trims) {
    setTrims(trims);
    ESP32PWM::allocateTimer(0);
    ESP32PWM::allocateTimer(1);
    for (int i = 0; i < 4; i++) { s_[i].setPeriodHertz(50); pos_[i] = 0; tgt_[i] = 0; }
    // Power the servos ONE AT A TIME: four starting together can pull the
    // supply down and reset the board.
    for (int i = 0; i < 4; i++) {
      s_[i].attach(PINS[i], 500, 2400);
      out(i);
      delay(250);
    }
    attached_ = true;
    ready_ = true;
    idleSince_ = millis();
    lastUpdate_ = millis();
  }

  void setTrims(const int8_t* t) { for (int i = 0; i < 4; i++) trimT_[i] = trim_[i] = constrain(t[i], -30, 30); }

  // Live calibration: the leg glides to the new trim and holds there.
  void setTrim(int i, int v) {
    if (i < 0 || i > 3) return;
    trimT_[i] = constrain(v, -30, 30);      // the output glides there in update()
    home(true);
  }

  // Stand straight. keepPowered = keep holding (used while calibrating).
  void home(bool keepPowered = false) {
    gait_ = G_NONE; queueLen_ = 0;
    if (!ready_) return;
    attachAll();
    for (int i = 0; i < 4; i++) tgt_[i] = 0;
    rate_ = RATE_SOFT;
    idleSince_ = millis();
    holdPower_ = keepPowered;
  }

  void stop() { home(); }

  // Start a movement: steps = number of cycles, speed 1..3
  void start(Gait g, int steps, uint8_t speed) {
    if (!ready_) return;
    queueLen_ = 0;
    begin_(g, steps, speed);
  }

  // A little dance. Every move is SYMMETRIC (both legs mirror each other, so the
  // weight always stays between the feet), small (max 14 deg) and slow at the
  // turns of each sway; no foot is ever lifted. Moves blend into each other.
  void dance(uint8_t speed) {
    if (!ready_) return;
    queueLen_ = 0;
    const Gait seq[] = {G_SWAY, G_TWIST, G_ROCK, G_TWIST, G_SWAY};
    const uint8_t n[] = {3, 3, 3, 2, 2};
    for (int i = 1; i < 5; i++) { queue_[queueLen_] = seq[i]; queueN_[queueLen_] = n[i]; queueLen_++; }
    begin_(seq[0], n[0], speed);
  }

  Gait gait() const { return gait_; }
  bool busy() const { return gait_ != G_NONE || !settled(); }
  bool walking() const { return gait_ != G_NONE; }

  // Call as often as possible (every loop).
  void update() {
    uint32_t now = millis();
    float dt = (now - lastUpdate_) / 1000.0f;
    lastUpdate_ = now;
    if (!ready_) return;
    if (dt > 0.1f) dt = 0.1f;

    if (gait_ != G_NONE) {
      float t = float(now - t0_) / float(T_);          // cycles since start
      if (t >= steps_) {
        if (queueLen_ > 0) {
          Gait g = queue_[0]; uint8_t n = queueN_[0];
          for (int i = 1; i < queueLen_; i++) { queue_[i - 1] = queue_[i]; queueN_[i - 1] = queueN_[i]; }
          queueLen_--;
          begin_(g, n, speed_);
          t = 0;
        } else {
          home();
        }
      }
      if (gait_ != G_NONE) {
        // fade in at the start, out at the end (a whole cycle for dance moves)
        float env = min(1.0f, min(t / fade_, (steps_ - t) / fade_));
        env = env * env * (3 - 2 * env);               // smoothstep
        float ph = t * TWO_PI;
        for (int i = 0; i < 4; i++) tgt_[i] = env * (O_[i] + A_[i] * sinf(ph + P_[i]));
      }
    }

    if (!attached_) return;
    // move every output towards its target at a capped speed
    float step = rate_ * dt;
    float tstep = RATE_SOFT * dt;
    for (int i = 0; i < 4; i++) {
      float d = tgt_[i] - pos_[i];
      pos_[i] += constrain(d, -step, step);
      trim_[i] += constrain(trimT_[i] - trim_[i], -tstep, tstep);
      out(i);
    }

    // Standing still: the servos stay powered and hold the pose. (Up to 2.3.0
    // they were switched off 1.5 s after each move, and the robot sagged.)
    if (!(gait_ == G_NONE && settled())) idleSince_ = now;
  }

 private:
  static constexpr int PINS[4] = {PIN_HIP_L, PIN_HIP_R, PIN_ANKLE_L, PIN_ANKLE_R};
  static constexpr float RATE_GAIT = 420.0f;   // deg/s while walking
  static constexpr float RATE_SOFT = 140.0f;   // deg/s when standing up / calibrating
  static constexpr float RATE_DANCE = 90.0f;   // deg/s cap for dance moves (smooth, no jolts)

  bool settled() const {
    for (int i = 0; i < 4; i++) if (fabsf(tgt_[i] - pos_[i]) > 0.5f || fabsf(trimT_[i] - trim_[i]) > 0.5f) return false;
    return true;
  }

  void begin_(Gait g, int steps, uint8_t speed) {
    attachAll();
    holdPower_ = false;
    speed_ = constrain(speed, 1, 3);
    static const uint16_t periods[] = {1600, 1600, 1200, 900};
    T_ = periods[speed_];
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
      case G_SWING:  A_[2] = 16; A_[3] = 16; O_[2] = 8; O_[3] = -8; break;
      case G_TIPTOE: A_[2] = 12; A_[3] = 12; O_[2] = 12; O_[3] = -12; P_[2] = -90 * D; P_[3] = 90 * D; break;
      case G_SHAKE:  A_[0] = 14; A_[1] = 14; P_[1] = 180 * D; T_ = 800; break;
      // ---- dance moves: symmetric, small, slow, feet stay on the ground
      case G_SWAY:   A_[2] = 10; A_[3] = 10; break;                       // body rocks side to side
      case G_TWIST:  A_[0] = 14; A_[1] = 14; break;                       // both feet swivel together
      case G_ROCK:   A_[0] = 8; A_[1] = 8; A_[2] = 7; A_[3] = 7; P_[2] = 90 * D; P_[3] = 90 * D; break;  // sway + twist
      case G_PUMP:   A_[2] = 6; A_[3] = -6; T_ = 600; break;              // tiny dip per game beat, mirrored
      default: home(); return;
    }
    dancing_ = (g == G_SWAY || g == G_TWIST || g == G_ROCK);
    if (dancing_ && T_ < 1400) T_ = 1400;      // dance never faster than 1.4 s per sway
    fade_ = dancing_ ? 1.0f : (g == G_PUMP ? 0.3f : 0.5f);
    rate_ = (dancing_ || g == G_PUMP) ? RATE_DANCE : RATE_GAIT;
    gait_ = g;
    t0_ = millis();
  }

  void out(int i) {
    int a = 90 + (int)lroundf(trim_[i] + SERVO_DIR[i] * pos_[i]);
    s_[i].write(constrain(a, 10, 170));
  }

  void attachAll() {
    if (attached_) return;
    for (int i = 0; i < 4; i++) s_[i].attach(PINS[i], 500, 2400);
    attached_ = true;
    // the servos stayed where they were while unpowered, so continuing from
    // the last position does not make them jump
  }

  void detachAll() {
    if (!attached_) return;
    for (int i = 0; i < 4; i++) s_[i].detach();
    attached_ = false;
  }

  Servo    s_[4];
  float    trim_[4] = {0, 0, 0, 0}, trimT_[4] = {0, 0, 0, 0};   // current / wanted trim
  float    A_[4] = {0}, O_[4] = {0}, P_[4] = {0};
  float    pos_[4] = {0}, tgt_[4] = {0};          // degrees from straight
  float    rate_ = RATE_SOFT;
  float    fade_ = 0.5f;                          // cycles to fade a move in / out
  bool     dancing_ = false;
  uint32_t T_ = 1200, t0_ = 0, idleSince_ = 0, lastUpdate_ = 0;
  int      steps_ = 0;
  Gait     gait_ = G_NONE;
  uint8_t  speed_ = 2;
  bool     attached_ = false, holdPower_ = false, ready_ = false;
  Gait     queue_[8];
  uint8_t  queueN_[8];
  uint8_t  queueLen_ = 0;
};

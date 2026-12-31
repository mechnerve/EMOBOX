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
#include "config.h"
#ifdef SERVO_PCA9685
#include "pca9685.h"
using ServoT = PcaServo;
#else
#include <ESP32Servo.h>
using ServoT = Servo;
#endif

enum Gait : uint8_t { G_NONE, G_WALK_F, G_WALK_B, G_TURN_L, G_TURN_R, G_SWING, G_TIPTOE, G_SHAKE,
                     G_SWAY, G_TWIST, G_ROCK,     // balanced dance moves
                     G_PUMP,                      // small body bob in time with the game's beats
                     G_DANCE,
                     G_TEST };                    // leg check: one joint at a time (testJoint)                   // the choreographed dance (beat engine below)

class Motion {
 public:
  void begin(const int8_t* trims) {
    setTrims(trims);
#ifndef SERVO_PCA9685
    ESP32PWM::allocateTimer(0);
    ESP32PWM::allocateTimer(1);
#endif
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

  // A servo mounted the other way round turns the leg backwards: then every
  // walk curves to one side and the dance tips over. The leg check in the app
  // finds it and sets this (saved on the robot).
  void setDir(int i, bool reversed) { if (i >= 0 && i < 4) dir_[i] = SERVO_DIR[i] * (reversed ? -1 : 1); }

  // Leg check moves, ~3.6 s each:
  //  0..3  wiggle ONE joint (hipL, hipR, ankL, ankR) by +-deg, the rest stand still
  //  4     both hips turn together and hold (feet should stay parallel)
  //  5     both ankles tilt together and hold (body should lean, feet flat)
  void testJoint(int j, float deg) {
    if (!ready_ || j < 0 || j > 5) return;
    queueLen_ = 0;
    attachAll();
    holdPower_ = true;
    test_ = j; testDeg_ = constrain(deg, 5.0f, 25.0f);
    rate_ = RATE_GAIT;
    gait_ = G_TEST;
    t0_ = millis();
  }
  int testing() const { return gait_ == G_TEST ? test_ : -1; }
  float angle(int i) const { return (i >= 0 && i < 4) ? pos_[i] : 0; }   // degrees from straight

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

  // The dance (2.5). Seen on the real robot, 2.4's dance hardly showed: every
  // move faded in and out over a whole cycle (so most of it ran at half size
  // or less) and small slow sines get lost in the MG90S gear play. Now it is
  // danced to a beat: each move snaps to a pose on the beat and HOLDS it (eased
  // in and out, so no jolts), moves at full size and blends straight into the
  // next. Every move keeps both feet flat on the floor and the weight between
  // them: the ankles either tilt together (body slides sideways, stays level)
  // or mirror each other (body bobs up and down); hips always turn together.
  void dance(uint8_t speed) {
    if (!ready_) return;
    queueLen_ = 0;
    attachAll();
    holdPower_ = false;
    speed_ = constrain(speed, 1, 3);
    static const uint16_t beats[] = {600, 600, 540, 480};
    beatMs_ = beats[speed_];
    dancing_ = true;
    rate_ = RATE_DANCE;
    gait_ = G_DANCE;
    t0_ = millis();
  }

  // Beat position while dancing (beats since the start), else -1. For the face.
  float danceBeat() const { return gait_ == G_DANCE ? float(millis() - t0_) / beatMs_ : -1.0f; }
  // How far the body is slid sideways right now, -1..1 (for the face).
  float lean() const { return constrain((pos_[2] + pos_[3]) / (2.0f * AMP_SWAY), -1.0f, 1.0f); }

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

    if (gait_ == G_TEST) {
      float t = (now - t0_) / 1000.0f;
      if (t >= TEST_S) home(true);
      else testTargets(t, tgt_);
    } else if (gait_ == G_DANCE) {
      float b = float(now - t0_) / float(beatMs_);
      if (b >= totalBeats()) home();
      else danceTargets(b, tgt_);
    } else if (gait_ != G_NONE) {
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
  static constexpr float RATE_DANCE = 200.0f;  // deg/s cap while dancing (the eased hits stay below it)

  // ---- dance engine --------------------------------------------------------
  //  BOUNCE  ankles mirror: body bobs up on every beat
  //  SWAY    ankles together: body slides left / right and holds, one per beat
  //  TWIST   hips together: body turns left / right and holds
  //  GROOVE  slide on the beat, turn on the off-beat: this is a walking rhythm,
  //          so the robot travels a few cm away...
  //  GROOVE_BACK  ...and the same with the turn half a beat EARLY walks it back.
  //          Equal beats of both: the dance ends where it started.
  //  WIGGLE  quick little turns (two per beat) while bobbing
  enum DMove : uint8_t { D_BOUNCE, D_SWAY, D_TWIST, D_GROOVE, D_WIGGLE, D_GROOVE_BACK };
  struct DStep { uint8_t move, beats; };
  static constexpr float AMP_SWAY = 13, AMP_TWIST = 13, AMP_BOB = 12;   // degrees
  static constexpr DStep CHOREO[] = {{D_BOUNCE, 4}, {D_SWAY, 8}, {D_TWIST, 8}, {D_GROOVE, 6},
                                     {D_GROOVE_BACK, 6}, {D_WIGGLE, 6}, {D_SWAY, 4}, {D_BOUNCE, 4}};
  static constexpr int N_STEPS = sizeof(CHOREO) / sizeof(CHOREO[0]);
  static float totalBeats() { int n = 0; for (int i = 0; i < N_STEPS; i++) n += CHOREO[i].beats; return n; }
  static float ease(float x) { x = constrain(x, 0.0f, 1.0f); return x * x * x * (x * (x * 6 - 15) + 10); }
  // snap to +1 / -1 on alternate beats, eased over the first `f` of the beat, then hold
  static float hit(float b, float f) {
    if (b < 0) return 0;
    int k = (int)floorf(b); float u = b - k;
    float to = (k & 1) ? -1.0f : 1.0f, from = k <= 0 ? 0.0f : -to;
    return from + (to - from) * ease(u / f);
  }
  static float bob(float b) { float u = b - floorf(b); float s = sinf(PI * u); return s * s; }  // 0 -> 1 -> 0 each beat
  static void moveAt(uint8_t m, float b, float* o) {   // o = hipL, hipR, ankL, ankR
    float h = 0, a = 0, r = 0;
    switch (m) {
      case D_BOUNCE: r = AMP_BOB * bob(b); break;
      case D_SWAY:   a = AMP_SWAY * hit(b, 0.55f); break;
      case D_TWIST:  h = AMP_TWIST * hit(b, 0.5f); break;
      case D_GROOVE: a = 8 * hit(b, 0.55f); h = 10 * hit(b - 0.5f, 0.5f); break;
      case D_GROOVE_BACK: a = 8 * hit(b, 0.55f); h = -10 * hit(b - 0.5f, 0.5f); break;   // turn leads: walks back
      case D_WIGGLE: h = 8 * hit(2 * b, 0.6f); r = 5 * bob(b); break;
    }
    o[0] = h; o[1] = h; o[2] = a + r; o[3] = a - r;
  }
  static void danceTargets(float b, float* o) {
    int i = 0; float s = 0;
    while (i < N_STEPS - 1 && b >= s + CHOREO[i].beats) { s += CHOREO[i].beats; i++; }
    float lb = b - s;
    moveAt(CHOREO[i].move, lb, o);
    // every move starts from standing and, on its last beat, glides back to
    // standing: the next move then starts cleanly on the beat (no blips)
    float back = 1.0f - ease((lb - (CHOREO[i].beats - 1)) / 0.55f);
    float env = ease(b / 0.5f) * back;          // first half beat starts gently
    for (int j = 0; j < 4; j++) o[j] *= env;
  }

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
    fade_ = (g == G_PUMP) ? 0.3f : 0.5f;      // half a cycle: moves reach full size quickly
    rate_ = (dancing_ || g == G_PUMP) ? RATE_DANCE : RATE_GAIT;
    gait_ = g;
    t0_ = millis();
  }

  // Pulse width, not whole degrees: write(int) moves in 1-degree stair steps,
  // which shows as stutter in slow moves. 500..2400 us = 0..180 deg (~0.1 deg).
  void out(int i) {
    float a = constrain(90.0f + trim_[i] + dir_[i] * pos_[i], 10.0f, 170.0f);
    s_[i].writeMicroseconds((int)lroundf(500.0f + a * (1900.0f / 180.0f)));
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

  ServoT   s_[4];
  float    trim_[4] = {0, 0, 0, 0}, trimT_[4] = {0, 0, 0, 0};   // current / wanted trim
  float    A_[4] = {0}, O_[4] = {0}, P_[4] = {0};
  float    pos_[4] = {0}, tgt_[4] = {0};          // degrees from straight
  float    rate_ = RATE_SOFT;
  float    fade_ = 0.5f;                          // cycles to fade a move in / out
  bool     dancing_ = false;
  int8_t   dir_[4] = {SERVO_DIR[0], SERVO_DIR[1], SERVO_DIR[2], SERVO_DIR[3]};
  int      test_ = 0;
  float    testDeg_ = 20;
  static constexpr float TEST_S = 3.6f;
  void testTargets(float t, float* o) {
    for (int i = 0; i < 4; i++) o[i] = 0;
    float env = ease(t / 0.4f) * ease((TEST_S - t) / 0.5f);
    if (test_ < 4) o[test_] = testDeg_ * env * sinf(2 * PI * t / 1.2f);      // three slow wiggles
    else {
      float hold = ease(t / 0.7f) * ease((TEST_S - 0.4f - t) / 0.7f);        // move, hold, come back
      if (test_ == 4) o[0] = o[1] = testDeg_ * hold;
      else            o[2] = o[3] = min(testDeg_, 10.0f) * hold;
    }
  }
  uint16_t beatMs_ = 600;
  uint32_t T_ = 1200, t0_ = 0, idleSince_ = 0, lastUpdate_ = 0;
  int      steps_ = 0;
  Gait     gait_ = G_NONE;
  uint8_t  speed_ = 2;
  bool     attached_ = false, holdPower_ = false, ready_ = false;
  Gait     queue_[8];
  uint8_t  queueN_[8];
  uint8_t  queueLen_ = 0;
};

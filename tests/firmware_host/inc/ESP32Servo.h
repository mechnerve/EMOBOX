#pragma once
#include <Arduino.h>
extern int g_servo[4]; extern int g_servoAttached; extern int g_servoWrites;
struct ESP32PWM { static void allocateTimer(int) {} };
class Servo {
 public:
  void setPeriodHertz(int) {}
  int attach(int pin, int, int) { pin_ = pin; g_servoAttached++; return 1; }
  void detach() { if (pin_ >= 0) g_servoAttached--; pin_ = -1; }
  void write(int a) { g_servo[idx()] = a; g_servoWrites++; }
 private:
  int idx() const { return pin_ == 1 ? 0 : pin_ == 10 ? 1 : pin_ == 20 ? 2 : 3; }
  int pin_ = -1;
};

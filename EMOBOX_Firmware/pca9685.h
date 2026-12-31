// ============================================================================
//  PCA9685 16-channel PWM chip (EMOBOX brain board rev D, I2C address 0x40)
//  Drives the 4 servos at 50 Hz (12-bit: ~4.9 us steps) and is used as a
//  simple output expander for: screen reset, speaker amp on/off, camera
//  power-down and camera reset (channels set fully on / fully off).
// ============================================================================
#pragma once
#include <Arduino.h>
#include <Wire.h>

class PCA9685 {
 public:
  bool begin(uint8_t addr = 0x40, float hz = 50.0f) {
    addr_ = addr;
    Wire.beginTransmission(addr_);
    if (Wire.endTransmission() != 0) return ok_ = false;
    write8(0x00, 0x10);                                   // MODE1: sleep (needed to set the prescaler)
    // prescale = round(25 MHz / (4096 * hz)) - 1   -> 121 for 50 Hz (50.0 Hz nominal)
    uint8_t pre = (uint8_t)lroundf(25000000.0f / (4096.0f * hz)) - 1;
    write8(0xFE, pre);
    write8(0x01, 0x04);                                   // MODE2: totem-pole outputs
    write8(0x00, 0x20);                                   // MODE1: wake, auto-increment
    delayMicroseconds(600);                               // oscillator start-up
    write8(0x00, 0xA0);                                   // restart PWM
    periodUs_ = 1000000.0f / (25000000.0f / (4096.0f * (pre + 1)));
    return ok_ = true;
  }
  bool ok() const { return ok_; }
  // pulse width in microseconds (servo)
  void pulseUs(uint8_t ch, int us) {
    if (!ok_) return;
    uint16_t off = (uint16_t)constrain(lroundf(us * 4096.0f / periodUs_), 0, 4095);
    setPWM(ch, 0, off);
  }
  // digital output: fully on / fully off
  void digital(uint8_t ch, bool high) {
    if (!ok_) return;
    if (high) setPWM(ch, 0x1000, 0); else setPWM(ch, 0, 0x1000);
  }
  void off(uint8_t ch) { if (ok_) setPWM(ch, 0, 0x1000); }

 private:
  void setPWM(uint8_t ch, uint16_t on, uint16_t off) {
    Wire.beginTransmission(addr_);
    Wire.write(0x06 + 4 * ch);
    Wire.write(on & 0xFF); Wire.write(on >> 8); Wire.write(off & 0xFF); Wire.write(off >> 8);
    Wire.endTransmission();
  }
  void write8(uint8_t reg, uint8_t v) {
    Wire.beginTransmission(addr_); Wire.write(reg); Wire.write(v); Wire.endTransmission();
  }
  uint8_t addr_ = 0x40;
  bool ok_ = false;
  float periodUs_ = 20000.0f;
};

inline PCA9685& pca() { static PCA9685 p; return p; }

// Servo-like wrapper so motion.h works the same on both boards
class PcaServo {
 public:
  void setPeriodHertz(int) {}
  void attach(int ch, int, int) { ch_ = ch; on_ = true; }
  void detach() { if (ch_ >= 0) pca().off(ch_); on_ = false; }
  void writeMicroseconds(int us) { if (on_ && ch_ >= 0) pca().pulseUs(ch_, us); }
 private:
  int ch_ = -1; bool on_ = false;
};

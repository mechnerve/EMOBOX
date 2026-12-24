#pragma once
#include <Arduino.h>
// Host stub of the Arduino ESP32 Update library: collects the image in memory.
extern std::vector<uint8_t> g_flashImage; extern bool g_updateEndOk; extern int g_updateWriteFailAt;
class UpdateClass {
 public:
  bool begin(size_t size) { if (size == 0) { err_ = "bad size"; return false; } size_ = size; g_flashImage.clear(); active_ = true; err_ = "No Error"; return true; }
  size_t write(uint8_t* d, size_t n) {
    if (!active_) return 0;
    if (g_updateWriteFailAt >= 0 && g_flashImage.size() + n > (size_t)g_updateWriteFailAt) { err_ = "Flash Write Failed"; return 0; }
    g_flashImage.insert(g_flashImage.end(), d, d + n); return n;
  }
  bool end(bool = false) {
    if (!active_) return false; active_ = false;
    if (g_flashImage.size() != size_) { err_ = "Not Enough Space"; return false; }
    if (g_flashImage.empty() || g_flashImage[0] != 0xE9) { err_ = "Magic byte is wrong, not 0xE9"; return false; }
    if (!g_updateEndOk) { err_ = "Could Not Activate The Firmware"; return false; }
    done_ = true; return true;
  }
  void abort() { active_ = false; err_ = "Aborted"; }
  const char* errorString() { return err_.c_str(); }
  bool isFinished() { return done_; }
 private:
  size_t size_ = 0; bool active_ = false, done_ = false; std::string err_ = "No Error";
};
extern UpdateClass Update;

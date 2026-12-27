// Host simulation of the Arduino core (just what EMOBOX uses)
#pragma once
#include <cstdint>
#include <cstring>
#include <cstdio>
#include <cstdlib>
#include <cmath>
#include <cctype>
#include <cstdarg>
#include <string>
#include <algorithm>
#include <deque>
#include <map>
#include <vector>
#include <ctime>
using std::min; using std::max;
extern uint32_t g_ms;
inline uint32_t millis() { return g_ms; }
inline void delay(uint32_t d) { g_ms += d; }
inline long random(long a) { return a <= 0 ? 0 : rand() % a; }
inline long random(long a, long b) { return b <= a ? a : a + rand() % (b - a); }
inline void randomSeed(uint32_t s) { srand(s); }
template <class T, class L, class H> inline T constrain(T x, L lo, H hi) { return x < (T)lo ? (T)lo : (x > (T)hi ? (T)hi : x); }
#define PI 3.14159265358979f
#define TWO_PI 6.28318530717958f
#define HALF_PI 1.57079632679489f
#define OUTPUT 1
#define INPUT 0
#define HIGH 1
#define LOW 0
extern int g_pins[64];
inline void pinMode(int, int) {}
inline void digitalWrite(int p, int v) { g_pins[p] = v; }
inline int digitalRead(int p) { return g_pins[p]; }
enum adc_attenuation_t { ADC_0db, ADC_2_5db, ADC_6db, ADC_11db };
inline void analogReadResolution(uint8_t) {}
inline void analogSetPinAttenuation(uint8_t, adc_attenuation_t) {}
extern uint32_t (*g_adc)(uint8_t);
inline uint32_t analogReadMilliVolts(uint8_t p) { return g_adc(p); }
class String {
 public:
  String(const char* c = "") : s_(c ? c : "") {}
  void toUpperCase() { for (auto& ch : s_) ch = toupper(ch); }
  const char* c_str() const { return s_.c_str(); }
 private:
  std::string s_;
};
struct SerialSim { void flush() {}
  void begin(int) {}
  void printf(const char* f, ...) { va_list a; va_start(a, f); vprintf(f, a); va_end(a); }
  void println(const char* s) { ::printf("%s\n", s); }
  void print(const char* s) { ::printf("%s", s); }
};
extern SerialSim Serial;
struct EspSim { bool restarted = false; void restart() { restarted = true; } uint32_t getFreeHeap() { return 200000; } uint32_t getMaxAllocHeap() { return 90000; } };
extern EspSim ESP;
// FreeRTOS queue
struct SimQueue { std::deque<std::string> d; int cap; };
typedef SimQueue* QueueHandle_t;
#define pdTRUE 1
inline QueueHandle_t xQueueCreate(int len, int) { return new SimQueue{{}, len}; }   // holds len items, like FreeRTOS
inline int xQueueSend(QueueHandle_t q, const void* d, int) { if ((int)q->d.size() >= q->cap) return 0; q->d.push_back((const char*)d); return 1; }
inline int xQueueReceive(QueueHandle_t q, void* out, int) { if (q->d.empty()) return 0; strcpy((char*)out, q->d.front().c_str()); q->d.pop_front(); return 1; }

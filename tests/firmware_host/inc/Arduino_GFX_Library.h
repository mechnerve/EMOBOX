#pragma once
#include <Arduino.h>
#define GFX_NOT_DEFINED -1
#define GFX_SKIP_OUTPUT_BEGIN -2
extern std::vector<std::string> g_frames;   // one entry per flushed frame
extern std::string g_ops;                    // drawing ops of the current frame
extern uint16_t g_panelFB[240 * 240];          // what the real panel would show (bitmaps only)
extern void (*g_panelFrameHook)();             // called when a full 240-row picture was sent
extern bool g_gfxBeginOk; extern std::pair<int,int> g_lastBand; extern bool g_bufferOk; extern bool g_directDraw;
class Arduino_DataBus {};
class Arduino_ESP32SPI : public Arduino_DataBus { public: Arduino_ESP32SPI(int8_t, int8_t, int8_t, int8_t, int8_t) {} };
class Arduino_G { public: virtual ~Arduino_G() {} virtual bool begin(int32_t = 0) { return g_gfxBeginOk; } };
class Arduino_GFX : public Arduino_G {
 public:
  void op(const char* f, ...) { char b[160]; va_list a; va_start(a, f); vsnprintf(b, sizeof b, f, a); va_end(a); g_ops += b; g_ops += ';'; }
  void fillScreen(uint16_t c) { if (g_directDraw && !g_ops.empty()) g_frames.push_back(g_ops); g_ops.clear(); op("S%u", c); }
  void fillRoundRect(int x, int y, int w, int h, int r, uint16_t c) { op("RR%d,%d,%d,%d,%d,%u", x, y, w, h, r, c); }
  void fillEllipse(int x, int y, int rx, int ry, uint16_t c) { op("E%d,%d,%d,%d,%u", x, y, rx, ry, c); }
  void fillTriangle(int a, int b, int c2, int d, int e, int f, uint16_t c) { op("T%d,%d,%d,%d,%d,%d,%u", a, b, c2, d, e, f, c); }
  void fillCircle(int x, int y, int r, uint16_t c) { op("C%d,%d,%d,%u", x, y, r, c); }
  void setTextColor(uint16_t c) { op("tc%u", c); }
  void setTextSize(uint8_t s) { ts_ = s; op("ts%d", s); }
  void setCursor(int16_t x, int16_t y) { op("cur%d,%d", x, y); }
  void print(const char* s) { op("txt:%s", s); }
  void getTextBounds(const char* s, int16_t, int16_t, int16_t* x1, int16_t* y1, uint16_t* w, uint16_t* h) { *x1 = 0; *y1 = 0; *w = strlen(s) * 6 * ts_; *h = 8 * ts_; }
  void drawIndexedBitmap(int16_t, int16_t y, uint8_t*, uint16_t*, int16_t, int16_t h, int16_t = 0) { g_frames.push_back(g_ops); g_lastBand = std::make_pair((int)y, (int)(y + h - 1)); }
  void draw16bitRGBBitmap(int16_t x, int16_t y, uint16_t* px, int16_t w, int16_t h) {
    for (int r = 0; r < h; r++) for (int c = 0; c < w; c++) {
      int X = x + c, Y = y + r; if (X >= 0 && X < 240 && Y >= 0 && Y < 240) g_panelFB[Y * 240 + X] = px[r * w + c]; }
    static uint32_t us = 0; us += (uint32_t)w * h * 16 * 1000 / 27000; g_ms += us / 1000; us %= 1000;  // 27 MHz SPI time
    if (y + h >= 240 && g_panelFrameHook) g_panelFrameHook();
  }
  uint16_t color565(uint8_t r, uint8_t g, uint8_t b) { return ((r & 0xF8) << 8) | ((g & 0xFC) << 3) | (b >> 3); }
 private:
  uint8_t ts_ = 1;
};
class Arduino_GC9A01 : public Arduino_GFX { public: Arduino_GC9A01(Arduino_DataBus*, int8_t, uint8_t, bool) {} };
class Arduino_Canvas_Indexed : public Arduino_GFX {
 public:
  Arduino_Canvas_Indexed(int16_t, int16_t, Arduino_G* o) : out_(o) {}
  bool begin(int32_t s = 0) override { if (s != GFX_SKIP_OUTPUT_BEGIN && !out_->begin(s)) return false; return g_bufferOk; }
  void flush(bool = false) { g_frames.push_back(g_ops); g_lastBand = std::make_pair(0, 239); }
  uint8_t* getFramebuffer() { static uint8_t fb[240 * 240]; return fb; }
  uint16_t* getColorIndex() { static uint16_t ci[256]; return ci; }
 private:
  Arduino_G* out_;
};
class Arduino_Canvas : public Arduino_GFX {
 public:
  Arduino_Canvas(int16_t, int16_t, Arduino_G* o) : out_(o) {}
  bool begin(int32_t s = 0) override { return out_->begin(s); }
  void flush() { g_frames.push_back(g_ops); }
 private:
  Arduino_G* out_;
};

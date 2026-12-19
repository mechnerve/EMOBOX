// ============================================================================
//  EMOBOX - display test (GC9A01 1.28" round, ESP32-C3 Super Mini)
//  Upload this first. If the screen shows colour rings + "EMOBOX OK" and two
//  eyes, the wiring is right and the full firmware will work.
//
//  Wiring (display -> ESP32-C3):
//    VCC -> 3V3      GND -> GND
//    SCL -> GPIO 4   SDA -> GPIO 6
//    DC  -> GPIO 5   CS  -> GPIO 7
//    RST -> GPIO 0   <- changed: RST must go to a pin, not to 3V3
//
//  Library: "GFX Library for Arduino" (Moon On Our Nation)
//  Board: ESP32C3 Dev Module, USB CDC On Boot: Enabled
// ============================================================================
#include <Arduino_GFX_Library.h>

#define PIN_SCK   4
#define PIN_MOSI  6
#define PIN_CS    7
#define PIN_DC    5
#define PIN_RST   0

#define SPI_HZ    27000000      // if the picture is garbled, try 10000000
#define IPS       true          // if colours look inverted (black shows white), set false
#define ROTATION  1             // 0 normal, 1 = 90 deg, 2 = 180 deg, 3 = 270 deg

Arduino_DataBus* bus = new Arduino_ESP32SPI(PIN_DC, PIN_CS, PIN_SCK, PIN_MOSI, GFX_NOT_DEFINED);
Arduino_GFX*     gfx = new Arduino_GC9A01(bus, PIN_RST, ROTATION, IPS);

void setup() {
  Serial.begin(115200);
  delay(1500);                                  // time to open Serial Monitor
  Serial.println("\nEMOBOX display test");

  if (!gfx->begin(SPI_HZ)) {
    Serial.println("gfx->begin() FAILED");
    while (true) delay(1000);
  }
  Serial.println("display started");

  // 1) full-screen colours: red, green, blue, white, black
  const uint16_t cols[] = {RGB565_RED, RGB565_GREEN, RGB565_BLUE, RGB565_WHITE, RGB565_BLACK};
  const char* names[] = {"red", "green", "blue", "white", "black"};
  for (int i = 0; i < 5; i++) {
    Serial.printf("fill %s\n", names[i]);
    gfx->fillScreen(cols[i]);
    delay(600);
  }

  // 2) colour rings + text
  for (int r = 120; r > 0; r -= 12) {
    uint16_t c = gfx->color565((r * 2) & 255, 255 - r * 2, 128 + r);
    gfx->fillCircle(120, 120, r, c);
  }
  gfx->setTextColor(RGB565_WHITE);
  gfx->setTextSize(3);
  gfx->setCursor(42, 108);
  gfx->print("EMOBOX OK");
  delay(2000);

  // 3) two eyes
  gfx->fillScreen(RGB565_BLACK);
  uint16_t cyan = gfx->color565(0x33, 0xE0, 0xFF);
  gfx->fillRoundRect(62, 80, 44, 70, 18, cyan);
  gfx->fillRoundRect(134, 80, 44, 70, 18, cyan);
  Serial.println("done - you should see two cyan eyes");
}

void loop() {
  // blink every 3 s
  static uint32_t t = 0;
  if (millis() - t > 3000) {
    t = millis();
    uint16_t cyan = gfx->color565(0x33, 0xE0, 0xFF);
    gfx->fillRect(60, 80, 120, 72, RGB565_BLACK);
    gfx->fillRoundRect(62, 112, 44, 8, 4, cyan);
    gfx->fillRoundRect(134, 112, 44, 8, 4, cyan);
    delay(150);
    gfx->fillRect(60, 80, 120, 72, RGB565_BLACK);
    gfx->fillRoundRect(62, 80, 44, 70, 18, cyan);
    gfx->fillRoundRect(134, 80, 44, 70, 18, cyan);
  }
}

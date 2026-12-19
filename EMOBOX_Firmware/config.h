// ============================================================================
//  EMOBOX firmware - configuration
//  Board: ESP32-C3 Super Mini   (Arduino IDE board: "ESP32C3 Dev Module")
// ============================================================================
#pragma once

#define FW_VERSION "1.0.0"

// ---------------- Pins (ESP32-C3 Super Mini) --------------------------------
// Display: 1.28" round GC9A01, 7 pins: VCC GND SCL SDA DC CS RST
#define PIN_TFT_SCK   4     // display SCL
#define PIN_TFT_MOSI  6     // display SDA
#define PIN_TFT_CS    7     // display CS
#define PIN_TFT_DC    5     // display DC
#define PIN_TFT_RST  -1     // wire display RST to 3V3 (software reset is used)

// Servos (ESP32Servo can only use GPIO 1-10 and 18-21 on the C3)
#define PIN_HIP_L     1
#define PIN_HIP_R    10
#define PIN_ANKLE_L  20
#define PIN_ANKLE_R  21     // note: may twitch for a moment at power-on (boot log pin)

#define PIN_BATT      3     // battery + through 100k / 100k divider -> GPIO3
#define PIN_LED       0     // status LED through 220 ohm to GND

// Do NOT use GPIO 2, 8, 9 (boot strapping pins).

// ---------------- Servo direction ------------------------------------------
// If a servo moves the wrong way while walking, change its 1 to -1.
// Order: hip L, hip R, ankle L, ankle R
static const int8_t SERVO_DIR[4] = { 1, 1, 1, 1 };

// ---------------- Battery ---------------------------------------------------
#define BATT_DIVIDER   2.0f   // 100k / 100k divider
#define BATT_LOW_PCT   10     // sleepy eyes below this
#define BATT_EMPTY_PCT 4      // goes to sleep below this

// ---------------- Bluetooth (must match the phone app) ----------------------
#define BLE_SERVICE_UUID "6e7b0001-5d1e-4c6a-9a43-454d4f424f58"
#define BLE_CMD_UUID     "6e7b0002-5d1e-4c6a-9a43-454d4f424f58"   // phone -> robot (write)
#define BLE_STATE_UUID   "6e7b0003-5d1e-4c6a-9a43-454d4f424f58"   // robot -> phone (notify)

// ---------------- Display ---------------------------------------------------
#define SCREEN_W 240
#define SCREEN_H 240
#define FRAME_MS 33           // ~30 frames per second

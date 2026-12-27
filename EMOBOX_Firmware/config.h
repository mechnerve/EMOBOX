// ============================================================================
//  EMOBOX firmware - configuration
//  Board: ESP32-C3 Super Mini   (Arduino IDE board: "ESP32C3 Dev Module")
// ============================================================================
#pragma once

#define FW_VERSION "2.6.3"

#if CONFIG_IDF_TARGET_ESP32S3
// ---------------- Pins (EMOBOX main board rev A, ESP32-S3-WROOM-1-N16R8) ----
// One PCB with battery charger, 5 V servo supply, balance sensor, speaker amp,
// microphone, RGB LED and touch pads. Full map: hardware/pcb/README.md
#define EMOBOX_BOARD  1
#define PIN_TFT_SCK   40
#define PIN_TFT_MOSI  41
#define PIN_TFT_CS    42
#define PIN_TFT_DC    39
#define PIN_TFT_RST   38
#define PIN_TFT_BL    2     // backlight, driven high at start
#define PIN_HIP_L     10
#define PIN_HIP_R     11
#define PIN_ANKLE_L   12
#define PIN_ANKLE_R   13
#define PIN_LED       14    // WS2812B RGB status LED
#define LED_IS_RGB    1
#define LED_ACTIVE_LOW 0
// on the board, not used by this firmware yet:
#define PIN_BAT_ADC   3     // battery voltage / 2
#define PIN_IMU_INT   1     // LSM6DS3TR-C INT1
#define PIN_SDA       8
#define PIN_SCL       9
#define PIN_I2S_BCLK  44    // rev C board: IO44 (RXD0 pin), moved from IO15 for a clean 2-layer route
#define PIN_I2S_LRCLK 16
#define PIN_I2S_DOUT  17    // to MAX98357A speaker amp
#define PIN_I2S_DIN   18    // from ICS-43434 microphone
#define PIN_AMP_SD    48    // amp on (high) / off (low)
#define PIN_CHRG      47    // low while charging
#define PIN_TOUCH1    4
#define PIN_TOUCH2    5
#define PIN_TOUCH3    6
#define PIN_TOUCH4    7
#else
// ---------------- Pins (ESP32-C3 Super Mini) --------------------------------
// Display: 1.28" round GC9A01, 7 pins: VCC GND SCL SDA DC CS RST
#define PIN_TFT_SCK   4     // display SCL
#define PIN_TFT_MOSI  6     // display SDA
#define PIN_TFT_CS    7     // display CS
#define PIN_TFT_DC    5     // display DC
#define PIN_TFT_RST   0     // display RST -> GPIO 0 (the display needs a real reset pulse)

// Servos (ESP32Servo can only use GPIO 1-10 and 18-21 on the C3)
#define PIN_HIP_L     1
#define PIN_HIP_R    10
#define PIN_ANKLE_L  20
#define PIN_ANKLE_R  21     // note: may twitch for a moment at power-on (boot log pin)

#define PIN_LED       8     // built-in blue LED on the Super Mini board
#define LED_ACTIVE_LOW 1    // built-in LED lights when the pin is LOW
#endif
#define TFT_SPI_HZ    27000000   // 27 MHz: safe with jumper wires

// Screen turn, to match how the display is mounted in the head:
//   0 = normal   1 = turned 90 deg   2 = upside down (180)   3 = turned 270 deg
// If the eyes look sideways, try 1 or 3. If upside down, use 2.
#define DISPLAY_ROTATION  1

// Keep GPIO 2 and 9 free (boot pins). GPIO 8 is only used for the built-in LED.

// ---------------- Servo direction ------------------------------------------
// If a servo moves the wrong way while walking, change its 1 to -1.
// Order: hip L, hip R, ankle L, ankle R
static const int8_t SERVO_DIR[4] = { 1, 1, 1, 1 };

// 1 = use the legs. Set 0 to test the face + app with the servos unplugged.
#define ENABLE_SERVOS 1

// ---------------- Battery ---------------------------------------------------
// (battery monitoring removed for now - GPIO3 is not used)

// ---------------- Bluetooth (must match the phone app) ----------------------
#define BLE_SERVICE_UUID "6e7b0001-5d1e-4c6a-9a43-454d4f424f58"
#define BLE_CMD_UUID     "6e7b0002-5d1e-4c6a-9a43-454d4f424f58"   // phone -> robot (write)
#define BLE_STATE_UUID   "6e7b0003-5d1e-4c6a-9a43-454d4f424f58"   // robot -> phone (notify)
#define BLE_OTA_UUID     "6e7b0004-5d1e-4c6a-9a43-454d4f424f58"   // phone -> robot firmware update data

// ---------------- Display ---------------------------------------------------
#define SCREEN_W 240
#define SCREEN_H 240
#define FRAME_MS 30           // up to 33 frames per second (only the eye area is sent each frame)

// ============================================================================
//  EMOBOX firmware - configuration
//  Board: ESP32-C3 Super Mini   (Arduino IDE board: "ESP32C3 Dev Module")
// ============================================================================
#pragma once

#define FW_VERSION "2.6.3"

#if CONFIG_IDF_TARGET_ESP32S3
// ---------------- Pins (EMOBOX brain board rev D, ESP32-S3-WROOM-1-N16R8) ---
// Two boards: brain (this chip, camera, sound, sensors) + power (battery, charger,
// 5 V servo supply), joined by a 14-pin cable. Full map: hardware/pcb/README.md
#define EMOBOX_BOARD  4
#define PIN_TFT_SCK   47
#define PIN_TFT_MOSI  48
#define PIN_TFT_CS    44
#define PIN_TFT_DC    45
#define PIN_TFT_RST   GFX_NOT_DEFINED   // screen reset comes from the PCA9685 (channel PCA_LCD_RST)
#define PIN_TFT_BL    43    // backlight (PWM capable)
#define PIN_LED       46    // WS2812B RGB status LED
#define LED_IS_RGB    1
#define LED_ACTIVE_LOW 0
#define PIN_SDA       8
#define PIN_SCL       9
// servos and a few outputs live on the PCA9685 (I2C 0x40), channels:
#define SERVO_PCA9685 1
#define PIN_HIP_L     0     // PCA channel numbers (not GPIOs) on this board
#define PIN_HIP_R     1
#define PIN_ANKLE_L   2
#define PIN_ANKLE_R   3
#define PCA_LCD_RST   4
#define PCA_AMP_SD    5     // amp on (high) / off (low)
#define PCA_CAM_PWDN  6     // camera power-down (high = off)
#define PCA_CAM_RST   7     // camera reset (low = reset)
#define PCA_SPARE     8     // spare PWM output on the SPARE header
// on the board, not used by this firmware yet:
#define PIN_BAT_ADC   3     // battery voltage / 2
#define PIN_CHRG      2     // low while charging
#define PIN_IMU_INT   1     // LSM6DS3TR-C INT1
#define PIN_I2S_BCLK  39
#define PIN_I2S_LRCLK 40
#define PIN_I2S_DOUT  41    // to MAX98357A speaker amp
#define PIN_I2S_DIN   42    // from ICS-43434 microphone
#define PIN_TOUCH1    4
#define PIN_TOUCH2    5
#define PIN_TOUCH3    6
#define PIN_TOUCH4    7
// OV2640 camera (24 MHz clock from an oscillator on the board, so no XCLK pin)
#define CAM_PIN_XCLK  -1
#define CAM_PIN_SIOD  8
#define CAM_PIN_SIOC  9
#define CAM_PIN_D0    10
#define CAM_PIN_D1    11
#define CAM_PIN_D2    12
#define CAM_PIN_D3    13
#define CAM_PIN_D4    14
#define CAM_PIN_D5    15
#define CAM_PIN_D6    16
#define CAM_PIN_D7    17
#define CAM_PIN_VSYNC 18
#define CAM_PIN_HREF  21
#define CAM_PIN_PCLK  38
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

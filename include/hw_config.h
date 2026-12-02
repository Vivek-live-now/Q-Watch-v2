#ifndef HW_CONFIG_H
#define HW_CONFIG_H

// ============================================================================
// Q-WATCH v2 HARDWARE CONFIGURATION (M5Stack M5StickS3 / ESP32-S3-PICO-1-N8R8)
// ============================================================================
#ifndef QWATCH_M5STICKS3
#define QWATCH_M5STICKS3 1
#endif

// Flip to 1 once the Top Hat2-Bus 3-way rocker switch is wired to GPIO 1/8/2
#ifndef QWATCH_ENABLE_HAT_ROCKER
#define QWATCH_ENABLE_HAT_ROCKER 0
#endif

// ----------------------------------------------------------------------------
// M5StickS3 Onboard Display (ST7789P3 1.14" 135x240 IPS managed by M5GFX)
// Virtual 128x64 U8g2 framebuffer is blitted cleanly to M5.Display
// ----------------------------------------------------------------------------
#define OLED_MOSI  -1
#define OLED_CLK   -1
#define OLED_CS    -1
#define OLED_DC    -1
#define OLED_RST   -1

// ----------------------------------------------------------------------------
// Bottom Grove Port (HY2.0-4P 2.0mm) -> External I2C Bus
// [BME280, QMC5883P, MAX30102] (Feed raw 3.3V sensors from Hat2 3V3_L2!)
// ----------------------------------------------------------------------------
#define I2C_SDA    9
#define I2C_SCL    10

// ----------------------------------------------------------------------------
// Top Hat2-Bus (2.54mm) -> MicroSD Card (SPI) & Optional 3-Way Rocker
// ----------------------------------------------------------------------------
#define SD_SCK     5
#define SD_CS      4
#define SD_MISO    6
#define SD_MOSI    7

#define BTN_UP     1   // Hat2 Pin 7 (Left)
#define BTN_OK     8   // Hat2 Pin 9 (Left)
#define BTN_SEL    BTN_OK
#define BTN_DN     2   // Hat2 Pin 14 (Right)
#define BTN_CANCEL 12  // Onboard M5.BtnB fallback (GPIO 12)

// Onboard M5StickS3 User Buttons (BtnA = GPIO 11, BtnB = GPIO 12)
#define M5_BTN_A_PIN 11
#define M5_BTN_B_PIN 12

// ----------------------------------------------------------------------------
// Onboard BMI270 IMU (Internal via M5.Imu)
// ----------------------------------------------------------------------------
#define MPU_INT    -1

// ----------------------------------------------------------------------------
// M5StickS3 Onboard Infrared Transceiver (IR TX + IR RX)
// ----------------------------------------------------------------------------
#define IR_RX      42
#define IR_TX      46

// ----------------------------------------------------------------------------
// Audio (ES8311 I2S + 1W Speaker via M5.Speaker), PMIC Battery, Virtual RGB LED
// ----------------------------------------------------------------------------
#define BUZZER_PIN   -1
#define BATTERY_ADC  -1
#define RGB_LED      -1
#define VIBRATOR_PIN -1

#endif // HW_CONFIG_H

#pragma once

#include <stdint.h>

/**
 * Q-Watch v2.0 Hardware Configuration (M5StickS3 / ESP32-S3-PICO-1-N8R8)
 *
 * Onboard peripherals (ST7789P3 display, M5PM1 PMIC, BMI270 IMU, RX8130 RTC,
 * ES8311 I2S audio codec + MEMS mic + 1W speaker, IR TX/RX) are managed
 * through M5Unified.
 *
 * All-Digital Expansion Layout (Zero Strapping Pins, Zero Resistors):
 *   - Top Hat2-Bus (2.54mm): MicroSD (SPI) + 3-Way Rocker (UP / OK / DOWN)
 *   - Bottom Grove (2.0mm):  External I2C (BME280, QMC5883P, MAX30102)
 */

namespace QWatchV2 {
    constexpr const char* FW_VERSION  = "2.0.0-alpha";
    constexpr const char* DEVICE_NAME = "Q-Watch v2 (M5StickS3)";

    // Display geometry (ST7789P3 1.14" Color IPS)
    constexpr int DISPLAY_WIDTH  = 135;
    constexpr int DISPLAY_HEIGHT = 240;

    // Top Hat2-Bus: MicroSD Card (SPI)
    constexpr int PIN_SD_SCK  = 5;  // Hat2 Pin 2 (Right)
    constexpr int PIN_SD_CS   = 4;  // Hat2 Pin 4 (Right)
    constexpr int PIN_SD_MISO = 6;  // Hat2 Pin 6 (Right)
    constexpr int PIN_SD_MOSI = 7;  // Hat2 Pin 8 (Right)

    // Top Hat2-Bus: 3-Way Rocker Switch (All-Digital, INPUT_PULLUP, Active-Low to GND)
    constexpr int PIN_BTN_UP   = 1;  // Hat2 Pin 7 (Left)
    constexpr int PIN_BTN_OK   = 8;  // Hat2 Pin 9 (Left)
    constexpr int PIN_BTN_DOWN = 2;  // Hat2 Pin 14 (Right)

    // Bottom Grove Port (HY2.0-4P / 2.0mm): External I2C Bus
    // NOTE: Grove Pin 2 is EXT_5V (enable via M5.Power.setExtOutput(true));
    //       power raw 3.3V-only sensors from Top Hat 3V3_L2 (Pin 13 Left).
    constexpr int PIN_EXT_SDA = 9;   // Grove Pin 3 (White)
    constexpr int PIN_EXT_SCL = 10;  // Grove Pin 4 (Yellow)

    // External I2C sensor addresses
    constexpr uint8_t I2C_ADDR_BME280   = 0x76;
    constexpr uint8_t I2C_ADDR_MAX30102 = 0x57;
}

#pragma once

#include <stdint.h>

/**
 * Q-Watch v2.0 Hardware Configuration (M5StickS3 / ESP32-S3-PICO-1-N8R8)
 *
 * Onboard peripherals (ST7789P3 display, M5PM1 PMIC, BMI270 IMU, RX8130 RTC,
 * ES8311 I2S audio codec + MEMS mic + 1W speaker, IR TX/RX) are managed
 * through M5Unified.
 *
 * Phase 1 runs 100% zero-soldering using M5.BtnA, M5.BtnB, ST7789P3 IPS,
 * RX8130 RTC, M5PM1 PMIC, and BMI270 IMU.
 *
 * Set QWATCH_ENABLE_HAT_ROCKER to 1 once the Top Hat2-Bus 3-way rocker is wired.
 */
#ifndef QWATCH_ENABLE_HAT_ROCKER
#define QWATCH_ENABLE_HAT_ROCKER 0
#endif

namespace QWatchV2 {
    constexpr const char* FW_VERSION  = "2.0.0-alpha.1";
    constexpr const char* DEVICE_NAME = "Q-Watch v2 (M5StickS3)";

    // Landscape display geometry (ST7789P3 1.14" Color IPS, rotation 1 or 3)
    constexpr int DISPLAY_WIDTH  = 240;
    constexpr int DISPLAY_HEIGHT = 135;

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
    // NOTE: Grove Pin 2 is EXT_5V; feed raw 3.3V-only sensors from Top Hat 3V3_L2 (Pin 13 Left).
    constexpr int PIN_EXT_SDA = 9;   // Grove Pin 3 (White)
    constexpr int PIN_EXT_SCL = 10;  // Grove Pin 4 (Yellow)

    // External I2C sensor addresses
    constexpr uint8_t I2C_ADDR_BME280   = 0x76;
    constexpr uint8_t I2C_ADDR_MAX30102 = 0x57;
}

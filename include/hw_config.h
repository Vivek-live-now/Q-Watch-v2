#pragma once

/**
 * Q-Watch v2.0 Hardware Configuration (M5StickS3 / ESP32-S3-PICO-1-N8R8)
 *
 * Onboard peripherals (display, PMIC/M5PM1, BMI270 IMU, RX8130 RTC,
 * ES8311 I2S audio codec + MEMS mic + 1W speaker, IR TX/RX) are managed
 * through M5Unified.
 *
 * Modular Tactical Hat / Grove Expansion (Planned):
 *   - I2C Sensors (Grove / Hat2-Bus): BME280, QMC5883P Magnetometer, MAX30102
 *   - SPI Storage (Hat2-Bus): MicroSD Card Reader
 */

namespace QWatchV2 {
    constexpr const char* FW_VERSION = "2.0.0-alpha";
    constexpr const char* DEVICE_NAME = "Q-Watch v2 (M5StickS3)";

    // Display geometry (ST7789P3 1.14" Color IPS)
    constexpr int DISPLAY_WIDTH  = 135;
    constexpr int DISPLAY_HEIGHT = 240;

    // External I2C sensor addresses (for Tactical Hat / Grove expansion)
    constexpr uint8_t I2C_ADDR_BME280   = 0x76;
    constexpr uint8_t I2C_ADDR_MAX30102 = 0x57;
}

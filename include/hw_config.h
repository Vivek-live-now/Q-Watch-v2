#pragma once

#include <stdint.h>

/**
 * Q-Watch v2.0 Hardware Configuration (M5StickS3 / ESP32-S3-PICO-1-N8R8)
 *
 * Onboard peripherals (ST7789P3 display, M5PM1 PMIC, BMI270 IMU, RX8130 RTC,
 * ES8311 I2S audio codec + MEMS mic + 1W speaker, IR TX/RX) are managed
 * through M5Unified.
 *
 * Top Hat2-Bus All-in-One Expansion (no bottom Grove connector required):
 *   - MicroSD (SPI): GPIO 4 (CS), GPIO 5 (SCK), GPIO 6 (MISO), GPIO 7 (MOSI)
 *   - External I2C (3V3_L2): GPIO 1 (SDA), GPIO 2 (SCL)
 *   - 3-Way Rocker (1-Pin ADC1_CH7 Ladder): GPIO 8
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

    // Top Hat2-Bus: External I2C Bus (BME280, QMC5883P, MAX30102 @ 3V3_L2)
    constexpr int PIN_EXT_SDA = 1;  // Hat2 Pin 7 (Left)
    constexpr int PIN_EXT_SCL = 2;  // Hat2 Pin 14 (Right)

    // Top Hat2-Bus: 3-Way Rocker Switch (1-Wire ADC1_CH7 Resistor Ladder)
    // 10k pull-up to 3V3_L2; switches to GND: UP=0R (~0mV), OK=4.7k (~1055mV), DOWN=15k (~1980mV)
    constexpr int PIN_ROCKER_ADC        = 8;     // Hat2 Pin 9 (Left), ADC1_CH7 (Wi-Fi/BLE safe)
    constexpr int ROCKER_MV_UP_MAX      = 500;   // < 500 mV  -> UP
    constexpr int ROCKER_MV_OK_MAX      = 1500;  // 500..1500 mV -> OK
    constexpr int ROCKER_MV_DOWN_MAX    = 2650;  // 1500..2650 mV -> DOWN (>= 2650 mV -> IDLE)

    // External I2C sensor addresses
    constexpr uint8_t I2C_ADDR_BME280   = 0x76;
    constexpr uint8_t I2C_ADDR_MAX30102 = 0x57;
}

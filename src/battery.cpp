#include "battery.h"
#include "hw_config.h"
#if QWATCH_M5STICKS3
#include <M5Unified.h>
#endif

BatteryMonitor battery;

void BatteryMonitor::begin() {
#if !QWATCH_M5STICKS3
    analogReadResolution(12);
    analogSetAttenuation(ADC_11db);
    pinMode(BATTERY_ADC, INPUT);
#endif
}

float BatteryMonitor::readVoltage() {
    uint32_t now = millis();
    if (cached_voltage > 0.0f && (now - last_read_time < 2000)) {
        return cached_voltage;
    }
    last_read_time = now;

#if QWATCH_M5STICKS3
    int16_t mv = M5.Power.getBatteryVoltage();
    if (mv > 0) {
        cached_voltage = mv / 1000.0f;
    } else if (cached_voltage <= 0.0f) {
        cached_voltage = 3.85f;
    }
    return cached_voltage;
#else
    uint32_t mv_sum = 0;
    const int NUM_SAMPLES = 10;
    for (int i = 0; i < NUM_SAMPLES; i++) {
        mv_sum += analogReadMilliVolts(BATTERY_ADC);
    }
    uint32_t mv_avg = mv_sum / NUM_SAMPLES;
    float actual_voltage = (mv_avg * 2.0f) / 1000.0f;
    cached_voltage = actual_voltage * CALIBRATION_MULTIPLIER;
    return cached_voltage;
#endif
}

int BatteryMonitor::readPercentage() {
#if QWATCH_M5STICKS3
    int32_t pct = M5.Power.getBatteryLevel();
    if (pct >= 0 && pct <= 100) {
        return static_cast<int>(pct);
    }
#endif
    float v = readVoltage();
    if (v >= 4.20f) return 100;
    if (v >= 4.10f) return 90;
    if (v >= 4.00f) return 80;
    if (v >= 3.90f) return 60;
    if (v >= 3.80f) return 40;
    if (v >= 3.70f) return 20;
    if (v >= 3.60f) return 10;
    if (v >= 3.50f) return 5;
    return 0;
}

float BatteryMonitor::getCoreTemperature() {
#ifdef ARDUINO
    return temperatureRead();
#else
    return 42.0f;
#endif
}

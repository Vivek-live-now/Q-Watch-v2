#include "imu_manager.h"
#include <M5Unified.h>
#include <cmath>

ImuManager imuManager;

void ImuManager::begin() {
    available = M5.Imu.isEnabled();
}

void ImuManager::update() {
    if (!available) return;

    uint32_t now = millis();
    if (now - last_poll_ms < 40) return;
    last_poll_ms = now;

    M5.Imu.getAccel(&ax, &ay, &az);
    M5.Imu.getGyro(&gx, &gy, &gz);

    // Lightweight magnitude-threshold step detector
    float mag = sqrtf(ax * ax + ay * ay + az * az);
    if (mag > 1.28f && !step_peak && (now - last_step_ms > 280)) {
        step_peak = true;
        last_step_ms = now;
        steps++;
    } else if (mag < 1.12f) {
        step_peak = false;
    }
}

float ImuManager::getPitchDeg() const {
    return atan2f(-ax, sqrtf(ay * ay + az * az)) * (180.0f / 3.14159265f);
}

float ImuManager::getRollDeg() const {
    return atan2f(ay, az) * (180.0f / 3.14159265f);
}

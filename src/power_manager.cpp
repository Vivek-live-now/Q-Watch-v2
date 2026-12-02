#include "power_manager.h"
#include "settings_manager.h"
#include <M5Unified.h>

PowerManager powerManager;

void PowerManager::begin() {
    applyBrightness(settingsManager.get().brightness);
    update();
}

void PowerManager::update() {
    uint32_t now = millis();
    if (last_poll_ms != 0 && (now - last_poll_ms < 1000)) return;
    last_poll_ms = now;

    int32_t pct = M5.Power.getBatteryLevel();
    if (pct >= 0 && pct <= 100) {
        batt_pct = pct;
    }

    int16_t mv = M5.Power.getBatteryVoltage();
    if (mv > 0) {
        batt_mv = mv;
    }

    charging = (M5.Power.isCharging() == m5::Power_Class::is_charging);
}

void PowerManager::setDimmed(bool dim) {
    dimmed = dim;
    M5.Display.setBrightness(dim ? 0 : settingsManager.get().brightness);
}

void PowerManager::applyBrightness(uint8_t level) {
    if (!dimmed) {
        M5.Display.setBrightness(level);
    }
}

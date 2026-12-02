#pragma once

#include <stdint.h>

class PowerManager {
public:
    void begin();
    void update();

    int getBatteryPercent() const { return batt_pct; }
    int getBatteryMilliVolts() const { return batt_mv; }
    bool isCharging() const { return charging; }

    void setDimmed(bool dim);
    bool isDimmed() const { return dimmed; }
    void applyBrightness(uint8_t level);

private:
    int batt_pct = 100;
    int batt_mv = 4100;
    bool charging = false;
    bool dimmed = false;
    uint32_t last_poll_ms = 0;
};

extern PowerManager powerManager;

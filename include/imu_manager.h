#pragma once

#include <stdint.h>

class ImuManager {
public:
    void begin();
    void update();

    bool isAvailable() const { return available; }
    float getAccelX() const { return ax; }
    float getAccelY() const { return ay; }
    float getAccelZ() const { return az; }
    float getGyroX() const { return gx; }
    float getGyroY() const { return gy; }
    float getGyroZ() const { return gz; }
    float getPitchDeg() const;
    float getRollDeg() const;

    uint32_t getSteps() const { return steps; }
    void resetSteps() { steps = 0; }

private:
    bool available = false;
    float ax = 0.0f, ay = 0.0f, az = 1.0f;
    float gx = 0.0f, gy = 0.0f, gz = 0.0f;
    uint32_t steps = 0;
    bool step_peak = false;
    uint32_t last_step_ms = 0;
    uint32_t last_poll_ms = 0;
};

extern ImuManager imuManager;

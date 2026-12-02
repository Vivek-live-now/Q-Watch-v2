#include <M5Unified.h>
#include "hw_config.h"
#include "settings_manager.h"
#include "button_manager.h"
#include "clock_manager.h"
#include "power_manager.h"
#include "imu_manager.h"
#include "display_manager.h"

void setup() {
    auto cfg = M5.config();
    cfg.internal_imu = true;
    cfg.internal_rtc = true;
    cfg.internal_spk = true;
    cfg.internal_mic = true;
    M5.begin(cfg);

    settingsManager.begin();
    powerManager.begin();
    qclock.begin();
    imuManager.begin();
    btnManager.begin();
    displayManager.begin();
}

void loop() {
    M5.update();
    btnManager.update();
    qclock.update();
    powerManager.update();
    imuManager.update();
    displayManager.handleInput();
    displayManager.render();
    delay(15);
}

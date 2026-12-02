#include <M5Unified.h>
#include "hw_config.h"
#include "settings_manager.h"
#include "button_manager.h"
#include "clock_manager.h"
#include "power_manager.h"
#include "imu_manager.h"
#include "sound_manager.h"
#include "timekeeping_manager.h"
#include "mochi_manager.h"
#include "wifi_recon.h"
#include "display_manager.h"

void setup() {
    auto cfg = M5.config();
    cfg.internal_imu = true;
    cfg.internal_rtc = true;
    cfg.internal_spk = true;
    cfg.internal_mic = false; // Speaker active by default; Mic enabled on demand
    M5.begin(cfg);

    settingsManager.begin();
    powerManager.begin();
    soundManager.begin();
    qclock.begin();
    timekeeping.begin();
    imuManager.begin();
    mochiManager.begin();
    btnManager.begin();
    displayManager.begin();

    soundManager.playBoot();
}

void loop() {
    M5.update();
    btnManager.update();
    qclock.update();
    timekeeping.update();
    powerManager.update();
    imuManager.update();
    soundManager.update();
    wifiRecon.update();
    displayManager.handleInput();
    displayManager.render();
    delay(15);
}

#include <M5Unified.h>
#include "hw_config.h"

void setup() {
    auto cfg = M5.config();
    cfg.internal_imu = true;
    cfg.internal_rtc = true;
    cfg.internal_spk = true;
    cfg.internal_mic = true;
    M5.begin(cfg);

    M5.Display.setRotation(1);
    M5.Display.fillScreen(TFT_BLACK);
    M5.Display.setTextColor(TFT_CYAN, TFT_BLACK);
    M5.Display.setTextSize(2);
    M5.Display.setCursor(10, 24);
    M5.Display.println("007 Q-Watch v2");

    M5.Display.setTextColor(TFT_WHITE, TFT_BLACK);
    M5.Display.setTextSize(1);
    M5.Display.setCursor(10, 56);
    M5.Display.printf("FW: %s\n", QWatchV2::FW_VERSION);
    M5.Display.setCursor(10, 74);
    M5.Display.println("Target: M5StickS3");
    M5.Display.setCursor(10, 92);
    M5.Display.println("Status: Scaffold Ready");
}

void loop() {
    M5.update();
    delay(20);
}

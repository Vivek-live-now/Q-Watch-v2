#pragma once

#include <M5Unified.h>
#include <M5GFX.h>

enum class AppScreen : uint8_t {
    HOME = 0,
    MENU,
    MOCHI,
    STOPWATCH,
    TIMER,
    ALARMS,
    JUKEBOX,
    MIC_SCOPE,
    WIFI_RECON,
    BATTERY,
    IMU,
    TIME_SET,
    ABOUT
};

class DisplayManager {
public:
    void begin();
    void handleInput();
    void render();
    void applyRotation();

private:
    M5Canvas canvas{&M5.Display};
    AppScreen screen = AppScreen::HOME;
    int menu_idx = 0;

    // Time editor
    int time_edit_field = 0; // 0=Hour, 1=Min, 2=Day, 3=Month, 4=Year, 5=Save
    int edit_h = 12, edit_m = 0, edit_d = 2, edit_mo = 12, edit_y = 2026;

    // App sub-states
    int alarm_sel = 0;
    uint8_t jukebox_sel = 0;
    bool mic_waveform_mode = false;
    bool wifi_list_mode = false;
    int16_t mic_samples[256] = {};
    float mic_bands[16] = {};
    uint32_t last_mic_ms = 0;

    uint32_t last_render_ms = 0;
    uint32_t last_mochi_ms = 0;
    bool force_redraw = true;

    uint16_t accentColor() const;
    uint16_t dimAccentColor() const;

    void switchScreen(AppScreen next);
    void enterTimeEdit();

    void drawHome();
    void drawHomeDigital();
    void drawHomeAnalog();
    void drawHomeRetro();
    void drawHomeMission();

    void drawMenu();
    void drawMochi();
    void drawStopwatch();
    void drawTimer();
    void drawAlarms();
    void drawJukebox();
    void drawMicScope();
    void drawWifiRecon();
    void drawBattery();
    void drawImu();
    void drawTimeSet();
    void drawAbout();

    void drawCornerBrackets(uint16_t color);
};

extern DisplayManager displayManager;

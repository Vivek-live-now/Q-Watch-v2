#pragma once

#include <M5Unified.h>
#include <M5GFX.h>

enum class AppScreen : uint8_t {
    HOME = 0,
    MENU,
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
    int time_edit_field = 0; // 0=Hour, 1=Min, 2=Day, 3=Month, 4=Year, 5=Save
    int edit_h = 12, edit_m = 0, edit_d = 2, edit_mo = 12, edit_y = 2026;
    uint32_t last_render_ms = 0;
    bool force_redraw = true;

    uint16_t accentColor() const;
    uint16_t dimAccentColor() const;

    void drawHome();
    void drawHomeDigital();
    void drawHomeAnalog();
    void drawHomeRetro();
    void drawHomeMission();

    void drawMenu();
    void drawBattery();
    void drawImu();
    void drawTimeSet();
    void drawAbout();

    void drawCornerBrackets(uint16_t color);
    void enterTimeEdit();
};

extern DisplayManager displayManager;

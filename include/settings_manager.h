#pragma once

#include <stdint.h>

enum class WatchFace : uint8_t {
    DIGITAL = 0,
    ANALOG  = 1,
    RETRO   = 2,
    MISSION = 3,
    COUNT   = 4
};

enum class ThemeColor : uint8_t {
    CYAN  = 0,
    GREEN = 1,
    AMBER = 2,
    WHITE = 3,
    COUNT = 4
};

struct SettingsData {
    uint8_t watch_face;       // 0..3
    uint8_t theme_color;      // 0..3
    bool    format_24hr;      // true = 24h, false = 12h
    uint8_t rotation;         // 1 or 3 (landscape)
    uint8_t brightness;       // 30..255
    uint32_t step_goal;       // default 10000
    bool    show_date;
    bool    show_battery;
    bool    show_steps;
};

class SettingsManager {
public:
    void begin();
    void save();
    SettingsData& get() { return data; }
    const SettingsData& get() const { return data; }

    void cycleWatchFace(int delta = 1);
    void cycleTheme(int delta = 1);
    void toggleRotation();

private:
    SettingsData data;
};

extern SettingsManager settingsManager;

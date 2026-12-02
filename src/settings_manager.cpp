#include "settings_manager.h"
#include <Preferences.h>

SettingsManager settingsManager;

static Preferences prefs;

void SettingsManager::begin() {
    data.watch_face   = static_cast<uint8_t>(WatchFace::FACE_DIGITAL);
    data.theme_color  = static_cast<uint8_t>(ThemeColor::THEME_CYAN);
    data.format_24hr  = true;
    data.rotation     = 1;
    data.brightness   = 180;
    data.step_goal    = 10000;
    data.show_date    = true;
    data.show_battery = true;
    data.show_steps   = true;
    data.sound_enabled = true;
    data.volume_pct   = 65;

    if (prefs.begin("qwatchv2", true)) {
        data.watch_face   = prefs.getUChar("face", data.watch_face);
        data.theme_color  = prefs.getUChar("theme", data.theme_color);
        data.format_24hr  = prefs.getBool("24hr", data.format_24hr);
        data.rotation     = prefs.getUChar("rot", data.rotation);
        data.brightness   = prefs.getUChar("bright", data.brightness);
        data.step_goal    = prefs.getULong("goal", data.step_goal);
        data.show_date    = prefs.getBool("date", data.show_date);
        data.show_battery = prefs.getBool("batt", data.show_battery);
        data.show_steps   = prefs.getBool("steps", data.show_steps);
        data.sound_enabled = prefs.getBool("snd_on", data.sound_enabled);
        data.volume_pct   = prefs.getUChar("vol", data.volume_pct);
        prefs.end();
    }

    if (data.watch_face >= static_cast<uint8_t>(WatchFace::FACE_COUNT)) data.watch_face = 0;
    if (data.theme_color >= static_cast<uint8_t>(ThemeColor::THEME_COUNT)) data.theme_color = 0;
    if (data.rotation != 1 && data.rotation != 3) data.rotation = 1;
    if (data.brightness < 30) data.brightness = 30;
    if (data.volume_pct > 100) data.volume_pct = 100;
}

void SettingsManager::save() {
    if (prefs.begin("qwatchv2", false)) {
        prefs.putUChar("face", data.watch_face);
        prefs.putUChar("theme", data.theme_color);
        prefs.putBool("24hr", data.format_24hr);
        prefs.putUChar("rot", data.rotation);
        prefs.putUChar("bright", data.brightness);
        prefs.putULong("goal", data.step_goal);
        prefs.putBool("date", data.show_date);
        prefs.putBool("batt", data.show_battery);
        prefs.putBool("steps", data.show_steps);
        prefs.putBool("snd_on", data.sound_enabled);
        prefs.putUChar("vol", data.volume_pct);
        prefs.end();
    }
}

void SettingsManager::cycleWatchFace(int delta) {
    int count = static_cast<int>(WatchFace::FACE_COUNT);
    int next = (static_cast<int>(data.watch_face) + delta) % count;
    if (next < 0) next += count;
    data.watch_face = static_cast<uint8_t>(next);
    save();
}

void SettingsManager::cycleTheme(int delta) {
    int count = static_cast<int>(ThemeColor::THEME_COUNT);
    int next = (static_cast<int>(data.theme_color) + delta) % count;
    if (next < 0) next += count;
    data.theme_color = static_cast<uint8_t>(next);
    save();
}

void SettingsManager::toggleRotation() {
    data.rotation = (data.rotation == 1) ? 3 : 1;
    save();
}

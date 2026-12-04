#ifndef UI_ICONS_H
#define UI_ICONS_H

#include <stdint.h>
#include "ui_theme.h"

struct AppIconMeta {
    const char* category;
    uint16_t accent;
};

inline AppIconMeta getAppIconMeta(int app_idx) {
    static const AppIconMeta META[18] = {
        {"TIME",   uiRgb565(92, 200, 255)},   // 0: CLOCK
        {"ATMOS",  uiRgb565(255, 208, 72)},   // 1: WEATHER
        {"NAV",    uiRgb565(255, 102, 128)},  // 2: COMPASS
        {"BIO",    uiRgb565(255, 86, 132)},   // 3: HEALTH
        {"MOTION", uiRgb565(172, 128, 255)},  // 4: IMU6500
        {"REMOTE", uiRgb565(255, 118, 92)},   // 5: IR REMOTE
        {"AUDIO",  uiRgb565(104, 238, 192)},  // 6: SOUND
        {"SENSOR", uiRgb565(112, 214, 255)},  // 7: BME280
        {"POWER",  uiRgb565(102, 240, 148)},  // 8: BATTERY
        {"LIGHTS", uiRgb565(255, 132, 216)},  // 9: LED RGB
        {"FILES",  uiRgb565(255, 186, 98)},   // 10: FILE MANAGER
        {"ARCADE", uiRgb565(132, 178, 255)},  // 11: APPS
        {"MEDIA",  uiRgb565(255, 152, 198)},  // 12: ANIMATIONS
        {"BUDDY",  uiRgb565(255, 130, 186)},  // 13: MOCHI PET
        {"RECON",  uiRgb565(72, 244, 176)},   // 14: WIRELESS
        {"HAPTIC", uiRgb565(255, 196, 86)},   // 15: VIBRATION
        {"SYSTEM", uiRgb565(168, 196, 224)},  // 16: SETTINGS
        {"DEVICE", uiRgb565(120, 228, 255)}   // 17: ABOUT
    };
    if (app_idx < 0 || app_idx >= 18) return META[0];
    return META[app_idx];
}

#ifdef ARDUINO
#if QWATCH_M5STICKS3
#include <M5GFX.h>

// Draws a crisp multi-color icon centered at (cx, cy) scaled by `small` (false = ~36px, true = ~22px)
inline void drawAppVectorIcon(M5Canvas& c, int app_idx, int cx, int cy, bool small, const UiThemePalette& th) {
    const int s = small ? 1 : 2;
    const uint16_t white = uiRgb565(245, 250, 255);
    const uint16_t gold  = uiRgb565(255, 210, 74);
    const uint16_t sky   = uiRgb565(104, 206, 255);
    const uint16_t pink  = uiRgb565(255, 122, 182);
    const uint16_t red   = uiRgb565(255, 86, 112);
    const uint16_t mint  = uiRgb565(102, 242, 178);
    const uint16_t vio   = uiRgb565(184, 132, 255);
    const uint16_t peach = uiRgb565(255, 168, 108);

    switch (app_idx) {
        case 0: // CLOCK
            c.fillSmoothCircle(cx - 5 * s, cy - 6 * s, 2 * s, gold);
            c.fillSmoothCircle(cx + 5 * s, cy - 6 * s, 2 * s, gold);
            c.fillSmoothCircle(cx, cy + 1 * s, 7 * s, sky);
            c.fillSmoothCircle(cx, cy + 1 * s, 5 * s, th.bg);
            c.drawLine(cx, cy + 1 * s, cx, cy - 3 * s, white);
            c.drawLine(cx, cy + 1 * s, cx + 3 * s, cy + 2 * s, pink);
            c.fillCircle(cx, cy + 1 * s, s, gold);
            break;

        case 1: // WEATHER
            c.fillSmoothCircle(cx - 3 * s, cy - 3 * s, 4 * s, gold);
            c.fillSmoothCircle(cx - 2 * s, cy + 2 * s, 3 * s, white);
            c.fillSmoothCircle(cx + 2 * s, cy + 1 * s, 4 * s, white);
            c.fillSmoothCircle(cx + 5 * s, cy + 3 * s, 3 * s, white);
            c.fillRoundRect(cx - 5 * s, cy + 1 * s, 12 * s, 4 * s, 2 * s, white);
            c.drawLine(cx - 3 * s, cy + 6 * s, cx - 4 * s, cy + 8 * s, sky);
            c.drawLine(cx + 1 * s, cy + 6 * s, cx, cy + 8 * s, sky);
            c.drawLine(cx + 5 * s, cy + 6 * s, cx + 4 * s, cy + 8 * s, sky);
            break;

        case 2: // COMPASS
            c.fillSmoothCircle(cx, cy, 8 * s, sky);
            c.fillSmoothCircle(cx, cy, 6 * s, th.bg);
            c.fillTriangle(cx, cy - 5 * s, cx - 2 * s, cy, cx + 2 * s, cy, red);
            c.fillTriangle(cx, cy + 5 * s, cx - 2 * s, cy, cx + 2 * s, cy, white);
            c.fillCircle(cx, cy, s, gold);
            break;

        case 3: // HEALTH
            c.fillSmoothCircle(cx - 3 * s, cy - 2 * s, 4 * s, red);
            c.fillSmoothCircle(cx + 3 * s, cy - 2 * s, 4 * s, red);
            c.fillTriangle(cx - 7 * s, cy - 1 * s, cx + 7 * s, cy - 1 * s, cx, cy + 7 * s, red);
            c.drawLine(cx - 5 * s, cy + 1 * s, cx - 2 * s, cy + 1 * s, white);
            c.drawLine(cx - 2 * s, cy + 1 * s, cx, cy - 3 * s, white);
            c.drawLine(cx, cy - 3 * s, cx + 2 * s, cy + 3 * s, white);
            c.drawLine(cx + 2 * s, cy + 3 * s, cx + 5 * s, cy + 1 * s, white);
            break;

        case 4: // IMU6500
            c.drawRoundRect(cx - 6 * s, cy - 6 * s, 12 * s, 12 * s, 2 * s, vio);
            c.drawCircle(cx, cy, 7 * s, sky);
            c.fillSmoothCircle(cx, cy, 2 * s, mint);
            c.drawLine(cx - 8 * s, cy, cx + 8 * s, cy, pink);
            c.drawLine(cx, cy - 8 * s, cx, cy + 8 * s, gold);
            break;

        case 5: // IR REMOTE
            c.fillSmoothRoundRect(cx - 4 * s, cy - 3 * s, 8 * s, 11 * s, 2 * s, th.text_secondary);
            c.fillSmoothCircle(cx, cy - 1 * s, 2 * s, red);
            c.fillCircle(cx - 2 * s, cy + 3 * s, s, th.bg);
            c.fillCircle(cx + 2 * s, cy + 3 * s, s, th.bg);
            c.fillCircle(cx, cy + 5 * s, s, gold);
            c.drawArc(cx, cy - 5 * s, 3 * s, 4 * s, 210, 330, red);
            c.drawArc(cx, cy - 5 * s, 5 * s, 6 * s, 215, 325, peach);
            break;

        case 6: // SOUND
            c.fillRect(cx - 7 * s, cy - 2 * s, 3 * s, 5 * s, mint);
            c.fillTriangle(cx - 4 * s, cy - 2 * s, cx + 1 * s, cy - 6 * s, cx + 1 * s, cy + 7 * s, mint);
            c.fillTriangle(cx - 4 * s, cy + 2 * s, cx - 4 * s, cy - 2 * s, cx + 1 * s, cy + 7 * s, mint);
            c.drawArc(cx + 1 * s, cy, 3 * s, 4 * s, 310, 360, gold);
            c.drawArc(cx + 1 * s, cy, 3 * s, 4 * s, 0, 50, gold);
            c.drawArc(cx + 1 * s, cy, 6 * s, 7 * s, 310, 360, sky);
            c.drawArc(cx + 1 * s, cy, 6 * s, 7 * s, 0, 50, sky);
            break;

        case 7: // BME280
            c.fillSmoothRoundRect(cx - 4 * s, cy - 7 * s, 4 * s, 11 * s, 2 * s, white);
            c.fillSmoothCircle(cx - 2 * s, cy + 4 * s, 3 * s, red);
            c.fillRect(cx - 3 * s, cy - 2 * s, 2 * s, 6 * s, red);
            c.fillSmoothCircle(cx + 5 * s, cy + 2 * s, 3 * s, sky);
            c.fillTriangle(cx + 2 * s, cy + 1 * s, cx + 8 * s, cy + 1 * s, cx + 5 * s, cy - 4 * s, sky);
            break;

        case 8: // BATTERY
            c.drawRoundRect(cx - 7 * s, cy - 4 * s, 13 * s, 9 * s, 2 * s, white);
            c.fillRect(cx + 6 * s, cy - 2 * s, 2 * s, 5 * s, white);
            c.fillRoundRect(cx - 5 * s, cy - 2 * s, 9 * s, 5 * s, 1 * s, mint);
            c.fillTriangle(cx, cy - 3 * s, cx - 3 * s, cy + 1 * s, cx + 1 * s, cy + 1 * s, gold);
            c.fillTriangle(cx, cy + 3 * s, cx - 1 * s, cy - 1 * s, cx + 3 * s, cy - 1 * s, gold);
            break;

        case 9: // LED RGB
            c.fillSmoothCircle(cx, cy - 4 * s, 4 * s, red);
            c.fillSmoothCircle(cx - 4 * s, cy + 3 * s, 4 * s, mint);
            c.fillSmoothCircle(cx + 4 * s, cy + 3 * s, 4 * s, sky);
            c.fillSmoothCircle(cx, cy + 1 * s, 2 * s, white);
            break;

        case 10: // FILE MANAGER
            c.fillSmoothRoundRect(cx - 7 * s, cy - 5 * s, 6 * s, 4 * s, 1 * s, gold);
            c.fillSmoothRoundRect(cx - 7 * s, cy - 3 * s, 14 * s, 9 * s, 2 * s, peach);
            c.fillRect(cx - 4 * s, cy, 8 * s, 1 * s, th.bg);
            c.fillRect(cx - 4 * s, cy + 3 * s, 5 * s, 1 * s, th.bg);
            break;

        case 11: // APPS (Arcade Pad)
            c.fillSmoothRoundRect(cx - 8 * s, cy - 4 * s, 16 * s, 9 * s, 3 * s, sky);
            c.fillRect(cx - 5 * s, cy - 1 * s, 4 * s, 2 * s, th.bg);
            c.fillRect(cx - 4 * s, cy - 2 * s, 2 * s, 4 * s, th.bg);
            c.fillCircle(cx + 3 * s, cy + 1 * s, s, red);
            c.fillCircle(cx + 5 * s, cy - 1 * s, s, gold);
            break;

        case 12: // ANIMATIONS
            c.fillSmoothRoundRect(cx - 7 * s, cy - 6 * s, 14 * s, 12 * s, 2 * s, vio);
            c.fillRect(cx - 5 * s, cy - 4 * s, 10 * s, 8 * s, th.bg);
            c.fillTriangle(cx - 2 * s, cy - 3 * s, cx - 2 * s, cy + 3 * s, cx + 4 * s, cy, pink);
            break;

        case 13: // MOCHI PET
            c.fillTriangle(cx - 6 * s, cy - 3 * s, cx - 4 * s, cy - 8 * s, cx - 1 * s, cy - 4 * s, pink);
            c.fillTriangle(cx + 1 * s, cy - 4 * s, cx + 4 * s, cy - 8 * s, cx + 6 * s, cy - 3 * s, pink);
            c.fillSmoothRoundRect(cx - 7 * s, cy - 5 * s, 14 * s, 11 * s, 4 * s, white);
            c.fillSmoothRoundRect(cx - 5 * s, cy - 3 * s, 10 * s, 7 * s, 2 * s, th.bg);
            c.fillRect(cx - 4 * s, cy - 1 * s, 2 * s, 3 * s, sky);
            c.fillRect(cx + 2 * s, cy - 1 * s, 2 * s, 3 * s, sky);
            c.fillCircle(cx - 4 * s, cy + 3 * s, s, pink);
            c.fillCircle(cx + 4 * s, cy + 3 * s, s, pink);
            break;

        case 14: // WIRELESS
            c.fillSmoothCircle(cx, cy + 4 * s, 2 * s, mint);
            c.drawArc(cx, cy + 4 * s, 4 * s, 5 * s, 220, 320, mint);
            c.drawArc(cx, cy + 4 * s, 7 * s, 8 * s, 220, 320, sky);
            c.fillCircle(cx + 5 * s, cy - 4 * s, s, red);
            break;

        case 15: // VIBRATION
            c.fillSmoothRoundRect(cx - 3 * s, cy - 6 * s, 6 * s, 12 * s, 2 * s, gold);
            c.fillRect(cx - 2 * s, cy - 4 * s, 4 * s, 7 * s, th.bg);
            c.drawLine(cx - 6 * s, cy - 3 * s, cx - 5 * s, cy, peach);
            c.drawLine(cx - 5 * s, cy, cx - 6 * s, cy + 3 * s, peach);
            c.drawLine(cx + 6 * s, cy - 3 * s, cx + 5 * s, cy, peach);
            c.drawLine(cx + 5 * s, cy, cx + 6 * s, cy + 3 * s, peach);
            break;

        case 16: // SETTINGS
            c.fillSmoothCircle(cx, cy, 5 * s, sky);
            for (int i = 0; i < 6; i++) {
                int dx = (i == 0 || i == 3) ? 0 : ((i == 1 || i == 2) ? 6 * s : -6 * s);
                int dy = (i == 0) ? -6 * s : ((i == 3) ? 6 * s : ((i == 1 || i == 5) ? -3 * s : 3 * s));
                c.fillCircle(cx + dx, cy + dy, 2 * s, sky);
            }
            c.fillSmoothCircle(cx, cy, 3 * s, th.bg);
            c.fillSmoothCircle(cx, cy, s, gold);
            break;

        case 17: // ABOUT
        default:
            c.fillSmoothCircle(cx, cy, 7 * s, sky);
            c.fillSmoothCircle(cx, cy, 5 * s, th.bg);
            c.fillCircle(cx, cy - 3 * s, s, gold);
            c.fillRect(cx - s / 2, cy - 1 * s, s + 1, 5 * s, white);
            break;
    }
}
#endif
#endif

#endif // UI_ICONS_H

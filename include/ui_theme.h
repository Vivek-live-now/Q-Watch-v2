#ifndef UI_THEME_H
#define UI_THEME_H

#include <stdint.h>

// Portable compile-time & runtime RGB565 helper (works on ESP32 & HOST_TEST)
constexpr uint16_t uiRgb565(uint8_t r, uint8_t g, uint8_t b) {
    return static_cast<uint16_t>(((r & 0xF8U) << 8) | ((g & 0xFCU) << 3) | (b >> 3));
}

enum UiThemeId : uint8_t {
    THEME_KAWAII_PASTEL = 0,
    THEME_CYBER_CUTE    = 1,
    THEME_COZY_BENTO    = 2,
    THEME_TACTICAL_007  = 3,
    THEME_CLASSIC_OLED  = 4,
    THEME_COUNT         = 5
};

struct UiThemePalette {
    const char* name;
    uint16_t bg;
    uint16_t bg_alt;
    uint16_t card;
    uint16_t card_border;
    uint16_t text_primary;
    uint16_t text_secondary;
    uint16_t accent_primary;
    uint16_t accent_secondary;
    uint16_t accent_cute;
    uint16_t good;
    uint16_t warn;
    uint16_t alert;
    uint16_t dim;
};

inline const UiThemePalette& getUiTheme(int idx) {
    static const UiThemePalette THEMES[THEME_COUNT] = {
        // 0: KAWAII PASTEL — deep berry-plum, sakura pink, mint, butter gold, sky blue
        {
            "KAWAII",
            uiRgb565(18, 13, 34),     // bg
            uiRgb565(28, 20, 52),     // bg_alt
            uiRgb565(36, 27, 66),     // card
            uiRgb565(98, 72, 152),    // card_border
            uiRgb565(255, 246, 252),  // text_primary
            uiRgb565(192, 178, 224),  // text_secondary
            uiRgb565(255, 130, 186),  // accent_primary (sakura pink)
            uiRgb565(126, 214, 255),  // accent_secondary (sky blue)
            uiRgb565(118, 242, 190),  // accent_cute (pastel mint)
            uiRgb565(110, 240, 175),  // good
            uiRgb565(255, 222, 120),  // warn (butter gold)
            uiRgb565(255, 102, 128),  // alert
            uiRgb565(76, 62, 118)     // dim
        },
        // 1: CYBER CUTE — midnight slate, neon cyan, hot coral, violet, amber
        {
            "CYBER",
            uiRgb565(7, 11, 22),      // bg
            uiRgb565(12, 20, 38),     // bg_alt
            uiRgb565(16, 28, 52),     // card
            uiRgb565(42, 86, 132),    // card_border
            uiRgb565(238, 248, 255),  // text_primary
            uiRgb565(132, 178, 214),  // text_secondary
            uiRgb565(0, 238, 255),    // accent_primary (neon cyan)
            uiRgb565(186, 124, 255),  // accent_secondary (electric violet)
            uiRgb565(255, 86, 152),   // accent_cute (hot coral)
            uiRgb565(48, 242, 162),   // good
            uiRgb565(255, 194, 48),   // warn
            uiRgb565(255, 68, 96),    // alert
            uiRgb565(36, 58, 92)      // dim
        },
        // 2: COZY BENTO — warm charcoal, peach, sage mint, cream, soft sky
        {
            "BENTO",
            uiRgb565(20, 22, 27),     // bg
            uiRgb565(29, 32, 39),     // bg_alt
            uiRgb565(38, 42, 50),     // card
            uiRgb565(82, 88, 102),    // card_border
            uiRgb565(250, 244, 234),  // text_primary (cream)
            uiRgb565(182, 178, 172),  // text_secondary
            uiRgb565(255, 162, 108),  // accent_primary (peach)
            uiRgb565(124, 192, 255),  // accent_secondary (soft sky)
            uiRgb565(134, 226, 168),  // accent_cute (sage mint)
            uiRgb565(124, 222, 156),  // good
            uiRgb565(255, 212, 102),  // warn
            uiRgb565(255, 104, 104),  // alert
            uiRgb565(72, 76, 86)      // dim
        },
        // 3: TACTICAL 007 — obsidian, emerald, cyan, tungsten amber, crimson
        {
            "007 TAC",
            uiRgb565(4, 10, 14),      // bg
            uiRgb565(8, 18, 24),      // bg_alt
            uiRgb565(11, 26, 32),     // card
            uiRgb565(24, 78, 72),     // card_border
            uiRgb565(228, 246, 240),  // text_primary
            uiRgb565(116, 172, 162),  // text_secondary
            uiRgb565(0, 255, 140),    // accent_primary (emerald)
            uiRgb565(0, 220, 255),    // accent_secondary (hud cyan)
            uiRgb565(255, 184, 0),    // accent_cute (tungsten amber)
            uiRgb565(0, 255, 136),    // good
            uiRgb565(255, 188, 0),    // warn
            uiRgb565(255, 58, 88),    // alert
            uiRgb565(18, 56, 52)      // dim
        },
        // 4: CLASSIC OLED — monochrome fallback (uses classic 128x64 U8g2 renderer)
        {
            "OLED",
            uiRgb565(0, 0, 0),
            uiRgb565(0, 0, 0),
            uiRgb565(0, 0, 0),
            uiRgb565(0, 105, 120),
            uiRgb565(0, 238, 255),
            uiRgb565(0, 180, 200),
            uiRgb565(0, 238, 255),
            uiRgb565(0, 238, 255),
            uiRgb565(0, 238, 255),
            uiRgb565(0, 238, 255),
            uiRgb565(0, 238, 255),
            uiRgb565(0, 238, 255),
            uiRgb565(0, 85, 95)
        }
    };

    if (idx < 0 || idx >= THEME_COUNT) idx = 0;
    return THEMES[idx];
}

inline bool isClassicOledTheme(int idx) {
    return idx == THEME_CLASSIC_OLED;
}

#endif // UI_THEME_H

#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "ui_theme.h"
#include "ui_icons.h"
#include "settings_data.h"

int main() {
    printf("[1/4] Testing uiRgb565 color packing...\n");
    assert(uiRgb565(255, 0, 0) == 0xF800);
    assert(uiRgb565(0, 255, 0) == 0x07E0);
    assert(uiRgb565(0, 0, 255) == 0x001F);
    assert(uiRgb565(255, 255, 255) == 0xFFFF);
    assert(uiRgb565(0, 0, 0) == 0x0000);

    printf("[2/4] Testing UI theme palette definitions & bounds...\n");
    assert(THEME_COUNT == IPS_PALETTE_COUNT);
    assert(THEME_COUNT == 5);
    for (int i = 0; i < THEME_COUNT; i++) {
        const UiThemePalette& th = getUiTheme(i);
        assert(th.name != nullptr && strlen(th.name) > 0);
        assert(strcmp(th.name, IPS_PALETTE_OPTIONS[i]) == 0);
        assert(th.accent_primary != 0);
        assert(th.text_primary != 0);
        if (i < THEME_CLASSIC_OLED) {
            assert(!isClassicOledTheme(i));
            assert(th.bg != th.text_primary);
            assert(th.card != th.text_primary);
            assert(th.accent_primary != th.accent_cute || th.accent_secondary != th.warn);
        } else {
            assert(isClassicOledTheme(i));
        }
    }
    assert(strcmp(getUiTheme(-1).name, "KAWAII") == 0);
    assert(strcmp(getUiTheme(99).name, "KAWAII") == 0);

    printf("[3/4] Testing Watchface & Settings counts...\n");
    assert(WATCH_FACE_COUNT == 6);
    assert(strcmp(WATCH_FACE_OPTIONS[4], "MOCHI") == 0);
    assert(strcmp(WATCH_FACE_OPTIONS[5], "KAWAII") == 0);
    for (int i = 0; i < WATCH_FACE_COUNT; i++) {
        assert(WATCH_FACE_OPTIONS[i] != nullptr && strlen(WATCH_FACE_OPTIONS[i]) > 0);
    }

    printf("[4/4] Testing 18-App Icon Carousel metadata...\n");
    for (int i = 0; i < 18; i++) {
        AppIconMeta m = getAppIconMeta(i);
        assert(m.category != nullptr && strlen(m.category) > 0);
        assert(m.accent != 0);
    }
    assert(strcmp(getAppIconMeta(-1).category, "TIME") == 0);
    assert(strcmp(getAppIconMeta(99).category, "TIME") == 0);

    printf("ALL COLOR WATCHFACE & THEME HOST TESTS PASSED!\n");
    return 0;
}

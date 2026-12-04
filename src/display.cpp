#include "display.h"
#include "hw_config.h"
#include "wifi_portal.h"
#include "clock.h"
#include "weather.h"
#include "config.h"
#include "ui_core.h"
#include "sensors.h"
#include <SPI.h>
#include "battery.h"
#include "file_manager.h"
#include "led_manager.h"
#include "sound_manager.h"
#include "settings_data.h"
#include "air_mouse.h"
#include "keyboard.h"
#include "timekeeping.h"
#include "qapp_loader.h"
#include "anim_engine.h"
#include "wireless_recon.h"
#include "power_manager.h"
#include "simd_accel.h"
#include "mochi_pet.h"
#include "vibration_manager.h"
#include "gesture_ai.h"
#include "poly_synth.h"
#include "wireframe_3d.h"
#include "gdma_manager.h"
#include "ui_theme.h"
#include "ui_icons.h"

static bool cs_clip_line(int16_t& x0, int16_t& y0, int16_t& x1, int16_t& y1, int16_t xmin, int16_t ymin, int16_t xmax, int16_t ymax);

#if QWATCH_M5STICKS3
static void drawIpsBottomStrip(const UiThemePalette& th);
static void drawIpsBentoCard(int x, int y, int w, int h, int r, uint16_t fill, uint16_t border);
static void drawIpsArcSweep(int cx, int cy, int r0, int r1, int start_deg, int sweep_deg, uint16_t col);
static void drawIpsBmeSparkPage(const char* title, const char* badge, const char* value_str,
                                const float* data, int count, float min_val, float max_val,
                                uint16_t accent_col);
static void formatHomeTimeHhMm(const SettingsData& s, char* buf, size_t len, bool& is_pm, bool& is_12h);
#endif

#if QWATCH_M5STICKS3
static uint8_t u8x8_m5_noop_cb(u8x8_t*, uint8_t, uint8_t, void*) {
    return 1;
}

U8G2_M5STICK_VIRTUAL::U8G2_M5STICK_VIRTUAL() : U8G2() {
    u8g2_Setup_sh1106_128x64_noname_f(&u8g2, U8G2_R0, u8x8_m5_noop_cb, u8x8_m5_noop_cb);
}

void U8G2_M5STICK_VIRTUAL::sendBuffer() {
    displayManager.flushAsync();
}

void U8G2_M5STICK_VIRTUAL::setPowerSave(uint8_t is_enable) {
    if (is_enable) {
        M5.Display.setBrightness(0);
        M5.Display.sleep();
    } else {
        M5.Display.wakeup();
        uint8_t br[4] = {64, 128, 192, 255};
        int idx = settingsManager.get().contrast_idx;
        if (idx < 0 || idx > 3) idx = 3;
        M5.Display.setBrightness(br[idx]);
    }
}

void U8G2_M5STICK_VIRTUAL::setContrast(uint8_t value) {
    M5.Display.setBrightness(value);
}

void U8G2_M5STICK_VIRTUAL::clearDisplay() {
    clearBuffer();
    sendBuffer();
}

static M5Canvas s_ips_canvas(&M5.Display);
static uint8_t s_x_lut[240];
static bool s_lut_init = false;

static void getIpsPaletteColors(int idx, uint16_t& out_fg, uint16_t& out_dim) {
    const UiThemePalette& th = getUiTheme(idx);
    out_fg = th.accent_primary;
    out_dim = th.dim;
}

static void compositeOledOverlayOntoIps(const uint8_t* buf, uint16_t fg_native) {
    if (!buf) return;
    if (!s_lut_init) {
        for (int dx = 0; dx < 240; dx++) {
            s_x_lut[dx] = static_cast<uint8_t>((dx * 128) / 240);
        }
        s_lut_init = true;
    }
    uint16_t* dst = static_cast<uint16_t*>(s_ips_canvas.getBuffer());
    for (int sy = 0; sy < 64; sy++) {
        const uint8_t* page_ptr = buf + (sy >> 3) * 128;
        const uint8_t bit_mask = static_cast<uint8_t>(1U << (sy & 7));
        uint16_t* row0 = dst + (sy * 2) * 240;
        uint16_t* row1 = row0 + 240;
        for (int dx = 0; dx < 240; dx++) {
            if (page_ptr[s_x_lut[dx]] & bit_mask) {
                row0[dx] = fg_native;
                row1[dx] = fg_native;
            }
        }
    }
}

static void blitVirtualOledToIps() {
    const uint8_t* buf = oled.getBufferPtr();
    if (!buf) return;

    if (!s_lut_init) {
        for (int dx = 0; dx < 240; dx++) {
            s_x_lut[dx] = static_cast<uint8_t>((dx * 128) / 240);
        }
        s_lut_init = true;
    }

    const SettingsData& s = settingsManager.get();
    uint16_t theme_fg = 0, theme_dim = 0;
    getIpsPaletteColors(s.ips_palette_idx, theme_fg, theme_dim);

    const uint16_t fg_col = s.invert_display ? TFT_BLACK : theme_fg;
    const uint16_t bg_col = s.invert_display ? theme_fg : TFT_BLACK;

    // Resolve native panel 16-bit representation directly from M5Canvas
    const uint16_t saved_px0 = static_cast<uint16_t*>(s_ips_canvas.getBuffer())[0];
    s_ips_canvas.drawPixel(0, 0, fg_col);
    const uint16_t fg_native = static_cast<uint16_t*>(s_ips_canvas.getBuffer())[0];
    s_ips_canvas.drawPixel(0, 0, bg_col);
    const uint16_t bg_native = static_cast<uint16_t*>(s_ips_canvas.getBuffer())[0];
    static_cast<uint16_t*>(s_ips_canvas.getBuffer())[0] = saved_px0;

    if (displayManager.isIpsFullFrameReady()) {
        s_ips_canvas.pushSprite(0, 0);
        displayManager.setIpsFullFrameReady(false);
        displayManager.setDirectColorActive(false);
        return;
    }

    if (displayManager.isDirectColorActive()) {
        // Direct color IPS frame already pushed into s_ips_canvas; composite any lit HUD/toast pixels over it
        if (ui.getState() == UIState::APP_ANIM_PLAYER && ui.isAnimHudVisible()) {
            s_ips_canvas.fillRect(0, 0, 240, 26, TFT_BLACK);
            s_ips_canvas.fillRect(0, 112, 240, 23, TFT_BLACK);
        }
        compositeOledOverlayOntoIps(buf, fg_native);
        s_ips_canvas.pushSprite(0, 0);
        displayManager.setDirectColorActive(false);
        return;
    }

    uint16_t* dst = static_cast<uint16_t*>(s_ips_canvas.getBuffer());
    for (int sy = 0; sy < 64; sy++) {
        const uint8_t* page_ptr = buf + (sy >> 3) * 128;
        const uint8_t bit_mask = static_cast<uint8_t>(1U << (sy & 7));
        uint16_t* row0 = dst + (sy * 2) * 240;
        uint16_t* row1 = row0 + 240;
        for (int dx = 0; dx < 240; dx++) {
            const uint16_t px = (page_ptr[s_x_lut[dx]] & bit_mask) ? fg_native : bg_native;
            row0[dx] = px;
            row1[dx] = px;
        }
    }

    // Bottom 7px status strip: virtual RGB LED + battery gauge
    s_ips_canvas.fillRect(0, 128, 240, 7, TFT_BLACK);
    s_ips_canvas.drawFastHLine(0, 128, 240, theme_dim);
    if (ledManager.isMasterSwitchOn()) {
        CRGB lc = ledManager.getActiveColor();
        if (lc.r || lc.g || lc.b) {
            s_ips_canvas.fillCircle(8, 131, 2, M5.Display.color565(lc.r, lc.g, lc.b));
        }
    }

    // Battery micro-gauge on bottom right (x=196..234, y=130..134)
    int pct = battery.readPercentage();
    bool chg = (M5.Power.isCharging() == m5::Power_Class::is_charging);
    uint16_t bat_col = chg ? TFT_GREEN : ((pct <= 20) ? TFT_RED : theme_fg);
    s_ips_canvas.drawRect(196, 130, 38, 4, theme_dim);
    s_ips_canvas.fillRect(234, 131, 2, 2, theme_dim);
    int bw = (pct * 36) / 100;
    if (bw > 0) {
        s_ips_canvas.fillRect(197, 131, bw, 2, bat_col);
    }

    s_ips_canvas.pushSprite(0, 0);
}

U8G2_M5STICK_VIRTUAL oled;
#else
U8G2_SH1106_128X64_NONAME_F_4W_HW_SPI oled(U8G2_R0, OLED_CS, OLED_DC, OLED_RST);
#endif

DisplayManager displayManager;

const uint8_t battery_icon[] U8X8_PROGMEM = {
  0x7e, 0xbd, 0x81, 0x81, 0x81, 0x81, 0xbd, 0x7e
};

void DisplayManager::begin() {
#if QWATCH_M5STICKS3
    M5.Display.setRotation(1);
    s_ips_canvas.setColorDepth(16);
    s_ips_canvas.createSprite(240, 135);
    oled.begin();
    applyDisplaySettings();
    oled.clearBuffer();
    flushAsync();
#else
    SPI.begin(OLED_CLK, -1, OLED_MOSI, OLED_CS);
    oled.begin();
    oled.setBusClock(8000000UL);
    gdmaManager.begin(OLED_CLK, OLED_MOSI, OLED_CS, OLED_DC, OLED_RST, 8000000UL);
    applyDisplaySettings();
    oled.clearBuffer();
    oled.sendBuffer();
#endif
}

void DisplayManager::flushAsync() {
#if QWATCH_M5STICKS3
    blitVirtualOledToIps();
#else
    if (gdma_enabled && gdmaManager.isInitialized()) {
        gdmaManager.flushAsync(oled.getBufferPtr());
        gdmaManager.waitIdle();
    }
    oled.sendBuffer();
#endif
}

void DisplayManager::blitRgb565Frame(const uint16_t* pixels_rgb565, int16_t w, int16_t h, bool push_now) {
#if QWATCH_M5STICKS3
    if (!pixels_rgb565 || w <= 0 || h <= 0) return;
    s_ips_canvas.setSwapBytes(false);
    if (w == 240 && h == 135) {
        s_ips_canvas.pushImage(0, 0, 240, 135, pixels_rgb565);
    } else if (w == 120 && h == 68) {
        // Pixel-double 120x68 into full 240x135 RGB565 IPS canvas
        for (int dy = 0; dy < 135; dy++) {
            const uint16_t* src_row = pixels_rgb565 + (dy >> 1) * 120;
            uint16_t line[240];
            for (int dx = 0; dx < 240; dx++) {
                line[dx] = src_row[dx >> 1];
            }
            s_ips_canvas.pushImage(0, dy, 240, 1, line);
        }
    } else {
        s_ips_canvas.fillScreen(TFT_BLACK);
        int16_t ox = (w < 240) ? (240 - w) / 2 : 0;
        int16_t oy = (h < 135) ? (135 - h) / 2 : 0;
        int16_t cw = (w > 240) ? 240 : w;
        int16_t ch = (h > 135) ? 135 : h;
        s_ips_canvas.pushImage(ox, oy, cw, ch, pixels_rgb565);
    }

    if (push_now) {
        s_ips_canvas.pushSprite(0, 0);
        direct_color_active = false;
    } else {
        direct_color_active = true;
    }
#else
    (void)pixels_rgb565; (void)w; (void)h; (void)push_now;
#endif
}

void DisplayManager::blitRgb332Frame(const uint8_t* pixels_rgb332, int16_t w, int16_t h, bool push_now) {
#if QWATCH_M5STICKS3
    if (!pixels_rgb332 || w <= 0 || h <= 0) return;
    if (w == 240 && h == 135) {
        s_ips_canvas.pushImage(0, 0, 240, 135, pixels_rgb332);
    } else if (w == 120 && h == 68) {
        for (int dy = 0; dy < 135; dy++) {
            const uint8_t* src_row = pixels_rgb332 + (dy >> 1) * 120;
            uint8_t line[240];
            for (int dx = 0; dx < 240; dx++) {
                line[dx] = src_row[dx >> 1];
            }
            s_ips_canvas.pushImage(0, dy, 240, 1, line);
        }
    } else {
        s_ips_canvas.fillScreen(TFT_BLACK);
        int16_t ox = (w < 240) ? (240 - w) / 2 : 0;
        int16_t oy = (h < 135) ? (135 - h) / 2 : 0;
        int16_t cw = (w > 240) ? 240 : w;
        int16_t ch = (h > 135) ? 135 : h;
        s_ips_canvas.pushImage(ox, oy, cw, ch, pixels_rgb332);
    }

    if (push_now) {
        s_ips_canvas.pushSprite(0, 0);
        direct_color_active = false;
    } else {
        direct_color_active = true;
    }
#else
    (void)pixels_rgb332; (void)w; (void)h; (void)push_now;
#endif
}

void DisplayManager::qappColorClear(uint16_t color565) {
#if QWATCH_M5STICKS3
    s_ips_canvas.fillScreen(color565);
    setIpsFullFrameReady(true);
#else
    (void)color565;
#endif
}

void DisplayManager::qappColorPixel(int16_t x, int16_t y, uint16_t color565) {
#if QWATCH_M5STICKS3
    s_ips_canvas.drawPixel(x, y, color565);
#else
    (void)x; (void)y; (void)color565;
#endif
}

void DisplayManager::qappColorLine(int16_t x0, int16_t y0, int16_t x1, int16_t y1, uint16_t color565) {
#if QWATCH_M5STICKS3
    s_ips_canvas.drawLine(x0, y0, x1, y1, color565);
#else
    (void)x0; (void)y0; (void)x1; (void)y1; (void)color565;
#endif
}

void DisplayManager::qappColorRect(int16_t x, int16_t y, int16_t w, int16_t h, uint16_t color565, bool fill) {
#if QWATCH_M5STICKS3
    if (fill) s_ips_canvas.fillRect(x, y, w, h, color565);
    else      s_ips_canvas.drawRect(x, y, w, h, color565);
#else
    (void)x; (void)y; (void)w; (void)h; (void)color565; (void)fill;
#endif
}

void DisplayManager::qappColorRoundRect(int16_t x, int16_t y, int16_t w, int16_t h, int16_t r, uint16_t color565, bool fill) {
#if QWATCH_M5STICKS3
    if (fill) s_ips_canvas.fillSmoothRoundRect(x, y, w, h, r, color565);
    else      s_ips_canvas.drawRoundRect(x, y, w, h, r, color565);
#else
    (void)x; (void)y; (void)w; (void)h; (void)r; (void)color565; (void)fill;
#endif
}

void DisplayManager::qappColorCircle(int16_t x, int16_t y, int16_t r, uint16_t color565, bool fill) {
#if QWATCH_M5STICKS3
    if (fill) s_ips_canvas.fillCircle(x, y, r, color565);
    else      s_ips_canvas.drawCircle(x, y, r, color565);
#else
    (void)x; (void)y; (void)r; (void)color565; (void)fill;
#endif
}

void DisplayManager::qappColorTriangle(int16_t x0, int16_t y0, int16_t x1, int16_t y1, int16_t x2, int16_t y2, uint16_t color565, bool fill) {
#if QWATCH_M5STICKS3
    if (fill) s_ips_canvas.fillTriangle(x0, y0, x1, y1, x2, y2, color565);
    else      s_ips_canvas.drawTriangle(x0, y0, x1, y1, x2, y2, color565);
#else
    (void)x0; (void)y0; (void)x1; (void)y1; (void)x2; (void)y2; (void)color565; (void)fill;
#endif
}

void DisplayManager::qappColorText(int16_t x, int16_t y, const char* str, uint16_t fg565, uint16_t bg565, uint8_t size) {
#if QWATCH_M5STICKS3
    if (!str) return;
    if (size == 0)      s_ips_canvas.setFont(&fonts::Font0);
    else if (size == 1) s_ips_canvas.setFont(&fonts::Font2);
    else                s_ips_canvas.setFont(&fonts::Font4);
    s_ips_canvas.setTextSize(1);
    s_ips_canvas.setTextDatum(TL_DATUM);
    if (bg565 != fg565) s_ips_canvas.setTextColor(fg565, bg565);
    else                s_ips_canvas.setTextColor(fg565);
    s_ips_canvas.drawString(str, x, y);
#else
    (void)x; (void)y; (void)str; (void)fg565; (void)bg565; (void)size;
#endif
}

void DisplayManager::qappColorBitmapRgb565(int16_t x, int16_t y, int16_t w, int16_t h, const uint16_t* pixels_rgb565) {
#if QWATCH_M5STICKS3
    if (!pixels_rgb565 || w <= 0 || h <= 0) return;
    s_ips_canvas.setSwapBytes(false);
    s_ips_canvas.pushImage(x, y, w, h, pixels_rgb565);
#else
    (void)x; (void)y; (void)w; (void)h; (void)pixels_rgb565;
#endif
}

void DisplayManager::qappColorFlush() {
#if QWATCH_M5STICKS3
    setIpsFullFrameReady(true);
#endif
}

void DisplayManager::drawColorBootFrame(int frame_idx, int total_frames) {
#if QWATCH_M5STICKS3
    if (total_frames <= 0) total_frames = 24;
    if (frame_idx < 0) frame_idx = 0;
    if (frame_idx >= total_frames) frame_idx = total_frames - 1;

    // Smooth RGB565 fade-in ramp (0.25 -> 1.0 across first 8 frames, fade subtle pulse at end)
    float fade = (frame_idx < 8) ? (0.25f + 0.75f * ((float)frame_idx / 7.0f)) : 1.0f;
    auto scale565 = [&](uint8_t r, uint8_t g, uint8_t b) -> uint16_t {
        return M5.Display.color565(
            static_cast<uint8_t>(r * fade),
            static_cast<uint8_t>(g * fade),
            static_cast<uint8_t>(b * fade)
        );
    };

    uint16_t col_bg      = M5.Display.color565(4, 10, 18);
    uint16_t col_scan    = M5.Display.color565(8, 18, 30);
    uint16_t col_cyan    = scale565(0, 238, 255);
    uint16_t col_dim     = scale565(0, 95, 115);
    uint16_t col_emerald = scale565(0, 255, 136);
    uint16_t col_amber   = scale565(255, 185, 0);
    uint16_t col_white   = scale565(235, 245, 255);

    s_ips_canvas.fillScreen(col_bg);
    // Subtle CRT/HUD scanlines across 240x135
    for (int y = 0; y < 135; y += 3) {
        s_ips_canvas.drawFastHLine(0, y, 240, col_scan);
    }

    // Outer tactical frame + corner brackets
    s_ips_canvas.drawRect(2, 2, 236, 131, col_dim);
    s_ips_canvas.fillRect(2, 2, 14, 2, col_cyan);
    s_ips_canvas.fillRect(2, 2, 2, 14, col_cyan);
    s_ips_canvas.fillRect(224, 2, 14, 2, col_cyan);
    s_ips_canvas.fillRect(236, 2, 2, 14, col_cyan);
    s_ips_canvas.fillRect(2, 131, 14, 2, col_cyan);
    s_ips_canvas.fillRect(2, 119, 2, 14, col_cyan);
    s_ips_canvas.fillRect(224, 131, 14, 2, col_cyan);
    s_ips_canvas.fillRect(236, 119, 2, 14, col_cyan);

    // Sweeping Q-Branch Radar Reticle (left panel)
    const int cx = 60;
    const int cy = 67;
    int r = (frame_idx < 8) ? (frame_idx * 5 + 4) : 42;
    s_ips_canvas.drawCircle(cx, cy, r, col_cyan);
    if (r > 12) s_ips_canvas.drawCircle(cx, cy, r / 2, col_dim);
    s_ips_canvas.drawFastHLine(cx - r - 6, cy, 2 * r + 12, col_dim);
    s_ips_canvas.drawFastVLine(cx, cy - r - 6, 2 * r + 12, col_dim);

    if (frame_idx >= 3) {
        float angle = (float)frame_idx * 0.45f;
        int rx = cx + static_cast<int>(cosf(angle) * (float)r);
        int ry = cy + static_cast<int>(sinf(angle) * (float)r);
        s_ips_canvas.drawLine(cx, cy, rx, ry, col_emerald);
        if (frame_idx > 9)  s_ips_canvas.fillCircle(cx + 16, cy - 14, 2, col_amber);
        if (frame_idx > 14) s_ips_canvas.fillCircle(cx - 18, cy + 16, 2, col_emerald);
    }

    // Right-hand Q-Branch Title & Progress Telemetry
    s_ips_canvas.setTextDatum(TL_DATUM);
    s_ips_canvas.setTextColor(col_white, col_bg);
    s_ips_canvas.setTextSize(2);
    s_ips_canvas.drawString("Q-WATCH", 116, 24);

    s_ips_canvas.setTextSize(1);
    s_ips_canvas.setTextColor(col_cyan, col_bg);
    s_ips_canvas.drawString("007 MI6 TACTICAL OS v2", 116, 46);
    s_ips_canvas.setTextColor(col_dim, col_bg);
    s_ips_canvas.drawString("ESP32-S3 // ST7789 IPS", 116, 58);

    // Progress Bar
    s_ips_canvas.drawRect(116, 74, 108, 12, col_cyan);
    int prog = ((frame_idx + 1) * 104) / total_frames;
    if (prog > 104) prog = 104;
    if (prog > 0) {
        uint16_t bar_col = (frame_idx >= total_frames - 4) ? col_emerald : col_cyan;
        s_ips_canvas.fillRect(118, 76, prog, 8, bar_col);
    }

    if (frame_idx < 8) {
        s_ips_canvas.setTextColor(col_amber, col_bg);
        s_ips_canvas.drawString("SYSTEM INIT...", 116, 96);
    } else if (frame_idx < 16) {
        s_ips_canvas.setTextColor(col_cyan, col_bg);
        s_ips_canvas.drawString("SENSORS ONLINE", 116, 96);
    } else {
        s_ips_canvas.setTextColor(col_emerald, col_bg);
        s_ips_canvas.drawString("SYSTEM READY", 116, 96);
    }

    s_ips_canvas.pushSprite(0, 0);
    direct_color_active = false;
#else
    (void)frame_idx; (void)total_frames;
#endif
}

const GdmaTransferStats& DisplayManager::getGdmaStats() const {
    return gdmaManager.getStats();
}

const uint8_t* DisplayManager::getBufferPtr() const {
    return oled.getBufferPtr();
}

void DisplayManager::invertBuffer() {
    uint8_t* buf = oled.getBufferPtr();
    if (buf) {
        simd_invert_128(buf, buf, getBufferSize());
    }
}

void DisplayManager::xorBuffer(const uint8_t* mask) {
    uint8_t* buf = oled.getBufferPtr();
    if (buf && mask) {
        simd_xor_mask_128(buf, buf, mask, getBufferSize());
    }
}

void DisplayManager::andBuffer(const uint8_t* mask) {
    uint8_t* buf = oled.getBufferPtr();
    if (buf && mask) {
        simd_and_mask_128(buf, buf, mask, getBufferSize());
    }
}

void DisplayManager::startTransition(simd_transition_t type, uint16_t duration_ms) {
    if (type == SIMD_TRANSITION_NONE) {
        transition_active = false;
        return;
    }
    transition_type = type;
    transition_duration_ms = (duration_ms > 0) ? duration_ms : 120;
    transition_start_time = millis();
    transition_active = true;
}

void DisplayManager::captureTransitionSnapshot() {
    uint8_t* current_buf = oled.getBufferPtr();
    if (current_buf) {
        gdmaManager.memcpyM2M(transition_old_buf, current_buf, 1024);
    }
}

void DisplayManager::update() {
    if (ui.isDisplayOff() || ui.getState() == UIState::SLEEPING) {
        return;
    }

    ips_full_frame_ready = false;
    oled.clearBuffer();

    if (wifiPortal.getState() == WifiState::PORTAL && ui.getState() != UIState::APP_SETTINGS) {
        drawPortalScreen();
    } else {
        switch (ui.getState()) {
            case UIState::APP_HOME: drawAppHome(); break;
            case UIState::APP_CLOCK: drawAppClock(); break;
            case UIState::APP_WEATHER: drawAppWeather(); break;
            case UIState::APP_COMPASS: drawAppCompass(); break;
            case UIState::APP_HEALTH: drawAppHealth(); break;
            case UIState::APP_MOTION: drawAppMotion(); break;
            case UIState::APP_IR: drawAppIR(); break;
            case UIState::APP_ALTIMETER: drawAppBme(); break;
            case UIState::APP_BATTERY: drawAppBattery(); break;
            case UIState::APP_LED: drawAppLED(); break;
            case UIState::APP_AUDIO: drawAppAudio(); break;
            case UIState::APP_BEAT_MAKER: drawBeatMaker(); break;
            case UIState::APP_ABOUT: drawAppAbout(); break;
            case UIState::APP_FILE_MANAGER: drawFileManager(); break;
            case UIState::APP_APPS: drawAppApps(); break;
            case UIState::APP_RUNNING: qappLoader.render(); break;
            case UIState::APP_ANIM_LIST: drawAppAnimList(); break;
            case UIState::APP_ANIM_PLAYER: drawAppAnimPlayer(); break;
            case UIState::APP_WIRELESS: drawAppWireless(); break;
            case UIState::APP_MOCHI: drawAppMochi(); break;
            case UIState::APP_VIBRATION: drawAppVibration(); break;
            case UIState::APP_STORAGE_INFO: drawStorageInfo(); break;

            case UIState::MAIN_MENU:
                drawMenu("SYS MENU", ui.main_menu_items, UICore::MAIN_MENU_ITEM_COUNT);
                break;
            case UIState::APP_SETTINGS:
                drawAppSettings();
                break;
            case UIState::APP_KEYBOARD: drawKeyboardScreen(); break;
            case UIState::VALUE_EDIT:
                drawValueEdit("ADJUST");
                break;
            case UIState::SLEEPING:
                break;
        }

        if (ui.getState() != UIState::APP_ANIM_PLAYER && ui.getState() != UIState::SLEEPING) {
            drawTacticalOverlay();
        }
        drawToastOverlay();
    }

    if (transition_active) {
        uint32_t elapsed = millis() - transition_start_time;
        if (elapsed >= transition_duration_ms) {
            transition_active = false;
        } else {
            uint8_t* current_frame = oled.getBufferPtr();
            if (current_frame) {
                uint8_t pct = (uint8_t)((elapsed * 100) / transition_duration_ms);
                if (transition_type == SIMD_TRANSITION_DISSOLVE || transition_type == SIMD_TRANSITION_CROSSFADE) {
                    uint8_t step = (uint8_t)((elapsed * 16) / transition_duration_ms);
                    simd_generate_dither_mask(transition_mask_buf, step, 1024);
                    simd_blend_frames_128(current_frame, transition_old_buf, current_frame, transition_mask_buf, 1024);
                } else if (transition_type == SIMD_TRANSITION_WIPE_RIGHT) {
                    simd_generate_wipe_mask(transition_mask_buf, pct, 0, 1024);
                    simd_blend_frames_128(current_frame, transition_old_buf, current_frame, transition_mask_buf, 1024);
                } else if (transition_type == SIMD_TRANSITION_WIPE_DOWN) {
                    simd_generate_wipe_mask(transition_mask_buf, pct, 1, 1024);
                    simd_blend_frames_128(current_frame, transition_old_buf, current_frame, transition_mask_buf, 1024);
                }
            }
        }
    }

    flushAsync();
}

bool DisplayManager::isIpsColorMode() const {
#if QWATCH_M5STICKS3
    return !isClassicOledTheme(settingsManager.get().ips_palette_idx);
#else
    return false;
#endif
}

bool DisplayManager::isCarouselAnimating() const {
#if QWATCH_M5STICKS3
    return isIpsColorMode() &&
           ui.getState() == UIState::MAIN_MENU &&
           carousel_anim_dir != 0 &&
           (millis() - carousel_anim_start_ms) < 165;
#else
    return false;
#endif
}

#if QWATCH_M5STICKS3
static void drawIpsHeaderBar(const char* title, const char* right_badge, const UiThemePalette& th, uint16_t badge_col) {
    s_ips_canvas.fillRect(0, 0, 240, 22, th.bg_alt);
    s_ips_canvas.drawFastHLine(0, 22, 240, th.card_border);
    s_ips_canvas.fillRoundRect(5, 4, 3, 14, 1, th.accent_primary);
    s_ips_canvas.setFont(&fonts::Font2);
    s_ips_canvas.setTextSize(1);
    s_ips_canvas.setTextDatum(ML_DATUM);
    s_ips_canvas.setTextColor(th.text_primary);
    s_ips_canvas.drawString(title ? title : "", 12, 11);

    if (right_badge && right_badge[0] != '\0') {
        int bw = s_ips_canvas.textWidth(right_badge) + 12;
        if (bw < 34) bw = 34;
        if (bw > 90) bw = 90;
        s_ips_canvas.fillSmoothRoundRect(234 - bw, 3, bw, 16, 6, th.card);
        s_ips_canvas.drawRoundRect(234 - bw, 3, bw, 16, 6, badge_col);
        s_ips_canvas.setTextDatum(MC_DATUM);
        s_ips_canvas.setTextColor(badge_col);
        s_ips_canvas.drawString(right_badge, 234 - bw / 2, 11);
    }
    s_ips_canvas.setTextDatum(TL_DATUM);
}

static void drawIpsValueBadge(int right_x, int cy, const char* val, const UiThemePalette& th, bool selected) {
    if (!val || val[0] == '\0') return;

    if (strcmp(val, "[*]") == 0) {
        s_ips_canvas.fillSmoothCircle(right_x - 8, cy, 5, th.accent_primary);
        s_ips_canvas.fillCircle(right_x - 8, cy, 2, th.bg);
        return;
    }
    if (strcmp(val, "[ ]") == 0) {
        s_ips_canvas.drawCircle(right_x - 8, cy, 5, th.dim);
        return;
    }

    uint16_t pill_bg = th.bg_alt;
    uint16_t pill_fg = th.accent_secondary;
    if (strcmp(val, "ON") == 0 || strcmp(val, "[ON]") == 0 || strcmp(val, "RUN") == 0) {
        pill_bg = th.good;
        pill_fg = th.bg;
    } else if (strcmp(val, "OFF") == 0 || strcmp(val, "[OFF]") == 0) {
        pill_bg = selected ? th.bg : th.card;
        pill_fg = th.text_secondary;
    } else if (strcmp(val, ">") == 0) {
        s_ips_canvas.setFont(&fonts::Font2);
        s_ips_canvas.setTextDatum(MR_DATUM);
        s_ips_canvas.setTextColor(selected ? th.accent_primary : th.text_secondary);
        s_ips_canvas.drawString(">", right_x - 2, cy);
        s_ips_canvas.setTextDatum(TL_DATUM);
        return;
    }

    s_ips_canvas.setFont(&fonts::Font0);
    s_ips_canvas.setTextSize(1);
    int tw = s_ips_canvas.textWidth(val);
    int pw = tw + 10;
    if (pw > 96) pw = 96;
    int px = right_x - pw;
    s_ips_canvas.fillSmoothRoundRect(px, cy - 7, pw, 14, 5, pill_bg);
    s_ips_canvas.setTextDatum(MC_DATUM);
    s_ips_canvas.setTextColor(pill_fg);
    s_ips_canvas.drawString(val, px + pw / 2, cy);
    s_ips_canvas.setTextDatum(TL_DATUM);
}

static void drawIpsStandardMenuImpl(const char* title, const char** items, int item_count, int selection, int offset, const String* str_vals, const char* const* cstr_vals) {
    const UiThemePalette& th = getUiTheme(settingsManager.get().ips_palette_idx);
    s_ips_canvas.fillScreen(th.bg);
    s_ips_canvas.setTextSize(1);

    char count_badge[16];
    int disp_sel = (item_count > 0 && selection >= 0 && selection < item_count) ? (selection + 1) : 0;
    snprintf(count_badge, sizeof(count_badge), "%d/%d", disp_sel, item_count);
    drawIpsHeaderBar(title, count_badge, th, th.accent_primary);

    for (int row = 0; row < 4; row++) {
        int idx = offset + row;
        if (idx >= item_count) break;
        int ry = 27 + row * 24;
        bool is_sel = (idx == selection);

        if (is_sel) {
            s_ips_canvas.fillSmoothRoundRect(6, ry, 218, 21, 7, th.card);
            s_ips_canvas.drawRoundRect(6, ry, 218, 21, 7, th.accent_primary);
            s_ips_canvas.fillRoundRect(9, ry + 4, 3, 13, 1, th.accent_cute);
        } else {
            s_ips_canvas.fillSmoothRoundRect(6, ry, 218, 21, 7, th.bg_alt);
        }

        s_ips_canvas.setFont(&fonts::Font2);
        s_ips_canvas.setTextDatum(ML_DATUM);
        s_ips_canvas.setTextColor(is_sel ? th.text_primary : th.text_secondary);
        s_ips_canvas.drawString(items[idx], 16, ry + 10);

        const char* vptr = nullptr;
        if (str_vals && str_vals[idx].length() > 0) vptr = str_vals[idx].c_str();
        else if (cstr_vals && cstr_vals[idx] && cstr_vals[idx][0] != '\0') vptr = cstr_vals[idx];
        if (vptr) {
            drawIpsValueBadge(219, ry + 10, vptr, th, is_sel);
        }
    }

    // Smooth Scrollbar Track
    if (item_count > 4) {
        const int track_x = 229;
        const int track_y = 28;
        const int track_h = 92;
        s_ips_canvas.fillRoundRect(track_x, track_y, 5, track_h, 2, th.bg_alt);
        int thumb_h = (track_h * 4) / item_count;
        if (thumb_h < 16) thumb_h = 16;
        int max_off = item_count - 4;
        int thumb_y = track_y + ((offset * (track_h - thumb_h)) / (max_off > 0 ? max_off : 1));
        s_ips_canvas.fillRoundRect(track_x, thumb_y, 5, thumb_h, 2, th.accent_primary);
    }

    s_ips_canvas.setTextDatum(TL_DATUM);
    drawIpsBottomStrip(th);
}

static void drawIpsMainMenuCarousel(const char** items, int item_count, int selection, int& last_sel, uint32_t& anim_start_ms, int& anim_dir) {
    if (item_count <= 0) return;
    if (selection < 0 || selection >= item_count) selection = 0;

    if (selection != last_sel) {
        if (last_sel >= 0 && item_count > 1) {
            if ((last_sel + 1) % item_count == selection) anim_dir = 1;
            else if ((selection + 1) % item_count == last_sel) anim_dir = -1;
            else anim_dir = (selection > last_sel) ? 1 : -1;
            anim_start_ms = millis();
        }
        last_sel = selection;
    }

    int slide_px = 0;
    if (anim_dir != 0) {
        uint32_t elapsed = millis() - anim_start_ms;
        if (elapsed < 160) {
            float t = static_cast<float>(elapsed) / 160.0f;
            float inv = 1.0f - t;
            float ease = 1.0f - (inv * inv * inv);
            slide_px = static_cast<int>(static_cast<float>(anim_dir) * 86.0f * (1.0f - ease));
        } else {
            anim_dir = 0;
        }
    }

    const SettingsData& s = settingsManager.get();
    const UiThemePalette& th = getUiTheme(s.ips_palette_idx);
    s_ips_canvas.fillScreen(th.bg);
    s_ips_canvas.setTextSize(1);

    AppIconMeta active_meta = getAppIconMeta(selection);

    // Top Launcher Header
    s_ips_canvas.fillRect(0, 0, 240, 22, th.bg_alt);
    s_ips_canvas.drawFastHLine(0, 22, 240, th.card_border);

    s_ips_canvas.fillSmoothRoundRect(6, 3, 62, 16, 6, active_meta.accent);
    s_ips_canvas.setFont(&fonts::Font0);
    s_ips_canvas.setTextDatum(MC_DATUM);
    s_ips_canvas.setTextColor(th.bg);
    s_ips_canvas.drawString(active_meta.category, 37, 11);

    char hhmm[8];
    bool is_pm = false, is_12h = false;
    formatHomeTimeHhMm(s, hhmm, sizeof(hhmm), is_pm, is_12h);
    s_ips_canvas.setFont(&fonts::Font2);
    s_ips_canvas.setTextColor(th.text_primary);
    s_ips_canvas.drawString(hhmm, 120, 11);

    char idx_buf[16];
    snprintf(idx_buf, sizeof(idx_buf), "%d/%d", selection + 1, item_count);
    s_ips_canvas.fillSmoothRoundRect(186, 3, 48, 16, 6, th.card);
    s_ips_canvas.setTextFont(0);
    s_ips_canvas.setFont(&fonts::Font0);
    s_ips_canvas.setTextColor(th.accent_secondary);
    s_ips_canvas.drawString(idx_buf, 210, 11);

    // Draw Neighbor & Active App Cards (-2 .. +2 for smooth offscreen entry)
    for (int d = -2; d <= 2; d++) {
        if (d == 0) continue; // Draw center active card last so it sits on top
        int cx = 120 + d * 88 + slide_px;
        if (cx < -44 || cx > 284) continue;
        int idx = ((selection + d) % item_count + item_count) % item_count;
        AppIconMeta m = getAppIconMeta(idx);

        const int cw = 64;
        const int ch = 62;
        const int cy = 65;
        drawIpsBentoCard(cx - cw / 2, cy - ch / 2, cw, ch, 11, th.bg_alt, th.dim);
        drawAppVectorIcon(s_ips_canvas, idx, cx, cy - 8, true, th);

        char short_lbl[10];
        snprintf(short_lbl, sizeof(short_lbl), "%.8s", items[idx]);
        s_ips_canvas.setFont(&fonts::Font0);
        s_ips_canvas.setTextDatum(MC_DATUM);
        s_ips_canvas.setTextColor(m.accent);
        s_ips_canvas.drawString(short_lbl, cx, cy + 19);
    }

    // Center Hero Card
    {
        int cx = 120 + slide_px;
        const int cw = 96;
        const int ch = 82;
        const int cy = 66;
        s_ips_canvas.fillSmoothRoundRect(cx - cw / 2 - 2, cy - ch / 2 - 2, cw + 4, ch + 4, 15, th.bg);
        drawIpsBentoCard(cx - cw / 2, cy - ch / 2, cw, ch, 14, th.card, active_meta.accent);
        s_ips_canvas.drawRoundRect(cx - cw / 2 + 1, cy - ch / 2 + 1, cw - 2, ch - 2, 13, active_meta.accent);

        // Soft circular icon backdrop
        s_ips_canvas.fillSmoothCircle(cx, cy - 11, 21, th.bg_alt);
        drawAppVectorIcon(s_ips_canvas, selection, cx, cy - 11, false, th);

        s_ips_canvas.setFont(&fonts::Font2);
        s_ips_canvas.setTextDatum(MC_DATUM);
        s_ips_canvas.setTextColor(th.text_primary);
        s_ips_canvas.drawString(items[selection], cx, cy + 25);
    }

    // Bottom 18-dot pagination strip
    const int dots_w = (item_count - 1) * 9 + 14;
    int dx = (240 - dots_w) / 2;
    for (int i = 0; i < item_count; i++) {
        if (i == selection) {
            s_ips_canvas.fillRoundRect(dx, 115, 14, 4, 2, active_meta.accent);
            dx += 17;
        } else {
            s_ips_canvas.fillCircle(dx + 2, 117, 2, th.dim);
            dx += 9;
        }
    }

    s_ips_canvas.setTextDatum(TL_DATUM);
    drawIpsBottomStrip(th);
}
#endif

void DisplayManager::drawIpsToastOverlay() {
#if QWATCH_M5STICKS3
    const char* msg = ui.getToastMessage();
    if (!msg || msg[0] == '\0') return;
    const UiThemePalette& th = getUiTheme(settingsManager.get().ips_palette_idx);
    s_ips_canvas.setFont(&fonts::Font2);
    s_ips_canvas.setTextSize(1);
    int tw = s_ips_canvas.textWidth(msg);
    int pw = tw + 22;
    if (pw > 224) pw = 224;
    if (pw < 80) pw = 80;
    int px = (240 - pw) / 2;
    int py = 52;
    int ph = 26;
    s_ips_canvas.fillSmoothRoundRect(px - 2, py - 2, pw + 4, ph + 4, 11, th.bg);
    s_ips_canvas.fillSmoothRoundRect(px, py, pw, ph, 10, th.card);
    s_ips_canvas.drawRoundRect(px, py, pw, ph, 10, th.accent_primary);
    s_ips_canvas.setTextDatum(MC_DATUM);
    s_ips_canvas.setTextColor(th.text_primary);
    s_ips_canvas.drawString(msg, 120, py + ph / 2);
    s_ips_canvas.setTextDatum(TL_DATUM);
#endif
}

void DisplayManager::drawToastOverlay() {
    if (ips_full_frame_ready) {
        drawIpsToastOverlay();
        return;
    }
    const char* msg = ui.getToastMessage();
    if (msg && msg[0] != '\0') {
        oled.setFont(u8g2_font_6x10_tf);
        int w = oled.getStrWidth(msg) + 8;
        int x = (128 - w) / 2;
        int y = 26;
        int h = 14;

        oled.setDrawColor(0);
        oled.drawBox(x - 2, y - 2, w + 4, h + 4);
        oled.setDrawColor(1);
        oled.drawFrame(x, y, w, h);
        oled.drawStr(x + 4, y + 10, msg);
    }
}

void DisplayManager::drawAppSettings() {
    SettingsSubmenu sub = ui.getSettingsSubmenu();
    SettingsData& s = settingsManager.get();

    if (sub == SettingsSubmenu::MAIN) {
        drawStandardMenu("SETTINGS", ui.settings_main_items, UICore::SETTINGS_MAIN_ITEM_COUNT, ui.getSettingsSelection(), ui.getSettingsScrollOffset());
    } else if (sub == SettingsSubmenu::CONNECTIVITY) {
        const char* vals[UICore::CONNECTIVITY_ITEM_COUNT] = {
            s.wifi_enabled ? "ON" : "OFF",
            wifiPortal.isHotspotActive() ? "ON" : "OFF",
            "",
            s.ble_enabled ? "ON" : "OFF",
            s.fileserver_enabled ? "ON" : "OFF"
        };
        drawSettingsMenuWithValues("CONNECTIVITY", ui.connectivity_items, vals, UICore::CONNECTIVITY_ITEM_COUNT, ui.getSettingsSelection(), ui.getSettingsScrollOffset());
    } else if (sub == SettingsSubmenu::WIFI_DETAILS) {
        drawWifiDetailsScreen();
    } else if (sub == SettingsSubmenu::WIFI_SCAN) {
        drawWifiScanScreen();
    } else if (sub == SettingsSubmenu::FILE_SERVER_DETAILS) {
        drawFileServerDetailsScreen();
    } else if (sub == SettingsSubmenu::TIME_SYNC_STATUS) {
        drawTimeSyncStatusScreen();
    } else if (sub == SettingsSubmenu::MANUAL_TIME_SET) {
        drawManualTimeSet();
    } else if (sub == SettingsSubmenu::TIME) {
        const char* vals[UICore::TIME_ITEM_COUNT] = {
            "",
            "",
            "",
            s.auto_sync ? "ON" : "OFF",
            TIMEZONE_OPTIONS[s.timezone_idx],
            s.format_24hr ? "ON" : "OFF"
        };
        drawSettingsMenuWithValues("TIME", ui.time_items, vals, UICore::TIME_ITEM_COUNT, ui.getSettingsSelection(), ui.getSettingsScrollOffset());
    } else if (sub == SettingsSubmenu::POWER) {
        const char* vals[5] = {
            DISPLAY_TIMEOUT_OPTIONS[s.display_timeout_idx],
            SLEEP_TIMEOUT_OPTIONS[s.sleep_time_idx],
            s.raise_to_wake ? "ON" : "OFF",
            WIFI_AUTO_OFF_OPTIONS[s.wifi_auto_off_idx],
            s.low_power ? "ON" : "OFF"
        };
        drawSettingsMenuWithValues("POWER", ui.power_items, vals, UICore::POWER_ITEM_COUNT, ui.getSettingsSelection(), ui.getSettingsScrollOffset());
    } else if (sub == SettingsSubmenu::SUB_DISPLAY) {
        const char* vals[UICore::DISPLAY_ITEM_COUNT] = {
            CONTRAST_OPTIONS[s.contrast_idx],
            s.invert_display ? "ON" : "OFF",
            FONT_STYLE_OPTIONS[s.font_style_idx],
            FONT_SIZE_OPTIONS[s.font_size_idx],
            UI_OPTIONS_LIST[s.ui_option_idx],
            FULLSCREEN_TIMEOUT_OPTIONS[s.fullscreen_timeout_idx],
            IPS_PALETTE_OPTIONS[s.ips_palette_idx % IPS_PALETTE_COUNT]
        };
        drawSettingsMenuWithValues("DISPLAY", ui.display_items, vals, UICore::DISPLAY_ITEM_COUNT, ui.getSettingsSelection(), ui.getSettingsScrollOffset());
    } else if (sub == SettingsSubmenu::SENSORS) {
        const char* vals[4] = {"", "", "", ""};
        drawSettingsMenuWithValues("SENSORS", ui.sensors_items, vals, UICore::SENSORS_ITEM_COUNT, ui.getSettingsSelection(), ui.getSettingsScrollOffset());
    } else if (sub == SettingsSubmenu::HEALTH_SETTINGS) {
        const char* vals[3] = {
            s.auto_record_enabled ? "ON" : "OFF",
            AUTO_RECORD_INTERVAL_OPTIONS[s.auto_record_interval_idx],
            AUTO_RECORD_TARGET_OPTIONS[s.auto_record_target_idx]
        };
        drawSettingsMenuWithValues("AUTO DATA REC", ui.auto_record_items, vals, UICore::AUTO_RECORD_ITEM_COUNT, ui.getSettingsSelection(), ui.getSettingsScrollOffset());
    } else if (sub == SettingsSubmenu::SYSTEM) {
        const char* vals[2] = {"", ""};
        drawSettingsMenuWithValues("SYSTEM", ui.system_items, vals, UICore::SYSTEM_ITEM_COUNT, ui.getSettingsSelection(), ui.getSettingsScrollOffset());
    } else if (sub == SettingsSubmenu::RESET_CONFIRM) {
        drawResetConfirm();
    }
}

void DisplayManager::drawWifiDetailsScreen() {
    SettingsData& s = settingsManager.get();
    String pwrVal = s.wifi_enabled ? "ON" : "OFF";
    String txVal = (s.wifi_tx_power_idx >= 0 && s.wifi_tx_power_idx < WIFI_TX_POWER_COUNT) 
                   ? WIFI_TX_POWER_OPTIONS[s.wifi_tx_power_idx] : "19.5dBm";
    String stVal = wifiPortal.getDetailedStatusStr();
    String rawSsid = wifiPortal.getSSID();
    String ssidVal = rawSsid.length() > 0 ? rawSsid : "NONE";
    if (ssidVal.length() > 9) {
        ssidVal = ssidVal.substring(0, 8) + "..";
    }
    String ipVal = wifiPortal.getIP().length() > 0 ? wifiPortal.getIP() : "0.0.0.0";
    String scanVal = "[SCAN]";
    String vals[UICore::WIFI_DETAILS_ITEM_COUNT] = { pwrVal, txVal, stVal, ssidVal, ipVal, scanVal };
    drawSettingsMenuWithValues("WI-FI SETTINGS", ui.wifi_details_items, vals, UICore::WIFI_DETAILS_ITEM_COUNT, ui.getSettingsSelection(), ui.getSettingsScrollOffset());
}

void DisplayManager::drawScrollBar(int offset, int item_count) {
    if (item_count > 4) {
        int scroll_h = 46;
        int scroll_y = 12 + ((float)offset / (item_count - 4)) * (scroll_h - 10);
        oled.drawFrame(123, 12, 3, scroll_h);
        oled.drawBox(123, scroll_y, 3, 10);
    }
}

void DisplayManager::drawStandardMenu(const char* title, const char** items, int item_count, int selection, int offset) {
    drawStandardMenu(title, items, item_count, selection, offset, (const char* const*)nullptr);
}

void DisplayManager::drawStandardMenu(const char* title, const char** items, int item_count, int selection, int offset, const String* values) {
    oled.setFont(getTitleFont());
    oled.drawStr(2, 7, title);
    oled.drawLine(0, 9, 128, 9);
    oled.setFont(getMenuFont());

    int y_pos = 21;

    for (int i = offset; i < offset + 4 && i < item_count; i++) {
        if (i == selection) {
            oled.drawRBox(2, y_pos - 9, 118, 11, 2);
            oled.setDrawColor(0);
            oled.drawStr(4, y_pos, items[i]);
            if (values && values[i].length() > 0) {
                int vw = oled.getStrWidth(values[i].c_str());
                oled.drawStr(118 - vw, y_pos, values[i].c_str());
            }
            oled.setDrawColor(1);
        } else {
            oled.drawStr(4, y_pos, items[i]);
            if (values && values[i].length() > 0) {
                int vw = oled.getStrWidth(values[i].c_str());
                oled.drawStr(118 - vw, y_pos, values[i].c_str());
            }
        }
        y_pos += 12;
    }

    drawScrollBar(offset, item_count);

#if QWATCH_M5STICKS3
    if (isIpsColorMode()) {
        drawIpsStandardMenuImpl(title, items, item_count, selection, offset, values, nullptr);
        setIpsFullFrameReady(true);
    }
#endif
}

void DisplayManager::drawSettingsMenuWithValues(const char* title, const char** items, const String* values, int item_count, int selection, int offset) {
    drawStandardMenu(title, items, item_count, selection, offset, values);
}

void DisplayManager::drawStandardMenu(const char* title, const char** items, int item_count, int selection, int offset, const char* const* values) {
    oled.setFont(getTitleFont());
    oled.drawStr(2, 7, title);
    oled.drawLine(0, 9, 128, 9);
    oled.setFont(getMenuFont());

    int y_pos = 21;

    for (int i = offset; i < offset + 4 && i < item_count; i++) {
        if (i == selection) {
            oled.drawRBox(2, y_pos - 9, 118, 11, 2);
            oled.setDrawColor(0);
            oled.drawStr(4, y_pos, items[i]);
            if (values && values[i] && values[i][0] != '\0') {
                int vw = oled.getStrWidth(values[i]);
                oled.drawStr(118 - vw, y_pos, values[i]);
            }
            oled.setDrawColor(1);
        } else {
            oled.drawStr(4, y_pos, items[i]);
            if (values && values[i] && values[i][0] != '\0') {
                int vw = oled.getStrWidth(values[i]);
                oled.drawStr(118 - vw, y_pos, values[i]);
            }
        }
        y_pos += 12;
    }

    drawScrollBar(offset, item_count);

#if QWATCH_M5STICKS3
    if (isIpsColorMode() && ui.getState() != UIState::MAIN_MENU) {
        drawIpsStandardMenuImpl(title, items, item_count, selection, offset, nullptr, values);
        setIpsFullFrameReady(true);
    }
#endif
}

void DisplayManager::drawSettingsMenuWithValues(const char* title, const char** items, const char* const* values, int item_count, int selection, int offset) {
    drawStandardMenu(title, items, item_count, selection, offset, values);
}

void DisplayManager::drawResetConfirm() {
    oled.setFont(u8g2_font_5x7_tr);
    oled.drawStr(2, 7, "FACTORY RESET");
    oled.drawLine(0, 9, 128, 9);

    oled.setFont(u8g2_font_6x10_tr);
    oled.drawStr(6, 25, "ERASE CONFIG & CAL?");
    oled.setFont(u8g2_font_5x7_tr);
    oled.drawStr(6, 41, "[OK]     : CONFIRM RESET");
    oled.drawStr(6, 54, "[CANCEL] : ABORT");

#if QWATCH_M5STICKS3
    if (isIpsColorMode()) {
        const UiThemePalette& th = getUiTheme(settingsManager.get().ips_palette_idx);
        s_ips_canvas.fillScreen(th.bg);
        drawIpsHeaderBar("FACTORY RESET", "WARN", th, th.alert);
        drawIpsBentoCard(10, 29, 220, 92, 12, th.card, th.alert);
        s_ips_canvas.setFont(&fonts::Font2);
        s_ips_canvas.setTextDatum(MC_DATUM);
        s_ips_canvas.setTextColor(th.text_primary);
        s_ips_canvas.drawString("ERASE CONFIG & CAL?", 120, 50);

        s_ips_canvas.fillSmoothRoundRect(20, 74, 92, 30, 8, th.alert);
        s_ips_canvas.setTextColor(th.bg);
        s_ips_canvas.drawString("OK: RESET", 66, 89);

        s_ips_canvas.fillSmoothRoundRect(128, 74, 92, 30, 8, th.bg_alt);
        s_ips_canvas.drawRoundRect(128, 74, 92, 30, 8, th.card_border);
        s_ips_canvas.setTextColor(th.text_primary);
        s_ips_canvas.drawString("BACK: ABORT", 174, 89);
        s_ips_canvas.setTextDatum(TL_DATUM);
        drawIpsBottomStrip(th);
        setIpsFullFrameReady(true);
    }
#endif
}

void DisplayManager::drawTacticalOverlay() {
    // Corner four lines removed per user preference
}

void DisplayManager::drawTopStatusBar() {
    oled.setFont(u8g2_font_4x6_tr);

    char t[12];
    qclock.getTimeStr(t, sizeof(t));
    oled.drawStr(56, 6, t);

    if (WiFi.status() == WL_CONNECTED) {
        oled.drawStr(100, 6, "W");
    } else {
        oled.drawStr(100, 6, "-");
    }

    int pct = battery.readPercentage();
    char bStr[8];
    snprintf(bStr, sizeof(bStr), "%d%%", pct);
    oled.drawStr(110, 6, bStr);

    oled.drawFrame(1, 1, 10, 6);
    oled.drawBox(11, 2, 2, 4);
    oled.drawBox(2, 2, (pct * 8) / 100, 4);

    oled.drawLine(0, 8, 128, 8);
}

void DisplayManager::drawPortalScreen() {
    oled.setFont(u8g2_font_6x10_tr);
    oled.drawStr(10, 30, "LINK: Q-Watch-Setup");
    oled.drawStr(10, 45, "ADDR: 192.168.4.1");

#if QWATCH_M5STICKS3
    if (isIpsColorMode()) {
        const UiThemePalette& th = getUiTheme(settingsManager.get().ips_palette_idx);
        s_ips_canvas.fillScreen(th.bg);
        drawIpsHeaderBar("WI-FI PORTAL", "AP", th, th.good);
        drawIpsBentoCard(10, 30, 220, 90, 12, th.card, th.accent_secondary);
        s_ips_canvas.setFont(&fonts::Font2);
        s_ips_canvas.setTextDatum(MC_DATUM);
        s_ips_canvas.setTextColor(th.accent_secondary);
        s_ips_canvas.drawString("SSID: Q-Watch-Setup", 120, 56);
        s_ips_canvas.fillSmoothRoundRect(34, 76, 172, 28, 8, th.bg_alt);
        s_ips_canvas.setTextColor(th.good);
        s_ips_canvas.drawString("http://192.168.4.1", 120, 90);
        s_ips_canvas.setTextDatum(TL_DATUM);
        drawIpsBottomStrip(th);
        setIpsFullFrameReady(true);
    }
#endif
}

void DisplayManager::drawAppHome() {
    SettingsData& s = settingsManager.get();
    switch (s.watch_face_style) {
        case 0: drawHomeDigital(); break;
        case 1: drawHomeAnalog(); break;
        case 2: drawHomeRetro(); break;
        case 3: drawHomeMission(); break;
        case 4: drawHomeMochiBuddy(); break;
        case 5: drawHomeKawaiiPill(); break;
        default: drawHomeDigital(); break;
    }
}

#if QWATCH_M5STICKS3
static void drawIpsBottomStrip(const UiThemePalette& th) {
    s_ips_canvas.fillRect(0, 128, 240, 7, th.bg);
    s_ips_canvas.drawFastHLine(0, 128, 240, th.dim);
    if (ledManager.isMasterSwitchOn()) {
        CRGB lc = ledManager.getActiveColor();
        if (lc.r || lc.g || lc.b) {
            s_ips_canvas.fillCircle(8, 131, 2, M5.Display.color565(lc.r, lc.g, lc.b));
        }
    }
    int pct = battery.readPercentage();
    bool chg = (M5.Power.isCharging() == m5::Power_Class::is_charging);
    uint16_t bat_col = chg ? th.good : ((pct <= 20) ? th.alert : th.accent_primary);
    s_ips_canvas.drawRect(196, 130, 38, 4, th.dim);
    s_ips_canvas.fillRect(234, 131, 2, 2, th.dim);
    int bw = (pct * 36) / 100;
    if (bw > 0) {
        s_ips_canvas.fillRect(197, 131, bw, 2, bat_col);
    }
}

static void drawIpsBentoCard(int x, int y, int w, int h, int r, uint16_t fill, uint16_t border) {
    s_ips_canvas.fillSmoothRoundRect(x, y, w, h, r, fill);
    s_ips_canvas.drawRoundRect(x, y, w, h, r, border);
}

static void drawIpsArcSweep(int cx, int cy, int r0, int r1, int start_deg, int sweep_deg, uint16_t col) {
    if (sweep_deg <= 0) return;
    if (sweep_deg >= 360) {
        s_ips_canvas.fillArc(cx, cy, r0, r1, 0, 360, col);
        return;
    }
    int a0 = ((start_deg % 360) + 360) % 360;
    int a1 = a0 + sweep_deg;
    if (a1 <= 360) {
        s_ips_canvas.fillArc(cx, cy, r0, r1, a0, a1, col);
    } else {
        s_ips_canvas.fillArc(cx, cy, r0, r1, a0, 360, col);
        s_ips_canvas.fillArc(cx, cy, r0, r1, 0, a1 - 360, col);
    }
}

static void formatHomeTimeHhMm(const SettingsData& s, char* buf, size_t len, bool& is_pm, bool& is_12h) {
    is_12h = !s.format_24hr;
    int hr = qclock.getHour();
    is_pm = (hr >= 12);
    if (!qclock.isTimeSet()) {
        snprintf(buf, len, "--:--");
        return;
    }
    int disp_hr = hr;
    if (is_12h) {
        disp_hr = hr % 12;
        if (disp_hr == 0) disp_hr = 12;
    }
    snprintf(buf, len, "%02d:%02d", disp_hr, qclock.getMinute());
}

static float getWatchHomeTemp(bool& valid) {
    if (sensors.isBmeOk()) {
        valid = true;
        return sensors.getEnvData().temperature;
    }
    if (weather.getData().valid) {
        valid = true;
        return weather.getData().temperature;
    }
    valid = false;
    return 0.0f;
}

static String getWatchHomeCond() {
    if (weather.getData().valid && weather.getData().condition.length() > 0) {
        return weather.getData().condition;
    }
    if (sensors.isBmeOk()) {
        float hum = sensors.getEnvData().humidity;
        if (hum > 75.0f) return "Clouds";
        return "Clear";
    }
    return "Clear";
}

static void drawIpsWeatherArt(int cx, int cy, const String& cond, const UiThemePalette& th, int hour) {
    String c = cond;
    c.toLowerCase();
    uint16_t sun_col   = uiRgb565(255, 210, 64);
    uint16_t cloud_col = uiRgb565(220, 234, 255);
    uint16_t rain_col  = uiRgb565(96, 188, 255);
    uint16_t bolt_col  = uiRgb565(255, 224, 92);
    uint16_t moon_col  = uiRgb565(245, 232, 168);

    bool is_night = (hour >= 20 || hour < 6);
    if (c.indexOf("thunder") >= 0 || c.indexOf("storm") >= 0) {
        s_ips_canvas.fillSmoothCircle(cx - 5, cy - 3, 6, cloud_col);
        s_ips_canvas.fillSmoothCircle(cx + 3, cy - 5, 7, cloud_col);
        s_ips_canvas.fillSmoothCircle(cx + 8, cy - 1, 5, cloud_col);
        s_ips_canvas.fillRoundRect(cx - 10, cy - 3, 22, 7, 3, cloud_col);
        s_ips_canvas.fillTriangle(cx + 1, cy + 4, cx - 4, cy + 10, cx + 1, cy + 10, bolt_col);
        s_ips_canvas.fillTriangle(cx - 1, cy + 9, cx + 4, cy + 9, cx - 2, cy + 15, bolt_col);
    } else if (c.indexOf("rain") >= 0 || c.indexOf("drizzle") >= 0 || c.indexOf("shower") >= 0) {
        s_ips_canvas.fillSmoothCircle(cx - 5, cy - 3, 6, cloud_col);
        s_ips_canvas.fillSmoothCircle(cx + 3, cy - 5, 7, cloud_col);
        s_ips_canvas.fillSmoothCircle(cx + 8, cy - 1, 5, cloud_col);
        s_ips_canvas.fillRoundRect(cx - 10, cy - 3, 22, 7, 3, cloud_col);
        s_ips_canvas.drawLine(cx - 6, cy + 6, cx - 8, cy + 11, rain_col);
        s_ips_canvas.drawLine(cx, cy + 6, cx - 2, cy + 12, rain_col);
        s_ips_canvas.drawLine(cx + 6, cy + 6, cx + 4, cy + 11, rain_col);
    } else if (c.indexOf("cloud") >= 0 || c.indexOf("overcast") >= 0 || c.indexOf("mist") >= 0 || c.indexOf("fog") >= 0) {
        s_ips_canvas.fillSmoothCircle(cx - 6, cy - 6, 5, is_night ? moon_col : sun_col);
        s_ips_canvas.fillSmoothCircle(cx - 4, cy + 1, 6, cloud_col);
        s_ips_canvas.fillSmoothCircle(cx + 3, cy - 1, 7, cloud_col);
        s_ips_canvas.fillSmoothCircle(cx + 9, cy + 2, 5, cloud_col);
        s_ips_canvas.fillRoundRect(cx - 9, cy + 1, 22, 7, 3, cloud_col);
    } else if (is_night) {
        s_ips_canvas.fillSmoothCircle(cx - 1, cy, 8, moon_col);
        s_ips_canvas.fillSmoothCircle(cx + 3, cy - 2, 7, th.card);
        s_ips_canvas.fillCircle(cx + 8, cy - 7, 1, th.accent_secondary);
        s_ips_canvas.fillCircle(cx + 10, cy + 4, 1, th.warn);
    } else {
        s_ips_canvas.fillSmoothCircle(cx, cy, 7, sun_col);
        for (int i = 0; i < 8; i++) {
            float a = i * (3.14159265f / 4.0f);
            int x0 = cx + static_cast<int>(cosf(a) * 9.5f);
            int y0 = cy + static_cast<int>(sinf(a) * 9.5f);
            int x1 = cx + static_cast<int>(cosf(a) * 12.5f);
            int y1 = cy + static_cast<int>(sinf(a) * 12.5f);
            s_ips_canvas.drawLine(x0, y0, x1, y1, sun_col);
        }
    }
}

static void drawIpsHomeDigital(const UiThemePalette& th, const SettingsData& s) {
    s_ips_canvas.fillScreen(th.bg);
    s_ips_canvas.setTextSize(1);

    // Subtle top accent dots
    for (int x = 12; x < 230; x += 18) {
        s_ips_canvas.drawPixel(x, 2, th.dim);
    }

    // Top Status Row
    if (s.show_status_icons) {
        s_ips_canvas.setFont(&fonts::Font2);
        if (s.show_date) {
            char dStr[24];
            snprintf(dStr, sizeof(dStr), "%s %d %s", qclock.getDayOfWeekCStr(), qclock.getDay(), qclock.getMonthCStr());
            drawIpsBentoCard(6, 4, 102, 17, 6, th.card, th.card_border);
            s_ips_canvas.setTextDatum(MC_DATUM);
            s_ips_canvas.setTextColor(th.accent_secondary);
            s_ips_canvas.drawString(dStr, 57, 12);
        }

        int rx = 234;
        if (s.show_battery) {
            int pct = battery.readPercentage();
            bool chg = (M5.Power.isCharging() == m5::Power_Class::is_charging);
            uint16_t bcol = chg ? th.good : ((pct <= 20) ? th.alert : th.good);
            drawIpsBentoCard(rx - 44, 4, 44, 17, 6, th.card, th.card_border);
            char bStr[8];
            snprintf(bStr, sizeof(bStr), "%d%%", pct);
            s_ips_canvas.setTextDatum(MC_DATUM);
            s_ips_canvas.setTextColor(bcol);
            s_ips_canvas.drawString(bStr, rx - 22, 12);
            rx -= 48;
        }

        bool any_alm = false;
        for (int i = 0; i < 3; i++) {
            if (timekeeping.alarmManager.getAlarm(i).enabled) any_alm = true;
        }
        if (any_alm) {
            s_ips_canvas.fillSmoothCircle(rx - 7, 12, 7, th.card);
            s_ips_canvas.setTextDatum(MC_DATUM);
            s_ips_canvas.setTextColor(th.warn);
            s_ips_canvas.drawString("A", rx - 7, 12);
            rx -= 17;
        }
        if (s.hourly_chime_enabled) {
            s_ips_canvas.fillSmoothCircle(rx - 7, 12, 7, th.card);
            s_ips_canvas.setTextDatum(MC_DATUM);
            s_ips_canvas.setTextColor(th.accent_cute);
            s_ips_canvas.drawString("C", rx - 7, 12);
            rx -= 17;
        }
        if (WiFi.status() == WL_CONNECTED) {
            s_ips_canvas.fillSmoothCircle(rx - 7, 12, 7, th.card);
            s_ips_canvas.setTextDatum(MC_DATUM);
            s_ips_canvas.setTextColor(th.good);
            s_ips_canvas.drawString("W", rx - 7, 12);
        }
    }

    // Center Hero Time Card
    drawIpsBentoCard(6, 25, 228, 66, 12, th.card, th.card_border);

    char hhmm[8];
    bool is_pm = false, is_12h = false;
    formatHomeTimeHhMm(s, hhmm, sizeof(hhmm), is_pm, is_12h);

    s_ips_canvas.setFont(&fonts::Font6);
    s_ips_canvas.setTextDatum(MC_DATUM);
    s_ips_canvas.setTextColor(th.text_primary);
    s_ips_canvas.drawString(hhmm, 88, 59);

    // Seconds Progress Ring
    int sec = qclock.getSecond();
    if (sec < 0) sec = 0;
    const int rcx = 200;
    const int rcy = 58;
    s_ips_canvas.fillArc(rcx, rcy, 19, 23, 0, 360, th.dim);
    int sweep = (sec == 0) ? 8 : (sec * 6);
    drawIpsArcSweep(rcx, rcy, 19, 23, 270, sweep, th.accent_primary);

    char secStr[4];
    qclock.getSecondsStr(secStr, sizeof(secStr));
    s_ips_canvas.setFont(&fonts::Font2);
    s_ips_canvas.setTextDatum(MC_DATUM);
    s_ips_canvas.setTextColor(th.accent_primary);
    s_ips_canvas.drawString(secStr, rcx, is_12h ? 53 : 58);
    if (is_12h) {
        s_ips_canvas.setFont(&fonts::Font0);
        s_ips_canvas.setTextColor(th.accent_cute);
        s_ips_canvas.drawString(is_pm ? "PM" : "AM", rcx, 66);
    }

    // Bottom Bento Pills
    if (s.show_weather_widget) {
        drawIpsBentoCard(6, 96, 110, 27, 9, th.card, th.card_border);
        bool has_t = false;
        float temp = getWatchHomeTemp(has_t);
        drawIpsWeatherArt(24, 109, getWatchHomeCond(), th, qclock.getHour());
        char w_buf[16];
        if (has_t) snprintf(w_buf, sizeof(w_buf), "%.1fC", temp);
        else snprintf(w_buf, sizeof(w_buf), "--.-C");
        s_ips_canvas.setFont(&fonts::Font2);
        s_ips_canvas.setTextDatum(ML_DATUM);
        s_ips_canvas.setTextColor(th.warn);
        s_ips_canvas.drawString(w_buf, 42, 109);
    }

    if (s.show_steps_widget) {
        drawIpsBentoCard(124, 96, 110, 27, 9, th.card, th.card_border);
        uint32_t stp = timekeeping.pedometer.getSteps();
        char s_buf[20];
        snprintf(s_buf, sizeof(s_buf), "%lu STP", (unsigned long)stp);
        s_ips_canvas.setFont(&fonts::Font2);
        s_ips_canvas.setTextDatum(MC_DATUM);
        s_ips_canvas.setTextColor(th.accent_cute);
        s_ips_canvas.drawString(s_buf, 179, 107);
        uint32_t goal = (s.step_goal > 0) ? s.step_goal : 10000;
        int gw = static_cast<int>((stp * 90UL) / goal);
        if (gw > 90) gw = 90;
        s_ips_canvas.fillRoundRect(134, 118, 90, 3, 1, th.dim);
        if (gw > 0) s_ips_canvas.fillRoundRect(134, 118, gw, 3, 1, th.accent_cute);
    }

    if (!s.show_status_icons && s.show_date) {
        char dStr[20];
        qclock.getDateStr(dStr, sizeof(dStr));
        s_ips_canvas.setFont(&fonts::Font2);
        s_ips_canvas.setTextDatum(MC_DATUM);
        s_ips_canvas.setTextColor(th.accent_secondary);
        s_ips_canvas.drawString(dStr, 120, 12);
    }

    s_ips_canvas.setTextDatum(TL_DATUM);
    drawIpsBottomStrip(th);
}

static void drawIpsHomeAnalog(const UiThemePalette& th, const SettingsData& s) {
    s_ips_canvas.fillScreen(th.bg);
    s_ips_canvas.setTextSize(1);

    const int cx = 68;
    const int cy = 63;
    const int r_dial = 56;

    // Outer & Inner Dial
    s_ips_canvas.fillSmoothCircle(cx, cy, r_dial + 2, th.card_border);
    s_ips_canvas.fillSmoothCircle(cx, cy, r_dial, th.card);
    s_ips_canvas.drawCircle(cx, cy, r_dial - 4, th.dim);

    // 12 Hour Ticks + Minute Dots
    for (int i = 0; i < 60; i++) {
        float ang = i * 6.0f * (3.14159265f / 180.0f) - (3.14159265f / 2.0f);
        if (i % 5 == 0) {
            bool cardinal = (i % 15 == 0);
            float r_out = 52.0f;
            float r_in = cardinal ? 42.0f : 46.0f;
            int x1 = cx + static_cast<int>(cosf(ang) * r_out);
            int y1 = cy + static_cast<int>(sinf(ang) * r_out);
            int x2 = cx + static_cast<int>(cosf(ang) * r_in);
            int y2 = cy + static_cast<int>(sinf(ang) * r_in);
            uint16_t tcol = cardinal ? th.accent_primary : th.text_secondary;
            s_ips_canvas.drawLine(x1, y1, x2, y2, tcol);
            if (cardinal) {
                s_ips_canvas.drawLine(x1 + 1, y1, x2 + 1, y2, tcol);
            }
        } else {
            int dx = cx + static_cast<int>(cosf(ang) * 51.0f);
            int dy = cy + static_cast<int>(sinf(ang) * 51.0f);
            s_ips_canvas.drawPixel(dx, dy, th.dim);
        }
    }

    auto drawTaperedHand = [&](float angle_rad, float len, float base_half_w, uint16_t col) {
        float cos_a = cosf(angle_rad);
        float sin_a = sinf(angle_rad);
        int tip_x = cx + static_cast<int>(cos_a * len);
        int tip_y = cy + static_cast<int>(sin_a * len);
        int lx = cx + static_cast<int>(-sin_a * base_half_w);
        int ly = cy + static_cast<int>(cos_a * base_half_w);
        int rx = cx - static_cast<int>(-sin_a * base_half_w);
        int ry = cy - static_cast<int>(cos_a * base_half_w);
        s_ips_canvas.fillTriangle(lx, ly, rx, ry, tip_x, tip_y, col);
    };

    float h_val = (qclock.getHour() % 12) + (qclock.getMinute() / 60.0f);
    float h_ang = h_val * 30.0f * (3.14159265f / 180.0f) - (3.14159265f / 2.0f);
    drawTaperedHand(h_ang, 31.0f, 3.0f, th.text_primary);

    float m_val = qclock.getMinute() + (qclock.getSecond() / 60.0f);
    float m_ang = m_val * 6.0f * (3.14159265f / 180.0f) - (3.14159265f / 2.0f);
    drawTaperedHand(m_ang, 44.0f, 2.2f, th.accent_secondary);

    int sec = qclock.getSecond();
    if (sec < 0) sec = 0;
    float s_ang = sec * 6.0f * (3.14159265f / 180.0f) - (3.14159265f / 2.0f);
    int sx = cx + static_cast<int>(cosf(s_ang) * 47.0f);
    int sy = cy + static_cast<int>(sinf(s_ang) * 47.0f);
    int stx = cx - static_cast<int>(cosf(s_ang) * 10.0f);
    int sty = cy - static_cast<int>(sinf(s_ang) * 10.0f);
    s_ips_canvas.drawLine(stx, sty, sx, sy, th.accent_cute);
    s_ips_canvas.fillSmoothCircle(cx, cy, 4, th.accent_primary);
    s_ips_canvas.fillCircle(cx, cy, 1, th.bg);

    // Right Complication Stack (x=134..234)
    if (s.show_date) {
        drawIpsBentoCard(134, 8, 100, 34, 9, th.card, th.card_border);
        s_ips_canvas.setFont(&fonts::Font0);
        s_ips_canvas.setTextDatum(TL_DATUM);
        s_ips_canvas.setTextColor(th.accent_primary);
        s_ips_canvas.drawString(qclock.getDayOfWeekCStr(), 143, 14);
        char d_buf[16];
        snprintf(d_buf, sizeof(d_buf), "%02d %s", qclock.getDay(), qclock.getMonthCStr());
        s_ips_canvas.setFont(&fonts::Font2);
        s_ips_canvas.setTextColor(th.text_primary);
        s_ips_canvas.drawString(d_buf, 143, 24);
    }

    if (s.show_battery || s.show_weather_widget) {
        drawIpsBentoCard(134, 47, 100, 34, 9, th.card, th.card_border);
        if (s.show_battery) {
            int pct = battery.readPercentage();
            uint16_t bcol = (pct <= 20) ? th.alert : th.good;
            drawIpsArcSweep(150, 64, 8, 11, 270, (pct * 360) / 100, bcol);
            char b_buf[8];
            snprintf(b_buf, sizeof(b_buf), "%d%%", pct);
            s_ips_canvas.setFont(&fonts::Font0);
            s_ips_canvas.setTextDatum(MC_DATUM);
            s_ips_canvas.setTextColor(bcol);
            s_ips_canvas.drawString(b_buf, 150, 64);
        }
        if (s.show_weather_widget) {
            bool has_t = false;
            float temp = getWatchHomeTemp(has_t);
            char w_buf[12];
            if (has_t) snprintf(w_buf, sizeof(w_buf), "%.0fC", temp);
            else snprintf(w_buf, sizeof(w_buf), "--C");
            s_ips_canvas.setFont(&fonts::Font2);
            s_ips_canvas.setTextDatum(MR_DATUM);
            s_ips_canvas.setTextColor(th.warn);
            s_ips_canvas.drawString(w_buf, 226, 64);
        }
    }

    if (s.show_steps_widget) {
        drawIpsBentoCard(134, 86, 100, 36, 9, th.card, th.card_border);
        uint32_t stp = timekeeping.pedometer.getSteps();
        char s_buf[16];
        snprintf(s_buf, sizeof(s_buf), "%lu STP", (unsigned long)stp);
        s_ips_canvas.setFont(&fonts::Font2);
        s_ips_canvas.setTextDatum(MC_DATUM);
        s_ips_canvas.setTextColor(th.accent_cute);
        s_ips_canvas.drawString(s_buf, 184, 98);
        uint32_t goal = (s.step_goal > 0) ? s.step_goal : 10000;
        int gw = static_cast<int>((stp * 80UL) / goal);
        if (gw > 80) gw = 80;
        s_ips_canvas.fillRoundRect(144, 112, 80, 4, 2, th.dim);
        if (gw > 0) s_ips_canvas.fillRoundRect(144, 112, gw, 4, 2, th.accent_cute);
    }

    s_ips_canvas.setTextDatum(TL_DATUM);
    drawIpsBottomStrip(th);
}

static void drawIpsHomeRetro(const UiThemePalette& th, const SettingsData& s) {
    uint16_t lcd_outer = uiRgb565(12, 22, 18);
    uint16_t lcd_bg    = uiRgb565(22, 38, 30);
    uint16_t lcd_dim   = uiRgb565(34, 62, 48);
    uint16_t lcd_digit = uiRgb565(132, 248, 178);
    uint16_t lcd_amber = uiRgb565(255, 206, 84);

    s_ips_canvas.fillScreen(lcd_outer);
    s_ips_canvas.setTextSize(1);
    drawIpsBentoCard(4, 4, 232, 121, 10, lcd_bg, th.accent_primary);
    s_ips_canvas.drawRoundRect(7, 7, 226, 115, 8, lcd_dim);

    // Corner decorative bezel rivets
    s_ips_canvas.fillCircle(12, 12, 2, lcd_dim);
    s_ips_canvas.fillCircle(228, 12, 2, lcd_dim);
    s_ips_canvas.fillCircle(12, 117, 2, lcd_dim);
    s_ips_canvas.fillCircle(228, 117, 2, lcd_dim);

    // Top DOW Pills
    const char* const DOW_NAMES[] = {"SU", "MO", "TU", "WE", "TH", "FR", "SA"};
    int cur_dow = qclock.getDayOfWeek();
    s_ips_canvas.setFont(&fonts::Font0);
    s_ips_canvas.setTextDatum(MC_DATUM);
    for (int i = 0; i < 7; i++) {
        int bx = 18 + (i * 22);
        if (i == cur_dow) {
            s_ips_canvas.fillSmoothRoundRect(bx - 1, 12, 19, 12, 3, lcd_amber);
            s_ips_canvas.setTextColor(lcd_outer);
        } else {
            s_ips_canvas.drawRoundRect(bx - 1, 12, 19, 12, 3, lcd_dim);
            s_ips_canvas.setTextColor(th.text_secondary);
        }
        s_ips_canvas.drawString(DOW_NAMES[i], bx + 8, 18);
    }

    if (s.hourly_chime_enabled) {
        s_ips_canvas.setTextColor(lcd_digit);
        s_ips_canvas.drawString("CHI", 184, 18);
    }
    bool any_alm = false;
    for (int i = 0; i < 3; i++) {
        if (timekeeping.alarmManager.getAlarm(i).enabled) any_alm = true;
    }
    if (any_alm) {
        s_ips_canvas.setTextColor(th.alert);
        s_ips_canvas.drawString("ALM", 210, 18);
    }

    s_ips_canvas.drawFastHLine(12, 28, 216, lcd_dim);

    // Ghost 7-segment background + Live 7-segment HH:MM
    char hhmm[8];
    bool is_pm = false, is_12h = false;
    formatHomeTimeHhMm(s, hhmm, sizeof(hhmm), is_pm, is_12h);

    s_ips_canvas.setFont(&fonts::Font7);
    s_ips_canvas.setTextDatum(ML_DATUM);
    s_ips_canvas.setTextColor(lcd_dim);
    s_ips_canvas.drawString("88:88", 16, 61);
    s_ips_canvas.setTextColor(lcd_digit);
    s_ips_canvas.drawString(hhmm, 16, 61);

    // Seconds Box
    drawIpsBentoCard(174, 38, 52, 46, 6, lcd_outer, lcd_amber);
    char secStr[4];
    qclock.getSecondsStr(secStr, sizeof(secStr));
    s_ips_canvas.setFont(&fonts::Font4);
    s_ips_canvas.setTextDatum(MC_DATUM);
    s_ips_canvas.setTextColor(lcd_amber);
    s_ips_canvas.drawString(secStr, 200, 56);
    s_ips_canvas.setFont(&fonts::Font0);
    s_ips_canvas.setTextColor(lcd_digit);
    s_ips_canvas.drawString(is_12h ? (is_pm ? "PM" : "AM") : "24H", 200, 75);

    s_ips_canvas.drawFastHLine(12, 92, 216, lcd_dim);

    // Bottom Telemetry Row
    s_ips_canvas.setFont(&fonts::Font2);
    if (s.show_date) {
        char d_buf[16];
        snprintf(d_buf, sizeof(d_buf), "%02d-%02d", qclock.getMonth(), qclock.getDay());
        s_ips_canvas.setTextDatum(ML_DATUM);
        s_ips_canvas.setTextColor(th.accent_secondary);
        s_ips_canvas.drawString(d_buf, 16, 106);
    }
    if (s.show_battery) {
        int pct = battery.readPercentage();
        char b_buf[16];
        snprintf(b_buf, sizeof(b_buf), "BAT %d%%", pct);
        s_ips_canvas.setTextDatum(MC_DATUM);
        s_ips_canvas.setTextColor((pct <= 20) ? th.alert : lcd_amber);
        s_ips_canvas.drawString(b_buf, 114, 106);
    }
    if (s.show_steps_widget) {
        char s_buf[16];
        snprintf(s_buf, sizeof(s_buf), "%lu STP", (unsigned long)timekeeping.pedometer.getSteps());
        s_ips_canvas.setTextDatum(MR_DATUM);
        s_ips_canvas.setTextColor(lcd_digit);
        s_ips_canvas.drawString(s_buf, 224, 106);
    }

    s_ips_canvas.setTextDatum(TL_DATUM);
    drawIpsBottomStrip(th);
}

static void drawIpsHomeMission(const UiThemePalette& th, const SettingsData& s) {
    uint16_t tac_bg    = uiRgb565(4, 10, 14);
    uint16_t tac_card  = uiRgb565(10, 22, 28);
    uint16_t tac_cyan  = uiRgb565(0, 225, 255);
    uint16_t tac_em    = uiRgb565(0, 255, 140);
    uint16_t tac_amber = uiRgb565(255, 188, 0);

    s_ips_canvas.fillScreen(tac_bg);
    s_ips_canvas.setTextSize(1);
    for (int y = 4; y < 126; y += 6) {
        s_ips_canvas.drawFastHLine(0, y, 240, uiRgb565(7, 15, 20));
    }

    // Corner HUD Brackets
    s_ips_canvas.fillRect(4, 4, 14, 2, tac_cyan);
    s_ips_canvas.fillRect(4, 4, 2, 14, tac_cyan);
    s_ips_canvas.fillRect(222, 4, 14, 2, tac_cyan);
    s_ips_canvas.fillRect(234, 4, 2, 14, tac_cyan);
    s_ips_canvas.fillRect(4, 122, 14, 2, tac_cyan);
    s_ips_canvas.fillRect(4, 110, 2, 14, tac_cyan);
    s_ips_canvas.fillRect(222, 122, 14, 2, tac_cyan);
    s_ips_canvas.fillRect(234, 110, 2, 14, tac_cyan);

    // Top Telemetry Bar
    OrientationData o = sensors.getOrientation();
    int hdg = (static_cast<int>(o.yaw) % 360 + 360) % 360;
    int alt = sensors.isBmeOk() ? static_cast<int>(sensors.getEnvData().altitude) : 0;
    char hud_top[36];
    snprintf(hud_top, sizeof(hud_top), "HDG %03dM  ALT %dm", hdg, alt);
    s_ips_canvas.setFont(&fonts::Font2);
    s_ips_canvas.setTextDatum(ML_DATUM);
    s_ips_canvas.setTextColor(tac_cyan);
    s_ips_canvas.drawString(hud_top, 12, 14);

    if (s.show_battery) {
        int pct = battery.readPercentage();
        char b_buf[12];
        snprintf(b_buf, sizeof(b_buf), "%d%%", pct);
        s_ips_canvas.setTextDatum(MR_DATUM);
        s_ips_canvas.setTextColor((pct <= 20) ? th.alert : tac_em);
        s_ips_canvas.drawString(b_buf, 228, 14);
    }

    // Center Time Panel
    drawIpsBentoCard(10, 25, 220, 48, 6, tac_card, th.dim);
    char hhmm[8];
    bool is_pm = false, is_12h = false;
    formatHomeTimeHhMm(s, hhmm, sizeof(hhmm), is_pm, is_12h);
    char secStr[4];
    qclock.getSecondsStr(secStr, sizeof(secStr));
    char full_time[14];
    snprintf(full_time, sizeof(full_time), "%s:%s", hhmm, secStr);

    s_ips_canvas.setFont(&fonts::Font4);
    s_ips_canvas.setTextDatum(MC_DATUM);
    s_ips_canvas.setTextColor(tac_em);
    s_ips_canvas.drawString(full_time, 120, 49);

    // Mini Attitude Roll Indicator
    int roll_bar = static_cast<int>(o.roll * 0.4f);
    if (roll_bar < -12) roll_bar = -12;
    if (roll_bar > 12) roll_bar = 12;
    s_ips_canvas.drawLine(18, 49 - roll_bar, 32, 49 + roll_bar, tac_cyan);
    s_ips_canvas.drawCircle(25, 49, 9, th.dim);

    // Objective Steps Bar
    uint32_t stp = timekeeping.pedometer.getSteps();
    uint32_t goal = (s.step_goal > 0) ? s.step_goal : 10000;
    char stp_buf[32];
    snprintf(stp_buf, sizeof(stp_buf), "OBJ STP %lu / %lu", (unsigned long)stp, (unsigned long)goal);
    s_ips_canvas.setFont(&fonts::Font0);
    s_ips_canvas.setTextDatum(TL_DATUM);
    s_ips_canvas.setTextColor(th.text_secondary);
    s_ips_canvas.drawString(stp_buf, 12, 78);

    s_ips_canvas.drawRoundRect(12, 88, 216, 10, 3, tac_cyan);
    int bar_w = static_cast<int>((stp * 212UL) / goal);
    if (bar_w > 212) bar_w = 212;
    if (bar_w > 0) {
        s_ips_canvas.fillRoundRect(14, 90, bar_w, 6, 2, tac_em);
    }

    // Footer Status + Date
    s_ips_canvas.setFont(&fonts::Font2);
    s_ips_canvas.setTextDatum(ML_DATUM);
    if (timekeeping.stopwatch.isRunning()) {
        s_ips_canvas.setTextColor(tac_amber);
        s_ips_canvas.drawString("OP: SW ACTIVE", 12, 111);
    } else if (timekeeping.timer.isRunning()) {
        char t_buf[24];
        snprintf(t_buf, sizeof(t_buf), "TMR %s", CountdownTimer::formatSec(timekeeping.timer.getRemaining()).c_str());
        s_ips_canvas.setTextColor(tac_amber);
        s_ips_canvas.drawString(t_buf, 12, 111);
    } else {
        s_ips_canvas.setTextColor(tac_cyan);
        s_ips_canvas.drawString("OP: MISSION READY", 12, 111);
    }

    if (s.show_date) {
        char dStr[16];
        qclock.getDateStr(dStr, sizeof(dStr));
        s_ips_canvas.setTextDatum(MR_DATUM);
        s_ips_canvas.setTextColor(th.text_primary);
        s_ips_canvas.drawString(dStr, 228, 111);
    }

    s_ips_canvas.setTextDatum(TL_DATUM);
    drawIpsBottomStrip(th);
}

static void drawIpsHomeMochiBuddy(const UiThemePalette& th, const SettingsData& s) {
    s_ips_canvas.fillScreen(th.bg);
    s_ips_canvas.setTextSize(1);

    uint32_t now_ms = millis();
    float bob = sinf(now_ms * 0.0045f) * 2.5f;
    bool blink = ((now_ms % 3600U) < 140U);

    OrientationData ori = sensors.getOrientation();
    int look_x = static_cast<int>(ori.roll * 0.12f);
    int look_y = static_cast<int>(-ori.pitch * 0.10f);
    if (look_x < -4) look_x = -4;
    if (look_x > 4) look_x = 4;
    if (look_y < -3) look_y = -3;
    if (look_y > 3) look_y = 3;

    int pct = battery.readPercentage();
    int hr = qclock.getHour();
    bool sleepy_time = (pct <= 18 || hr >= 23 || hr < 6);
    bool charging = (M5.Power.isCharging() == m5::Power_Class::is_charging);

    // Left Pod: Mini Cute Mochi Buddy (x=6..106, y=8..122)
    drawIpsBentoCard(6, 8, 100, 114, 16, th.card, th.accent_primary);
    // Cute Cat/Mochi Ears
    int mx = 56;
    int my = 68 + static_cast<int>(bob);
    uint16_t ear_outer = th.accent_primary;
    uint16_t ear_inner = uiRgb565(255, 165, 200);
    s_ips_canvas.fillTriangle(mx - 30, my - 18, mx - 20, my - 38, mx - 8, my - 24, ear_outer);
    s_ips_canvas.fillTriangle(mx - 26, my - 21, mx - 20, my - 33, mx - 12, my - 24, ear_inner);
    s_ips_canvas.fillTriangle(mx + 8, my - 24, mx + 20, my - 38, mx + 30, my - 18, ear_outer);
    s_ips_canvas.fillTriangle(mx + 12, my - 24, mx + 20, my - 33, mx + 26, my - 21, ear_inner);

    // Mochi Head & Visor
    uint16_t body_col = th.text_primary;
    uint16_t visor_col = th.bg;
    s_ips_canvas.fillSmoothRoundRect(mx - 36, my - 26, 72, 54, 20, body_col);
    s_ips_canvas.fillSmoothRoundRect(mx - 30, my - 19, 60, 40, 14, visor_col);

    // Rosy Blush Cheeks
    uint16_t blush = uiRgb565(255, 118, 168);
    s_ips_canvas.fillSmoothCircle(mx - 19, my + 6, 4, blush);
    s_ips_canvas.fillSmoothCircle(mx + 19, my + 6, 4, blush);

    // Expressive Eyes
    uint16_t eye_col = sleepy_time ? th.accent_secondary : th.accent_primary;
    int lx = mx - 13 + look_x;
    int rx = mx + 13 + look_x;
    int ey = my - 4 + look_y;
    if (blink || sleepy_time) {
        s_ips_canvas.fillRoundRect(lx - 6, ey, 12, 3, 1, eye_col);
        s_ips_canvas.fillRoundRect(rx - 6, ey, 12, 3, 1, eye_col);
    } else {
        s_ips_canvas.fillSmoothRoundRect(lx - 5, ey - 7, 10, 14, 4, eye_col);
        s_ips_canvas.fillSmoothRoundRect(rx - 5, ey - 7, 10, 14, 4, eye_col);
        s_ips_canvas.fillCircle(lx - 2, ey - 3, 2, th.text_primary);
        s_ips_canvas.fillCircle(rx - 2, ey - 3, 2, th.text_primary);
    }

    // Cute 'w' Smile
    s_ips_canvas.drawCircle(mx - 3, my + 9, 3, th.accent_cute);
    s_ips_canvas.drawCircle(mx + 3, my + 9, 3, th.accent_cute);
    s_ips_canvas.fillRect(mx - 7, my + 5, 14, 5, visor_col);

    // Floating Mood Badge at Top of Pod
    s_ips_canvas.setFont(&fonts::Font0);
    s_ips_canvas.setTextDatum(MC_DATUM);
    if (charging) {
        s_ips_canvas.setTextColor(th.good);
        s_ips_canvas.drawString("CHG +", mx, 18);
    } else if (sleepy_time) {
        s_ips_canvas.setTextColor(th.accent_secondary);
        s_ips_canvas.drawString("z Z z", mx + 18, 22);
    } else {
        s_ips_canvas.fillCircle(mx + 22, 20, 2, blush);
        s_ips_canvas.fillCircle(mx + 26, 20, 2, blush);
        s_ips_canvas.fillTriangle(mx + 20, 21, mx + 28, 21, mx + 24, 25, blush);
    }

    // Right Column (x=112..234): Time + Bento Pills
    drawIpsBentoCard(112, 8, 122, 54, 12, th.card, th.card_border);
    char hhmm[8];
    bool is_pm = false, is_12h = false;
    formatHomeTimeHhMm(s, hhmm, sizeof(hhmm), is_pm, is_12h);
    char secStr[4];
    qclock.getSecondsStr(secStr, sizeof(secStr));

    s_ips_canvas.setFont(&fonts::Font4);
    s_ips_canvas.setTextDatum(MC_DATUM);
    s_ips_canvas.setTextColor(th.text_primary);
    s_ips_canvas.drawString(hhmm, 158, 28);

    s_ips_canvas.setFont(&fonts::Font2);
    s_ips_canvas.setTextColor(th.accent_primary);
    s_ips_canvas.drawString(secStr, 214, 26);

    if (s.show_date) {
        char dStr[20];
        snprintf(dStr, sizeof(dStr), "%s %02d %s", qclock.getDayOfWeekCStr(), qclock.getDay(), qclock.getMonthCStr());
        s_ips_canvas.setFont(&fonts::Font0);
        s_ips_canvas.setTextColor(th.accent_secondary);
        s_ips_canvas.drawString(dStr, 173, 50);
    }

    if (s.show_weather_widget) {
        drawIpsBentoCard(112, 67, 122, 25, 8, th.card, th.card_border);
        bool has_t = false;
        float temp = getWatchHomeTemp(has_t);
        drawIpsWeatherArt(128, 79, getWatchHomeCond(), th, hr);
        char w_buf[18];
        if (has_t) snprintf(w_buf, sizeof(w_buf), "%.1fC  %s", temp, getWatchHomeCond().substring(0, 5).c_str());
        else snprintf(w_buf, sizeof(w_buf), "--.-C");
        s_ips_canvas.setFont(&fonts::Font2);
        s_ips_canvas.setTextDatum(ML_DATUM);
        s_ips_canvas.setTextColor(th.warn);
        s_ips_canvas.drawString(w_buf, 144, 79);
    }

    if (s.show_battery || s.show_steps_widget) {
        drawIpsBentoCard(112, 97, 122, 25, 8, th.card, th.card_border);
        s_ips_canvas.setFont(&fonts::Font0);
        if (s.show_battery) {
            char b_buf[10];
            snprintf(b_buf, sizeof(b_buf), "BAT %d%%", pct);
            s_ips_canvas.setTextDatum(ML_DATUM);
            s_ips_canvas.setTextColor((pct <= 20) ? th.alert : th.good);
            s_ips_canvas.drawString(b_buf, 120, 109);
        }
        if (s.show_steps_widget) {
            char s_buf[14];
            snprintf(s_buf, sizeof(s_buf), "%lu STP", (unsigned long)timekeeping.pedometer.getSteps());
            s_ips_canvas.setTextDatum(MR_DATUM);
            s_ips_canvas.setTextColor(th.accent_cute);
            s_ips_canvas.drawString(s_buf, 226, 109);
        }
    }

    s_ips_canvas.setTextDatum(TL_DATUM);
    drawIpsBottomStrip(th);
}

static void drawIpsHomeKawaiiPill(const UiThemePalette& th, const SettingsData& s) {
    s_ips_canvas.fillScreen(th.bg);
    s_ips_canvas.setTextSize(1);

    // Tile 1: Main Time & Date Bento (Top-Left)
    drawIpsBentoCard(6, 6, 154, 76, 14, th.card, th.accent_primary);
    char hhmm[8];
    bool is_pm = false, is_12h = false;
    formatHomeTimeHhMm(s, hhmm, sizeof(hhmm), is_pm, is_12h);
    char secStr[4];
    qclock.getSecondsStr(secStr, sizeof(secStr));

    s_ips_canvas.setFont(&fonts::Font6);
    s_ips_canvas.setTextDatum(MC_DATUM);
    s_ips_canvas.setTextColor(th.text_primary);
    s_ips_canvas.drawString(hhmm, 83, 35);

    // Date + Seconds Sub-Pill
    s_ips_canvas.fillSmoothRoundRect(14, 60, 96, 16, 7, th.bg_alt);
    s_ips_canvas.setFont(&fonts::Font0);
    if (s.show_date) {
        char dStr[20];
        snprintf(dStr, sizeof(dStr), "%s %02d %s", qclock.getDayOfWeekCStr(), qclock.getDay(), qclock.getMonthCStr());
        s_ips_canvas.setTextColor(th.accent_secondary);
        s_ips_canvas.drawString(dStr, 62, 68);
    }
    s_ips_canvas.fillSmoothRoundRect(114, 60, 38, 16, 7, th.accent_cute);
    s_ips_canvas.setTextColor(th.bg);
    if (is_12h) {
        char spm[8];
        snprintf(spm, sizeof(spm), "%s%s", secStr, is_pm ? "P" : "A");
        s_ips_canvas.drawString(spm, 133, 68);
    } else {
        s_ips_canvas.drawString(secStr, 133, 68);
    }

    // Tile 2: Weather Illustration Bento (Top-Right)
    drawIpsBentoCard(165, 6, 69, 76, 14, th.card, th.card_border);
    drawIpsWeatherArt(199, 32, getWatchHomeCond(), th, qclock.getHour());
    bool has_t = false;
    float temp = getWatchHomeTemp(has_t);
    char w_buf[12];
    if (has_t) snprintf(w_buf, sizeof(w_buf), "%.0fC", temp);
    else snprintf(w_buf, sizeof(w_buf), "--C");
    s_ips_canvas.setFont(&fonts::Font4);
    s_ips_canvas.setTextDatum(MC_DATUM);
    s_ips_canvas.setTextColor(th.warn);
    s_ips_canvas.drawString(w_buf, 199, 64);

    // Tile 3: Radial Battery Bento (Bottom-Left)
    drawIpsBentoCard(6, 87, 108, 37, 12, th.card, th.card_border);
    int pct = battery.readPercentage();
    bool chg = (M5.Power.isCharging() == m5::Power_Class::is_charging);
    uint16_t bcol = chg ? th.good : ((pct <= 20) ? th.alert : th.good);
    s_ips_canvas.fillArc(25, 105, 9, 13, 0, 360, th.dim);
    drawIpsArcSweep(25, 105, 9, 13, 270, (pct * 360) / 100, bcol);
    s_ips_canvas.setFont(&fonts::Font2);
    s_ips_canvas.setTextDatum(ML_DATUM);
    s_ips_canvas.setTextColor(bcol);
    char b_buf[12];
    snprintf(b_buf, sizeof(b_buf), "%d%%", pct);
    s_ips_canvas.drawString(b_buf, 44, 100);
    s_ips_canvas.setFont(&fonts::Font0);
    s_ips_canvas.setTextColor(th.text_secondary);
    s_ips_canvas.drawString(chg ? "CHARGING" : "POWER", 44, 114);

    // Tile 4: Steps Progress Bento (Bottom-Right)
    drawIpsBentoCard(119, 87, 115, 37, 12, th.card, th.card_border);
    uint32_t stp = timekeeping.pedometer.getSteps();
    uint32_t goal = (s.step_goal > 0) ? s.step_goal : 10000;
    char s_buf[16];
    snprintf(s_buf, sizeof(s_buf), "%lu STP", (unsigned long)stp);
    s_ips_canvas.setFont(&fonts::Font2);
    s_ips_canvas.setTextDatum(MC_DATUM);
    s_ips_canvas.setTextColor(th.accent_primary);
    s_ips_canvas.drawString(s_buf, 176, 100);
    int gw = static_cast<int>((stp * 92UL) / goal);
    if (gw > 92) gw = 92;
    s_ips_canvas.fillRoundRect(130, 113, 92, 5, 2, th.dim);
    if (gw > 0) s_ips_canvas.fillRoundRect(130, 113, gw, 5, 2, th.accent_cute);

    s_ips_canvas.setTextDatum(TL_DATUM);
    drawIpsBottomStrip(th);
}
#endif // QWATCH_M5STICKS3

void DisplayManager::drawHomeDigital() {
    SettingsData& s = settingsManager.get();

    // Top status line if enabled
    if (s.show_status_icons) {
        oled.setFont(u8g2_font_4x6_tr);
        if (s.show_date) {
            char dStr[24];
            snprintf(dStr, sizeof(dStr), "%s %d %s", qclock.getDayOfWeekCStr(), qclock.getDay(), qclock.getMonthCStr());
            oled.drawStr(2, 6, dStr);
        }

        int rx = 126;
        if (s.show_battery) {
            int pct = battery.readPercentage();
            char bStr[8];
            snprintf(bStr, sizeof(bStr), "%d%%", pct);
            int bw = oled.getStrWidth(bStr);
            rx -= bw;
            oled.drawStr(rx, 6, bStr);
            rx -= 4;
        }
        if (s.hourly_chime_enabled) {
            rx -= 6;
            oled.drawStr(rx, 6, "C");
        }
        bool any_alm = false;
        for (int i = 0; i < 3; i++) {
            if (timekeeping.alarmManager.getAlarm(i).enabled) any_alm = true;
        }
        if (any_alm) {
            rx -= 6;
            oled.drawStr(rx, 6, "A");
        }
        if (WiFi.status() == WL_CONNECTED) {
            rx -= 6;
            oled.drawStr(rx, 6, "W");
        }
        oled.drawLine(0, 8, 128, 8);
    }

    // Main Time
    oled.setFont(u8g2_font_logisoso24_tn);
    char timeStr[12];
    qclock.getTimeStr(timeStr, sizeof(timeStr));
    int w_time = oled.getStrWidth(timeStr);
    int time_y = s.show_status_icons ? 40 : 36;
    oled.drawStr((128 - w_time) / 2, time_y, timeStr);

    // Seconds display
    oled.setFont(u8g2_font_5x7_tr);
    char secStr[4];
    qclock.getSecondsStr(secStr, sizeof(secStr));
    oled.drawStr(108, time_y - 2, secStr);

    // Bottom Widgets
    int bot_y = 58;
    oled.setFont(u8g2_font_4x6_tr);

    if (s.show_weather_widget) {
        char w_buf[20];
        if (sensors.isBmeOk()) {
            snprintf(w_buf, sizeof(w_buf), "%.1fC", sensors.getEnvData().temperature);
        } else if (weather.getData().valid) {
            snprintf(w_buf, sizeof(w_buf), "%.1fC", weather.getData().temperature);
        } else {
            snprintf(w_buf, sizeof(w_buf), "--.- C");
        }
        oled.drawStr(4, bot_y, w_buf);
    }

    if (s.show_steps_widget) {
        char s_buf[20];
        snprintf(s_buf, sizeof(s_buf), "%lu stp", (unsigned long)timekeeping.pedometer.getSteps());
        int sw = oled.getStrWidth(s_buf);
        oled.drawStr(124 - sw, bot_y, s_buf);
    }

    if (!s.show_status_icons && s.show_date) {
        char dStr[16];
        qclock.getDateStr(dStr, sizeof(dStr));
        int dw = oled.getStrWidth(dStr);
        oled.drawStr((128 - dw) / 2, 50, dStr);
    }

#if QWATCH_M5STICKS3
    if (isIpsColorMode()) {
        drawIpsHomeDigital(getUiTheme(s.ips_palette_idx), s);
        setIpsFullFrameReady(true);
    }
#endif
}

void DisplayManager::drawHomeAnalog() {
    SettingsData& s = settingsManager.get();
    int cx = 64;
    int cy = 32;

    // 12 hour ticks
    for (int i = 0; i < 12; i++) {
        float angle = i * 30.0f * (3.14159265f / 180.0f) - (3.14159265f / 2.0f);
        float r_outer = 29.0f;
        float r_inner = (i % 3 == 0) ? 23.0f : 26.0f;
        int x1 = cx + (int)(cosf(angle) * r_outer);
        int y1 = cy + (int)(sinf(angle) * r_outer);
        int x2 = cx + (int)(cosf(angle) * r_inner);
        int y2 = cy + (int)(sinf(angle) * r_inner);
        oled.drawLine(x1, y1, x2, y2);
    }

    // Hour Hand
    float h_val = (qclock.getHour() % 12) + (qclock.getMinute() / 60.0f);
    float h_angle = h_val * 30.0f * (3.14159265f / 180.0f) - (3.14159265f / 2.0f);
    int hx = cx + (int)(cosf(h_angle) * 16.0f);
    int hy = cy + (int)(sinf(h_angle) * 16.0f);
    oled.drawLine(cx, cy, hx, hy);
    oled.drawLine(cx + 1, cy, hx + 1, hy);
    oled.drawLine(cx, cy + 1, hx, hy + 1);

    // Minute Hand
    float m_val = qclock.getMinute() + (qclock.getSecond() / 60.0f);
    float m_angle = m_val * 6.0f * (3.14159265f / 180.0f) - (3.14159265f / 2.0f);
    int mx = cx + (int)(cosf(m_angle) * 23.0f);
    int my = cy + (int)(sinf(m_angle) * 23.0f);
    oled.drawLine(cx, cy, mx, my);

    // Second Hand
    float s_angle = qclock.getSecond() * 6.0f * (3.14159265f / 180.0f) - (3.14159265f / 2.0f);
    int sx = cx + (int)(cosf(s_angle) * 26.0f);
    int sy = cy + (int)(sinf(s_angle) * 26.0f);
    oled.drawLine(cx, cy, sx, sy);

    // Center hub
    oled.drawDisc(cx, cy, 2);

    // Flank widgets
    oled.setFont(u8g2_font_4x6_tr);
    if (s.show_battery) {
        char b_buf[8];
        snprintf(b_buf, sizeof(b_buf), "%d%%", battery.readPercentage());
        oled.drawStr(2, 10, b_buf);
    }
    if (s.show_weather_widget) {
        char w_buf[10];
        float temp = sensors.isBmeOk() ? sensors.getEnvData().temperature : weather.getData().temperature;
        snprintf(w_buf, sizeof(w_buf), "%.0fC", temp);
        oled.drawStr(108, 10, w_buf);
    }
    if (s.show_date) {
        oled.drawFrame(1, 26, 26, 12);
        char d_buf[8];
        snprintf(d_buf, sizeof(d_buf), "%d", qclock.getDay());
        int dw = oled.getStrWidth(d_buf);
        oled.drawStr(1 + (26 - dw) / 2, 35, d_buf);
    }
    if (s.show_steps_widget) {
        uint32_t stp = timekeeping.pedometer.getSteps();
        char s_buf[10];
        if (stp >= 1000) {
            snprintf(s_buf, sizeof(s_buf), "%.1fk", stp / 1000.0f);
        } else {
            snprintf(s_buf, sizeof(s_buf), "%lu", (unsigned long)stp);
        }
        int sw = oled.getStrWidth(s_buf);
        oled.drawStr(127 - sw, 35, s_buf);
    }

#if QWATCH_M5STICKS3
    if (isIpsColorMode()) {
        drawIpsHomeAnalog(getUiTheme(s.ips_palette_idx), s);
        setIpsFullFrameReady(true);
    }
#endif
}

void DisplayManager::drawHomeRetro() {
    SettingsData& s = settingsManager.get();

    // Double frame
    oled.drawFrame(0, 0, 128, 64);
    oled.drawFrame(2, 2, 124, 60);

    // Top DOW pills: SU MO TU WE TH FR SA
    const char* const DOW_NAMES[] = {"SU", "MO", "TU", "WE", "TH", "FR", "SA"};
    int cur_dow = qclock.getDayOfWeek();
    for (int i = 0; i < 7; i++) {
        int bx = 6 + (i * 12);
        if (i == cur_dow) {
            oled.drawBox(bx - 1, 4, 11, 8);
            oled.setDrawColor(0);
            oled.setFont(u8g2_font_4x6_tr);
            oled.drawStr(bx, 10, DOW_NAMES[i]);
            oled.setDrawColor(1);
        } else {
            oled.setFont(u8g2_font_4x6_tr);
            oled.drawStr(bx, 10, DOW_NAMES[i]);
        }
    }

    // Top status tags
    oled.setFont(u8g2_font_4x6_tr);
    if (s.hourly_chime_enabled) oled.drawStr(92, 10, "CHI");
    bool any_alm = false;
    for (int i = 0; i < 3; i++) {
        if (timekeeping.alarmManager.getAlarm(i).enabled) any_alm = true;
    }
    if (any_alm) oled.drawStr(108, 10, "ALM");

    oled.drawLine(4, 13, 124, 13);

    // Large Retro LCD Time
    oled.setFont(u8g2_font_logisoso24_tn);
    char timeStr[12];
    qclock.getTimeStr(timeStr, sizeof(timeStr));
    oled.drawStr(10, 40, timeStr);

    // Seconds box
    oled.drawFrame(98, 20, 24, 14);
    oled.setFont(u8g2_font_6x10_tr);
    char secStr[4];
    qclock.getSecondsStr(secStr, sizeof(secStr));
    oled.drawStr(104, 31, secStr);

    oled.drawLine(4, 45, 124, 45);

    // Bottom telemetry
    oled.setFont(u8g2_font_4x6_tr);
    if (s.show_date) {
        char d_buf[16];
        snprintf(d_buf, sizeof(d_buf), "%d-%02d", qclock.getMonth(), qclock.getDay());
        oled.drawStr(6, 55, d_buf);
    }
    if (s.show_battery) {
        char b_buf[16];
        snprintf(b_buf, sizeof(b_buf), "BAT %d%%", battery.readPercentage());
        oled.drawStr(48, 55, b_buf);
    }
    if (s.show_steps_widget) {
        char s_buf[16];
        snprintf(s_buf, sizeof(s_buf), "%lu STP", (unsigned long)timekeeping.pedometer.getSteps());
        int sw = oled.getStrWidth(s_buf);
        oled.drawStr(122 - sw, 55, s_buf);
    }

#if QWATCH_M5STICKS3
    if (isIpsColorMode()) {
        drawIpsHomeRetro(getUiTheme(s.ips_palette_idx), s);
        setIpsFullFrameReady(true);
    }
#endif
}

void DisplayManager::drawHomeMission() {
    SettingsData& s = settingsManager.get();

    // Top Mission Bar
    OrientationData o = sensors.getOrientation();
    float heading = o.yaw;
    int alt = sensors.isBmeOk() ? (int)sensors.getEnvData().altitude : 0;
    char hud_top[32];
    snprintf(hud_top, sizeof(hud_top), "HDG %03dM  ALT %dm", (int)heading, alt);
    oled.setFont(u8g2_font_4x6_tr);
    oled.drawStr(4, 7, hud_top);

    if (s.show_battery) {
        char b_buf[12];
        snprintf(b_buf, sizeof(b_buf), "%d%%", battery.readPercentage());
        int bw = oled.getStrWidth(b_buf);
        oled.drawStr(124 - bw, 7, b_buf);
    }
    oled.drawLine(0, 9, 128, 9);

    // Center Military Time
    oled.setFont(u8g2_font_logisoso16_tr);
    char mil_time[16];
    snprintf(mil_time, sizeof(mil_time), "%02d:%02d:%02d", qclock.getHour(), qclock.getMinute(), qclock.getSecond());
    int tw = oled.getStrWidth(mil_time);
    oled.drawStr((128 - tw) / 2, 29, mil_time);

    // Tactical Steps / Objective Bar
    uint32_t stp = timekeeping.pedometer.getSteps();
    uint32_t goal = s.step_goal;
    char stp_buf[32];
    snprintf(stp_buf, sizeof(stp_buf), "STP %lu/%lu", (unsigned long)stp, (unsigned long)goal);
    oled.setFont(u8g2_font_4x6_tr);
    oled.drawStr(4, 40, stp_buf);

    oled.drawFrame(4, 43, 120, 5);
    int bar_w = min(118, (int)((stp * 118) / (goal > 0 ? goal : 10000)));
    if (bar_w > 0) oled.drawBox(5, 44, bar_w, 3);

    // Tactical Status Footer
    oled.drawLine(0, 51, 128, 51);
    oled.setFont(u8g2_font_4x6_tr);
    if (timekeeping.stopwatch.isRunning()) {
        oled.drawStr(4, 60, "OP: SW RUNNING");
    } else if (timekeeping.timer.isRunning()) {
        char t_buf[24];
        snprintf(t_buf, sizeof(t_buf), "OP: TMR %s", CountdownTimer::formatSec(timekeeping.timer.getRemaining()).c_str());
        oled.drawStr(4, 60, t_buf);
    } else {
        oled.drawStr(4, 60, "OP: MISSION READY");
    }

    if (s.show_date) {
        char dStr[16];
        qclock.getDateStr(dStr, sizeof(dStr));
        int dw = oled.getStrWidth(dStr);
        oled.drawStr(124 - dw, 60, dStr);
    }

#if QWATCH_M5STICKS3
    if (isIpsColorMode()) {
        drawIpsHomeMission(getUiTheme(s.ips_palette_idx), s);
        setIpsFullFrameReady(true);
    }
#endif
}

void DisplayManager::drawHomeMochiBuddy() {
    SettingsData& s = settingsManager.get();

    // 1-bit shadow / classic OLED fallback (keeps Q-Link mirroring intact)
    oled.drawRFrame(2, 6, 48, 52, 6);
    oled.drawBox(12, 22, 6, 10);
    oled.drawBox(34, 22, 6, 10);
    oled.drawLine(20, 40, 26, 44);
    oled.drawLine(26, 44, 32, 40);

    oled.setFont(u8g2_font_logisoso16_tr);
    char hhmm[8];
    bool is_pm = false, is_12h = false;
    formatHomeTimeHhMm(s, hhmm, sizeof(hhmm), is_pm, is_12h);
    oled.drawStr(56, 28, hhmm);

    oled.setFont(u8g2_font_4x6_tr);
    if (s.show_date) {
        char dStr[20];
        snprintf(dStr, sizeof(dStr), "%s %02d %s", qclock.getDayOfWeekCStr(), qclock.getDay(), qclock.getMonthCStr());
        oled.drawStr(56, 40, dStr);
    }
    if (s.show_battery) {
        char bStr[12];
        snprintf(bStr, sizeof(bStr), "BAT %d%%", battery.readPercentage());
        oled.drawStr(56, 52, bStr);
    }

#if QWATCH_M5STICKS3
    if (isIpsColorMode()) {
        drawIpsHomeMochiBuddy(getUiTheme(s.ips_palette_idx), s);
        setIpsFullFrameReady(true);
    }
#endif
}

void DisplayManager::drawHomeKawaiiPill() {
    SettingsData& s = settingsManager.get();

    // 1-bit shadow / classic OLED fallback
    oled.drawRFrame(2, 2, 82, 38, 5);
    oled.drawRFrame(86, 2, 40, 38, 5);
    oled.drawRFrame(2, 42, 60, 20, 4);
    oled.drawRFrame(64, 42, 62, 20, 4);

    oled.setFont(u8g2_font_logisoso16_tr);
    char hhmm[8];
    bool is_pm = false, is_12h = false;
    formatHomeTimeHhMm(s, hhmm, sizeof(hhmm), is_pm, is_12h);
    oled.drawStr(10, 25, hhmm);

    oled.setFont(u8g2_font_4x6_tr);
    if (s.show_date) {
        char dStr[16];
        qclock.getDateStr(dStr, sizeof(dStr));
        oled.drawStr(10, 36, dStr);
    }
    if (s.show_battery) {
        char bStr[12];
        snprintf(bStr, sizeof(bStr), "%d%%", battery.readPercentage());
        oled.drawStr(16, 55, bStr);
    }
    if (s.show_steps_widget) {
        char sStr[16];
        snprintf(sStr, sizeof(sStr), "%lu", (unsigned long)timekeeping.pedometer.getSteps());
        oled.drawStr(74, 55, sStr);
    }

#if QWATCH_M5STICKS3
    if (isIpsColorMode()) {
        drawIpsHomeKawaiiPill(getUiTheme(s.ips_palette_idx), s);
        setIpsFullFrameReady(true);
    }
#endif
}

void DisplayManager::drawAppClock() {
    switch (ui.getClockSubmenu()) {
        case ClockSubmenu::MAIN:         drawClockMenu(); break;
        case ClockSubmenu::FACE_SELECT:  drawClockFaceSelect(); break;
        case ClockSubmenu::FACE_WIDGETS: drawClockFaceWidgets(); break;
        case ClockSubmenu::STOPWATCH:    drawClockStopwatch(); break;
        case ClockSubmenu::TIMER:        drawClockTimer(); break;
        case ClockSubmenu::ALARMS:       drawClockAlarms(); break;
        case ClockSubmenu::ALARM_EDIT:   drawClockAlarmEdit(); break;
        case ClockSubmenu::WORLD_CLOCK:  drawClockWorldClock(); break;
        case ClockSubmenu::PEDOMETER:    drawClockPedometer(); break;
    }
}

void DisplayManager::drawClockMenu() {
    SettingsData& s = settingsManager.get();
    const char* vals[UICore::CLOCK_MENU_ITEM_COUNT];
    int wf = s.watch_face_style;
    if (wf < 0 || wf >= UICore::WATCH_FACE_COUNT) wf = 0;
    vals[0] = ui.watch_face_items[wf];
    vals[1] = ">";
    vals[2] = timekeeping.stopwatch.isRunning() ? "RUN" : (timekeeping.stopwatch.isPaused() ? "PAUS" : "");
    vals[3] = timekeeping.timer.isRunning() ? "RUN" : (timekeeping.timer.isExpired() ? "DONE" : "");
    int alm_active = 0;
    for (int i = 0; i < 3; i++) {
        if (timekeeping.alarmManager.getAlarm(i).enabled) alm_active++;
    }
    char buf_alm[8];
    snprintf(buf_alm, sizeof(buf_alm), "%d/3", alm_active);
    vals[4] = buf_alm;
    vals[5] = s.hourly_chime_enabled ? "ON" : "OFF";
    vals[6] = timekeeping.getWorldCityNameCStr(s.world_clock_tz_idx);
    char buf_stp[16];
    snprintf(buf_stp, sizeof(buf_stp), "%lu", (unsigned long)timekeeping.pedometer.getSteps());
    vals[7] = buf_stp;

    drawStandardMenu("CLOCK SUITE", ui.clock_menu_items, UICore::CLOCK_MENU_ITEM_COUNT, ui.getClockSelection(), ui.getClockScrollOffset(), vals);
}

void DisplayManager::drawClockFaceSelect() {
    SettingsData& s = settingsManager.get();
    const char* vals[UICore::WATCH_FACE_COUNT];
    for (int i = 0; i < UICore::WATCH_FACE_COUNT; i++) {
        vals[i] = (s.watch_face_style == i) ? "[*]" : "[ ]";
    }
    drawStandardMenu("WATCH FACE", ui.watch_face_items, UICore::WATCH_FACE_COUNT, ui.getClockSelection(), ui.getClockScrollOffset(), vals);
}

void DisplayManager::drawClockFaceWidgets() {
    SettingsData& s = settingsManager.get();
    const char* vals[UICore::WIDGETS_ITEM_COUNT] = {
        s.show_date ? "ON" : "OFF",
        s.show_battery ? "ON" : "OFF",
        s.show_weather_widget ? "ON" : "OFF",
        s.show_steps_widget ? "ON" : "OFF",
        s.show_status_icons ? "ON" : "OFF"
    };
    drawStandardMenu("FACE WIDGETS", ui.widgets_items, UICore::WIDGETS_ITEM_COUNT, ui.getWidgetsSelection(), ui.getWidgetsScrollOffset(), vals);
}

void DisplayManager::drawClockStopwatch() {
    oled.setFont(u8g2_font_5x7_tr);
    oled.drawStr(2, 7, "STOPWATCH");
    if (timekeeping.stopwatch.isRunning()) {
        oled.drawStr(100, 7, "RUN");
    } else if (timekeeping.stopwatch.isPaused()) {
        oled.drawStr(95, 7, "PAUSE");
    } else {
        oled.drawStr(95, 7, "READY");
    }
    oled.drawLine(0, 9, 128, 9);

    oled.setFont(u8g2_font_logisoso16_tr);
    String timeStr = Stopwatch::formatMs(timekeeping.stopwatch.getElapsedMs());
    int w = oled.getStrWidth(timeStr.c_str());
    oled.drawStr((128 - w) / 2, 29, timeStr.c_str());

    oled.setFont(u8g2_font_4x6_tr);
    int lap_count = timekeeping.stopwatch.getLapCount();
    if (lap_count > 0) {
        StopwatchLap last = timekeeping.stopwatch.getLap(lap_count - 1);
        char lap_buf[36];
        snprintf(lap_buf, sizeof(lap_buf), "LAP %d: %s (TOT %s)", lap_count, Stopwatch::formatMs(last.lap_ms).c_str(), Stopwatch::formatMs(last.total_ms).c_str());
        oled.drawStr(4, 42, lap_buf);
    } else {
        oled.drawStr(4, 42, "LAPS: NONE RECORDED");
    }

    oled.drawLine(0, 52, 128, 52);
    oled.setFont(u8g2_font_4x6_tr);
    if (timekeeping.stopwatch.isRunning()) {
        oled.drawStr(2, 60, "[OK] LAP   [UP/DN] PAUSE");
    } else if (timekeeping.stopwatch.isPaused()) {
        oled.drawStr(2, 60, "[UP/OK] RESUME  [DN] RESET");
    } else {
        oled.drawStr(2, 60, "[OK] START  [BACK] EXIT");
    }
}

void DisplayManager::drawClockTimer() {
    oled.setFont(u8g2_font_5x7_tr);
    oled.drawStr(2, 7, "COUNTDOWN TIMER");
    oled.drawLine(0, 9, 128, 9);

    if (timekeeping.timer.isExpired()) {
        oled.setFont(u8g2_font_6x10_tr);
        oled.drawStr(14, 25, "*** TIME UP! ***");
        oled.drawStr(10, 42, "PRESS ANY KEY TO STOP");
        oled.drawLine(0, 52, 128, 52);
        oled.setFont(u8g2_font_4x6_tr);
        oled.drawStr(2, 60, "[ANY KEY] DISMISS ALERT");
        return;
    }

    oled.setFont(u8g2_font_logisoso16_tr);
    String remStr = CountdownTimer::formatSec(timekeeping.timer.getRemaining());
    int w = oled.getStrWidth(remStr.c_str());
    oled.drawStr((128 - w) / 2, 29, remStr.c_str());

    oled.setFont(u8g2_font_4x6_tr);
    if (!timekeeping.timer.isRunning() && !timekeeping.timer.isPaused()) {
        const char* const PRESET_NAMES[] = {"1 MIN", "3 MIN", "5 MIN", "10 MIN", "15 MIN", "30 MIN", "60 MIN"};
        char pbuf[32];
        snprintf(pbuf, sizeof(pbuf), "PRESET: < %s >", PRESET_NAMES[ui.getTimerPresetIdx()]);
        oled.drawStr(4, 42, pbuf);
    } else if (timekeeping.timer.isRunning()) {
        oled.drawStr(4, 42, "STATUS: COUNTING DOWN...");
    } else {
        oled.drawStr(4, 42, "STATUS: PAUSED");
    }

    oled.drawLine(0, 52, 128, 52);
    oled.setFont(u8g2_font_4x6_tr);
    if (timekeeping.timer.isRunning()) {
        oled.drawStr(2, 60, "[OK] PAUSE   [DN] RESET");
    } else if (timekeeping.timer.isPaused()) {
        oled.drawStr(2, 60, "[OK] RESUME  [DN] RESET");
    } else {
        oled.drawStr(2, 60, "[UP/DN] PRESET   [OK] START");
    }
}

void DisplayManager::drawClockAlarms() {
    oled.setFont(u8g2_font_5x7_tr);
    oled.drawStr(2, 7, "DAILY ALARMS");
    oled.drawLine(0, 9, 128, 9);

    if (timekeeping.alarmManager.isRinging()) {
        oled.setFont(u8g2_font_6x10_tr);
        oled.drawBox(0, 12, 128, 38);
        oled.setDrawColor(0);
        oled.drawStr(8, 26, "** ALARM RINGING! **");
        oled.drawStr(12, 42, "[OK] SNOOZE 5 MIN");
        oled.setDrawColor(1);
        oled.setFont(u8g2_font_4x6_tr);
        oled.drawStr(2, 60, "[CANCEL] DISMISS ALARM");
        return;
    }

    int sel = ui.getAlarmEditIdx();
    oled.setFont(u8g2_font_6x10_tr);
    int y = 22;
    for (int i = 0; i < 3; i++) {
        const AlarmEntry& a = timekeeping.alarmManager.getAlarm(i);
        char buf[28];
        snprintf(buf, sizeof(buf), "ALM %d:  %02d:%02d   [%s]", i + 1, a.hour, a.minute, a.enabled ? "ON" : "OFF");
        if (i == sel) {
            oled.drawBox(2, y - 8, 124, 11);
            oled.setDrawColor(0);
            oled.drawStr(4, y, buf);
            oled.setDrawColor(1);
        } else {
            oled.drawStr(4, y, buf);
        }
        y += 12;
    }

    oled.drawLine(0, 52, 128, 52);
    oled.setFont(u8g2_font_4x6_tr);
    oled.drawStr(2, 60, "[OK] TOGGLE  [UP/DN] NAV  HOLD[OK] EDIT");
}

void DisplayManager::drawClockAlarmEdit() {
    int idx = ui.getAlarmEditIdx();
    const AlarmEntry& a = timekeeping.alarmManager.getAlarm(idx);
    int field = ui.getAlarmEditField(); // 0: hour, 1: minute

    oled.setFont(u8g2_font_5x7_tr);
    char title[24];
    snprintf(title, sizeof(title), "EDIT ALARM %d", idx + 1);
    oled.drawStr(2, 7, title);
    oled.drawLine(0, 9, 128, 9);

    oled.setFont(u8g2_font_logisoso24_tn);
    char h_str[6], m_str[6];
    snprintf(h_str, sizeof(h_str), "%02d", a.hour);
    snprintf(m_str, sizeof(m_str), "%02d", a.minute);

    int colon_x = 61;
    oled.drawStr(colon_x, 38, ":");

    int h_w = oled.getStrWidth(h_str);
    int h_x = colon_x - h_w - 4;
    oled.drawStr(h_x, 38, h_str);

    int m_x = colon_x + 10;
    oled.drawStr(m_x, 38, m_str);

    if (field == 0) {
        oled.drawFrame(h_x - 2, 16, h_w + 4, 25);
    } else {
        int m_w = oled.getStrWidth(m_str);
        oled.drawFrame(m_x - 2, 16, m_w + 4, 25);
    }

    oled.setFont(u8g2_font_4x6_tr);
    oled.drawStr(16, 48, field == 0 ? "ADJUSTING: HOUR" : "ADJUSTING: MINUTE");

    oled.drawLine(0, 52, 128, 52);
    oled.drawStr(2, 60, "[UP/DN] SET   [OK] NEXT/SAVE");
}

void DisplayManager::drawClockWorldClock() {
    int tz_idx = settingsManager.get().world_clock_tz_idx;

    oled.setFont(u8g2_font_5x7_tr);
    oled.drawStr(2, 7, "WORLD CLOCK");
    oled.drawLine(0, 9, 128, 9);

    oled.setFont(u8g2_font_6x10_tr);
    String city = timekeeping.getWorldCityName(tz_idx);
    String offset = timekeeping.getWorldDateOffsetStr(tz_idx);
    oled.drawStr(4, 20, city.c_str());
    oled.setFont(u8g2_font_4x6_tr);
    oled.drawStr(80, 20, offset.c_str());

    oled.setFont(u8g2_font_logisoso16_tr);
    String timeStr = timekeeping.getWorldTimeStr(tz_idx);
    int w = oled.getStrWidth(timeStr.c_str());
    oled.drawStr((128 - w) / 2, 39, timeStr.c_str());

    oled.setFont(u8g2_font_4x6_tr);
    String locTime = "LOCAL: " + qclock.getTimeStr();
    oled.drawStr(4, 49, locTime.c_str());

    oled.drawLine(0, 52, 128, 52);
    oled.drawStr(2, 60, "[UP/DN] PREV/NEXT CITY");
}

void DisplayManager::drawClockPedometer() {
    oled.setFont(u8g2_font_5x7_tr);
    oled.drawStr(2, 7, "PEDOMETER / STEPS");
    oled.drawLine(0, 9, 128, 9);

    uint32_t steps = timekeeping.pedometer.getSteps();
    uint32_t goal = settingsManager.get().step_goal;

    oled.setFont(u8g2_font_6x10_tr);
    char buf[32];
    snprintf(buf, sizeof(buf), "STEPS: %lu", (unsigned long)steps);
    oled.drawStr(4, 20, buf);

    oled.drawFrame(4, 24, 120, 6);
    int bar_w = min(118, (int)((steps * 118) / (goal > 0 ? goal : 10000)));
    if (bar_w > 0) oled.drawBox(5, 25, bar_w, 4);

    oled.setFont(u8g2_font_4x6_tr);
    float dist = timekeeping.pedometer.getDistanceKm();
    uint32_t cal = timekeeping.pedometer.getCaloriesKcal();
    int pct = goal > 0 ? (int)((steps * 100) / goal) : 0;
    snprintf(buf, sizeof(buf), "DIST: %.2f km  CAL: %lu kcal", dist, (unsigned long)cal);
    oled.drawStr(4, 38, buf);

    snprintf(buf, sizeof(buf), "GOAL: %lu (%d%%)", (unsigned long)goal, pct);
    oled.drawStr(4, 47, buf);

    oled.drawLine(0, 52, 128, 52);
    oled.drawStr(2, 60, "[UP/DN] GOAL  [OK] RESET STEPS");
}

void DisplayManager::drawAppWeather() {
    drawTopStatusBar();
    const WeatherData& wd = weather.getData();
    AppConfig& cfg = configManager.get();

    if (weather.isUpdateInProgress()) {
        oled.setFont(u8g2_font_6x10_tr);
        oled.drawStr(18, 28, "FETCHING OWM...");
        oled.setFont(u8g2_font_4x6_tr);
        oled.drawStr(10, 42, "CONNECTING TO OPENWEATHER");
        int dots = (millis() / 300) % 4;
        String dotStr = "PLEASE WAIT";
        for (int i = 0; i < dots; i++) dotStr += ".";
        oled.drawStr(10, 54, dotStr.c_str());

#if QWATCH_M5STICKS3
        if (isIpsColorMode()) {
            const UiThemePalette& th = getUiTheme(settingsManager.get().ips_palette_idx);
            s_ips_canvas.fillScreen(th.bg);
            drawIpsHeaderBar("OPENWEATHER", "SYNC", th, th.accent_secondary);
            drawIpsBentoCard(14, 34, 212, 80, 14, th.card, th.accent_secondary);
            drawIpsWeatherArt(48, 72, "cloud", th, qclock.getHour());
            s_ips_canvas.setFont(&fonts::Font2);
            s_ips_canvas.setTextDatum(ML_DATUM);
            s_ips_canvas.setTextColor(th.text_primary);
            s_ips_canvas.drawString("FETCHING OWM...", 76, 62);
            for (int d = 0; d < 4; d++) {
                s_ips_canvas.fillCircle(84 + d * 14, 86, 3, (d <= dots) ? th.accent_primary : th.dim);
            }
            s_ips_canvas.setTextDatum(TL_DATUM);
            drawIpsBottomStrip(th);
            setIpsFullFrameReady(true);
        }
#endif
        return;
    }

    int page = ui.getWeatherPage();
    if (page == 0) {
        // Page 1: Local BME280 Environment (Header removed to prevent status bar collision)
        drawThermometerIcon(102, 12);
        drawHygrometerIcon(116, 12);

        if (sensors.isBmeOk()) {
            EnvironmentData env = sensors.getEnvData();
            char temp_str[16];
            snprintf(temp_str, sizeof(temp_str), "%.1f\260C", env.temperature);
            oled.setFont(u8g2_font_ncenB14_tr);
            oled.drawStr(4, 28, temp_str);

            char details[40];
            snprintf(details, sizeof(details), "HUM: %.0f%%  P: %.0f hPa", env.humidity, env.pressure);
            oled.setFont(u8g2_font_5x7_tf);
            oled.drawStr(4, 44, details);
        } else {
            oled.setFont(u8g2_font_6x10_tr);
            oled.drawStr(4, 30, "BME NOT DETECTED");
            oled.setFont(u8g2_font_4x6_tr);
            oled.drawStr(4, 44, "Check I2C connections");
        }

        oled.setFont(u8g2_font_4x6_tr);
        oled.drawStr(4, 60, "[UP/DN] ONLINE WEATHER   (1/2)");
    } else if (wd.valid) {
        const char* unit_sym = (cfg.owm_units == "imperial") ? "\260F" : "\260C";
        char temp_str[16];
        snprintf(temp_str, sizeof(temp_str), "%.1f%s", wd.temperature, unit_sym);

        drawCuteWeatherIcon(104, 12, wd.condition);

        // Big temperature
        oled.setFont(u8g2_font_ncenB14_tr);
        oled.drawStr(4, 28, temp_str);

        // Condition text
        oled.setFont(u8g2_font_5x7_tf);
        String cond = wd.condition;
        if (cond.length() > 14) cond = cond.substring(0, 14);
        oled.drawStr(4, 40, cond.c_str());

        // Environmental stats: Humidity & Wind & Feels Like
        char details[40];
        const char* wind_unit = (cfg.owm_units == "imperial") ? "mph" : "m/s";
        snprintf(details, sizeof(details), "HUM:%d%% WND:%.1f%s FL:%.0f%s", wd.humidity, wd.wind_speed, wind_unit, wd.feels_like, unit_sym);
        oled.setFont(u8g2_font_4x6_tr);
        oled.drawStr(4, 50, details);

        oled.drawStr(4, 60, "[OK] SYNC  [UP/DN] LOCAL (2/2)");
    } else {
        drawCuteWeatherIcon(104, 12, "cloud");
        oled.setFont(u8g2_font_6x10_tr);
        oled.drawStr(4, 28, "NO WEATHER DATA");
        oled.setFont(u8g2_font_4x6_tr);
        oled.drawStr(4, 42, "Connect Wi-Fi to fetch");
        oled.drawStr(4, 60, "[OK] SYNC NOW  [UP/DN] (2/2)");
    }

#if QWATCH_M5STICKS3
    if (isIpsColorMode()) {
        const UiThemePalette& th = getUiTheme(settingsManager.get().ips_palette_idx);
        s_ips_canvas.fillScreen(th.bg);
        s_ips_canvas.setTextSize(1);

        const char* badge = (page == 0) ? "1/2" : "2/2";
        drawIpsHeaderBar((page == 0) ? "LOCAL WEATHER" : "OPENWEATHER", badge, th, th.warn);

        if (page == 0) {
            if (sensors.isBmeOk()) {
                EnvironmentData env = sensors.getEnvData();
                uint16_t tcol = (env.temperature >= 30.0f) ? th.alert : ((env.temperature <= 16.0f) ? th.accent_secondary : th.warn);
                drawIpsBentoCard(8, 28, 114, 68, 12, th.card, tcol);

                // Thermometer Art
                s_ips_canvas.fillSmoothRoundRect(20, 40, 8, 34, 4, th.text_primary);
                s_ips_canvas.fillSmoothCircle(24, 76, 8, tcol);
                s_ips_canvas.fillRect(22, 52, 4, 24, tcol);

                char temp_str[16];
                snprintf(temp_str, sizeof(temp_str), "%.1fC", env.temperature);
                s_ips_canvas.setFont(&fonts::Font4);
                s_ips_canvas.setTextDatum(ML_DATUM);
                s_ips_canvas.setTextColor(tcol);
                s_ips_canvas.drawString(temp_str, 38, 56);
                s_ips_canvas.setFont(&fonts::Font0);
                s_ips_canvas.setTextColor(th.text_secondary);
                s_ips_canvas.drawString("BME280 TEMP", 38, 82);

                // Humidity Tile
                drawIpsBentoCard(128, 28, 104, 31, 9, th.card, th.accent_secondary);
                s_ips_canvas.fillSmoothCircle(141, 46, 5, th.accent_secondary);
                s_ips_canvas.fillTriangle(136, 45, 146, 45, 141, 36, th.accent_secondary);
                char h_str[16];
                snprintf(h_str, sizeof(h_str), "%.0f%% HUM", env.humidity);
                s_ips_canvas.setFont(&fonts::Font2);
                s_ips_canvas.setTextDatum(ML_DATUM);
                s_ips_canvas.setTextColor(th.text_primary);
                s_ips_canvas.drawString(h_str, 152, 43);

                // Pressure Tile
                drawIpsBentoCard(128, 65, 104, 31, 9, th.card, th.accent_cute);
                s_ips_canvas.drawCircle(141, 80, 6, th.accent_cute);
                s_ips_canvas.drawLine(141, 80, 145, 76, th.warn);
                char p_str[16];
                snprintf(p_str, sizeof(p_str), "%.0f hPa", env.pressure);
                s_ips_canvas.setFont(&fonts::Font2);
                s_ips_canvas.setTextDatum(ML_DATUM);
                s_ips_canvas.setTextColor(th.text_primary);
                s_ips_canvas.drawString(p_str, 152, 80);
            } else {
                drawIpsBentoCard(10, 30, 220, 64, 12, th.card, th.alert);
                s_ips_canvas.setFont(&fonts::Font2);
                s_ips_canvas.setTextDatum(MC_DATUM);
                s_ips_canvas.setTextColor(th.alert);
                s_ips_canvas.drawString("BME280 NOT DETECTED", 120, 52);
                s_ips_canvas.setFont(&fonts::Font0);
                s_ips_canvas.setTextColor(th.text_secondary);
                s_ips_canvas.drawString("Check Grove I2C (GPIO 9/10)", 120, 72);
            }
            s_ips_canvas.fillSmoothRoundRect(8, 102, 224, 20, 7, th.bg_alt);
            s_ips_canvas.setFont(&fonts::Font0);
            s_ips_canvas.setTextDatum(MC_DATUM);
            s_ips_canvas.setTextColor(th.accent_secondary);
            s_ips_canvas.drawString("[UP/DN] SWITCH TO ONLINE WEATHER", 120, 112);
        } else if (wd.valid) {
            const char* unit_sym = (cfg.owm_units == "imperial") ? "F" : "C";
            drawIpsBentoCard(8, 28, 134, 68, 12, th.card, th.warn);
            drawIpsWeatherArt(34, 52, wd.condition, th, qclock.getHour());

            char temp_str[16];
            snprintf(temp_str, sizeof(temp_str), "%.1f%s", wd.temperature, unit_sym);
            s_ips_canvas.setFont(&fonts::Font4);
            s_ips_canvas.setTextDatum(ML_DATUM);
            s_ips_canvas.setTextColor(th.text_primary);
            s_ips_canvas.drawString(temp_str, 58, 50);

            String cond = wd.condition;
            if (cond.length() > 14) cond = cond.substring(0, 14);
            s_ips_canvas.setFont(&fonts::Font2);
            s_ips_canvas.setTextColor(th.accent_secondary);
            s_ips_canvas.drawString(cond.c_str(), 18, 80);

            // Right Metric Pills
            const char* wind_unit = (cfg.owm_units == "imperial") ? "mph" : "m/s";
            char vbuf[20];
            drawIpsBentoCard(148, 28, 84, 20, 6, th.card, th.accent_secondary);
            snprintf(vbuf, sizeof(vbuf), "HUM %d%%", wd.humidity);
            s_ips_canvas.setFont(&fonts::Font0);
            s_ips_canvas.setTextDatum(MC_DATUM);
            s_ips_canvas.setTextColor(th.accent_secondary);
            s_ips_canvas.drawString(vbuf, 190, 38);

            drawIpsBentoCard(148, 52, 84, 20, 6, th.card, th.good);
            snprintf(vbuf, sizeof(vbuf), "W %.1f%s", wd.wind_speed, wind_unit);
            s_ips_canvas.setTextColor(th.good);
            s_ips_canvas.drawString(vbuf, 190, 62);

            drawIpsBentoCard(148, 76, 84, 20, 6, th.card, th.warn);
            snprintf(vbuf, sizeof(vbuf), "FL %.0f%s", wd.feels_like, unit_sym);
            s_ips_canvas.setTextColor(th.warn);
            s_ips_canvas.drawString(vbuf, 190, 86);

            s_ips_canvas.fillSmoothRoundRect(8, 102, 224, 20, 7, th.bg_alt);
            s_ips_canvas.setTextDatum(MC_DATUM);
            s_ips_canvas.setTextColor(th.good);
            s_ips_canvas.drawString("[OK] SYNC NOW   [UP/DN] LOCAL", 120, 112);
        } else {
            drawIpsBentoCard(10, 30, 220, 64, 12, th.card, th.accent_secondary);
            drawIpsWeatherArt(42, 62, "cloud", th, qclock.getHour());
            s_ips_canvas.setFont(&fonts::Font2);
            s_ips_canvas.setTextDatum(ML_DATUM);
            s_ips_canvas.setTextColor(th.text_primary);
            s_ips_canvas.drawString("NO WEATHER DATA", 68, 52);
            s_ips_canvas.setFont(&fonts::Font0);
            s_ips_canvas.setTextColor(th.text_secondary);
            s_ips_canvas.drawString("Connect Wi-Fi to fetch OWM", 68, 72);

            s_ips_canvas.fillSmoothRoundRect(8, 102, 224, 20, 7, th.bg_alt);
            s_ips_canvas.setTextDatum(MC_DATUM);
            s_ips_canvas.setTextColor(th.warn);
            s_ips_canvas.drawString("[OK] SYNC NOW   [UP/DN] LOCAL", 120, 112);
        }

        s_ips_canvas.setTextDatum(TL_DATUM);
        drawIpsBottomStrip(th);
        setIpsFullFrameReady(true);
    }
#endif
}

void DisplayManager::drawAppCompass() {
    CompassState s = ui.getCompassState();

    if (s == CompassState::PAGE_METRICS) {
        drawAppCompassMetrics();
        return;
    } else if (s == CompassState::PAGE_CAL_MENU) {
        drawAppCompassCalMenu();
        return;
    } else if (s == CompassState::CAL_SWEEP) {
        drawAppCompassCalSweep();
        return;
    } else if (s == CompassState::CAL_RESULT) {
        drawAppCompassCalResult();
        return;
    } else if (s == CompassState::CAL_TELEMETRY) {
        drawAppCompassTelemetry();
        return;
    } else if (s == CompassState::CAL_DECLINATION) {
        drawAppCompassDeclination();
        return;
    } else if (s == CompassState::CAL_ORIENTATION_3D) {
        drawAppCompassOrientation3D();
        return;
    }

    OrientationData o = sensors.getOrientation();
    float heading = o.yaw;

    String hdgStr = String((int)heading) + "°";

    if (sensors.isTiltedZMode()) {
        oled.setFont(u8g2_font_4x6_tr);
        oled.drawStr(98, 7, "Z-AXIS");
    }

    int cx = 64;
    int cy = 60;
    int r = 50;

    for (int i = 0; i < 360; i += 15) {
        float angle = (i - heading - 90) * PI / 180.0f;
        int x1 = cx + (r * cosf(angle));
        int y1 = cy + (r * sinf(angle));

        if (y1 <= cy + 5) {
            int len = (i % 90 == 0) ? 6 : (i % 30 == 0 ? 4 : 2);
            int x2 = cx + ((r - len) * cosf(angle));
            int y2 = cy + ((r - len) * sinf(angle));
            oled.drawLine(x1, y1, x2, y2);

            if (i % 90 == 0) {
                const char* lbl = (i == 0) ? "N" : (i == 90) ? "E" : (i == 180) ? "S" : "W";
                int tx = cx + ((r - 12) * cosf(angle));
                int ty = cy + ((r - 12) * sinf(angle));
                oled.setFont(u8g2_font_5x7_tr);
                int sw = oled.getStrWidth(lbl);
                oled.drawStr(tx - sw/2, ty + 3, lbl);
            } else if (i % 30 == 0) {
                String lbl = String(i);
                int tx = cx + ((r - 12) * cosf(angle));
                int ty = cy + ((r - 12) * sinf(angle));
                oled.setFont(u8g2_font_4x6_tr);
                int sw = oled.getStrWidth(lbl.c_str());
                oled.drawStr(tx - sw/2, ty + 3, lbl.c_str());
            }
        }
    }

    oled.drawTriangle(64, 4, 60, 12, 68, 12);

    oled.setFont(u8g2_font_ncenB12_tr);

    const char* dirStr = "N";
    if (heading >= 337.5f || heading < 22.5f) dirStr = "N";
    else if (heading >= 22.5f && heading < 67.5f) dirStr = "NE";
    else if (heading >= 67.5f && heading < 112.5f) dirStr = "E";
    else if (heading >= 112.5f && heading < 157.5f) dirStr = "SE";
    else if (heading >= 157.5f && heading < 202.5f) dirStr = "S";
    else if (heading >= 202.5f && heading < 247.5f) dirStr = "SW";
    else if (heading >= 247.5f && heading < 292.5f) dirStr = "W";
    else if (heading >= 292.5f && heading < 337.5f) dirStr = "NW";

    String fullHdg = hdgStr + " " + String(dirStr);
    int w = oled.getStrWidth(fullHdg.c_str());
    oled.drawStr(64 - w/2, 60, fullHdg.c_str());

#if QWATCH_M5STICKS3
    if (isIpsColorMode()) {
        const UiThemePalette& th = getUiTheme(settingsManager.get().ips_palette_idx);
        s_ips_canvas.fillScreen(th.bg);
        s_ips_canvas.setTextSize(1);

        // Left Rotating Color Compass Rose
        const int rcx = 68;
        const int rcy = 64;
        const int rr = 54;
        s_ips_canvas.fillSmoothCircle(rcx, rcy, rr + 2, th.card_border);
        s_ips_canvas.fillSmoothCircle(rcx, rcy, rr, th.card);
        s_ips_canvas.drawCircle(rcx, rcy, rr - 14, th.dim);

        for (int i = 0; i < 360; i += 15) {
            float rad = (i - heading - 90.0f) * 3.14159265f / 180.0f;
            int len = (i % 90 == 0) ? 9 : ((i % 30 == 0) ? 6 : 3);
            int x1 = rcx + static_cast<int>(rr * cosf(rad));
            int y1 = rcy + static_cast<int>(rr * sinf(rad));
            int x2 = rcx + static_cast<int>((rr - len) * cosf(rad));
            int y2 = rcy + static_cast<int>((rr - len) * sinf(rad));
            uint16_t tcol = (i == 0) ? th.alert : ((i % 90 == 0) ? th.accent_primary : ((i % 30 == 0) ? th.text_secondary : th.dim));
            s_ips_canvas.drawLine(x1, y1, x2, y2, tcol);

            if (i % 90 == 0) {
                const char* lbl = (i == 0) ? "N" : ((i == 90) ? "E" : ((i == 180) ? "S" : "W"));
                int tx = rcx + static_cast<int>((rr - 18) * cosf(rad));
                int ty = rcy + static_cast<int>((rr - 18) * sinf(rad));
                s_ips_canvas.setFont(&fonts::Font2);
                s_ips_canvas.setTextDatum(MC_DATUM);
                s_ips_canvas.setTextColor((i == 0) ? th.alert : th.accent_secondary);
                s_ips_canvas.drawString(lbl, tx, ty);
            }
        }

        // Fixed Top Lubber Pointer & Center Needle
        s_ips_canvas.fillTriangle(rcx, 6, rcx - 5, 14, rcx + 5, 14, th.warn);
        s_ips_canvas.drawFastHLine(rcx - 10, rcy, 20, th.dim);
        s_ips_canvas.drawFastVLine(rcx, rcy - 10, 20, th.dim);
        s_ips_canvas.fillSmoothCircle(rcx, rcy, 4, th.accent_primary);

        // Right Column: Heading Hero Card + Status Card
        drawIpsBentoCard(134, 8, 98, 60, 11, th.card, th.accent_primary);
        char deg_buf[12];
        snprintf(deg_buf, sizeof(deg_buf), "%03d", (static_cast<int>(heading) % 360 + 360) % 360);
        s_ips_canvas.setFont(&fonts::Font4);
        s_ips_canvas.setTextDatum(MC_DATUM);
        s_ips_canvas.setTextColor(th.text_primary);
        s_ips_canvas.drawString(deg_buf, 174, 28);
        s_ips_canvas.drawCircle(206, 20, 3, th.accent_primary);

        s_ips_canvas.fillSmoothRoundRect(156, 44, 54, 18, 7, th.accent_primary);
        s_ips_canvas.setFont(&fonts::Font2);
        s_ips_canvas.setTextColor(th.bg);
        s_ips_canvas.drawString(dirStr, 183, 53);

        drawIpsBentoCard(134, 74, 98, 48, 10, th.card, th.card_border);
        s_ips_canvas.setFont(&fonts::Font0);
        s_ips_canvas.setTextColor(sensors.isTiltedZMode() ? th.warn : th.good);
        s_ips_canvas.drawString(sensors.isTiltedZMode() ? "MODE: Z-AXIS" : "MODE: HORIZON", 183, 86);
        s_ips_canvas.setTextColor(th.text_secondary);
        s_ips_canvas.drawString(sensors.isMagOk() ? sensors.getMagChipName() : "IMU YAW", 183, 98);
        s_ips_canvas.setTextColor(th.accent_secondary);
        s_ips_canvas.drawString("[OK] METRICS", 183, 111);

        s_ips_canvas.setTextDatum(TL_DATUM);
        drawIpsBottomStrip(th);
        setIpsFullFrameReady(true);
    }
#endif
}

void DisplayManager::drawAppCompassMetrics() {
    CalibratedSensorData data = sensors.getCalData();
    // Performance Optimization: Use sqrtf for single-precision hardware FPU execution
    float magTotal = sqrtf(data.mx*data.mx + data.my*data.my + data.mz*data.mz);

    mag_history[mag_history_idx] = magTotal;
    mag_history_idx = (mag_history_idx + 1) % 64;

    oled.setFont(u8g2_font_4x6_tr);
    String xStr = "X:" + String(data.mx, 1);
    String yStr = "Y:" + String(data.my, 1);
    String zStr = "Z:" + String(data.mz, 1);

    oled.drawStr(10, 22, xStr.c_str());
    oled.drawStr(50, 22, yStr.c_str());
    oled.drawStr(90, 22, zStr.c_str());

    String totStr = "TOTAL: " + String(magTotal, 1) + "uT";
    oled.drawStr(10, 32, totStr.c_str());

    int graph_x = 10;
    int graph_y = 52;
    int graph_w = 108;
    int graph_h = 15;

    oled.drawFrame(graph_x, graph_y - graph_h, graph_w, graph_h + 1);

    float max_val = 1.0f;
    for (int i = 0; i < 64; i++) {
        if (mag_history[i] > max_val) max_val = mag_history[i];
    }

    int prev_x = graph_x + 1;
    int prev_y = graph_y - (int)((mag_history[mag_history_idx % 64] / max_val) * graph_h);
    if (prev_y < graph_y - graph_h + 1) prev_y = graph_y - graph_h + 1;

    for (int i = 0; i < 63; i++) {
        int idx2 = (mag_history_idx + i + 1) % 64;

        int curr_x = graph_x + 1 + ((i + 1) * (graph_w - 2) / 63);
        int curr_y = graph_y - (int)((mag_history[idx2] / max_val) * graph_h);

        if (curr_y < graph_y - graph_h + 1) curr_y = graph_y - graph_h + 1;

        oled.drawLine(prev_x, prev_y, curr_x, curr_y);

        prev_x = curr_x;
        prev_y = curr_y;
    }

#if QWATCH_M5STICKS3
    if (isIpsColorMode()) {
        const UiThemePalette& th = getUiTheme(settingsManager.get().ips_palette_idx);
        s_ips_canvas.fillScreen(th.bg);
        s_ips_canvas.setTextSize(1);

        char tbuf[20];
        snprintf(tbuf, sizeof(tbuf), "%.1fuT", magTotal);
        drawIpsHeaderBar("MAG METRICS", tbuf, th, th.accent_cute);

        // 3 Axis Colored Chips
        char xbuf[14], ybuf[14], zbuf[14];
        snprintf(xbuf, sizeof(xbuf), "X %.1f", data.mx);
        snprintf(ybuf, sizeof(ybuf), "Y %.1f", data.my);
        snprintf(zbuf, sizeof(zbuf), "Z %.1f", data.mz);
        drawIpsBentoCard(8, 27, 72, 22, 6, th.card, th.alert);
        drawIpsBentoCard(84, 27, 72, 22, 6, th.card, th.good);
        drawIpsBentoCard(160, 27, 72, 22, 6, th.card, th.accent_secondary);
        s_ips_canvas.setFont(&fonts::Font0);
        s_ips_canvas.setTextDatum(MC_DATUM);
        s_ips_canvas.setTextColor(th.alert);
        s_ips_canvas.drawString(xbuf, 44, 38);
        s_ips_canvas.setTextColor(th.good);
        s_ips_canvas.drawString(ybuf, 120, 38);
        s_ips_canvas.setTextColor(th.accent_secondary);
        s_ips_canvas.drawString(zbuf, 196, 38);

        // Live Waveform Card
        const int gx = 8, gy = 54, gw = 224, gh = 69;
        drawIpsBentoCard(gx, gy, gw, gh, 9, th.card, th.card_border);
        s_ips_canvas.drawFastHLine(gx + 6, gy + gh / 2, gw - 12, th.dim);
        int px = gx + 8;
        int py = gy + gh - 6 - static_cast<int>((mag_history[mag_history_idx % 64] / max_val) * (gh - 12));
        for (int i = 0; i < 63; i++) {
            int idx2 = (mag_history_idx + i + 1) % 64;
            int cx = gx + 8 + ((i + 1) * (gw - 16) / 63);
            int cy = gy + gh - 6 - static_cast<int>((mag_history[idx2] / max_val) * (gh - 12));
            if (cy < gy + 5) cy = gy + 5;
            if (cy > gy + gh - 5) cy = gy + gh - 5;
            s_ips_canvas.drawLine(px, py, cx, cy, th.accent_primary);
            px = cx;
            py = cy;
        }
        s_ips_canvas.fillSmoothCircle(px, py, 3, th.accent_cute);

        s_ips_canvas.setTextDatum(TL_DATUM);
        drawIpsBottomStrip(th);
        setIpsFullFrameReady(true);
    }
#endif
}

#include "max30102_manager.h"

void DisplayManager::drawAppHealth() {
    drawTopStatusBar();
    int page = ui.getHealthPage();
    if (page == 0) {
        drawHealthPage1Live();
    } else {
        drawHealthPage2History();
    }
}

void DisplayManager::drawHealthPage1Live() {
    HealthMetrics m = max30102Manager.getMetrics();

    oled.setFont(u8g2_font_5x7_tr);
    oled.drawStr(2, 17, "HEALTH MONITOR");

    if (!max30102Manager.isAvailable()) {
        oled.setFont(u8g2_font_6x10_tr);
        oled.drawStr(6, 30, "[ SENSOR NOT DETECTED ]");
        oled.setFont(u8g2_font_4x6_tr);
        oled.drawStr(6, 42, "I2C 0x57 NACK / NOT FOUND");
        oled.drawStr(6, 52, "Check 3.3V power & pullup");
        oled.drawStr(6, 62, "OK:RETRY PROBE  CANCEL:BACK");

#if QWATCH_M5STICKS3
        if (isIpsColorMode()) {
            const UiThemePalette& th = getUiTheme(settingsManager.get().ips_palette_idx);
            s_ips_canvas.fillScreen(th.bg);
            drawIpsHeaderBar("HEALTH MONITOR", "OFF", th, th.alert);
            drawIpsBentoCard(10, 29, 220, 66, 12, th.card, th.alert);
            s_ips_canvas.setFont(&fonts::Font2);
            s_ips_canvas.setTextDatum(MC_DATUM);
            s_ips_canvas.setTextColor(th.alert);
            s_ips_canvas.drawString("MAX30102 NOT DETECTED", 120, 48);
            s_ips_canvas.setFont(&fonts::Font0);
            s_ips_canvas.setTextColor(th.text_secondary);
            s_ips_canvas.drawString("I2C 0x57 NACK / Check 3.3V Grove", 120, 68);
            s_ips_canvas.fillSmoothRoundRect(8, 102, 224, 20, 7, th.bg_alt);
            s_ips_canvas.setTextColor(th.accent_secondary);
            s_ips_canvas.drawString("[OK] RETRY PROBE   [BACK] EXIT", 120, 112);
            s_ips_canvas.setTextDatum(TL_DATUM);
            drawIpsBottomStrip(th);
            setIpsFullFrameReady(true);
        }
#endif
        return;
    }

    if (!m.finger_detected) {
        oled.setFont(u8g2_font_6x10_tr);
        oled.drawStr(6, 30, "[ PLACE FINGER ]");
        oled.setFont(u8g2_font_4x6_tr);
        char diag_buf[48];
        snprintf(diag_buf, sizeof(diag_buf), "RAW IR: %u  RAW RED: %u", (unsigned int)m.ir_value, (unsigned int)m.red_value);
        oled.drawStr(6, 42, diag_buf);
        String tempStr = "SENSOR TEMP: " + String(m.temperature, 1) + " C";
        oled.drawStr(6, 52, tempStr.c_str());
        oled.drawStr(6, 62, "Touch MAX30102 firmly");

#if QWATCH_M5STICKS3
        if (isIpsColorMode()) {
            const UiThemePalette& th = getUiTheme(settingsManager.get().ips_palette_idx);
            s_ips_canvas.fillScreen(th.bg);
            drawIpsHeaderBar("HEALTH MONITOR", "WAIT", th, th.accent_cute);
            drawIpsBentoCard(10, 29, 220, 66, 12, th.card, th.accent_cute);

            // Cute Heart Icon
            int hx = 40, hy = 58;
            s_ips_canvas.fillSmoothCircle(hx - 5, hy - 3, 6, th.alert);
            s_ips_canvas.fillSmoothCircle(hx + 5, hy - 3, 6, th.alert);
            s_ips_canvas.fillTriangle(hx - 11, hy - 1, hx + 11, hy - 1, hx, hy + 11, th.alert);

            s_ips_canvas.setFont(&fonts::Font2);
            s_ips_canvas.setTextDatum(ML_DATUM);
            s_ips_canvas.setTextColor(th.text_primary);
            s_ips_canvas.drawString("PLACE FINGER", 66, 48);
            s_ips_canvas.setFont(&fonts::Font0);
            s_ips_canvas.setTextColor(th.accent_secondary);
            s_ips_canvas.drawString(diag_buf, 66, 66);
            s_ips_canvas.setTextColor(th.warn);
            s_ips_canvas.drawString(tempStr.c_str(), 66, 80);

            s_ips_canvas.fillSmoothRoundRect(8, 102, 224, 20, 7, th.bg_alt);
            s_ips_canvas.setTextDatum(MC_DATUM);
            s_ips_canvas.setTextColor(th.text_secondary);
            s_ips_canvas.drawString("Touch MAX30102 firmly   [UP/DN] HIST", 120, 112);
            s_ips_canvas.setTextDatum(TL_DATUM);
            drawIpsBottomStrip(th);
            setIpsFullFrameReady(true);
        }
#endif
        return;
    }

    // BPM and SpO2 display
    oled.setFont(u8g2_font_6x10_tr);
    String bpmStr = "BPM: " + String(m.bpm > 0 ? String(m.bpm) : "--");
    String spo2Str = "SpO2: " + String(m.spo2 > 0 ? String(m.spo2) + "%" : "--");

    oled.drawStr(2, 26, bpmStr.c_str());
    oled.drawStr(65, 26, spo2Str.c_str());

    // Horizontal SpO2 Progress Indicator Bar
    oled.drawFrame(65, 28, 61, 4);
    if (m.spo2 > 0) {
        int fill_w = (m.spo2 * 57) / 100;
        if (fill_w > 57) fill_w = 57;
        if (fill_w > 0) oled.drawBox(67, 29, fill_w, 2);
    }

    // PPG Pulse Waveform Graph - Expanded, Real & Big!
    int graph_x = 2;
    int graph_y = 62;
    int graph_w = 98;
    int graph_h = 28;

    oled.drawFrame(graph_x, graph_y - graph_h, graph_w, graph_h + 1);

    uint8_t waveform[64];
    max30102Manager.getPPGWaveformChronological(waveform);

    uint8_t min_w = 255, max_w = 0;
    for (int i = 0; i < 64; i++) {
        if (waveform[i] < min_w) min_w = waveform[i];
        if (waveform[i] > max_w) max_w = waveform[i];
    }
    int span = max_w - min_w;

    int usable_h = graph_h - 4; // 24 vertical pixels
    int baseline_y = graph_y - 1 - (graph_h / 2);

    auto getYCoord = [&](uint8_t sample) -> int {
        if (span >= 6) {
            int y = (graph_y - 2) - (((int)(sample - min_w) * usable_h) / span);
            if (y < graph_y - graph_h + 2) y = graph_y - graph_h + 2;
            if (y > graph_y - 2) y = graph_y - 2;
            return y;
        } else {
            return baseline_y;
        }
    };

    int inner_w = graph_w - 2; // 96 pixels
    int prev_x = graph_x + 1;
    int prev_y = getYCoord(waveform[0]);

    for (int i = 1; i < 64; i++) {
        int cx = graph_x + 1 + (i * (inner_w - 1)) / 63;
        int cy = getYCoord(waveform[i]);

        oled.drawLine(prev_x, prev_y, cx, cy);
        prev_x = cx;
        prev_y = cy;
    }

    // Right column info
    oled.setFont(u8g2_font_4x6_tr);
    String tempStr = "DIE:" + String(m.temperature, 0) + "C";
    oled.drawStr(102, 38, tempStr.c_str());
    oled.drawStr(102, 48, "PULSE");
    if (max30102Manager.isBeating()) {
        oled.drawDisc(122, 46, 2); // Beating pulse dot
    } else {
        oled.drawCircle(122, 46, 2);
    }
    oled.drawStr(102, 59, "1/2");

#if QWATCH_M5STICKS3
    if (isIpsColorMode()) {
        const UiThemePalette& th = getUiTheme(settingsManager.get().ips_palette_idx);
        s_ips_canvas.fillScreen(th.bg);
        drawIpsHeaderBar("HEALTH MONITOR", "1/2", th, th.alert);

        // Top Left BPM Card
        drawIpsBentoCard(8, 27, 108, 32, 8, th.card, th.alert);
        bool beat = max30102Manager.isBeating();
        int hr_r = beat ? 5 : 4;
        s_ips_canvas.fillSmoothCircle(23 - hr_r + 1, 41, hr_r, th.alert);
        s_ips_canvas.fillSmoothCircle(23 + hr_r - 1, 41, hr_r, th.alert);
        s_ips_canvas.fillTriangle(23 - hr_r * 2 + 1, 42, 23 + hr_r * 2 - 1, 42, 23, 42 + hr_r * 2, th.alert);

        char bpm_num[16];
        snprintf(bpm_num, sizeof(bpm_num), "%s", m.bpm > 0 ? String(m.bpm).c_str() : "--");
        s_ips_canvas.setFont(&fonts::Font4);
        s_ips_canvas.setTextDatum(ML_DATUM);
        s_ips_canvas.setTextColor(th.text_primary);
        s_ips_canvas.drawString(bpm_num, 40, 44);
        s_ips_canvas.setFont(&fonts::Font0);
        s_ips_canvas.setTextColor(th.alert);
        s_ips_canvas.drawString("BPM", 90, 44);

        // Top Right SpO2 Card
        drawIpsBentoCard(122, 27, 110, 32, 8, th.card, th.accent_secondary);
        s_ips_canvas.setFont(&fonts::Font0);
        s_ips_canvas.setTextDatum(ML_DATUM);
        s_ips_canvas.setTextColor(th.text_secondary);
        s_ips_canvas.drawString("SpO2", 130, 36);
        s_ips_canvas.setFont(&fonts::Font2);
        s_ips_canvas.setTextDatum(MR_DATUM);
        s_ips_canvas.setTextColor(th.accent_secondary);
        s_ips_canvas.drawString(m.spo2 > 0 ? (String(m.spo2) + "%").c_str() : "--%", 224, 37);
        s_ips_canvas.fillRoundRect(130, 49, 94, 5, 2, th.dim);
        if (m.spo2 > 0) {
            int sw = (m.spo2 * 94) / 100;
            if (sw > 94) sw = 94;
            s_ips_canvas.fillRoundRect(130, 49, sw, 5, 2, th.accent_secondary);
        }

        // Bottom Left PPG Waveform Card
        const int gx2 = 8, gy2 = 64, gw2 = 176, gh2 = 59;
        drawIpsBentoCard(gx2, gy2, gw2, gh2, 9, th.card, th.card_border);
        s_ips_canvas.drawFastHLine(gx2 + 6, gy2 + gh2 / 2, gw2 - 12, th.dim);
        auto getIpsY = [&](uint8_t samp) -> int {
            if (span >= 6) {
                int y = (gy2 + gh2 - 6) - ((static_cast<int>(samp - min_w) * (gh2 - 12)) / span);
                if (y < gy2 + 6) y = gy2 + 6;
                if (y > gy2 + gh2 - 6) y = gy2 + gh2 - 6;
                return y;
            }
            return gy2 + gh2 / 2;
        };
        int ipx = gx2 + 6;
        int ipy = getIpsY(waveform[0]);
        for (int i = 1; i < 64; i++) {
            int cx = gx2 + 6 + (i * (gw2 - 12)) / 63;
            int cy = getIpsY(waveform[i]);
            s_ips_canvas.drawLine(ipx, ipy, cx, cy, th.alert);
            s_ips_canvas.drawLine(ipx, ipy + 1, cx, cy + 1, th.alert);
            ipx = cx;
            ipy = cy;
        }
        s_ips_canvas.fillSmoothCircle(ipx, ipy, 2, th.text_primary);

        // Bottom Right Die Temp & Pulse Pill
        drawIpsBentoCard(190, 64, 42, 59, 9, th.card, th.card_border);
        s_ips_canvas.setFont(&fonts::Font0);
        s_ips_canvas.setTextDatum(MC_DATUM);
        s_ips_canvas.setTextColor(th.text_secondary);
        s_ips_canvas.drawString("DIE", 211, 75);
        s_ips_canvas.setFont(&fonts::Font2);
        s_ips_canvas.setTextColor(th.warn);
        char dt_buf[12];
        snprintf(dt_buf, sizeof(dt_buf), "%.0fC", m.temperature);
        s_ips_canvas.drawString(dt_buf, 211, 90);
        s_ips_canvas.fillSmoothCircle(211, 109, 5, beat ? th.alert : th.dim);

        s_ips_canvas.setTextDatum(TL_DATUM);
        drawIpsBottomStrip(th);
        setIpsFullFrameReady(true);
    }
#endif
}

void DisplayManager::drawHealthPage2History() {
    int graph_idx = ui.getHealthHistoryGraphIdx(); // 0: HR, 1: SpO2, 2: Temp

    oled.setFont(u8g2_font_5x7_tr);
    if (graph_idx == 0) oled.drawStr(2, 17, "TODAY: HEART RATE");
    else if (graph_idx == 1) oled.drawStr(2, 17, "TODAY: SPO2");
    else oled.drawStr(2, 17, "TODAY: SENSOR TEMP");

    HealthHistoryEntry raw_history[288];
    bool has_h = max30102Manager.getHistory(raw_history, 288);
    int total_raw = max30102Manager.getHistoryCount();
    if (total_raw > 288) total_raw = 288;

    uint32_t now_epoch = qclock.getEpoch();
    time_t now_t = (time_t)now_epoch;
    struct tm now_tm;
    bool has_now_tm = false;
    if (now_epoch > 0) {
        localtime_r(&now_t, &now_tm);
        has_now_tm = true;
    }

    float data[64];
    int valid_count = 0;
    float min_val = 999.0f, max_val = -999.0f, sum_val = 0.0f;

    if (has_h && total_raw > 0) {
        for (int i = 0; i < total_raw && valid_count < 64; i++) {
            // Filter records strictly to today's local calendar day
            if (has_now_tm && raw_history[i].timestamp > 0) {
                time_t rec_t = (time_t)raw_history[i].timestamp;
                struct tm rec_tm;
                localtime_r(&rec_t, &rec_tm);
                if (rec_tm.tm_year != now_tm.tm_year || rec_tm.tm_yday != now_tm.tm_yday) {
                    continue; // Skip records from previous calendar days
                }
            }

            float val = 0.0f;
            if (graph_idx == 0) val = raw_history[i].bpm;
            else if (graph_idx == 1) val = raw_history[i].spo2;
            else val = raw_history[i].temp_x10 / 10.0f;

            if (val <= 0.0f && (graph_idx == 0 || graph_idx == 1)) continue; // Skip invalid records

            data[valid_count] = val;
            if (val < min_val) min_val = val;
            if (val > max_val) max_val = val;
            sum_val += val;
            valid_count++;
        }
    }

    if (valid_count == 0) {
        oled.setFont(u8g2_font_6x10_tr);
        oled.drawStr(10, 36, "(NO DATA FOR TODAY)");
        oled.setFont(u8g2_font_4x6_tr);
        oled.drawStr(10, 50, "Enable Auto Rec in Settings");

#if QWATCH_M5STICKS3
        if (isIpsColorMode()) {
            const UiThemePalette& th = getUiTheme(settingsManager.get().ips_palette_idx);
            s_ips_canvas.fillScreen(th.bg);
            const char* htitle = (graph_idx == 0) ? "TODAY: HEART RATE" : ((graph_idx == 1) ? "TODAY: SPO2" : "TODAY: TEMP");
            drawIpsHeaderBar(htitle, "2/2", th, th.accent_secondary);
            drawIpsBentoCard(14, 34, 212, 74, 12, th.card, th.card_border);
            s_ips_canvas.setFont(&fonts::Font2);
            s_ips_canvas.setTextDatum(MC_DATUM);
            s_ips_canvas.setTextColor(th.text_primary);
            s_ips_canvas.drawString("NO DATA FOR TODAY", 120, 60);
            s_ips_canvas.setFont(&fonts::Font0);
            s_ips_canvas.setTextColor(th.text_secondary);
            s_ips_canvas.drawString("Enable Auto Record in Settings", 120, 82);
            s_ips_canvas.setTextDatum(TL_DATUM);
            drawIpsBottomStrip(th);
            setIpsFullFrameReady(true);
        }
#endif
        return;
    }

    float avg_val = sum_val / valid_count;
    float latest_val = data[valid_count - 1];

    // Summary line
    oled.setFont(u8g2_font_4x6_tr);
    char sum_buf[64];
    if (graph_idx == 0 || graph_idx == 1) {
        snprintf(sum_buf, sizeof(sum_buf), "L:%.0f MIN:%.0f MAX:%.0f AVG:%.0f", latest_val, min_val, max_val, avg_val);
    } else {
        snprintf(sum_buf, sizeof(sum_buf), "L:%.1f MIN:%.1f MAX:%.1f AVG:%.1f", latest_val, min_val, max_val, avg_val);
    }
    oled.drawStr(2, 25, sum_buf);

    // Render trend graph
    int gx = 4;
    int gy = 60;
    int gw = 110;
    int gh = 30;

    oled.drawFrame(gx, gy - gh, gw, gh);

    if (max_val - min_val < 0.1f) {
        max_val += 1.0f;
        min_val -= 1.0f;
    }

    int prev_x = gx + 1;
    int prev_y = gy - 1 - (int)(((data[0] - min_val) / (max_val - min_val)) * (gh - 2));

    for (int i = 1; i < valid_count; i++) {
        int cx = gx + 1 + (i * (gw - 2)) / (valid_count - 1);
        int cy = gy - 1 - (int)(((data[i] - min_val) / (max_val - min_val)) * (gh - 2));
        if (cy < gy - gh + 1) cy = gy - gh + 1;
        if (cy > gy - 1) cy = gy - 1;

        oled.drawLine(prev_x, prev_y, cx, cy);
        prev_x = cx;
        prev_y = cy;
    }

    oled.setFont(u8g2_font_4x6_tr);
    oled.drawStr(116, 60, "2/2");

#if QWATCH_M5STICKS3
    if (isIpsColorMode()) {
        const UiThemePalette& th = getUiTheme(settingsManager.get().ips_palette_idx);
        const char* htitle = (graph_idx == 0) ? "TODAY: HEART RATE" : ((graph_idx == 1) ? "TODAY: SPO2" : "TODAY: TEMP");
        uint16_t hcol = (graph_idx == 0) ? th.alert : ((graph_idx == 1) ? th.accent_secondary : th.warn);
        char lbuf[16];
        if (graph_idx == 0) snprintf(lbuf, sizeof(lbuf), "%.0f BPM", latest_val);
        else if (graph_idx == 1) snprintf(lbuf, sizeof(lbuf), "%.0f %%", latest_val);
        else snprintf(lbuf, sizeof(lbuf), "%.1f C", latest_val);
        drawIpsBmeSparkPage(htitle, "2/2", lbuf, data, valid_count, min_val, max_val, hcol);
        setIpsFullFrameReady(true);
    }
#endif
}



void DisplayManager::drawAppMotionMenu() {
    drawStandardMenu("IMU6500", ui.imu_subapp_items, UICore::IMU_SUBAPP_COUNT, ui.getImuSubAppSelection(), ui.getImuSubAppOffset());
}

void DisplayManager::drawAppAirMouse() {
    oled.setFont(u8g2_font_5x7_tr);
    oled.drawStr(2, 7, "AIR MOUSE");
    oled.drawLine(0, 9, 128, 9);

    oled.setFont(u8g2_font_6x10_tr);

    String ble_str = "BLE : ";
    AirMouseBleStatus st = airMouse.getBleStatus();
    if (st == AirMouseBleStatus::OFF) {
        ble_str += "OFF";
    } else if (st == AirMouseBleStatus::CONNECTED) {
        ble_str += "CONNECTED";
    } else if (st == AirMouseBleStatus::DISCONNECTED) {
        ble_str += "DISCONNECTED";
    } else {
        ble_str += "CONNECTING";
    }

    String mode_str = "MODE: ";
    if (airMouse.getMode() == AirMouseMode::POINTER) {
        mode_str += airMouse.getPrecisionMode() ? "POINTER [P]" : "POINTER";
    } else {
        mode_str += airMouse.getPrecisionMode() ? "SCROLL [P]" : "SCROLL";
    }

    char sens_str[32];
    snprintf(sens_str, sizeof(sens_str), "SENS: %.2fx", airMouse.getSensitivityScale());

    String move_str = "MOVE: ";
    move_str += airMouse.isMovementActive() ? (airMouse.isStationary() ? "STILL" : "ACTIVE") : "PAUSED";

    oled.drawStr(4, 21, ble_str.c_str());
    oled.drawStr(4, 32, mode_str.c_str());
    oled.drawStr(4, 43, sens_str);
    oled.drawStr(4, 54, move_str.c_str());

    oled.setFont(u8g2_font_4x6_tr);
    if (!airMouse.isEnabled() || st == AirMouseBleStatus::DISCONNECTED) {
        oled.drawStr(4, 63, "OK:RECONNECT L-C:EXIT");
    } else {
        oled.drawStr(4, 63, "U:L D:R OK:BK L-OK:PAUS"); // OK:BK L-C:PAUS
    }

#if QWATCH_M5STICKS3
    if (isIpsColorMode()) {
        const UiThemePalette& th = getUiTheme(settingsManager.get().ips_palette_idx);
        s_ips_canvas.fillScreen(th.bg);
        const char* st_lbl = (st == AirMouseBleStatus::CONNECTED) ? "LINKED" :
                             (st == AirMouseBleStatus::OFF) ? "OFF" :
                             (st == AirMouseBleStatus::DISCONNECTED) ? "DISC" : "WAIT";
        uint16_t st_col = (st == AirMouseBleStatus::CONNECTED) ? th.good :
                          (st == AirMouseBleStatus::DISCONNECTED || st == AirMouseBleStatus::OFF) ? th.alert : th.warn;
        drawIpsHeaderBar("AIR MOUSE", st_lbl, th, st_col);

        drawIpsBentoCard(8, 28, 108, 40, 9, th.card, th.accent_primary);
        s_ips_canvas.setFont(&fonts::Font0);
        s_ips_canvas.setTextDatum(TL_DATUM);
        s_ips_canvas.setTextColor(th.text_secondary);
        s_ips_canvas.drawString("MODE", 16, 34);
        s_ips_canvas.setFont(&fonts::Font2);
        s_ips_canvas.setTextColor(th.accent_primary);
        const char* m_lbl = (airMouse.getMode() == AirMouseMode::POINTER) ?
                            (airMouse.getPrecisionMode() ? "PTR [P]" : "POINTER") :
                            (airMouse.getPrecisionMode() ? "SCR [P]" : "SCROLL");
        s_ips_canvas.drawString(m_lbl, 16, 46);

        drawIpsBentoCard(124, 28, 108, 40, 9, th.card, th.accent_secondary);
        s_ips_canvas.setFont(&fonts::Font0);
        s_ips_canvas.setTextColor(th.text_secondary);
        s_ips_canvas.drawString("SENSITIVITY", 132, 34);
        char sb[16];
        snprintf(sb, sizeof(sb), "%.2fx", airMouse.getSensitivityScale());
        s_ips_canvas.setFont(&fonts::Font2);
        s_ips_canvas.setTextColor(th.accent_secondary);
        s_ips_canvas.drawString(sb, 132, 46);

        bool moving = airMouse.isMovementActive() && !airMouse.isStationary();
        uint16_t mv_col = airMouse.isMovementActive() ? (moving ? th.good : th.accent_cute) : th.warn;
        drawIpsBentoCard(8, 73, 224, 26, 8, th.card, mv_col);
        s_ips_canvas.setFont(&fonts::Font2);
        s_ips_canvas.setTextDatum(ML_DATUM);
        s_ips_canvas.setTextColor(th.text_primary);
        s_ips_canvas.drawString("MOTION", 16, 86);
        drawIpsValueBadge(224, 86, airMouse.isMovementActive() ? (airMouse.isStationary() ? "STILL" : "ACTIVE") : "PAUSED", th, true);

        s_ips_canvas.fillSmoothRoundRect(8, 104, 224, 19, 6, th.bg_alt);
        s_ips_canvas.setFont(&fonts::Font0);
        s_ips_canvas.setTextDatum(MC_DATUM);
        s_ips_canvas.setTextColor(th.text_secondary);
        s_ips_canvas.drawString((!airMouse.isEnabled() || st == AirMouseBleStatus::DISCONNECTED) ?
                                "[OK] RECONNECT   [L-C] EXIT" :
                                "[U/D] L/R CLICK  [OK] BACK  [HOLD OK] PAUSE", 120, 113);
        s_ips_canvas.setTextDatum(TL_DATUM);
        drawIpsBottomStrip(th);
        setIpsFullFrameReady(true);
    }
#endif
}

void DisplayManager::drawAppMouseSettings() {
    bool in_air_mouse = (ui.getImuSubApp() == Imu6500SubApp::SUBAPP_AIRMOUSE);

    oled.setFont(u8g2_font_5x7_tr);
    if (in_air_mouse) {
        oled.drawStr(2, 7, "MOUSE [PAUSED]");
    } else {
        oled.drawStr(2, 7, "MOUSE SETTINGS");
    }
    oled.drawLine(0, 9, 128, 9);

    int sel = ui.getMouseSettingsSelection();
    int total_items = in_air_mouse ? 9 : 10;

    char sens_buf[32];
    snprintf(sens_buf, sizeof(sens_buf), "Sens: %.2fx", airMouse.getSensitivityScale());

    char dead_buf[32];
    snprintf(dead_buf, sizeof(dead_buf), "Dead: %.1f\xb0", airMouse.getDeadZone());

    char anti_buf[32];
    snprintf(anti_buf, sizeof(anti_buf), "Anti: %.1f\xb0", airMouse.getAntiDeadZone());

    char prec_buf[32];
    snprintf(prec_buf, sizeof(prec_buf), "Precision: %s", airMouse.getPrecisionMode() ? "ON" : "OFF");

    char yr_buf[32];
    snprintf(yr_buf, sizeof(yr_buf), "Yaw+Roll: %s", airMouse.getCombinedYawRoll() ? "ON" : "OFF");

    char swap_buf[32];
    snprintf(swap_buf, sizeof(swap_buf), "Swap X/Y: %s", airMouse.getSwapXY() ? "ON" : "OFF");

    char invx_buf[32];
    snprintf(invx_buf, sizeof(invx_buf), "Invert X: %s", airMouse.getInvX() ? "ON" : "OFF");

    char invy_buf[32];
    snprintf(invy_buf, sizeof(invy_buf), "Invert Y: %s", airMouse.getInvY() ? "ON" : "OFF");

    const char* items[10] = {
        sens_buf,
        dead_buf,
        anti_buf,
        prec_buf,
        yr_buf,
        swap_buf,
        invx_buf,
        invy_buf,
        "Recenter Gyro",
        "Start Air Mouse"
    };

    int offset = (sel >= 4) ? sel - 3 : 0;
    oled.setFont(u8g2_font_6x10_tr);
    for (int i = offset; i < offset + 4 && i < total_items; i++) {
        int y = 22 + ((i - offset) * 10);
        if (i == sel) {
            oled.drawBox(2, y - 8, 120, 10);
            oled.setDrawColor(0);
            oled.drawStr(4, y, items[i]);
            if (i == 0) {
                int step = airMouse.getSensitivityStep();
                int max_s = airMouse.getSensitivityLevelsCount() - 1;
                oled.drawFrame(74, y - 7, 44, 6);
                int bar_w = ((step + 1) * 40) / (max_s + 1);
                oled.drawBox(76, y - 5, bar_w, 2);
            } else if (i == 1) {
                int step = airMouse.getDeadZoneStep();
                int max_s = airMouse.getDeadZoneLevelsCount() - 1;
                oled.drawFrame(74, y - 7, 44, 6);
                int bar_w = ((step + 1) * 40) / (max_s + 1);
                oled.drawBox(76, y - 5, bar_w, 2);
            } else if (i == 2) {
                int step = airMouse.getAntiDeadZoneStep();
                int max_s = airMouse.getAntiDeadZoneLevelsCount() - 1;
                oled.drawFrame(74, y - 7, 44, 6);
                int bar_w = ((step + 1) * 40) / (max_s + 1);
                oled.drawBox(76, y - 5, bar_w, 2);
            }
            oled.setDrawColor(1);
        } else {
            oled.drawStr(4, y, items[i]);
            if (i == 0) {
                int step = airMouse.getSensitivityStep();
                int max_s = airMouse.getSensitivityLevelsCount() - 1;
                oled.drawFrame(74, y - 7, 44, 6);
                int bar_w = ((step + 1) * 40) / (max_s + 1);
                oled.drawBox(76, y - 5, bar_w, 2);
            } else if (i == 1) {
                int step = airMouse.getDeadZoneStep();
                int max_s = airMouse.getDeadZoneLevelsCount() - 1;
                oled.drawFrame(74, y - 7, 44, 6);
                int bar_w = ((step + 1) * 40) / (max_s + 1);
                oled.drawBox(76, y - 5, bar_w, 2);
            } else if (i == 2) {
                int step = airMouse.getAntiDeadZoneStep();
                int max_s = airMouse.getAntiDeadZoneLevelsCount() - 1;
                oled.drawFrame(74, y - 7, 44, 6);
                int bar_w = ((step + 1) * 40) / (max_s + 1);
                oled.drawBox(76, y - 5, bar_w, 2);
            }
        }
    }

    if (total_items > 4) {
        int scroll_h = 36;
        int scroll_y = 13 + ((float)offset / (total_items - 4)) * (scroll_h - 10);
        oled.drawFrame(124, 13, 3, scroll_h);
        oled.drawBox(124, scroll_y, 3, 10);
    }

    oled.setFont(u8g2_font_4x6_tr);
    if (in_air_mouse) {
        oled.drawStr(4, 63, "OK:ADJ L-OK:RESUM L-C:EXT");
    } else {
        oled.drawStr(4, 63, "OK:TOGGLE CANCEL:BACK");
    }

#if QWATCH_M5STICKS3
    if (isIpsColorMode()) {
        const char* labels[10] = {
            "SENSITIVITY", "DEAD ZONE", "ANTI-DEAD", "PRECISION",
            "YAW + ROLL", "SWAP X/Y", "INVERT X", "INVERT Y",
            "RECENTER GYRO", "START AIR MOUSE"
        };
        char v0[12], v1[12], v2[12];
        snprintf(v0, sizeof(v0), "%.2fx", airMouse.getSensitivityScale());
        snprintf(v1, sizeof(v1), "%.1f d", airMouse.getDeadZone());
        snprintf(v2, sizeof(v2), "%.1f d", airMouse.getAntiDeadZone());
        const char* vals[10] = {
            v0, v1, v2,
            airMouse.getPrecisionMode() ? "ON" : "OFF",
            airMouse.getCombinedYawRoll() ? "ON" : "OFF",
            airMouse.getSwapXY() ? "ON" : "OFF",
            airMouse.getInvX() ? "ON" : "OFF",
            airMouse.getInvY() ? "ON" : "OFF",
            ">", ">"
        };
        drawIpsStandardMenuImpl(in_air_mouse ? "MOUSE [PAUSED]" : "MOUSE SETTINGS", labels, total_items, sel, offset, nullptr, vals);
        setIpsFullFrameReady(true);
    }
#endif
}

void DisplayManager::drawAppGestureAi() {
    if (ui.getGestureAiViewMode() == 1) {
        drawAppGestureAiHud();
    } else {
        drawAppGestureAiSettings();
    }
}

void DisplayManager::drawAppGestureAiHud() {
    oled.setFont(u8g2_font_5x7_tr);
    if (gestureAi.isEnabled()) {
        oled.drawStr(2, 7, "GESTURE AI [ON]");
    } else {
        oled.drawStr(2, 7, "GESTURE AI [OFF]");
    }
    oled.drawLine(0, 9, 128, 9);

    GestureType g = gestureAi.getLastDetectedGesture();
    const char* g_name = gestureAi.getGestureName(g);
    uint8_t conf = gestureAi.getLastConfidence();

    // Detected Gesture Banner (inverted box if active gesture)
    oled.setFont(u8g2_font_6x10_tr);
    if (g != GestureType::NONE) {
        oled.drawBox(2, 12, 124, 16);
        oled.setDrawColor(0);
        int str_w = oled.getStrWidth(g_name);
        int str_x = (128 - str_w) / 2;
        oled.drawStr(str_x, 24, g_name);
        oled.setDrawColor(1);
    } else {
        oled.drawFrame(2, 12, 124, 16);
        int str_w = oled.getStrWidth("IDLE / READY");
        int str_x = (128 - str_w) / 2;
        oled.drawStr(str_x, 24, "IDLE / READY");
    }

    // Confidence Bar
    oled.setFont(u8g2_font_5x7_tr);
    char conf_str[16];
    snprintf(conf_str, sizeof(conf_str), "CONF: %u%%", (unsigned int)conf);
    oled.drawStr(4, 37, conf_str);
    oled.drawFrame(56, 31, 68, 7);
    int bar_w = (conf * 64) / 100;
    if (bar_w > 64) bar_w = 64;
    if (bar_w > 0) {
        oled.drawBox(58, 33, bar_w, 3);
    }

    // SIMD Latency & Rate
    char stat1[32];
    snprintf(stat1, sizeof(stat1), "SIMD: %uus  RATE: 50Hz", (unsigned int)gestureAi.getLastInferenceLatencyUs());
    oled.drawStr(4, 47, stat1);

    // Inferences count & Action
    char stat2[32];
    snprintf(stat2, sizeof(stat2), "INF: %lu  SENS: %s", (unsigned long)gestureAi.getInferenceCount(),
             gestureAi.getSensitivity() == GestureSensitivity::SENS_LOW ? "LOW" :
             gestureAi.getSensitivity() == GestureSensitivity::SENS_MEDIUM ? "MED" :
             gestureAi.getSensitivity() == GestureSensitivity::SENS_HIGH ? "HIGH" : "ULTRA");
    oled.drawStr(4, 55, stat2);

    // Footer
    oled.setFont(u8g2_font_4x6_tr);
    oled.drawStr(2, 63, "OK:ON/OFF  UP:SENS  C:CFG");

#if QWATCH_M5STICKS3
    if (isIpsColorMode()) {
        const UiThemePalette& th = getUiTheme(settingsManager.get().ips_palette_idx);
        s_ips_canvas.fillScreen(th.bg);
        drawIpsHeaderBar("GESTURE AI", gestureAi.isEnabled() ? "ON" : "OFF", th, gestureAi.isEnabled() ? th.good : th.alert);

        bool active_g = (g != GestureType::NONE);
        drawIpsBentoCard(8, 27, 224, 34, 9, active_g ? th.accent_primary : th.card, active_g ? th.accent_primary : th.card_border);
        s_ips_canvas.setFont(&fonts::Font4);
        s_ips_canvas.setTextDatum(MC_DATUM);
        s_ips_canvas.setTextColor(active_g ? th.bg : th.text_primary);
        s_ips_canvas.drawString(active_g ? g_name : "IDLE / READY", 120, 44);

        // Confidence Bar
        drawIpsBentoCard(8, 65, 224, 24, 7, th.card, th.card_border);
        s_ips_canvas.setFont(&fonts::Font0);
        s_ips_canvas.setTextDatum(ML_DATUM);
        s_ips_canvas.setTextColor(th.text_secondary);
        s_ips_canvas.drawString(conf_str, 16, 77);
        s_ips_canvas.fillRoundRect(78, 73, 144, 8, 3, th.dim);
        int cw = (conf * 144) / 100;
        if (cw > 144) cw = 144;
        if (cw > 0) s_ips_canvas.fillRoundRect(78, 73, cw, 8, 3, (conf >= 70) ? th.good : th.warn);

        // Telemetry & Footer
        s_ips_canvas.setTextColor(th.accent_secondary);
        s_ips_canvas.drawString(stat1, 10, 96);
        s_ips_canvas.setTextColor(th.accent_cute);
        s_ips_canvas.drawString(stat2, 10, 106);

        s_ips_canvas.setTextDatum(MC_DATUM);
        s_ips_canvas.setTextColor(th.text_secondary);
        s_ips_canvas.drawString("[OK] ON/OFF  [UP] SENS  [BACK] CFG", 120, 120);
        s_ips_canvas.setTextDatum(TL_DATUM);
        drawIpsBottomStrip(th);
        setIpsFullFrameReady(true);
    }
#endif
}

void DisplayManager::drawAppGestureAiSettings() {
    oled.setFont(u8g2_font_5x7_tr);
    oled.drawStr(2, 7, "GESTURE AI CFG");
    oled.drawLine(0, 9, 128, 9);

    int sel = ui.getGestureAiSelection();
    const int total_items = 11;

    char buf_master[32];
    snprintf(buf_master, sizeof(buf_master), "Master: %s", gestureAi.isEnabled() ? "ON" : "OFF");

    char buf_sens[32];
    snprintf(buf_sens, sizeof(buf_sens), "Sens: %s", gestureAi.getSensitivityName());

    char buf_wake[32];
    snprintf(buf_wake, sizeof(buf_wake), "Raise Wake: %s", gestureAi.isGestureEnabled(GestureType::RAISE_WAKE) ? "ON" : "OFF");

    char buf_flick[32];
    snprintf(buf_flick, sizeof(buf_flick), "Wrist Flick: %s", gestureAi.isGestureEnabled(GestureType::WRIST_FLICK) ? "ON" : "OFF");

    char buf_tap[32];
    snprintf(buf_tap, sizeof(buf_tap), "Double Tap: %s", gestureAi.isGestureEnabled(GestureType::DOUBLE_TAP) ? "ON" : "OFF");

    char buf_shake[32];
    snprintf(buf_shake, sizeof(buf_shake), "Shake Watch: %s", gestureAi.isGestureEnabled(GestureType::SHAKE) ? "ON" : "OFF");

    char buf_act_flick[32];
    snprintf(buf_act_flick, sizeof(buf_act_flick), "Flick: %s", gestureAi.getActionName(gestureAi.getGestureAction(GestureType::WRIST_FLICK)));

    char buf_act_tap[32];
    snprintf(buf_act_tap, sizeof(buf_act_tap), "Tap: %s", gestureAi.getActionName(gestureAi.getGestureAction(GestureType::DOUBLE_TAP)));

    char buf_act_shake[32];
    snprintf(buf_act_shake, sizeof(buf_act_shake), "Shake: %s", gestureAi.getActionName(gestureAi.getGestureAction(GestureType::SHAKE)));

    const char* items[total_items] = {
        buf_master,
        "Live Monitor >",
        buf_sens,
        buf_wake,
        buf_flick,
        buf_tap,
        buf_shake,
        buf_act_flick,
        buf_act_tap,
        buf_act_shake,
        "Reset Defaults"
    };

    int offset = (sel >= 4) ? sel - 3 : 0;
    oled.setFont(u8g2_font_6x10_tr);
    for (int i = offset; i < offset + 4 && i < total_items; i++) {
        int y = 22 + ((i - offset) * 10);
        if (i == sel) {
            oled.drawBox(2, y - 8, 120, 10);
            oled.setDrawColor(0);
            oled.drawStr(4, y, items[i]);
            oled.setDrawColor(1);
        } else {
            oled.drawStr(4, y, items[i]);
        }
    }

    if (total_items > 4) {
        int scroll_h = 36;
        int scroll_y = 13 + ((float)offset / (total_items - 4)) * (scroll_h - 10);
        oled.drawFrame(124, 13, 3, scroll_h);
        oled.drawBox(124, scroll_y, 3, 10);
    }

    oled.setFont(u8g2_font_4x6_tr);
    oled.drawStr(4, 63, "OK:TOGGLE/SEL CANCEL:BACK");

#if QWATCH_M5STICKS3
    if (isIpsColorMode()) {
        const char* labels[11] = {
            "MASTER AI", "LIVE MONITOR", "SENSITIVITY", "RAISE WAKE",
            "WRIST FLICK", "DOUBLE TAP", "SHAKE WATCH",
            "FLICK ACTION", "TAP ACTION", "SHAKE ACTION", "RESET DEFAULTS"
        };
        const char* vals[11] = {
            gestureAi.isEnabled() ? "ON" : "OFF",
            ">",
            gestureAi.getSensitivityName(),
            gestureAi.isGestureEnabled(GestureType::RAISE_WAKE) ? "ON" : "OFF",
            gestureAi.isGestureEnabled(GestureType::WRIST_FLICK) ? "ON" : "OFF",
            gestureAi.isGestureEnabled(GestureType::DOUBLE_TAP) ? "ON" : "OFF",
            gestureAi.isGestureEnabled(GestureType::SHAKE) ? "ON" : "OFF",
            gestureAi.getActionName(gestureAi.getGestureAction(GestureType::WRIST_FLICK)),
            gestureAi.getActionName(gestureAi.getGestureAction(GestureType::DOUBLE_TAP)),
            gestureAi.getActionName(gestureAi.getGestureAction(GestureType::SHAKE)),
            ">"
        };
        drawIpsStandardMenuImpl("GESTURE AI CFG", labels, total_items, sel, offset, nullptr, vals);
        setIpsFullFrameReady(true);
    }
#endif
}

void DisplayManager::drawAppMotion() {
    Imu6500SubApp sub = ui.getImuSubApp();
    if (sub == Imu6500SubApp::SUBAPP_MENU) {
        drawAppMotionMenu();
    } else if (sub == Imu6500SubApp::SUBAPP_AIRMOUSE) {
        if (airMouse.isMovementPaused()) {
            drawAppMouseSettings();
        } else {
            drawAppAirMouse();
        }
    } else if (sub == Imu6500SubApp::SUBAPP_MOUSE_SETTINGS) {
        drawAppMouseSettings();
    } else if (sub == Imu6500SubApp::SUBAPP_GESTURE_AI) {
        drawAppGestureAi();
    } else if (sub == Imu6500SubApp::SUBAPP_WIREFRAME_3D) {
        drawAppWireframe3D();
    } else {
        MotionState s = ui.getMotionState();
        if (s == MotionState::PAGE_LEVEL) {
            drawAppMotionLevel();
        } else if (s == MotionState::PAGE_DATA) {
            drawAppMotionData();
        } else if (s == MotionState::PAGE_SETTINGS) {
            drawAppMotionSettings();
        } else if (s == MotionState::PAGE_ORIENTATION_3D) {
            drawAppMotionOrientation3D();
        }
    }
}

void DisplayManager::drawAppMotionLevel() {
    OrientationData o = sensors.getOrientation();
    EnvironmentData env = sensors.getEnvData();

    float pitch = o.pitch;
    float roll = o.roll;
    float heading = o.yaw;

    const char* dirStr = "N";
    if (heading >= 337.5f || heading < 22.5f) dirStr = "N";
    else if (heading >= 22.5f && heading < 67.5f) dirStr = "NE";
    else if (heading >= 67.5f && heading < 112.5f) dirStr = "E";
    else if (heading >= 112.5f && heading < 157.5f) dirStr = "SE";
    else if (heading >= 157.5f && heading < 202.5f) dirStr = "S";
    else if (heading >= 202.5f && heading < 247.5f) dirStr = "SW";
    else if (heading >= 247.5f && heading < 292.5f) dirStr = "W";
    else if (heading >= 292.5f && heading < 337.5f) dirStr = "NW";

    oled.setFont(u8g2_font_4x6_tr);

    // Top Header: Heading (Left) and Altitude (Right)
    char hdgBuf[16];
    snprintf(hdgBuf, sizeof(hdgBuf), "%03d° %s", (int)heading, dirStr);
    oled.drawStr(2, 6, hdgBuf);

    char altBuf[16];
    snprintf(altBuf, sizeof(altBuf), "ALT %+.1fm", env.altitude);
    int altWidth = oled.getStrWidth(altBuf);
    oled.drawStr(126 - altWidth, 6, altBuf);

    int cx = 64;
    int cy = 34;

    // Top Bank Arc (Radius 28)
    int r_bank = 28;
    int bank_angles[] = {-60, -45, -30, -20, -10, 0, 10, 20, 30, 45, 60};
    for (int b : bank_angles) {
        float rad = (-90.0f + b) * PI / 180.0f;
        int x1 = cx + (int)(r_bank * cosf(rad));
        int y1 = cy + (int)(r_bank * sinf(rad));
        int tick_len = (b == 0 || b == -30 || b == 30 || b == -60 || b == 60) ? 3 : 2;
        int x2 = cx + (int)((r_bank - tick_len) * cosf(rad));
        int y2 = cy + (int)((r_bank - tick_len) * sinf(rad));
        oled.drawLine(x1, y1, x2, y2);
    }
    // Fixed Sky Pointer Triangle at top center (0° bank mark)
    oled.drawLine(cx - 2, cy - r_bank, cx, cy - r_bank + 3);
    oled.drawLine(cx + 2, cy - r_bank, cx, cy - r_bank + 3);

    // Roll Pointer Triangle along bank arc at angle (-roll)
    float roll_rad_ptr = (-90.0f - roll) * PI / 180.0f;
    int rpx = cx + (int)((r_bank - 2) * cosf(roll_rad_ptr));
    int rpy = cy + (int)((r_bank - 2) * sinf(roll_rad_ptr));
    oled.drawDisc(rpx, rpy, 1);

    // Dynamic Artificial Horizon & Pitch Ladder
    float pitch_scale = 0.8f;
    float roll_rad = roll * PI / 180.0f;

    float u_x = cosf(roll_rad);
    float u_y = sinf(roll_rad);
    float v_x = -sinf(roll_rad);
    float v_y = cosf(roll_rad);

    float pitch_offset = pitch * pitch_scale;
    float hc_x = cx - pitch_offset * v_x;
    float hc_y = cy + pitch_offset * v_y;

    int L_h = 38;
    int h_x1 = (int)(hc_x - L_h * u_x);
    int h_y1 = (int)(hc_y - L_h * u_y);
    int h_x2 = (int)(hc_x + L_h * u_x);
    int h_y2 = (int)(hc_y + L_h * u_y);
    oled.drawLine(h_x1, h_y1, h_x2, h_y2);

    int pitch_marks[] = {20, 10, -10, -20};
    for (int pm : pitch_marks) {
        float ladder_offset = (pitch - pm) * pitch_scale;
        float lc_x = cx - ladder_offset * v_x;
        float lc_y = cy + ladder_offset * v_y;

        if (lc_y < 8 || lc_y > 60 || lc_x < 10 || lc_x > 118) continue;

        int L_l = 10;
        int l_x1 = (int)(lc_x - L_l * u_x);
        int l_y1 = (int)(lc_y - L_l * u_y);
        int l_x2 = (int)(lc_x + L_l * u_x);
        int l_y2 = (int)(lc_y + L_l * u_y);

        oled.drawLine(l_x1, l_y1, l_x2, l_y2);

        int tick_dir = (pm > 0) ? 1 : -1;
        int t_x1 = l_x1 + (int)(3 * tick_dir * v_x);
        int t_y1 = l_y1 - (int)(3 * tick_dir * v_y);
        int t_x2 = l_x2 + (int)(3 * tick_dir * v_x);
        int t_y2 = l_y2 - (int)(3 * tick_dir * v_y);
        oled.drawLine(l_x1, l_y1, t_x1, t_y1);
        oled.drawLine(l_x2, l_y2, t_x2, t_y2);
    }

    // Fixed Center Aircraft Symbol `-[o]-`
    oled.drawDisc(cx, cy, 2);
    oled.drawLine(cx - 18, cy, cx - 6, cy);
    oled.drawLine(cx - 18, cy, cx - 18, cy + 3);
    oled.drawLine(cx + 6, cy, cx + 18, cy);
    oled.drawLine(cx + 18, cy, cx + 18, cy + 3);

    // Confirmation banner for ALT ZERO
    if (millis() - sensors.getLastAltZeroTime() < 1500) {
        oled.setDrawColor(0);
        oled.drawBox(32, 48, 64, 13);
        oled.setDrawColor(1);
        oled.drawFrame(32, 48, 64, 13);
        oled.drawStr(42, 57, "ALT ZERO");
    }

#if QWATCH_M5STICKS3
    if (isIpsColorMode()) {
        const UiThemePalette& th = getUiTheme(settingsManager.get().ips_palette_idx);
        s_ips_canvas.fillScreen(th.bg);
        s_ips_canvas.setTextSize(1);

        // Left Artificial Horizon Instrument (x=6..152, y=6..122)
        const int hcx = 79;
        const int hcy = 64;
        const int hr  = 54;
        drawIpsBentoCard(6, 6, 146, 116, 14, th.card, th.card_border);

        // Bank Arc
        for (int b : bank_angles) {
            float rad = (-90.0f + b) * 3.14159265f / 180.0f;
            int x1 = hcx + static_cast<int>(hr * cosf(rad));
            int y1 = hcy + static_cast<int>(hr * sinf(rad));
            int tlen = (b % 30 == 0) ? 7 : 4;
            int x2 = hcx + static_cast<int>((hr - tlen) * cosf(rad));
            int y2 = hcy + static_cast<int>((hr - tlen) * sinf(rad));
            s_ips_canvas.drawLine(x1, y1, x2, y2, (b == 0) ? th.warn : th.accent_secondary);
        }
        int irpx = hcx + static_cast<int>((hr - 4) * cosf(roll_rad_ptr));
        int irpy = hcy + static_cast<int>((hr - 4) * sinf(roll_rad_ptr));
        s_ips_canvas.fillSmoothCircle(irpx, irpy, 3, th.accent_cute);

        // Clipped Horizon Line & Pitch Ladder inside Horizon Card
        float ips_ps = 1.25f;
        float ihc_x = hcx - (pitch * ips_ps) * v_x;
        float ihc_y = hcy + (pitch * ips_ps) * v_y;
        int16_t hx0 = static_cast<int16_t>(ihc_x - 56.0f * u_x);
        int16_t hy0 = static_cast<int16_t>(ihc_y - 56.0f * u_y);
        int16_t hx1 = static_cast<int16_t>(ihc_x + 56.0f * u_x);
        int16_t hy1 = static_cast<int16_t>(ihc_y + 56.0f * u_y);
        if (cs_clip_line(hx0, hy0, hx1, hy1, 12, 12, 146, 116)) {
            s_ips_canvas.drawLine(hx0, hy0, hx1, hy1, th.good);
            s_ips_canvas.drawLine(hx0, hy0 + 1, hx1, hy1 + 1, th.good);
        }

        for (int pm : pitch_marks) {
            float loff = (pitch - pm) * ips_ps;
            float lcx = hcx - loff * v_x;
            float lcy = hcy + loff * v_y;
            int16_t lx0 = static_cast<int16_t>(lcx - 16.0f * u_x);
            int16_t ly0 = static_cast<int16_t>(lcy - 16.0f * u_y);
            int16_t lx1 = static_cast<int16_t>(lcx + 16.0f * u_x);
            int16_t ly1 = static_cast<int16_t>(lcy + 16.0f * u_y);
            if (cs_clip_line(lx0, ly0, lx1, ly1, 16, 16, 142, 112)) {
                s_ips_canvas.drawLine(lx0, ly0, lx1, ly1, (pm > 0) ? th.accent_secondary : th.warn);
            }
        }

        // Fixed Center Aircraft Reticle
        s_ips_canvas.fillSmoothCircle(hcx, hcy, 3, th.warn);
        s_ips_canvas.drawFastHLine(hcx - 24, hcy, 15, th.warn);
        s_ips_canvas.drawFastVLine(hcx - 24, hcy, 5, th.warn);
        s_ips_canvas.drawFastHLine(hcx + 9, hcy, 15, th.warn);
        s_ips_canvas.drawFastVLine(hcx + 24, hcy, 5, th.warn);

        // Right Telemetry Stack (x=158..234)
        drawIpsBentoCard(158, 6, 76, 35, 8, th.card, th.accent_secondary);
        s_ips_canvas.setFont(&fonts::Font0);
        s_ips_canvas.setTextDatum(MC_DATUM);
        s_ips_canvas.setTextColor(th.text_secondary);
        s_ips_canvas.drawString("HEADING", 196, 14);
        s_ips_canvas.setFont(&fonts::Font2);
        s_ips_canvas.setTextColor(th.accent_secondary);
        s_ips_canvas.drawString(hdgBuf, 196, 28);

        drawIpsBentoCard(158, 46, 76, 36, 8, th.card, th.accent_primary);
        char pr_buf[20];
        snprintf(pr_buf, sizeof(pr_buf), "P %+.0f", pitch);
        s_ips_canvas.setFont(&fonts::Font0);
        s_ips_canvas.setTextColor(th.text_primary);
        s_ips_canvas.drawString(pr_buf, 196, 56);
        snprintf(pr_buf, sizeof(pr_buf), "R %+.0f", roll);
        s_ips_canvas.setTextColor(th.accent_primary);
        s_ips_canvas.drawString(pr_buf, 196, 70);

        drawIpsBentoCard(158, 87, 76, 35, 8, th.card, th.good);
        s_ips_canvas.setTextColor(th.text_secondary);
        s_ips_canvas.drawString("ALTITUDE", 196, 95);
        s_ips_canvas.setFont(&fonts::Font2);
        s_ips_canvas.setTextColor(th.good);
        char a_short[16];
        snprintf(a_short, sizeof(a_short), "%+.1fm", env.altitude);
        s_ips_canvas.drawString(a_short, 196, 109);

        if (millis() - sensors.getLastAltZeroTime() < 1500) {
            s_ips_canvas.fillSmoothRoundRect(42, 92, 74, 20, 6, th.good);
            s_ips_canvas.setFont(&fonts::Font0);
            s_ips_canvas.setTextColor(th.bg);
            s_ips_canvas.drawString("ALT ZERO", 79, 102);
        }

        s_ips_canvas.setTextDatum(TL_DATUM);
        drawIpsBottomStrip(th);
        setIpsFullFrameReady(true);
    }
#endif
}

void DisplayManager::drawAppMotionData() {
    oled.setFont(u8g2_font_4x6_tr);

    OrientationData o = sensors.getOrientation();
    CalibratedSensorData cal = sensors.getCalData();
    EnvironmentData env = sensors.getEnvData();

    float heading = o.yaw;
    const char* dirStr = "N";
    if (heading >= 337.5f || heading < 22.5f) dirStr = "N";
    else if (heading >= 22.5f && heading < 67.5f) dirStr = "NE";
    else if (heading >= 67.5f && heading < 112.5f) dirStr = "E";
    else if (heading >= 112.5f && heading < 157.5f) dirStr = "SE";
    else if (heading >= 157.5f && heading < 202.5f) dirStr = "S";
    else if (heading >= 202.5f && heading < 247.5f) dirStr = "SW";
    else if (heading >= 247.5f && heading < 292.5f) dirStr = "W";
    else if (heading >= 292.5f && heading < 337.5f) dirStr = "NW";

    oled.drawStr(2, 8, "IMU6500 TELEMETRY");

    char buf[32];
    snprintf(buf, sizeof(buf), "ATT: P:%+.1f° R:%+.1f°", o.pitch, o.roll);
    oled.drawStr(2, 19, buf);

    snprintf(buf, sizeof(buf), "HDG: %03d° %s", (int)heading, dirStr);
    oled.drawStr(2, 28, buf);

    snprintf(buf, sizeof(buf), "ACC: X:%+.2f Y:%+.2f Z:%+.2f", cal.ax, cal.ay, cal.az);
    oled.drawStr(2, 37, buf);

    snprintf(buf, sizeof(buf), "GYR: X:%+.1f Y:%+.1f Z:%+.1f", cal.gx, cal.gy, cal.gz);
    oled.drawStr(2, 46, buf);

    snprintf(buf, sizeof(buf), "BME: %.1fhPa %.1fC", env.pressure, env.temperature);
    oled.drawStr(2, 55, buf);

    snprintf(buf, sizeof(buf), "ALT: %+.1fm (REF:%.1f)", env.altitude, sensors.getReferencePressure());
    oled.drawStr(2, 63, buf);

#if QWATCH_M5STICKS3
    if (isIpsColorMode()) {
        const UiThemePalette& th = getUiTheme(settingsManager.get().ips_palette_idx);
        s_ips_canvas.fillScreen(th.bg);
        char hdg_b[16];
        snprintf(hdg_b, sizeof(hdg_b), "%03d %s", (int)heading, dirStr);
        drawIpsHeaderBar("IMU6500 TELEMETRY", hdg_b, th, th.accent_secondary);

        char tbuf[48];
        drawIpsBentoCard(8, 27, 224, 21, 6, th.card, th.accent_primary);
        snprintf(tbuf, sizeof(tbuf), "ATTITUDE  P:%+.1f   R:%+.1f   Y:%03d", o.pitch, o.roll, (int)heading);
        s_ips_canvas.setFont(&fonts::Font0);
        s_ips_canvas.setTextDatum(ML_DATUM);
        s_ips_canvas.setTextColor(th.text_primary);
        s_ips_canvas.drawString(tbuf, 14, 37);

        drawIpsBentoCard(8, 51, 224, 21, 6, th.card, th.good);
        snprintf(tbuf, sizeof(tbuf), "ACCEL G   X:%+.2f  Y:%+.2f  Z:%+.2f", cal.ax, cal.ay, cal.az);
        s_ips_canvas.setTextColor(th.good);
        s_ips_canvas.drawString(tbuf, 14, 61);

        drawIpsBentoCard(8, 75, 224, 21, 6, th.card, th.warn);
        snprintf(tbuf, sizeof(tbuf), "GYRO d/s  X:%+.1f  Y:%+.1f  Z:%+.1f", cal.gx, cal.gy, cal.gz);
        s_ips_canvas.setTextColor(th.warn);
        s_ips_canvas.drawString(tbuf, 14, 85);

        drawIpsBentoCard(8, 99, 224, 22, 6, th.card, th.accent_cute);
        snprintf(tbuf, sizeof(tbuf), "ENV %.1fhPa  %.1fC  ALT %+.1fm", env.pressure, env.temperature, env.altitude);
        s_ips_canvas.setTextColor(th.accent_cute);
        s_ips_canvas.drawString(tbuf, 14, 110);

        s_ips_canvas.setTextDatum(TL_DATUM);
        drawIpsBottomStrip(th);
        setIpsFullFrameReady(true);
    }
#endif
}

void DisplayManager::drawAppMotionSettings() {
    oled.setFont(u8g2_font_6x10_tr);

    int sel = ui.getCompassMenuSelection();
    int offset = ui.getCompassMenuOffset();

    int y_pos = 18;
    for (int i = offset; i < offset + 4 && i < UICore::MOTION_MENU_ITEM_COUNT; i++) {
        if (i == sel) {
            oled.drawBox(2, y_pos - 8, 118, 9);
            oled.setDrawColor(0);
        }

        String label = ui.motion_menu_items[i];
        if (i == 4) {
            static const bool kImuFlags[8][4] = {
                {false, false, false, false},
                {true,  false, true,  false},
                {false, true,  true,  false},
                {true,  true,  false, false},
                {false, false, true,  true},
                {true,  false, false, true},
                {false, true,  false, true},
                {true,  true,  true,  true}
            };
            int p = 0;
            for (int k = 0; k < 8; k++) {
                if (kImuFlags[k][0] == sensors.getImuSwapXY() &&
                    kImuFlags[k][1] == sensors.getImuInvX() &&
                    kImuFlags[k][2] == sensors.getImuInvY() &&
                    kImuFlags[k][3] == sensors.getImuInvZ()) {
                    p = k;
                    break;
                }
            }
            label += " [" + String(p + 1) + "/8]";
        }
        else if (i == 5) label += sensors.getImuSwapXY() ? " [ON]" : " [OFF]";
        else if (i == 6) label += sensors.getImuInvX() ? " [ON]" : " [OFF]";
        else if (i == 7) label += sensors.getImuInvZ() ? " [ON]" : " [OFF]";

        oled.drawStr(4, y_pos, label.c_str());
        oled.setDrawColor(1);
        y_pos += 10;
    }

    int scroll_h = 36;
    int scroll_y = 12 + ((float)offset / (UICore::MOTION_MENU_ITEM_COUNT - 4)) * (scroll_h - 10);
    oled.drawFrame(123, 12, 3, scroll_h);
    oled.drawBox(123, scroll_y, 3, 10);

    oled.setFont(u8g2_font_4x6_tr);
    String stat = "IMU:" + String(sensors.isMpuOk() ? "OK" : "ERR") +
                  " MAG:" + String(sensors.isMagOk() ? "OK" : "ERR") +
                  " BME:" + String(sensors.isBmeOk() ? "OK" : "ERR");
    oled.drawStr(4, 58, stat.c_str());

#if QWATCH_M5STICKS3
    if (isIpsColorMode()) {
        String vals[UICore::MOTION_MENU_ITEM_COUNT];
        static const bool kImuFlags2[8][4] = {
            {false, false, false, false},
            {true,  false, true,  false},
            {false, true,  true,  false},
            {true,  true,  false, false},
            {false, false, true,  true},
            {true,  false, false, true},
            {false, true,  false, true},
            {true,  true,  true,  true}
        };
        int p = 0;
        for (int k = 0; k < 8; k++) {
            if (kImuFlags2[k][0] == sensors.getImuSwapXY() &&
                kImuFlags2[k][1] == sensors.getImuInvX() &&
                kImuFlags2[k][2] == sensors.getImuInvY() &&
                kImuFlags2[k][3] == sensors.getImuInvZ()) {
                p = k;
                break;
            }
        }
        vals[4] = "[" + String(p + 1) + "/8]";
        vals[5] = sensors.getImuSwapXY() ? "ON" : "OFF";
        vals[6] = sensors.getImuInvX() ? "ON" : "OFF";
        vals[7] = sensors.getImuInvZ() ? "ON" : "OFF";
        drawIpsStandardMenuImpl("MOTION SETTINGS", ui.motion_menu_items, UICore::MOTION_MENU_ITEM_COUNT, sel, offset, vals, nullptr);
        setIpsFullFrameReady(true);
    }
#endif
}

void DisplayManager::drawAppMotionOrientation3D() {
    int preset = ui.getImuOrientPreset();
    if (preset < 0 || preset >= 8) preset = 0;

    // Header banner
    oled.setFont(u8g2_font_5x7_tr);
    oled.drawBox(0, 0, 128, 10);
    oled.setDrawColor(0);
    oled.drawStr(10, 8, "3D IMU ORIENTATION");
    oled.setDrawColor(1);

    // 3D Projection center and scale
    const int cx = 27;
    const int cy = 34;
    const int scale = 14;

    auto project3D = [&](float x, float y, float z, int& px, int& py) {
        px = cx + (int)((y * 0.866f - x * 0.707f) * scale);
        py = cy + (int)((-x * 0.5f + y * 0.35f + z * 0.85f) * scale);
    };

    // Draw watch plate in 3D perspective
    int p1x, p1y, p2x, p2y, p3x, p3y, p4x, p4y;
    project3D(1.2f, -0.9f, 0.0f, p1x, p1y);
    project3D(1.2f,  0.9f, 0.0f, p2x, p2y);
    project3D(-1.2f, 0.9f, 0.0f, p3x, p3y);
    project3D(-1.2f, -0.9f, 0.0f, p4x, p4y);

    oled.drawLine(p1x, p1y, p2x, p2y);
    oled.drawLine(p2x, p2y, p3x, p3y);
    oled.drawLine(p3x, p3y, p4x, p4y);
    oled.drawLine(p4x, p4y, p1x, p1y);

    // 12H Forward indicator on plate
    int f1x, f1y;
    project3D(1.5f, 0.0f, 0.0f, f1x, f1y);
    oled.setFont(u8g2_font_4x6_tr);
    oled.drawStr(f1x - 5, f1y, "12H");

    // Origin hub
    oled.drawDisc(cx, cy, 1);

    // Vector definitions for the 8 IMU presets:
    struct ImuPresetDef {
        const char* name;
        const char* tag;
        float vx[3];
        float vy[3];
        float vz[3];
        const char* x_dir;
        const char* y_dir;
        const char* z_dir;
    };

    static const ImuPresetDef kPresets[8] = {
        {"X-FWD", "[FLIP]", { 1.0f,  0.0f,  0.0f}, { 0.0f,  1.0f,  0.0f}, { 0.0f,  0.0f,  1.0f}, "FWD",  "RGHT", "DOWN"},
        {"Y-FWD", "[FLIP]", { 0.0f, -1.0f,  0.0f}, { 1.0f,  0.0f,  0.0f}, { 0.0f,  0.0f,  1.0f}, "LEFT", "FWD",  "DOWN"},
        {"X-BCK", "[FLIP]", {-1.0f,  0.0f,  0.0f}, { 0.0f, -1.0f,  0.0f}, { 0.0f,  0.0f,  1.0f}, "BCK",  "LEFT", "DOWN"},
        {"Y-BCK", "[FLIP]", { 0.0f,  1.0f,  0.0f}, {-1.0f,  0.0f,  0.0f}, { 0.0f,  0.0f,  1.0f}, "RGHT", "BCK",  "DOWN"},
        {"X-FWD", "[NORM]", { 1.0f,  0.0f,  0.0f}, { 0.0f, -1.0f,  0.0f}, { 0.0f,  0.0f, -1.0f}, "FWD",  "LEFT", "UP"},
        {"Y-FWD", "[NORM]", { 0.0f,  1.0f,  0.0f}, { 1.0f,  0.0f,  0.0f}, { 0.0f,  0.0f, -1.0f}, "RGHT", "FWD",  "UP"},
        {"X-BCK", "[NORM]", {-1.0f,  0.0f,  0.0f}, { 0.0f,  1.0f,  0.0f}, { 0.0f,  0.0f, -1.0f}, "BCK",  "RGHT", "UP"},
        {"Y-BCK", "[NORM]", { 0.0f, -1.0f,  0.0f}, {-1.0f,  0.0f,  0.0f}, { 0.0f,  0.0f, -1.0f}, "LEFT", "BCK",  "UP"}
    };

    const ImuPresetDef& pdef = kPresets[preset];

    // Project and draw X, Y, Z vector arrows
    int vx_x, vx_y, vy_x, vy_y, vz_x, vz_y;
    project3D(pdef.vx[0], pdef.vx[1], pdef.vx[2], vx_x, vx_y);
    project3D(pdef.vy[0], pdef.vy[1], pdef.vy[2], vy_x, vy_y);
    project3D(pdef.vz[0], pdef.vz[1], pdef.vz[2], vz_x, vz_y);

    // Draw vector lines
    oled.drawLine(cx, cy, vx_x, vx_y);
    oled.drawLine(cx, cy, vy_x, vy_y);
    oled.drawLine(cx, cy, vz_x, vz_y);

    // Tip discs & labels
    oled.drawDisc(vx_x, vx_y, 1);
    oled.drawDisc(vy_x, vy_y, 1);
    oled.drawDisc(vz_x, vz_y, 1);

    oled.setFont(u8g2_font_4x6_tr);
    oled.drawStr(vx_x + (vx_x >= cx ? 2 : -6), vx_y + (vx_y >= cy ? 4 : -2), "X");
    oled.drawStr(vy_x + (vy_x >= cx ? 2 : -6), vy_y + (vy_y >= cy ? 4 : -2), "Y");
    oled.drawStr(vz_x + (vz_x >= cx ? 2 : -6), vz_y + (vz_y >= cy ? 5 : -2), "Z");

    // Vertical divider line
    oled.drawVLine(57, 12, 42);

    // Right-hand telemetry & preset card
    oled.setFont(u8g2_font_5x7_tr);
    char pbuf[20];
    snprintf(pbuf, sizeof(pbuf), "[%d/8] %s", preset + 1, pdef.name);
    oled.drawStr(60, 20, pbuf);

    oled.setFont(u8g2_font_4x6_tr);
    char axBuf[24];
    snprintf(axBuf, sizeof(axBuf), "+X: %s", pdef.x_dir);
    oled.drawStr(60, 28, axBuf);
    snprintf(axBuf, sizeof(axBuf), "+Y: %s", pdef.y_dir);
    oled.drawStr(60, 36, axBuf);
    snprintf(axBuf, sizeof(axBuf), "+Z: %s %s", pdef.z_dir, pdef.tag);
    oled.drawStr(60, 44, axBuf);

    // Live pitch & roll telemetry from previewed orientation
    OrientationData ori = sensors.getOrientation();
    char telemBuf[24];
    snprintf(telemBuf, sizeof(telemBuf), "P:%+03d\xb0 R:%+03d\xb0", (int)ori.pitch, (int)ori.roll);
    oled.drawStr(60, 52, telemBuf);

    // Bottom control hint
    oled.drawHLine(0, 55, 128);
    oled.drawStr(2, 63, "[OK]APPLY");
    oled.drawStr(68, 63, "[UP/DN]CYCLE");
}

// Cohen-Sutherland Line Clipping to prevent integer underflow / distortion in U8g2
static const int CS_INSIDE = 0; // 0000
static const int CS_LEFT   = 1; // 0001
static const int CS_RIGHT  = 2; // 0010
static const int CS_BOTTOM = 4; // 0100
static const int CS_TOP    = 8; // 1000

static int cs_compute_out_code(int16_t x, int16_t y, int16_t xmin, int16_t ymin, int16_t xmax, int16_t ymax) {
    int code = CS_INSIDE;
    if (x < xmin) code |= CS_LEFT;
    else if (x > xmax) code |= CS_RIGHT;
    if (y < ymin) code |= CS_TOP;
    else if (y > ymax) code |= CS_BOTTOM;
    return code;
}

static bool cs_clip_line(int16_t& x0, int16_t& y0, int16_t& x1, int16_t& y1, int16_t xmin, int16_t ymin, int16_t xmax, int16_t ymax) {
    int code0 = cs_compute_out_code(x0, y0, xmin, ymin, xmax, ymax);
    int code1 = cs_compute_out_code(x1, y1, xmin, ymin, xmax, ymax);
    bool accept = false;

    while (true) {
        if ((code0 | code1) == 0) {
            accept = true;
            break;
        } else if (code0 & code1) {
            break;
        } else {
            int16_t x = 0, y = 0;
            int outcodeOut = code0 ? code0 : code1;

            if (outcodeOut & CS_BOTTOM) {
                x = x0 + (int32_t)(x1 - x0) * (ymax - y0) / (y1 - y0);
                y = ymax;
            } else if (outcodeOut & CS_TOP) {
                x = x0 + (int32_t)(x1 - x0) * (ymin - y0) / (y1 - y0);
                y = ymin;
            } else if (outcodeOut & CS_RIGHT) {
                y = y0 + (int32_t)(y1 - y0) * (xmax - x0) / (x1 - x0);
                x = xmax;
            } else if (outcodeOut & CS_LEFT) {
                y = y0 + (int32_t)(y1 - y0) * (xmin - x0) / (x1 - x0);
                x = xmin;
            }

            if (outcodeOut == code0) {
                x0 = x;
                y0 = y;
                code0 = cs_compute_out_code(x0, y0, xmin, ymin, xmax, ymax);
            } else {
                x1 = x;
                y1 = y;
                code1 = cs_compute_out_code(x1, y1, xmin, ymin, xmax, ymax);
            }
        }
    }
    return accept;
}

void DisplayManager::drawAppWireframe3D() {
    bool full = ui.isFullScreen();

    if (!full) {
        // 1. Header Banner
        oled.setFont(u8g2_font_5x7_tf);
        char hdr[32];
        snprintf(hdr, sizeof(hdr), "3D: %s", wireframe3d.getModelName(wireframe3d.getModel()));
        oled.drawStr(2, 8, hdr);

        const char* modeStr = (wireframe3d.getControlMode() == WireframeControlMode::IMU_TILT) ? "[IMU TILT]" : "[AUTO SPIN]";
        oled.drawStr(72, 8, modeStr);
        oled.drawLine(0, 10, 128, 10);
    }

    // 2. Render 3D Wireframe Model Lines
    const Point2D* verts = wireframe3d.getProjectedVertices();
    const WireframeEdge* edges = wireframe3d.getEdges();
    size_t edge_count = wireframe3d.getEdgeCount();
    size_t vert_count = wireframe3d.getVertexCount();

    int16_t ymin = full ? 0 : 11;
    int16_t ymax = full ? 63 : 53;

    if (verts && edges && vert_count > 0) {
        for (size_t i = 0; i < edge_count; i++) {
            uint8_t v1 = edges[i].v1;
            uint8_t v2 = edges[i].v2;
            if (v1 < vert_count && v2 < vert_count) {
                int16_t x0 = verts[v1].x;
                int16_t y0 = verts[v1].y;
                int16_t x1 = verts[v2].x;
                int16_t y1 = verts[v2].y;
                if (cs_clip_line(x0, y0, x1, y1, 0, ymin, 127, ymax)) {
                    oled.drawLine(x0, y0, x1, y1);
                }
            }
        }
    }

    if (!full) {
        // 3. Telemetry Overlay (Euler Angles or Performance metrics)
        oled.drawLine(0, 54, 128, 54);
        oled.setFont(u8g2_font_4x6_tr);

        if (wireframe3d.isFpsDisplayEnabled()) {
            char perf[32];
            snprintf(perf, sizeof(perf), "%uus | %.0f FPS", wireframe3d.getRenderTimeUs(), wireframe3d.getFps());
            oled.drawStr(2, 62, perf);
        } else {
            char ang[32];
            snprintf(ang, sizeof(ang), "P:%+d R:%+d Y:%+d", wireframe3d.getPitch(), wireframe3d.getRoll(), wireframe3d.getYaw());
            oled.drawStr(2, 62, ang);
        }

        oled.drawStr(66, 62, "OK:MODE UP/DN:MDL");
    }

#if QWATCH_M5STICKS3
    if (isIpsColorMode()) {
        const UiThemePalette& th = getUiTheme(settingsManager.get().ips_palette_idx);
        s_ips_canvas.fillScreen(th.bg);
        s_ips_canvas.setTextSize(1);

        if (!full) {
            const char* mode_badge = (wireframe3d.getControlMode() == WireframeControlMode::IMU_TILT) ? "IMU TILT" : "AUTO SPIN";
            drawIpsHeaderBar(wireframe3d.getModelName(wireframe3d.getModel()), mode_badge, th, th.accent_primary);
        }

        const int16_t ips_ymin = full ? 2 : 25;
        const int16_t ips_ymax = full ? 126 : 108;
        if (verts && edges && vert_count > 0) {
            const uint16_t edge_cols[4] = {th.accent_primary, th.accent_secondary, th.accent_cute, th.warn};
            for (size_t i = 0; i < edge_count; i++) {
                uint8_t v1 = edges[i].v1;
                uint8_t v2 = edges[i].v2;
                if (v1 < vert_count && v2 < vert_count) {
                    int16_t ix0 = static_cast<int16_t>((verts[v1].x * 240) / 128);
                    int16_t iy0 = static_cast<int16_t>((verts[v1].y * 135) / 64);
                    int16_t ix1 = static_cast<int16_t>((verts[v2].x * 240) / 128);
                    int16_t iy1 = static_cast<int16_t>((verts[v2].y * 135) / 64);
                    if (cs_clip_line(ix0, iy0, ix1, iy1, 2, ips_ymin, 237, ips_ymax)) {
                        uint16_t ecol = edge_cols[i % 4];
                        s_ips_canvas.drawLine(ix0, iy0, ix1, iy1, ecol);
                    }
                }
            }
            for (size_t v = 0; v < vert_count; v++) {
                int16_t vx = static_cast<int16_t>((verts[v].x * 240) / 128);
                int16_t vy = static_cast<int16_t>((verts[v].y * 135) / 64);
                if (vx >= 2 && vx <= 237 && vy >= ips_ymin && vy <= ips_ymax) {
                    s_ips_canvas.fillCircle(vx, vy, 2, th.text_primary);
                }
            }
        }

        if (!full) {
            s_ips_canvas.fillSmoothRoundRect(6, 110, 228, 16, 5, th.bg_alt);
            s_ips_canvas.setFont(&fonts::Font0);
            s_ips_canvas.setTextDatum(ML_DATUM);
            s_ips_canvas.setTextColor(th.good);
            if (wireframe3d.isFpsDisplayEnabled()) {
                char perf[32];
                snprintf(perf, sizeof(perf), "%uus | %.0f FPS", wireframe3d.getRenderTimeUs(), wireframe3d.getFps());
                s_ips_canvas.drawString(perf, 12, 118);
            } else {
                char ang[32];
                snprintf(ang, sizeof(ang), "P:%+d R:%+d Y:%+d", wireframe3d.getPitch(), wireframe3d.getRoll(), wireframe3d.getYaw());
                s_ips_canvas.drawString(ang, 12, 118);
            }
            s_ips_canvas.setTextDatum(MR_DATUM);
            s_ips_canvas.setTextColor(th.accent_secondary);
            s_ips_canvas.drawString("OK:MODE  UP/DN:MDL", 228, 118);
        }

        s_ips_canvas.setTextDatum(TL_DATUM);
        drawIpsBottomStrip(th);
        setIpsFullFrameReady(true);
    }
#endif
}



void DisplayManager::drawAppIR() {
    IrSubmenu sub = ui.getIrSubmenu();
#if QWATCH_M5STICKS3
    auto drawIpsIrCard = [&](const char* title, const char* badge, uint16_t badge_col, const char* line1, const char* line2, const char* cta, uint16_t cta_col) {
        const UiThemePalette& th = getUiTheme(settingsManager.get().ips_palette_idx);
        s_ips_canvas.fillScreen(th.bg);
        drawIpsHeaderBar(title, badge, th, badge_col);
        s_ips_canvas.fillSmoothRoundRect(10, 28, 220, 92, 8, th.card);
        s_ips_canvas.drawRoundRect(10, 28, 220, 92, 8, badge_col);
        s_ips_canvas.setFont(&fonts::Font2);
        s_ips_canvas.setTextDatum(MC_DATUM);
        s_ips_canvas.setTextColor(th.text_primary);
        if (line1) s_ips_canvas.drawString(line1, 120, 48);
        s_ips_canvas.setFont(&fonts::Font0);
        s_ips_canvas.setTextColor(th.text_secondary);
        if (line2) s_ips_canvas.drawString(line2, 120, 68);
        if (cta) {
            s_ips_canvas.fillSmoothRoundRect(34, 86, 172, 22, 6, cta_col);
            s_ips_canvas.setFont(&fonts::Font0);
            s_ips_canvas.setTextColor(th.bg);
            s_ips_canvas.drawString(cta, 120, 97);
        }
        s_ips_canvas.setTextDatum(TL_DATUM);
        drawIpsBottomStrip(th);
        setIpsFullFrameReady(true);
    };
#endif

    switch (sub) {
        case IrSubmenu::MAIN: {
            drawStandardMenu("IR REMOTE", ui.ir_main_items, UICore::IR_MAIN_ITEM_COUNT, ui.getIrSelection(), ui.getIrScrollOffset());
            break;
        }
        case IrSubmenu::TV_B_GONE: {
            oled.setFont(u8g2_font_5x7_tr);
            oled.drawStr(2, 17, "TV-B-GONE POWER BLAST");
            oled.drawLine(0, 19, 128, 19);

            oled.setFont(u8g2_font_6x10_tr);
            if (irEngine.isTvBGoneRunning()) {
                oled.drawStr(4, 32, "STATUS: RUNNING...");
                char buf[32];
                snprintf(buf, sizeof(buf), "CODE %d/%d (%s)",
                         irEngine.getTvBGoneCurrentIndex(),
                         irEngine.getTvBGoneTotalCount(),
                         irEngine.getTvBGoneCurrentBrand().c_str());
                oled.drawStr(4, 44, buf);

                oled.drawFrame(4, 50, 120, 8);
                int pct = irEngine.getTvBGoneProgressPercent();
                if (pct > 0) oled.drawBox(4, 50, (pct * 120) / 100, 8);
            } else {
                oled.drawStr(4, 32, "STATUS: READY / IDLE");
                oled.drawStr(4, 46, "[OK]: START BLAST");
            }
#if QWATCH_M5STICKS3
            if (isIpsColorMode()) {
                const UiThemePalette& th = getUiTheme(settingsManager.get().ips_palette_idx);
                if (irEngine.isTvBGoneRunning()) {
                    s_ips_canvas.fillScreen(th.bg);
                    char badge[16];
                    int pct = irEngine.getTvBGoneProgressPercent();
                    snprintf(badge, sizeof(badge), "%d%% TX", pct);
                    drawIpsHeaderBar("TV-B-GONE", badge, th, th.alert);

                    s_ips_canvas.fillSmoothRoundRect(10, 28, 220, 92, 8, th.card);
                    s_ips_canvas.drawRoundRect(10, 28, 220, 92, 8, th.alert);
                    s_ips_canvas.fillSmoothRoundRect(20, 35, 76, 16, 4, th.alert);
                    s_ips_canvas.setFont(&fonts::Font0);
                    s_ips_canvas.setTextDatum(MC_DATUM);
                    s_ips_canvas.setTextColor(th.bg);
                    s_ips_canvas.drawString("BLASTING IR", 58, 43);

                    s_ips_canvas.setFont(&fonts::Font2);
                    s_ips_canvas.setTextDatum(TL_DATUM);
                    s_ips_canvas.setTextColor(th.text_primary);
                    s_ips_canvas.drawString(irEngine.getTvBGoneCurrentBrand().c_str(), 104, 35);

                    char cbuf[32];
                    snprintf(cbuf, sizeof(cbuf), "CODE %d / %d",
                             irEngine.getTvBGoneCurrentIndex(),
                             irEngine.getTvBGoneTotalCount());
                    s_ips_canvas.setFont(&fonts::Font0);
                    s_ips_canvas.setTextColor(th.warn);
                    s_ips_canvas.drawString(cbuf, 20, 62);

                    s_ips_canvas.fillRoundRect(20, 78, 200, 14, 5, th.bg_alt);
                    int fw = (pct * 196) / 100;
                    if (fw > 2) s_ips_canvas.fillRoundRect(22, 80, fw, 10, 4, th.alert);

                    s_ips_canvas.setTextColor(th.text_secondary);
                    s_ips_canvas.drawString("[CANCEL] ABORT BLAST", 20, 102);
                    drawIpsBottomStrip(th);
                    setIpsFullFrameReady(true);
                } else {
                    drawIpsIrCard("TV-B-GONE", "READY", th.good, "UNIVERSAL POWER BLAST", "CYCLES TV POWER OFF CODES", "[OK] START POWER BLAST", th.accent_primary);
                }
            }
#endif
            break;
        }
        case IrSubmenu::CUSTOM_IR: {
            drawStandardMenu("CUSTOM IR", ui.ir_custom_items, UICore::IR_CUSTOM_ITEM_COUNT, ui.getIrSelection(), ui.getIrScrollOffset());
            break;
        }
        case IrSubmenu::REMOTE_VIEW: {
            const IrRemoteFile& rem = ui.getIrActiveRemote();
            oled.setFont(u8g2_font_5x7_tr);
            String title = rem.name.length() > 0 ? rem.name : "IR REMOTE";
            oled.drawStr(2, 17, title.c_str());
            oled.drawLine(0, 19, 128, 19);

            oled.setFont(u8g2_font_6x10_tr);
            int count = rem.buttons.size();
            if (count == 0) {
                oled.drawStr(10, 36, "(NO BUTTONS)");
#if QWATCH_M5STICKS3
                if (isIpsColorMode()) {
                    const UiThemePalette& th = getUiTheme(settingsManager.get().ips_palette_idx);
                    drawIpsIrCard(title.c_str(), "EMPTY", th.warn, "NO IR BUTTONS SAVED", "USE IR READ OR QUICK REMOTE", "PRESS [CANCEL] TO GO BACK", th.accent_secondary);
                }
#endif
                break;
            }

            int sel = ui.getIrSelection();
            int offset = ui.getIrScrollOffset();
            int y_pos = 28;

            for (int i = offset; i < offset + 4 && i < count; i++) {
                if (i == sel) {
                    oled.drawBox(2, y_pos - 8, 118, 10);
                    oled.setDrawColor(0);
                    oled.drawStr(4, y_pos, rem.buttons[i].name.c_str());
                    String tStr = (rem.buttons[i].type == IrSignalType::PARSED) ? rem.buttons[i].protocol : "RAW";
                    int tw = oled.getStrWidth(tStr.c_str());
                    oled.drawStr(118 - tw, y_pos, tStr.c_str());
                    oled.setDrawColor(1);
                } else {
                    oled.drawStr(4, y_pos, rem.buttons[i].name.c_str());
                    String tStr = (rem.buttons[i].type == IrSignalType::PARSED) ? rem.buttons[i].protocol : "RAW";
                    int tw = oled.getStrWidth(tStr.c_str());
                    oled.drawStr(118 - tw, y_pos, tStr.c_str());
                }
                y_pos += 10;
            }

            if (count > 4) {
                int scroll_h = 36;
                int scroll_y = 20 + ((float)offset / (count - 4)) * (scroll_h - 10);
                oled.drawFrame(123, 20, 3, scroll_h);
                oled.drawBox(123, scroll_y, 3, 10);
            }
#if QWATCH_M5STICKS3
            if (isIpsColorMode()) {
                const UiThemePalette& th = getUiTheme(settingsManager.get().ips_palette_idx);
                s_ips_canvas.fillScreen(th.bg);
                char rbadge[16];
                snprintf(rbadge, sizeof(rbadge), "%d/%d TX", sel + 1, count);
                drawIpsHeaderBar(title.c_str(), rbadge, th, th.accent_primary);

                for (int r = 0; r < 4; r++) {
                    int idx = offset + r;
                    if (idx >= count) break;
                    int ry = 27 + r * 24;
                    bool is_sel = (idx == sel);
                    bool is_parsed = (rem.buttons[idx].type == IrSignalType::PARSED);
                    uint16_t pcol = is_parsed ? th.accent_secondary : th.accent_cute;

                    s_ips_canvas.fillSmoothRoundRect(6, ry, 218, 21, 7, is_sel ? th.card : th.bg_alt);
                    if (is_sel) s_ips_canvas.drawRoundRect(6, ry, 218, 21, 7, th.accent_primary);
                    s_ips_canvas.fillRoundRect(9, ry + 4, 3, 13, 1, pcol);

                    s_ips_canvas.setFont(&fonts::Font2);
                    s_ips_canvas.setTextDatum(ML_DATUM);
                    s_ips_canvas.setTextColor(is_sel ? th.text_primary : th.text_secondary);
                    s_ips_canvas.drawString(rem.buttons[idx].name.c_str(), 17, ry + 10);

                    String tStr = is_parsed ? rem.buttons[idx].protocol : "RAW";
                    s_ips_canvas.fillSmoothRoundRect(160, ry + 3, 58, 15, 5, is_sel ? pcol : th.bg);
                    s_ips_canvas.setFont(&fonts::Font0);
                    s_ips_canvas.setTextDatum(MC_DATUM);
                    s_ips_canvas.setTextColor(is_sel ? th.bg : pcol);
                    s_ips_canvas.drawString(tStr.c_str(), 189, ry + 10);
                }
                if (count > 4) {
                    s_ips_canvas.fillRoundRect(229, 28, 5, 92, 2, th.bg_alt);
                    int th_h = (92 * 4) / count;
                    if (th_h < 16) th_h = 16;
                    int th_y = 28 + ((offset * (92 - th_h)) / (count - 4));
                    s_ips_canvas.fillRoundRect(229, th_y, 5, th_h, 2, th.accent_primary);
                }
                s_ips_canvas.setTextDatum(TL_DATUM);
                drawIpsBottomStrip(th);
                setIpsFullFrameReady(true);
            }
#endif
            break;
        }
        case IrSubmenu::IR_READ:
        case IrSubmenu::IR_READ_WAIT:
        case IrSubmenu::IR_READ_RESULT: {
            oled.setFont(u8g2_font_5x7_tr);
            oled.drawStr(2, 17, "IR READ / DECODE");
            oled.drawLine(0, 19, 128, 19);

            oled.setFont(u8g2_font_6x10_tr);
            if (sub == IrSubmenu::IR_READ) {
                oled.drawStr(4, 34, "POINT REMOTE AT WATCH");
                oled.drawStr(4, 48, "[OK]: START LEARN");
#if QWATCH_M5STICKS3
                if (isIpsColorMode()) {
                    const UiThemePalette& th = getUiTheme(settingsManager.get().ips_palette_idx);
                    drawIpsIrCard("IR READ / DECODE", "RX IDLE", th.accent_secondary, "POINT REMOTE AT WATCH", "38 kHz DEMODULATOR READY", "[OK] START IR CAPTURE", th.accent_primary);
                }
#endif
            } else if (sub == IrSubmenu::IR_READ_WAIT) {
                oled.drawStr(4, 38, "LISTENING FOR IR...");
#if QWATCH_M5STICKS3
                if (isIpsColorMode()) {
                    const UiThemePalette& th = getUiTheme(settingsManager.get().ips_palette_idx);
                    drawIpsIrCard("IR READ / DECODE", "RX LIVE", th.good, "LISTENING FOR IR...", "PRESS ANY KEY ON TARGET REMOTE", "[CANCEL] STOP LISTENING", th.warn);
                }
#endif
            } else {
                const IrButton& b = ui.getIrCapturedButton();
                char buf[32];
                if (b.type == IrSignalType::PARSED) {
                    oled.drawStr(4, 28, ("PROTO: " + b.protocol).c_str());
                    snprintf(buf, sizeof(buf), "CMD  : 0x%04X", (uint32_t)b.command);
                    oled.drawStr(4, 40, buf);
                } else {
                    oled.drawStr(4, 28, "PROTO: UNKNOWN (RAW)");
                    snprintf(buf, sizeof(buf), "PULSES: %d", (int)b.raw_data.size());
                    oled.drawStr(4, 40, buf);
                }
                oled.drawStr(4, 54, "[OK]: TEST TRANSMIT");
#if QWATCH_M5STICKS3
                if (isIpsColorMode()) {
                    const UiThemePalette& th = getUiTheme(settingsManager.get().ips_palette_idx);
                    String l1 = (b.type == IrSignalType::PARSED) ? ("PROTO: " + b.protocol) : "PROTO: RAW TIMING";
                    drawIpsIrCard("IR CAPTURED!", "DECODED", th.good, l1.c_str(), buf, "[OK] TEST TRANSMIT", th.good);
                }
#endif
            }
            break;
        }
        case IrSubmenu::QUICK_REMOTE:
        case IrSubmenu::QUICK_REMOTE_BUILD:
        case IrSubmenu::QUICK_REMOTE_WAIT: {
            oled.setFont(u8g2_font_5x7_tr);
            oled.drawStr(2, 17, "QUICK REMOTE SETUP");
            oled.drawLine(0, 19, 128, 19);

            oled.setFont(u8g2_font_6x10_tr);
            if (sub == IrSubmenu::QUICK_REMOTE) {
                oled.drawStr(4, 34, "CREATE VIRTUAL REMOTE");
                oled.drawStr(4, 48, "[OK]: NAME REMOTE");
#if QWATCH_M5STICKS3
                if (isIpsColorMode()) {
                    const UiThemePalette& th = getUiTheme(settingsManager.get().ips_palette_idx);
                    drawIpsIrCard("QUICK REMOTE", "BUILDER", th.accent_cute, "CREATE VIRTUAL REMOTE", "LEARN & SAVE TO /ir/*.ir", "[OK] NAME NEW REMOTE", th.accent_primary);
                }
#endif
            } else if (sub == IrSubmenu::QUICK_REMOTE_BUILD) {
                const IrRemoteFile& rem = ui.getIrActiveRemote();
                char buf1[32], buf2[32];
                snprintf(buf1, sizeof(buf1), "REMOTE: %s", rem.name.c_str());
                oled.drawStr(4, 28, buf1);
                snprintf(buf2, sizeof(buf2), "BUTTONS: %d", (int)rem.buttons.size());
                oled.drawStr(4, 40, buf2);
                oled.drawStr(4, 54, "[OK]: ADD BUTTON");
#if QWATCH_M5STICKS3
                if (isIpsColorMode()) {
                    const UiThemePalette& th = getUiTheme(settingsManager.get().ips_palette_idx);
                    drawIpsIrCard("QUICK REMOTE", "ACTIVE", th.good, buf1, buf2, "[OK] ADD LEARNED BUTTON", th.accent_secondary);
                }
#endif
            } else {
                oled.drawStr(4, 34, "POINT REMOTE & PRESS");
                oled.drawStr(4, 48, "[WAITING SIGNAL...]");
#if QWATCH_M5STICKS3
                if (isIpsColorMode()) {
                    const UiThemePalette& th = getUiTheme(settingsManager.get().ips_palette_idx);
                    drawIpsIrCard("QUICK REMOTE", "RX WAIT", th.warn, "POINT REMOTE & PRESS", "CAPTURING BUTTON SIGNAL...", "[CANCEL] ABORT CAPTURE", th.warn);
                }
#endif
            }
            break;
        }
        case IrSubmenu::UNIVERSAL: {
            oled.setFont(u8g2_font_5x7_tr);
            oled.drawStr(2, 17, "UNIVERSAL REMOTES");
            oled.drawLine(0, 19, 128, 19);
            oled.setFont(u8g2_font_6x10_tr);
            oled.drawStr(4, 32, "CATEGORIES: TV / AC");
            oled.drawStr(4, 48, "[OK]: SEARCH CODES");
#if QWATCH_M5STICKS3
            if (isIpsColorMode()) {
                const UiThemePalette& th = getUiTheme(settingsManager.get().ips_palette_idx);
                drawIpsIrCard("UNIVERSAL IR", "DB", th.accent_primary, "CATEGORIES: TV / AC", "LOAD BUILT-IN DEVICE CODES", "[OK] SEARCH / LOAD CODES", th.accent_primary);
            }
#endif
            break;
        }
        case IrSubmenu::RECENT:
        case IrSubmenu::FAVORITES:
        case IrSubmenu::IR_FILES: {
            const char* title = (sub == IrSubmenu::RECENT) ? "RECENT IR SIGNALS"
                              : (sub == IrSubmenu::FAVORITES) ? "FAVORITE IR BUTTONS"
                              : "IR FILES (/ir)";
            const char* empty_msg = (sub == IrSubmenu::RECENT) ? "(NO RECENT SIGNALS)"
                                  : (sub == IrSubmenu::FAVORITES) ? "(NO FAVORITES)"
                                  : "(NO .IR FILES)";

            std::vector<String> list;
            if (sub == IrSubmenu::RECENT) {
                list = irEngine.getRecentList();
            } else if (sub == IrSubmenu::FAVORITES) {
                list = irEngine.getFavoritesList();
            } else {
                const std::vector<String>& raw_files = ui.getIrFileList();
                list.reserve(raw_files.size());
                for (size_t i = 0; i < raw_files.size(); i++) {
                    String fname = raw_files[i];
                    int slash = fname.lastIndexOf('/');
                    if (slash >= 0) fname = fname.substring(slash + 1);
                    list.push_back(fname);
                }
            }

            oled.setFont(u8g2_font_5x7_tr);
            oled.drawStr(2, 17, title);
            oled.drawLine(0, 19, 128, 19);

            int count = (int)list.size();
            oled.setFont(u8g2_font_6x10_tr);
            if (count == 0) {
                oled.drawStr(10, 36, empty_msg);
#if QWATCH_M5STICKS3
                if (isIpsColorMode()) {
                    const UiThemePalette& th = getUiTheme(settingsManager.get().ips_palette_idx);
                    drawIpsIrCard(title, "0 ITEM", th.text_secondary, empty_msg, "SAVE OR SEND IR SIGNALS FIRST", "[CANCEL] BACK TO MENU", th.accent_secondary);
                }
#endif
                break;
            }

            int sel = ui.getIrSelection();
            int offset = ui.getIrScrollOffset();
            int y_pos = 28;
            for (int i = offset; i < offset + 4 && i < count; i++) {
                if (i == sel) {
                    oled.drawBox(2, y_pos - 8, 118, 10);
                    oled.setDrawColor(0);
                    oled.drawStr(4, y_pos, list[i].c_str());
                    oled.setDrawColor(1);
                } else {
                    oled.drawStr(4, y_pos, list[i].c_str());
                }
                y_pos += 10;
            }
#if QWATCH_M5STICKS3
            if (isIpsColorMode()) {
                std::vector<const char*> c_items(count);
                for (int i = 0; i < count; i++) c_items[i] = list[i].c_str();
                drawIpsStandardMenuImpl(title, c_items.data(), count, sel, offset, nullptr, nullptr);
                setIpsFullFrameReady(true);
            }
#endif
            break;
        }
        case IrSubmenu::IR_LAB: {
            drawStandardMenu("IR SIGNAL LAB", ui.ir_lab_items, UICore::IR_LAB_ITEM_COUNT, ui.getIrSelection(), ui.getIrScrollOffset());
            oled.setFont(u8g2_font_4x6_tr);
            char lab_buf[40] = "OK:RUN TEST";
            bool lab_active = irEngine.isCarrierTestActive();
            if (lab_active) {
                snprintf(lab_buf, sizeof(lab_buf), "CARRIER %d Hz ON", (int)irEngine.getCarrierFreq());
                char obuf[44];
                snprintf(obuf, sizeof(obuf), "[%s]", lab_buf);
                oled.drawStr(4, 62, obuf);
            } else {
                String status = irEngine.getLastLabStatus();
                if (status.length() > 0 && status != "IDLE") {
                    snprintf(lab_buf, sizeof(lab_buf), "%.34s", status.c_str());
                    char obuf[44];
                    snprintf(obuf, sizeof(obuf), "[%s]", lab_buf);
                    oled.drawStr(4, 62, obuf);
                } else {
                    oled.drawStr(4, 62, "OK:RUN TEST CANCEL:BACK");
                }
            }
#if QWATCH_M5STICKS3
            if (isIpsColorMode()) {
                const UiThemePalette& th = getUiTheme(settingsManager.get().ips_palette_idx);
                uint16_t pill_col = lab_active ? th.alert : th.accent_secondary;
                s_ips_canvas.fillSmoothRoundRect(68, 123, 166, 11, 3, pill_col);
                s_ips_canvas.setFont(&fonts::Font0);
                s_ips_canvas.setTextDatum(MC_DATUM);
                s_ips_canvas.setTextColor(th.bg);
                s_ips_canvas.drawString(lab_buf, 151, 128);
                s_ips_canvas.setTextDatum(TL_DATUM);
                setIpsFullFrameReady(true);
            }
#endif
            break;
        }
    }
}


void DisplayManager::drawBatteryPageHud() {
    int pct = battery.readPercentage();
    float vol = battery.readVoltage();
    PowerProfile profile = powerManager.getProfile();

    // Title bar
    oled.setFont(u8g2_font_5x7_tr);
    oled.drawStr(2, 7, "POWER COCKPIT [1/5]");
    oled.drawLine(0, 9, 128, 9);

    // Battery outline & tip
    oled.drawFrame(4, 14, 46, 20);
    oled.drawBox(50, 19, 3, 10);

    // Fill gauge
    int fill_w = (pct * 40) / 100;
    if (fill_w > 0) {
        oled.drawBox(7, 17, fill_w, 14);
    }

    // Percentage & Voltage
    oled.setFont(u8g2_font_ncenB10_tr);
    char pct_buf[16];
    snprintf(pct_buf, sizeof(pct_buf), "%d%%", pct);
    oled.drawStr(58, 25, pct_buf);

    oled.setFont(u8g2_font_5x7_tr);
    char vol_buf[16];
    snprintf(vol_buf, sizeof(vol_buf), "%.2fV", vol);
    oled.drawStr(58, 34, vol_buf);

    char temp_buf[16];
    snprintf(temp_buf, sizeof(temp_buf), "%.1f\260C", battery.getCoreTemperature());
    oled.drawStr(94, 34, temp_buf);

    // Profile & Runtime estimate
    oled.setFont(u8g2_font_6x10_tr);
    char est_buf[24];
    char run_str[16];
    powerManager.formatRuntimeEstimate(run_str, sizeof(run_str), vol, pct);
    snprintf(est_buf, sizeof(est_buf), "EST: %s", run_str);
    oled.drawStr(4, 46, est_buf);

    // Active profile badge
    const char* prof_name = powerManager.getProfileNameCStr(profile);
    char prof_buf[32];
    snprintf(prof_buf, sizeof(prof_buf), "MODE: [%s]", prof_name);
    oled.setFont(u8g2_font_5x7_tr);
    oled.drawStr(4, 55, prof_buf);

    // Bottom navigation hint
    oled.setFont(u8g2_font_4x6_tr);
    oled.drawStr(4, 63, "[DN] PROFILES  [OK] REFRESH");

#if QWATCH_M5STICKS3
    if (isIpsColorMode()) {
        const UiThemePalette& th = getUiTheme(settingsManager.get().ips_palette_idx);
        s_ips_canvas.fillScreen(th.bg);
        drawIpsHeaderBar("POWER COCKPIT", "1/5", th, th.good);

        bool chg = (M5.Power.isCharging() == m5::Power_Class::is_charging);
        uint16_t bcol = chg ? th.good : ((pct <= 20) ? th.alert : ((pct <= 45) ? th.warn : th.good));

        // Left Radial SoC Arc Gauge Card
        drawIpsBentoCard(8, 27, 94, 72, 12, th.card, bcol);
        const int arc_cx = 55;
        const int arc_cy = 58;
        s_ips_canvas.fillArc(arc_cx, arc_cy, 20, 26, 0, 360, th.dim);
        drawIpsArcSweep(arc_cx, arc_cy, 20, 26, 270, (pct * 360) / 100, bcol);
        s_ips_canvas.setFont(&fonts::Font2);
        s_ips_canvas.setTextDatum(MC_DATUM);
        s_ips_canvas.setTextColor(th.text_primary);
        s_ips_canvas.drawString(pct_buf, arc_cx, arc_cy);
        s_ips_canvas.setFont(&fonts::Font0);
        s_ips_canvas.setTextColor(bcol);
        s_ips_canvas.drawString(chg ? "CHARGING" : "BATTERY", arc_cx, 90);

        // Right Telemetry Cards
        drawIpsBentoCard(108, 27, 124, 22, 6, th.card, th.card_border);
        s_ips_canvas.setFont(&fonts::Font2);
        s_ips_canvas.setTextDatum(ML_DATUM);
        s_ips_canvas.setTextColor(th.accent_secondary);
        s_ips_canvas.drawString(vol_buf, 115, 38);
        s_ips_canvas.setTextDatum(MR_DATUM);
        s_ips_canvas.setTextColor(th.warn);
        char t_ips[16];
        snprintf(t_ips, sizeof(t_ips), "%.1fC", battery.getCoreTemperature());
        s_ips_canvas.drawString(t_ips, 225, 38);

        drawIpsBentoCard(108, 52, 124, 22, 6, th.card, th.accent_secondary);
        s_ips_canvas.setFont(&fonts::Font0);
        s_ips_canvas.setTextDatum(ML_DATUM);
        s_ips_canvas.setTextColor(th.text_secondary);
        s_ips_canvas.drawString("EST", 115, 63);
        s_ips_canvas.setFont(&fonts::Font2);
        s_ips_canvas.setTextDatum(MR_DATUM);
        s_ips_canvas.setTextColor(th.accent_secondary);
        s_ips_canvas.drawString(run_str, 225, 63);

        drawIpsBentoCard(108, 77, 124, 22, 6, th.card, th.accent_primary);
        s_ips_canvas.setFont(&fonts::Font0);
        s_ips_canvas.setTextDatum(ML_DATUM);
        s_ips_canvas.setTextColor(th.text_secondary);
        s_ips_canvas.drawString("MODE", 115, 88);
        drawIpsValueBadge(225, 88, prof_name, th, true);

        s_ips_canvas.fillSmoothRoundRect(8, 104, 224, 19, 6, th.bg_alt);
        s_ips_canvas.setFont(&fonts::Font0);
        s_ips_canvas.setTextDatum(MC_DATUM);
        s_ips_canvas.setTextColor(th.text_secondary);
        s_ips_canvas.drawString("[DN] PROFILES   [OK] REFRESH", 120, 113);
        s_ips_canvas.setTextDatum(TL_DATUM);
        drawIpsBottomStrip(th);
        setIpsFullFrameReady(true);
    }
#endif
}

void DisplayManager::drawBatteryPageProfiles() {
    int sel = ui.getBatterySelection();
    int off = ui.getBatteryScrollOffset();
    PowerProfile active_p = powerManager.getProfile();

    const char* items[4] = {
        "1. PERFORMANCE",
        "2. BALANCED",
        "3. ENDURANCE",
        "4. CUSTOM LAB"
    };

    String vals[4];
    char est_buf[16];
    if (active_p == PowerProfile::PERFORMANCE) {
        vals[0] = "[ACTIVE]";
    } else {
        powerManager.formatProfileRuntimeEstimate(PowerProfile::PERFORMANCE, est_buf, sizeof(est_buf));
        vals[0] = est_buf;
    }
    if (active_p == PowerProfile::BALANCED) {
        vals[1] = "[ACTIVE]";
    } else {
        powerManager.formatProfileRuntimeEstimate(PowerProfile::BALANCED, est_buf, sizeof(est_buf));
        vals[1] = est_buf;
    }
    if (active_p == PowerProfile::ENDURANCE) {
        vals[2] = "[ACTIVE]";
    } else {
        powerManager.formatProfileRuntimeEstimate(PowerProfile::ENDURANCE, est_buf, sizeof(est_buf));
        vals[2] = est_buf;
    }
    vals[3] = (active_p == PowerProfile::CUSTOM) ? "[ACTIVE]" : "--";

    drawStandardMenu("POWER PROFILES [2/5]", items, 4, sel, off, vals);
}

void DisplayManager::drawBatteryPageSleep() {
    int sel = ui.getBatterySelection();
    int off = ui.getBatteryScrollOffset();
    SettingsData& s = settingsManager.get();

    const char* items[4] = {
        "Sleep Mode",
        "24/7 Steps",
        "Raise-Wake",
        "Screen Lock"
    };

    String vals[4];
    vals[0] = powerManager.getSleepEngineNameCStr(powerManager.getSleepEngine());
    vals[1] = powerManager.isPedometer247Enabled() ? "ON" : "OFF";
    vals[2] = s.raise_to_wake ? "ON" : "OFF";
    vals[3] = DISPLAY_TIMEOUT_OPTIONS[s.display_timeout_idx];

    drawStandardMenu("SLEEP ENGINE [3/5]", items, 4, sel, off, vals);
}

void DisplayManager::drawBatteryPagePeripherals() {
    int sel = ui.getBatterySelection();
    int off = ui.getBatteryScrollOffset();

    const char* items[4] = {
        "Radio Cut",
        "RGB LED",
        "Audio/Chime",
        "Low-Bat Cut"
    };

    String vals[4];
    vals[0] = powerManager.isEcoRadioCutEnabled() ? "AUTO-OFF" : "ALWAYS ON";
    vals[1] = powerManager.isEcoLedBlockEnabled() ? "BLOCKED" : "ALLOWED";
    vals[2] = powerManager.isEcoAudioMuteEnabled() ? "ECO MUTE" : "NORMAL";
    vals[3] = "3.20V";

    drawStandardMenu("PERIPHERALS [4/5]", items, 4, sel, off, vals);
}

void DisplayManager::drawBatteryPageUlp() {
    UlpTelemetry t = powerManager.getUlpTelemetry();
    bool enabled = powerManager.isUlpEnabled();

    oled.setFont(u8g2_font_5x7_tr);
    oled.drawStr(2, 7, "ULP RISC-V COP [5/5]");
    oled.drawLine(0, 9, 128, 9);

    oled.setFont(u8g2_font_6x10_tr);
    char line1[32];
    snprintf(line1, sizeof(line1), "SENTRY: %s", enabled ? "[ON] ACTIVE" : "[OFF] STANDBY");
    oled.drawStr(4, 21, line1);

    char line2[32];
    snprintf(line2, sizeof(line2), "RTC RAM: %u / 8192B", (unsigned)t.rtc_mem_used_bytes);
    oled.drawStr(4, 33, line2);

    char line3[32];
    snprintf(line3, sizeof(line3), "TRIGGERS: %lu", (unsigned long)t.wake_count);
    oled.drawStr(4, 45, line3);

    oled.setFont(u8g2_font_5x7_tr);
    oled.drawStr(4, 55, "[OK] TOGGLE ON / OFF");

    oled.setFont(u8g2_font_4x6_tr);
    oled.drawStr(4, 63, "[UP] PERIPH  [CANCEL] HUD");

#if QWATCH_M5STICKS3
    if (isIpsColorMode()) {
        const UiThemePalette& th = getUiTheme(settingsManager.get().ips_palette_idx);
        s_ips_canvas.fillScreen(th.bg);
        drawIpsHeaderBar("ULP RISC-V COP", "5/5", th, enabled ? th.good : th.warn);

        drawIpsBentoCard(8, 27, 224, 22, 7, th.card, enabled ? th.good : th.card_border);
        s_ips_canvas.setFont(&fonts::Font2);
        s_ips_canvas.setTextDatum(ML_DATUM);
        s_ips_canvas.setTextColor(th.text_primary);
        s_ips_canvas.drawString("ULP SENTRY", 16, 38);
        drawIpsValueBadge(224, 38, enabled ? "ON" : "OFF", th, true);

        drawIpsBentoCard(8, 53, 224, 22, 7, th.card, th.accent_secondary);
        s_ips_canvas.setFont(&fonts::Font2);
        s_ips_canvas.setTextDatum(ML_DATUM);
        s_ips_canvas.setTextColor(th.text_primary);
        s_ips_canvas.drawString("RTC RAM", 16, 64);
        char rbuf[24];
        snprintf(rbuf, sizeof(rbuf), "%u/8192B", (unsigned)t.rtc_mem_used_bytes);
        drawIpsValueBadge(224, 64, rbuf, th, true);

        drawIpsBentoCard(8, 79, 224, 22, 7, th.card, th.accent_cute);
        s_ips_canvas.setFont(&fonts::Font2);
        s_ips_canvas.setTextDatum(ML_DATUM);
        s_ips_canvas.setTextColor(th.text_primary);
        s_ips_canvas.drawString("WAKE TRIGGERS", 16, 90);
        char wbuf[16];
        snprintf(wbuf, sizeof(wbuf), "%lu", (unsigned long)t.wake_count);
        drawIpsValueBadge(224, 90, wbuf, th, true);

        s_ips_canvas.fillSmoothRoundRect(8, 105, 224, 18, 6, th.bg_alt);
        s_ips_canvas.setFont(&fonts::Font0);
        s_ips_canvas.setTextDatum(MC_DATUM);
        s_ips_canvas.setTextColor(th.accent_secondary);
        s_ips_canvas.drawString("[OK] TOGGLE   [UP] PERIPH   [BACK] HUD", 120, 114);
        s_ips_canvas.setTextDatum(TL_DATUM);
        drawIpsBottomStrip(th);
        setIpsFullFrameReady(true);
    }
#endif
}

void DisplayManager::drawAppBattery() {
    int page = ui.getBatteryPage();
    switch (page) {
        case 0: drawBatteryPageHud(); break;
        case 1: drawBatteryPageProfiles(); break;
        case 2: drawBatteryPageSleep(); break;
        case 3: drawBatteryPagePeripherals(); break;
        case 4: drawBatteryPageUlp(); break;
        default: drawBatteryPageHud(); break;
    }
}

void DisplayManager::drawAppLED() {
    String vals[UICore::LED_MENU_ITEM_COUNT];
    vals[0] = ledManager.isMasterSwitchOn() ? "ON" : "OFF";
    LedMode m = ledManager.getMode();
    if (m == LedMode::OFF) vals[1] = "OFF";
    else if (m == LedMode::SOLID) vals[1] = "SOLID";
    else if (m == LedMode::BREATHING) vals[1] = "BREATH";
    else if (m == LedMode::RAINBOW) vals[1] = "RNBW";
    else if (m == LedMode::COMPASS_SYNC) vals[1] = "SYNC";
    else vals[1] = "SYS";
    vals[2] = String(ledManager.getBrightness());
    vals[3] = "COLOR";
    vals[4] = "BURST";
    vals[5] = "RESET";

    drawStandardMenu("LED CONTROL", ui.led_menu_items, UICore::LED_MENU_ITEM_COUNT, ui.getLedMenuSelection(), ui.getLedMenuOffset(), vals);
}




void DisplayManager::drawAppAbout() {
    oled.setFont(u8g2_font_5x7_tr);
    oled.drawStr(10, 25, "ID: 007 Q-WATCH");
    oled.drawStr(10, 35, "CORE: ESP32-S3 S-MINI");
    oled.drawStr(10, 45, "VER: FIRST LIGHT v0.1");
}

void DisplayManager::drawFileManager() {
    drawTopStatusBar();

    String path = ui.getFmCurrentPath();
    oled.setFont(u8g2_font_5x7_tf);
    oled.drawStr(0, 18, path.c_str());
    oled.drawHLine(0, 21, 128);

    int count = ui.getFmEntryCount();
    bool isRoot = (path == "/");
    int total_items = count + (isRoot ? 2 : 0);

    if (total_items == 0) {
        oled.setFont(u8g2_font_6x10_tf);
        oled.drawStr(10, 40, "(Empty)");
        return;
    }

    const struct FileInfo* entries = ui.getFmEntries();
    int sel = ui.getFmSelection();
    int offset = ui.getFmScrollOffset();

    for (int i = 0; i < 4; i++) {
        int idx = offset + i;
        if (idx >= total_items) break;

        int y = 31 + (i * 10);

        if (idx == sel) {
            oled.drawStr(0, y, ">");
        }

        String displayName;
        if (isRoot && idx == count) {
            displayName = "STORAGE INFO";
        } else if (isRoot && idx == count + 1) {
            displayName = fileManager.isSdMounted() ? "[UNMOUNT SD]" : "[MOUNT SD]";
        } else {
            displayName = entries[idx].name;
            if (entries[idx].isDir) {
                displayName += "/";
            }
        }

        oled.drawStr(10, y, displayName.c_str());

        if (!isRoot || idx < count) {
            if (!entries[idx].isDir) {
                char sizeStr[16];
                snprintf(sizeStr, sizeof(sizeStr), "%u B", entries[idx].size);
                int sw = oled.getStrWidth(sizeStr);
                oled.drawStr(128 - sw, y, sizeStr);
            }
        }
    }

    if (ui.isFmContextMenu()) {
        oled.setDrawColor(0);
        oled.drawBox(14, 11, 100, 50);
        oled.setDrawColor(1);
        oled.drawFrame(14, 11, 100, 50);
        oled.setFont(u8g2_font_4x6_tr);
        oled.drawStr(44, 18, "ACTIONS");
        oled.drawHLine(14, 20, 100);

        int c_sel = ui.getFmContextSelection();
        bool hasCut = (ui.getFmMoveSource().length() > 0);
        const char* c_items[5] = {
            "OPEN",
            "RENAME",
            hasCut ? "PASTE HERE" : "MOVE",
            "DELETE",
            "PROPERTIES"
        };
        oled.setFont(u8g2_font_5x7_tf);
        for (int i = 0; i < 5; i++) {
            int cy = 28 + (i * 8);
            if (i == c_sel) {
                oled.drawBox(16, cy - 6, 96, 8);
                oled.setDrawColor(0);
                oled.drawStr(18, cy, c_items[i]);
                oled.setDrawColor(1);
            } else {
                oled.drawStr(18, cy, c_items[i]);
            }
        }
    } else if (ui.isFmDeleteConfirm()) {
        oled.setDrawColor(0);
        oled.drawBox(8, 20, 112, 38);
        oled.setDrawColor(1);
        oled.drawFrame(8, 20, 112, 38);
        oled.setFont(u8g2_font_5x7_tf);
        oled.drawStr(22, 33, "DELETE ITEM?");
        oled.drawStr(14, 47, "[OK] YES  [CANC] NO");
    } else if (ui.isFmProperties()) {
        oled.setDrawColor(0);
        oled.drawBox(10, 11, 108, 50);
        oled.setDrawColor(1);
        oled.drawFrame(10, 11, 108, 50);
        oled.setFont(u8g2_font_4x6_tr);
        oled.drawStr(40, 18, "PROPERTIES");
        oled.drawHLine(10, 20, 108);

        int cur_sel = ui.getFmSelection();
        if (cur_sel < ui.getFmEntryCount()) {
            const struct FileInfo* f_entries = ui.getFmEntries();
            char pName[32];
            snprintf(pName, sizeof(pName), "N: %.14s", f_entries[cur_sel].name.c_str());
            oled.drawStr(14, 28, pName);

            char pType[32];
            snprintf(pType, sizeof(pType), "T: %s", f_entries[cur_sel].isDir ? "DIRECTORY" : "FILE");
            oled.drawStr(14, 37, pType);

            char pSize[32];
            if (f_entries[cur_sel].isDir) snprintf(pSize, sizeof(pSize), "S: -");
            else snprintf(pSize, sizeof(pSize), "S: %u B", (unsigned int)f_entries[cur_sel].size);
            oled.drawStr(14, 46, pSize);
        }
        oled.drawStr(34, 56, "[OK/CANCEL]");
    }

#if QWATCH_M5STICKS3
    if (isIpsColorMode()) {
        const UiThemePalette& th = getUiTheme(settingsManager.get().ips_palette_idx);
        s_ips_canvas.fillScreen(th.bg);
        s_ips_canvas.setTextSize(1);

        char fm_badge[16];
        snprintf(fm_badge, sizeof(fm_badge), fileManager.isSdMounted() ? "SD+LFS" : "LFS");
        drawIpsHeaderBar(path.c_str(), fm_badge, th, fileManager.isSdMounted() ? th.good : th.accent_secondary);

        if (total_items == 0) {
            drawIpsBentoCard(16, 40, 208, 52, 12, th.card, th.card_border);
            s_ips_canvas.setFont(&fonts::Font2);
            s_ips_canvas.setTextDatum(MC_DATUM);
            s_ips_canvas.setTextColor(th.text_secondary);
            s_ips_canvas.drawString("(Empty Directory)", 120, 66);
        } else {
            for (int row = 0; row < 4; row++) {
                int idx = offset + row;
                if (idx >= total_items) break;
                int ry = 27 + row * 24;
                bool is_sel = (idx == sel);

                if (is_sel) {
                    s_ips_canvas.fillSmoothRoundRect(6, ry, 218, 21, 7, th.card);
                    s_ips_canvas.drawRoundRect(6, ry, 218, 21, 7, th.accent_primary);
                } else {
                    s_ips_canvas.fillSmoothRoundRect(6, ry, 218, 21, 7, th.bg_alt);
                }

                const char* tag = "FIL";
                uint16_t tag_col = th.text_secondary;
                String dname;
                String size_str = "";

                if (isRoot && idx == count) {
                    tag = "INF";
                    tag_col = th.accent_secondary;
                    dname = "STORAGE INFO";
                } else if (isRoot && idx == count + 1) {
                    tag = "SD";
                    tag_col = fileManager.isSdMounted() ? th.good : th.warn;
                    dname = fileManager.isSdMounted() ? "UNMOUNT SD" : "MOUNT SD";
                } else {
                    dname = entries[idx].name;
                    if (entries[idx].isDir) {
                        tag = "DIR";
                        tag_col = th.warn;
                    } else {
                        String lower = dname;
                        lower.toLowerCase();
                        if (lower.endsWith(".qapp")) { tag = "APP"; tag_col = th.accent_secondary; }
                        else if (lower.endsWith(".anim") || lower.endsWith(".bmp")) { tag = "ANM"; tag_col = th.accent_cute; }
                        else if (lower.endsWith(".ir")) { tag = "IR"; tag_col = th.alert; }
                        else { tag = "DAT"; tag_col = th.good; }
                        char sbuf[16];
                        if (entries[idx].size >= 1024) snprintf(sbuf, sizeof(sbuf), "%uK", (unsigned)(entries[idx].size / 1024));
                        else snprintf(sbuf, sizeof(sbuf), "%uB", (unsigned)entries[idx].size);
                        size_str = sbuf;
                    }
                }

                s_ips_canvas.fillSmoothRoundRect(10, ry + 3, 28, 15, 4, tag_col);
                s_ips_canvas.setFont(&fonts::Font0);
                s_ips_canvas.setTextDatum(MC_DATUM);
                s_ips_canvas.setTextColor(th.bg);
                s_ips_canvas.drawString(tag, 24, ry + 10);

                if (dname.length() > 16) dname = dname.substring(0, 15) + "..";
                s_ips_canvas.setFont(&fonts::Font2);
                s_ips_canvas.setTextDatum(ML_DATUM);
                s_ips_canvas.setTextColor(is_sel ? th.text_primary : th.text_secondary);
                s_ips_canvas.drawString(dname.c_str(), 44, ry + 10);

                if (size_str.length() > 0) {
                    s_ips_canvas.setFont(&fonts::Font0);
                    s_ips_canvas.setTextDatum(MR_DATUM);
                    s_ips_canvas.setTextColor(th.accent_secondary);
                    s_ips_canvas.drawString(size_str.c_str(), 218, ry + 10);
                }
            }
        }

        if (ui.isFmContextMenu()) {
            drawIpsBentoCard(26, 16, 188, 106, 10, th.bg, th.accent_primary);
            int c_sel = ui.getFmContextSelection();
            bool hasCut = (ui.getFmMoveSource().length() > 0);
            const char* c_items[5] = {"OPEN", "RENAME", hasCut ? "PASTE HERE" : "MOVE", "DELETE", "PROPERTIES"};
            for (int i = 0; i < 5; i++) {
                int cy = 22 + i * 19;
                if (i == c_sel) {
                    s_ips_canvas.fillSmoothRoundRect(34, cy, 172, 16, 5, th.accent_primary);
                    s_ips_canvas.setTextColor(th.bg);
                } else {
                    s_ips_canvas.setTextColor(th.text_primary);
                }
                s_ips_canvas.setFont(&fonts::Font2);
                s_ips_canvas.setTextDatum(MC_DATUM);
                s_ips_canvas.drawString(c_items[i], 120, cy + 8);
            }
        } else if (ui.isFmDeleteConfirm()) {
            drawIpsBentoCard(20, 32, 200, 72, 12, th.bg, th.alert);
            s_ips_canvas.setFont(&fonts::Font2);
            s_ips_canvas.setTextDatum(MC_DATUM);
            s_ips_canvas.setTextColor(th.text_primary);
            s_ips_canvas.drawString("DELETE ITEM?", 120, 52);
            s_ips_canvas.fillSmoothRoundRect(34, 70, 76, 22, 6, th.alert);
            s_ips_canvas.setTextColor(th.bg);
            s_ips_canvas.drawString("OK: YES", 72, 81);
            s_ips_canvas.fillSmoothRoundRect(130, 70, 76, 22, 6, th.card);
            s_ips_canvas.setTextColor(th.text_primary);
            s_ips_canvas.drawString("BACK: NO", 168, 81);
        } else if (ui.isFmProperties()) {
            drawIpsBentoCard(20, 22, 200, 92, 12, th.bg, th.accent_secondary);
            s_ips_canvas.setFont(&fonts::Font2);
            s_ips_canvas.setTextDatum(MC_DATUM);
            s_ips_canvas.setTextColor(th.accent_secondary);
            s_ips_canvas.drawString("PROPERTIES", 120, 34);
            int cur_sel = ui.getFmSelection();
            if (cur_sel < ui.getFmEntryCount()) {
                const struct FileInfo* f_entries = ui.getFmEntries();
                s_ips_canvas.setFont(&fonts::Font0);
                s_ips_canvas.setTextDatum(ML_DATUM);
                s_ips_canvas.setTextColor(th.text_primary);
                char pBuf[36];
                snprintf(pBuf, sizeof(pBuf), "NAME: %.20s", f_entries[cur_sel].name.c_str());
                s_ips_canvas.drawString(pBuf, 32, 54);
                snprintf(pBuf, sizeof(pBuf), "TYPE: %s", f_entries[cur_sel].isDir ? "DIRECTORY" : "FILE");
                s_ips_canvas.drawString(pBuf, 32, 68);
                if (f_entries[cur_sel].isDir) snprintf(pBuf, sizeof(pBuf), "SIZE: -");
                else snprintf(pBuf, sizeof(pBuf), "SIZE: %u B", (unsigned int)f_entries[cur_sel].size);
                s_ips_canvas.drawString(pBuf, 32, 82);
            }
            s_ips_canvas.setTextDatum(MC_DATUM);
            s_ips_canvas.setTextColor(th.accent_primary);
            s_ips_canvas.drawString("[OK / BACK]", 120, 100);
        }

        s_ips_canvas.setTextDatum(TL_DATUM);
        drawIpsBottomStrip(th);
        setIpsFullFrameReady(true);
    }
#endif
}

void DisplayManager::drawAppApps() {
    drawTopStatusBar();

    oled.setFont(u8g2_font_5x7_tf);
    oled.drawStr(0, 18, "Q-APP STORE");
    oled.drawHLine(0, 21, 128);

    int count = ui.getAppCount();
    if (count == 0) {
        oled.setFont(u8g2_font_6x10_tf);
        oled.drawStr(10, 36, "NO APPS INSTALLED");
        oled.setFont(u8g2_font_5x7_tf);
        oled.drawStr(10, 48, "Drop .qapp to /apps/");
        oled.drawStr(10, 58, "via http://.../fm");
        return;
    }

    int sel = ui.getAppSelection();
    int offset = ui.getAppScrollOffset();

    for (int i = 0; i < 4; i++) {
        int idx = offset + i;
        if (idx >= count) break;

        int y = 31 + (i * 10);

        if (idx == sel) {
            oled.drawStr(0, y, ">");
        }

        oled.setFont(u8g2_font_6x10_tf);
        oled.drawStr(8, y, ui.getAppName(idx));

        const UICore::AppEntry* app = ui.getAppEntry(idx);
        if (app && app->valid) {
            oled.setFont(u8g2_font_4x6_tr);
            int sw = oled.getStrWidth(app->version);
            oled.drawStr(128 - sw, y, app->version);
        }
    }

    drawScrollBar(offset, count);

#if QWATCH_M5STICKS3
    if (isIpsColorMode()) {
        const UiThemePalette& th = getUiTheme(settingsManager.get().ips_palette_idx);
        s_ips_canvas.fillScreen(th.bg);
        char badge[12];
        snprintf(badge, sizeof(badge), "%d APPS", count);
        drawIpsHeaderBar("Q-APP STORE", badge, th, th.accent_secondary);

        if (count == 0) {
            drawIpsBentoCard(14, 36, 212, 64, 12, th.card, th.card_border);
            s_ips_canvas.setFont(&fonts::Font2);
            s_ips_canvas.setTextDatum(MC_DATUM);
            s_ips_canvas.setTextColor(th.text_primary);
            s_ips_canvas.drawString("NO APPS INSTALLED", 120, 58);
            s_ips_canvas.setFont(&fonts::Font0);
            s_ips_canvas.setTextColor(th.text_secondary);
            s_ips_canvas.drawString("Drop .qapp files in /apps/", 120, 78);
        } else {
            for (int row = 0; row < 4; row++) {
                int idx = offset + row;
                if (idx >= count) break;
                int ry = 27 + row * 24;
                bool is_sel = (idx == sel);
                if (is_sel) {
                    s_ips_canvas.fillSmoothRoundRect(6, ry, 218, 21, 7, th.card);
                    s_ips_canvas.drawRoundRect(6, ry, 218, 21, 7, th.accent_primary);
                } else {
                    s_ips_canvas.fillSmoothRoundRect(6, ry, 218, 21, 7, th.bg_alt);
                }

                s_ips_canvas.fillSmoothRoundRect(10, ry + 3, 28, 15, 4, is_sel ? th.accent_primary : th.accent_secondary);
                s_ips_canvas.setFont(&fonts::Font0);
                s_ips_canvas.setTextDatum(MC_DATUM);
                s_ips_canvas.setTextColor(th.bg);
                s_ips_canvas.drawString("ELF", 24, ry + 10);

                s_ips_canvas.setFont(&fonts::Font2);
                s_ips_canvas.setTextDatum(ML_DATUM);
                s_ips_canvas.setTextColor(is_sel ? th.text_primary : th.text_secondary);
                s_ips_canvas.drawString(ui.getAppName(idx), 44, ry + 10);

                const UICore::AppEntry* app_i = ui.getAppEntry(idx);
                if (app_i && app_i->valid) {
                    drawIpsValueBadge(219, ry + 10, app_i->version, th, is_sel);
                }
            }
        }
        s_ips_canvas.setTextDatum(TL_DATUM);
        drawIpsBottomStrip(th);
        setIpsFullFrameReady(true);
    }
#endif
}

void DisplayManager::drawAppAnimList() {
    drawTopStatusBar();

    oled.setFont(u8g2_font_5x7_tf);
    oled.drawStr(0, 18, "ANIM / PHOTOS");
    oled.drawHLine(0, 21, 128);

    int count = ui.getAnimCount();
    if (count == 0) {
        oled.setFont(u8g2_font_6x10_tf);
        oled.drawStr(10, 36, "NO MEDIA FOUND");
        oled.setFont(u8g2_font_5x7_tf);
        oled.drawStr(10, 48, "Drop .anim / .bmp");
        oled.drawStr(10, 58, "to /photos or /anim");
        return;
    }

    int sel = ui.getAnimSelection();
    int offset = ui.getAnimScrollOffset();

    for (int i = 0; i < 4; i++) {
        int idx = offset + i;
        if (idx >= count) break;

        int y = 31 + (i * 10);

        if (idx == sel) {
            oled.setFont(u8g2_font_5x7_tf);
            oled.drawStr(0, y, ">");
        }

        oled.setFont(u8g2_font_6x10_tf);
        oled.drawStr(8, y, ui.getAnimName(idx));

        oled.setFont(u8g2_font_4x6_tr);
        char tag[16];
        if (ui.isAnimBmp(idx)) {
            snprintf(tag, sizeof(tag), "BMP");
        } else {
            snprintf(tag, sizeof(tag), "%uF", (unsigned int)ui.getAnimFrameCount(idx));
        }
        int sw = oled.getStrWidth(tag);
        oled.drawStr(128 - sw - 4, y, tag);
    }

    drawScrollBar(offset, count);

#if QWATCH_M5STICKS3
    if (isIpsColorMode()) {
        const UiThemePalette& th = getUiTheme(settingsManager.get().ips_palette_idx);
        s_ips_canvas.fillScreen(th.bg);
        char badge[12];
        snprintf(badge, sizeof(badge), "%d FILES", count);
        drawIpsHeaderBar("ANIM / PHOTOS", badge, th, th.accent_cute);

        if (count == 0) {
            drawIpsBentoCard(14, 36, 212, 64, 12, th.card, th.card_border);
            s_ips_canvas.setFont(&fonts::Font2);
            s_ips_canvas.setTextDatum(MC_DATUM);
            s_ips_canvas.setTextColor(th.text_primary);
            s_ips_canvas.drawString("NO MEDIA FOUND", 120, 58);
            s_ips_canvas.setFont(&fonts::Font0);
            s_ips_canvas.setTextColor(th.text_secondary);
            s_ips_canvas.drawString("Drop .anim / .bmp to /anim", 120, 78);
        } else {
            for (int row = 0; row < 4; row++) {
                int idx = offset + row;
                if (idx >= count) break;
                int ry = 27 + row * 24;
                bool is_sel = (idx == sel);
                if (is_sel) {
                    s_ips_canvas.fillSmoothRoundRect(6, ry, 218, 21, 7, th.card);
                    s_ips_canvas.drawRoundRect(6, ry, 218, 21, 7, th.accent_cute);
                } else {
                    s_ips_canvas.fillSmoothRoundRect(6, ry, 218, 21, 7, th.bg_alt);
                }

                bool isBmp = ui.isAnimBmp(idx);
                s_ips_canvas.fillSmoothRoundRect(10, ry + 3, 28, 15, 4, isBmp ? th.warn : th.accent_cute);
                s_ips_canvas.setFont(&fonts::Font0);
                s_ips_canvas.setTextDatum(MC_DATUM);
                s_ips_canvas.setTextColor(th.bg);
                s_ips_canvas.drawString(isBmp ? "BMP" : "ANM", 24, ry + 10);

                s_ips_canvas.setFont(&fonts::Font2);
                s_ips_canvas.setTextDatum(ML_DATUM);
                s_ips_canvas.setTextColor(is_sel ? th.text_primary : th.text_secondary);
                s_ips_canvas.drawString(ui.getAnimName(idx), 44, ry + 10);

                char tbuf[16];
                if (isBmp) snprintf(tbuf, sizeof(tbuf), "IMG");
                else snprintf(tbuf, sizeof(tbuf), "%uF", (unsigned int)ui.getAnimFrameCount(idx));
                drawIpsValueBadge(219, ry + 10, tbuf, th, is_sel);
            }
        }
        s_ips_canvas.setTextDatum(TL_DATUM);
        drawIpsBottomStrip(th);
        setIpsFullFrameReady(true);
    }
#endif
}

void DisplayManager::drawAppAnimPlayer() {
    animEngine.drawFrame(0, 0);

    if (ui.isAnimHudVisible()) {
        oled.setDrawColor(0);
        oled.drawBox(0, 0, 128, 12);
        oled.setDrawColor(1);
        oled.drawHLine(0, 12, 128);

        oled.setFont(u8g2_font_5x7_tf);
        bool isPhoto = animEngine.isBmpFormat() || (animEngine.getTotalFrames() <= 1);
        if (isPhoto) {
            oled.drawStr(2, 9, "[PHOTO]");
            oled.drawStr(44, 9, "UP/DN:NEXT");
            char pnum[16];
            snprintf(pnum, sizeof(pnum), "%d/%d", ui.getAnimSelection() + 1, ui.getAnimCount());
            int sw = oled.getStrWidth(pnum);
            oled.drawStr(128 - sw - 2, 9, pnum);
        } else {
            if (animEngine.isPaused()) {
                oled.drawStr(2, 9, "|| PAUSE");
            } else {
                oled.drawStr(2, 9, "> PLAY");
            }

            char spd[10];
            snprintf(spd, sizeof(spd), "%.1fx", animEngine.getSpeedMultiplier());
            oled.drawStr(54, 9, spd);

            char fnum[16];
            snprintf(fnum, sizeof(fnum), "%u/%u", (unsigned int)(animEngine.getCurrentFrame() + 1), (unsigned int)animEngine.getTotalFrames());
            int sw = oled.getStrWidth(fnum);
            oled.drawStr(128 - sw - 2, 9, fnum);
        }

        oled.setDrawColor(0);
        oled.drawBox(0, 57, 128, 7);
        oled.setDrawColor(1);
        oled.drawHLine(0, 56, 128);
        if (!isPhoto && animEngine.getTotalFrames() > 1) {
            int prog = ((int)animEngine.getCurrentFrame() * 122) / (animEngine.getTotalFrames() - 1);
            if (prog > 122) prog = 122;
            oled.drawBox(3, 59, prog, 3);
        } else if (isPhoto) {
            oled.setFont(u8g2_font_4x6_tr);
            oled.drawStr(3, 63, "LONG OK: BOOT  CANCEL: EXIT");
        }
    }
}

void DisplayManager::drawStorageInfo() {
    drawTopStatusBar();

    oled.setFont(u8g2_font_5x7_tf);
    oled.drawStr(0, 18, "STORAGE INFO");
    oled.drawHLine(0, 21, 128);

    size_t total = fileManager.totalSpace();
    size_t free = fileManager.freeSpace();
    size_t used = total - free;

    char buf[36];
    if (fileManager.isSdMounted()) {
        oled.setFont(u8g2_font_5x7_tf);
        snprintf(buf, sizeof(buf), "LFS: %u/%u KB", (unsigned)(used / 1024), (unsigned)(total / 1024));
        oled.drawStr(0, 32, buf);
        snprintf(buf, sizeof(buf), "LFS Free: %u KB", (unsigned)(free / 1024));
        oled.drawStr(0, 42, buf);

        size_t sd_tot_mb = fileManager.sdTotalSpace() / (1024 * 1024);
        size_t sd_free_mb = fileManager.sdFreeSpace() / (1024 * 1024);
        snprintf(buf, sizeof(buf), "SD Total: %u MB", (unsigned)sd_tot_mb);
        oled.drawStr(0, 53, buf);
        snprintf(buf, sizeof(buf), "SD Free:  %u MB", (unsigned)sd_free_mb);
        oled.drawStr(0, 63, buf);
    } else {
        oled.setFont(u8g2_font_6x10_tf);
        snprintf(buf, sizeof(buf), "Total: %u B", (unsigned)total);
        oled.drawStr(0, 35, buf);

        snprintf(buf, sizeof(buf), "Used:  %u B", (unsigned)used);
        oled.drawStr(0, 48, buf);

        snprintf(buf, sizeof(buf), "Free:  %u B", (unsigned)free);
        oled.drawStr(0, 61, buf);
    }

#if QWATCH_M5STICKS3
    if (isIpsColorMode()) {
        const UiThemePalette& th = getUiTheme(settingsManager.get().ips_palette_idx);
        s_ips_canvas.fillScreen(th.bg);
        drawIpsHeaderBar("STORAGE INFO", fileManager.isSdMounted() ? "SD ON" : "LFS", th, th.good);

        int lfs_pct = (total > 0) ? static_cast<int>((used * 100ULL) / total) : 0;
        drawIpsBentoCard(8, 28, 224, 44, 10, th.card, th.accent_secondary);
        s_ips_canvas.setFont(&fonts::Font2);
        s_ips_canvas.setTextDatum(ML_DATUM);
        s_ips_canvas.setTextColor(th.accent_secondary);
        s_ips_canvas.drawString("LITTLEFS", 16, 42);
        snprintf(buf, sizeof(buf), "%u / %u KB", (unsigned)(used / 1024), (unsigned)(total / 1024));
        s_ips_canvas.setFont(&fonts::Font0);
        s_ips_canvas.setTextDatum(MR_DATUM);
        s_ips_canvas.setTextColor(th.text_primary);
        s_ips_canvas.drawString(buf, 224, 42);
        s_ips_canvas.fillRoundRect(16, 56, 208, 7, 3, th.dim);
        int lw = (lfs_pct * 208) / 100;
        if (lw > 0) s_ips_canvas.fillRoundRect(16, 56, lw, 7, 3, (lfs_pct > 85) ? th.alert : th.accent_secondary);

        drawIpsBentoCard(8, 78, 224, 44, 10, th.card, fileManager.isSdMounted() ? th.good : th.dim);
        if (fileManager.isSdMounted()) {
            size_t sd_tot_mb = fileManager.sdTotalSpace() / (1024 * 1024);
            size_t sd_free_mb = fileManager.sdFreeSpace() / (1024 * 1024);
            size_t sd_used_mb = (sd_tot_mb >= sd_free_mb) ? (sd_tot_mb - sd_free_mb) : 0;
            int sd_pct = (sd_tot_mb > 0) ? static_cast<int>((sd_used_mb * 100ULL) / sd_tot_mb) : 0;
            s_ips_canvas.setFont(&fonts::Font2);
            s_ips_canvas.setTextDatum(ML_DATUM);
            s_ips_canvas.setTextColor(th.good);
            s_ips_canvas.drawString("HAT2 MICROSD", 16, 92);
            snprintf(buf, sizeof(buf), "%u / %u MB", (unsigned)sd_used_mb, (unsigned)sd_tot_mb);
            s_ips_canvas.setFont(&fonts::Font0);
            s_ips_canvas.setTextDatum(MR_DATUM);
            s_ips_canvas.setTextColor(th.text_primary);
            s_ips_canvas.drawString(buf, 224, 92);
            s_ips_canvas.fillRoundRect(16, 106, 208, 7, 3, th.dim);
            int sw = (sd_pct * 208) / 100;
            if (sw > 0) s_ips_canvas.fillRoundRect(16, 106, sw, 7, 3, th.good);
        } else {
            s_ips_canvas.setFont(&fonts::Font2);
            s_ips_canvas.setTextDatum(MC_DATUM);
            s_ips_canvas.setTextColor(th.text_secondary);
            s_ips_canvas.drawString("MICROSD NOT MOUNTED", 120, 100);
        }
        s_ips_canvas.setTextDatum(TL_DATUM);
        drawIpsBottomStrip(th);
        setIpsFullFrameReady(true);
    }
#endif
}

void DisplayManager::drawMenu(const char* title, const char** items, int item_count) {
    drawStandardMenu(title, items, item_count, ui.getMenuSelection(), ui.getMenuScrollOffset());

#if QWATCH_M5STICKS3
    if (isIpsColorMode() && ui.getState() == UIState::MAIN_MENU) {
        drawIpsMainMenuCarousel(items, item_count, ui.getMenuSelection(), carousel_last_sel, carousel_anim_start_ms, carousel_anim_dir);
        setIpsFullFrameReady(true);
    }
#endif
}

void DisplayManager::drawValueEdit(const char* title) {
    oled.setFont(u8g2_font_5x7_tr);
    oled.drawStr(2, 7, title);
    oled.drawLine(0, 9, 128, 9);
    int val = ui.getEditValue();
    oled.setFont(u8g2_font_5x7_tr);
    oled.drawStr(10, 26, "ADJUST PARAMETER:");

    oled.drawFrame(10, 34, 104, 10);
    if (val > 0) {
        for(int i = 0; i < val; i++) {
            oled.drawBox(12 + (i*10), 36, 8, 6);
        }
    }

#if QWATCH_M5STICKS3
    if (isIpsColorMode()) {
        const UiThemePalette& th = getUiTheme(settingsManager.get().ips_palette_idx);
        s_ips_canvas.fillScreen(th.bg);
        char vbadge[12];
        snprintf(vbadge, sizeof(vbadge), "%d%%", val * 10);
        drawIpsHeaderBar(title, vbadge, th, th.accent_primary);
        drawIpsBentoCard(12, 34, 216, 78, 12, th.card, th.card_border);
        s_ips_canvas.setFont(&fonts::Font2);
        s_ips_canvas.setTextDatum(MC_DATUM);
        s_ips_canvas.setTextColor(th.text_secondary);
        s_ips_canvas.drawString("ADJUST PARAMETER", 120, 52);

        for (int i = 0; i < 10; i++) {
            int bx = 24 + i * 19;
            uint16_t col = (i < val) ? th.accent_primary : th.dim;
            s_ips_canvas.fillSmoothRoundRect(bx, 68, 15, 24, 4, col);
        }
        s_ips_canvas.setTextDatum(TL_DATUM);
        drawIpsBottomStrip(th);
        setIpsFullFrameReady(true);
    }
#endif
}

void DisplayManager::drawAppCompassCalMenu() {
    String vals[UICore::COMPASS_MENU_ITEM_COUNT];
    int o = sensors.getMagCalibration().orientation_mode;
    vals[1] = o == 0 ? " [YF]" : (o == 1 ? " [XF]" : (o == 2 ? " [YB]" : " [XB]"));
    vals[2] = sensors.getMagCalibration().invert_z ? " [ON]" : " [OFF]";
    vals[3] = String(" [") + sensors.getMagFilterModeName() + "]";

    drawStandardMenu("COMPASS CAL", ui.compass_menu_items, UICore::COMPASS_MENU_ITEM_COUNT, ui.getCompassMenuSelection(), ui.getCompassMenuOffset(), vals);
}

void DisplayManager::drawAppCompassCalSweep() {
    oled.setFont(u8g2_font_5x7_tr);
    oled.drawStr(10, 22, "ROTATE FIGURE 8");
    oled.drawStr(10, 32, "ACROSS ALL AXES");

    oled.drawFrame(10, 42, 108, 6);
    int p = sensors.getCalProgress();
    oled.drawBox(10, 42, (p * 108) / 100, 6);

    oled.setFont(u8g2_font_4x6_tr);
    oled.drawStr(10, 58, "PRESS OK TO CANCEL");

#if QWATCH_M5STICKS3
    if (isIpsColorMode()) {
        const UiThemePalette& th = getUiTheme(settingsManager.get().ips_palette_idx);
        s_ips_canvas.fillScreen(th.bg);
        char pbuf[12];
        snprintf(pbuf, sizeof(pbuf), "%d%%", p);
        drawIpsHeaderBar("COMPASS CAL", pbuf, th, th.accent_primary);
        drawIpsBentoCard(10, 30, 220, 88, 12, th.card, th.accent_primary);
        s_ips_canvas.setFont(&fonts::Font2);
        s_ips_canvas.setTextDatum(MC_DATUM);
        s_ips_canvas.setTextColor(th.text_primary);
        s_ips_canvas.drawString("ROTATE IN FIGURE-8", 120, 50);
        s_ips_canvas.fillRoundRect(22, 66, 196, 12, 5, th.dim);
        int bw = (p * 196) / 100;
        if (bw > 0) s_ips_canvas.fillRoundRect(22, 66, bw, 12, 5, th.good);
        s_ips_canvas.setFont(&fonts::Font0);
        s_ips_canvas.setTextColor(th.text_secondary);
        s_ips_canvas.drawString("PRESS [OK] TO CANCEL", 120, 98);
        s_ips_canvas.setTextDatum(TL_DATUM);
        drawIpsBottomStrip(th);
        setIpsFullFrameReady(true);
    }
#endif
}

void DisplayManager::drawAppCompassCalResult() {
    oled.setFont(u8g2_font_5x7_tr);

    MagCalResult res = sensors.getCalResult();

    oled.drawStr(10, 18, "Coverage:");
    oled.drawStr(65, 18, res.coverage_ok ? "GOOD" : "POOR");

    oled.drawStr(10, 28, "Field:");
    oled.drawStr(65, 28, res.field_ok ? "GOOD" : "ERR");

    oled.drawStr(10, 38, "Overall:");
    oled.drawStr(65, 38, res.is_good ? "OK" : "BAD");

    // Clear instruction banner
    oled.drawHLine(0, 48, 128);
    oled.setFont(u8g2_font_4x6_tr);
    oled.drawStr(4, 58, "UP/OK: SAVE    DN: CANCEL");

#if QWATCH_M5STICKS3
    if (isIpsColorMode()) {
        const UiThemePalette& th = getUiTheme(settingsManager.get().ips_palette_idx);
        s_ips_canvas.fillScreen(th.bg);
        drawIpsHeaderBar("CAL RESULT", res.is_good ? "PASS" : "RETRY", th, res.is_good ? th.good : th.alert);

        auto drawResRow = [&](int y, const char* lbl, const char* val, bool ok) {
            drawIpsBentoCard(8, y, 224, 22, 7, th.card, ok ? th.good : th.alert);
            s_ips_canvas.setFont(&fonts::Font2);
            s_ips_canvas.setTextDatum(ML_DATUM);
            s_ips_canvas.setTextColor(th.text_primary);
            s_ips_canvas.drawString(lbl, 16, y + 11);
            drawIpsValueBadge(224, y + 11, val, th, true);
        };
        drawResRow(28, "SPHERE COVERAGE", res.coverage_ok ? "ON" : "POOR", res.coverage_ok);
        drawResRow(54, "FIELD UNIFORMITY", res.field_ok ? "ON" : "ERR", res.field_ok);
        drawResRow(80, "OVERALL QUALITY", res.is_good ? "ON" : "BAD", res.is_good);

        s_ips_canvas.fillSmoothRoundRect(8, 106, 224, 17, 6, th.bg_alt);
        s_ips_canvas.setFont(&fonts::Font0);
        s_ips_canvas.setTextDatum(MC_DATUM);
        s_ips_canvas.setTextColor(th.accent_secondary);
        s_ips_canvas.drawString("[UP/OK] SAVE   [DN] CANCEL", 120, 114);
        s_ips_canvas.setTextDatum(TL_DATUM);
        drawIpsBottomStrip(th);
        setIpsFullFrameReady(true);
    }
#endif
}

void DisplayManager::drawAppCompassTelemetry() {
    oled.setFont(u8g2_font_4x6_tr);

    RawSensorData raw = sensors.getRawData();
    CalibratedSensorData cal = sensors.getCalData();

    oled.drawStr(2, 22, "RAW");
    oled.drawStr(30, 22, ("X:" + String(raw.mx)).c_str());
    oled.drawStr(65, 22, ("Y:" + String(raw.my)).c_str());
    oled.drawStr(100, 22, ("Z:" + String(raw.mz)).c_str());

    oled.drawStr(2, 32, "CAL");
    oled.drawStr(30, 32, ("X:" + String(cal.mx, 1)).c_str());
    oled.drawStr(65, 32, ("Y:" + String(cal.my, 1)).c_str());
    oled.drawStr(100, 32, ("Z:" + String(cal.mz, 1)).c_str());

    oled.drawStr(2, 42, "HDG:");
    oled.drawStr(30, 42, String(sensors.getOrientation().yaw, 1).c_str());

    MagCalibration mcal = sensors.getMagCalibration();
    oled.drawStr(65, 42, ("DEC:" + String(mcal.declination, 1)).c_str());

    String chipStr = "CHIP:" + String(sensors.getMagChipName());
    if (!sensors.isMagOk()) {
        chipStr += " [RE-PROBE: OK]";
    } else {
        chipStr += " [OK]";
    }
    oled.drawStr(2, 52, chipStr.c_str());

    String filtStr = "FILT:" + String(sensors.getMagFilterModeName());
    oled.drawStr(2, 62, filtStr.c_str());

#if QWATCH_M5STICKS3
    if (isIpsColorMode()) {
        const UiThemePalette& th = getUiTheme(settingsManager.get().ips_palette_idx);
        s_ips_canvas.fillScreen(th.bg);
        drawIpsHeaderBar("MAG DIAGNOSTICS", sensors.isMagOk() ? "OK" : "NONE", th, sensors.isMagOk() ? th.good : th.alert);

        char lbuf[48];
        drawIpsBentoCard(8, 27, 224, 21, 6, th.card, th.card_border);
        snprintf(lbuf, sizeof(lbuf), "RAW  X:%d  Y:%d  Z:%d", raw.mx, raw.my, raw.mz);
        s_ips_canvas.setFont(&fonts::Font0);
        s_ips_canvas.setTextDatum(ML_DATUM);
        s_ips_canvas.setTextColor(th.text_secondary);
        s_ips_canvas.drawString(lbuf, 14, 37);

        drawIpsBentoCard(8, 51, 224, 21, 6, th.card, th.accent_primary);
        snprintf(lbuf, sizeof(lbuf), "CAL  X:%.1f  Y:%.1f  Z:%.1f", cal.mx, cal.my, cal.mz);
        s_ips_canvas.setTextColor(th.text_primary);
        s_ips_canvas.drawString(lbuf, 14, 61);

        drawIpsBentoCard(8, 75, 224, 21, 6, th.card, th.accent_secondary);
        snprintf(lbuf, sizeof(lbuf), "HDG %.1f deg   DEC %.1f deg", sensors.getOrientation().yaw, mcal.declination);
        s_ips_canvas.setTextColor(th.accent_secondary);
        s_ips_canvas.drawString(lbuf, 14, 85);

        drawIpsBentoCard(8, 99, 224, 22, 6, th.card, th.good);
        snprintf(lbuf, sizeof(lbuf), "CHIP: %s   FILT: %s", sensors.getMagChipName(), sensors.getMagFilterModeName());
        s_ips_canvas.setTextColor(th.good);
        s_ips_canvas.drawString(lbuf, 14, 110);

        s_ips_canvas.setTextDatum(TL_DATUM);
        drawIpsBottomStrip(th);
        setIpsFullFrameReady(true);
    }
#endif
}

void DisplayManager::drawAppCompassDeclination() {
    oled.setFont(u8g2_font_5x7_tr);
    oled.drawStr(10, 26, "ADJUST OFFSET:");

    oled.setFont(u8g2_font_ncenB12_tr);
    String dStr = String(sensors.getMagCalibration().declination, 1) + "\260";
    int w = oled.getStrWidth(dStr.c_str());
    oled.drawStr(64 - w/2, 44, dStr.c_str());

#if QWATCH_M5STICKS3
    if (isIpsColorMode()) {
        const UiThemePalette& th = getUiTheme(settingsManager.get().ips_palette_idx);
        s_ips_canvas.fillScreen(th.bg);
        drawIpsHeaderBar("DECLINATION", "DEG", th, th.warn);
        drawIpsBentoCard(14, 30, 212, 86, 12, th.card, th.warn);
        s_ips_canvas.setFont(&fonts::Font2);
        s_ips_canvas.setTextDatum(MC_DATUM);
        s_ips_canvas.setTextColor(th.text_secondary);
        s_ips_canvas.drawString("MAGNETIC OFFSET", 120, 48);

        char dbuf[16];
        snprintf(dbuf, sizeof(dbuf), "%+.1f deg", sensors.getMagCalibration().declination);
        s_ips_canvas.setFont(&fonts::Font4);
        s_ips_canvas.setTextColor(th.warn);
        s_ips_canvas.drawString(dbuf, 120, 76);

        s_ips_canvas.setFont(&fonts::Font0);
        s_ips_canvas.setTextColor(th.accent_secondary);
        s_ips_canvas.drawString("[UP/DN] ADJUST   [OK] SAVE", 120, 102);
        s_ips_canvas.setTextDatum(TL_DATUM);
        drawIpsBottomStrip(th);
        setIpsFullFrameReady(true);
    }
#endif
}

void DisplayManager::drawAppCompassOrientation3D() {
    int preset = ui.getCalOrientPreset();
    if (preset < 0 || preset >= 8) preset = 0;

    // Header banner
    oled.setFont(u8g2_font_5x7_tr);
    oled.drawBox(0, 0, 128, 10);
    oled.setDrawColor(0);
    oled.drawStr(8, 8, "3D MOUNT ORIENTATION");
    oled.setDrawColor(1);

    // 3D Projection center and scale
    const int cx = 27;
    const int cy = 34;
    const int scale = 14;

    auto project3D = [&](float x, float y, float z, int& px, int& py) {
        px = cx + (int)((y * 0.866f - x * 0.707f) * scale);
        py = cy + (int)((-x * 0.5f + y * 0.35f + z * 0.85f) * scale);
    };

    // Draw watch plate in 3D perspective
    int p1x, p1y, p2x, p2y, p3x, p3y, p4x, p4y;
    project3D(1.2f, -0.9f, 0.0f, p1x, p1y);
    project3D(1.2f,  0.9f, 0.0f, p2x, p2y);
    project3D(-1.2f, 0.9f, 0.0f, p3x, p3y);
    project3D(-1.2f, -0.9f, 0.0f, p4x, p4y);

    oled.drawLine(p1x, p1y, p2x, p2y);
    oled.drawLine(p2x, p2y, p3x, p3y);
    oled.drawLine(p3x, p3y, p4x, p4y);
    oled.drawLine(p4x, p4y, p1x, p1y);

    // 12H Forward indicator on plate
    int f1x, f1y;
    project3D(1.5f, 0.0f, 0.0f, f1x, f1y);
    oled.setFont(u8g2_font_4x6_tr);
    oled.drawStr(f1x - 5, f1y, "12H");

    // Origin hub
    oled.drawDisc(cx, cy, 1);

    // Vector definitions for the 8 presets:
    struct OrientPresetDef {
        const char* name;
        const char* tag;
        float vx[3];
        float vy[3];
        float vz[3];
        const char* x_dir;
        const char* y_dir;
        const char* z_dir;
    };

    static const OrientPresetDef kPresets[8] = {
        {"Y-FWD", "[DFLT]", { 0.0f, -1.0f,  0.0f}, { 1.0f,  0.0f,  0.0f}, { 0.0f,  0.0f,  1.0f}, "LEFT", "FWD",  "DOWN"},
        {"X-FWD", "[FLIP]", { 1.0f,  0.0f,  0.0f}, { 0.0f,  1.0f,  0.0f}, { 0.0f,  0.0f,  1.0f}, "FWD",  "RGHT", "DOWN"},
        {"Y-BCK", "[FLIP]", { 0.0f,  1.0f,  0.0f}, {-1.0f,  0.0f,  0.0f}, { 0.0f,  0.0f,  1.0f}, "RGHT", "BCK",  "DOWN"},
        {"X-BCK", "[FLIP]", {-1.0f,  0.0f,  0.0f}, { 0.0f, -1.0f,  0.0f}, { 0.0f,  0.0f,  1.0f}, "BCK",  "LEFT", "DOWN"},
        {"Y-FWD", "[NORM]", { 0.0f,  1.0f,  0.0f}, { 1.0f,  0.0f,  0.0f}, { 0.0f,  0.0f, -1.0f}, "RGHT", "FWD",  "UP"},
        {"X-FWD", "[NORM]", { 1.0f,  0.0f,  0.0f}, { 0.0f, -1.0f,  0.0f}, { 0.0f,  0.0f, -1.0f}, "FWD",  "LEFT", "UP"},
        {"Y-BCK", "[NORM]", { 0.0f, -1.0f,  0.0f}, {-1.0f,  0.0f,  0.0f}, { 0.0f,  0.0f, -1.0f}, "LEFT", "BCK",  "UP"},
        {"X-BCK", "[NORM]", {-1.0f,  0.0f,  0.0f}, { 0.0f,  1.0f,  0.0f}, { 0.0f,  0.0f, -1.0f}, "RGHT", "BCK",  "UP"}
    };

    const OrientPresetDef& pdef = kPresets[preset];

    // Project and draw X, Y, Z vector arrows
    int vx_x, vx_y, vy_x, vy_y, vz_x, vz_y;
    project3D(pdef.vx[0], pdef.vx[1], pdef.vx[2], vx_x, vx_y);
    project3D(pdef.vy[0], pdef.vy[1], pdef.vy[2], vy_x, vy_y);
    project3D(pdef.vz[0], pdef.vz[1], pdef.vz[2], vz_x, vz_y);

    // Draw vector lines
    oled.drawLine(cx, cy, vx_x, vx_y);
    oled.drawLine(cx, cy, vy_x, vy_y);
    oled.drawLine(cx, cy, vz_x, vz_y);

    // Tip discs & labels
    oled.drawDisc(vx_x, vx_y, 1);
    oled.drawDisc(vy_x, vy_y, 1);
    oled.drawDisc(vz_x, vz_y, 1);

    oled.setFont(u8g2_font_4x6_tr);
    oled.drawStr(vx_x + (vx_x >= cx ? 2 : -6), vx_y + (vx_y >= cy ? 4 : -2), "X");
    oled.drawStr(vy_x + (vy_x >= cx ? 2 : -6), vy_y + (vy_y >= cy ? 4 : -2), "Y");
    oled.drawStr(vz_x + (vz_x >= cx ? 2 : -6), vz_y + (vz_y >= cy ? 5 : -2), "Z");

    // Vertical divider line
    oled.drawVLine(57, 12, 42);

    // Right-hand telemetry & preset card
    oled.setFont(u8g2_font_5x7_tr);
    char pbuf[20];
    snprintf(pbuf, sizeof(pbuf), "[%d/8] %s", preset + 1, pdef.name);
    oled.drawStr(60, 20, pbuf);

    oled.setFont(u8g2_font_4x6_tr);
    char axBuf[24];
    snprintf(axBuf, sizeof(axBuf), "+X: %s", pdef.x_dir);
    oled.drawStr(60, 28, axBuf);
    snprintf(axBuf, sizeof(axBuf), "+Y: %s", pdef.y_dir);
    oled.drawStr(60, 36, axBuf);
    snprintf(axBuf, sizeof(axBuf), "+Z: %s %s", pdef.z_dir, pdef.tag);
    oled.drawStr(60, 44, axBuf);

    // Live heading readout from previewed orientation
    float live_hdg = sensors.getOrientation().yaw;
    const char* card = "N";
    if (live_hdg >= 337.5f || live_hdg < 22.5f) card = "N";
    else if (live_hdg < 67.5f) card = "NE";
    else if (live_hdg < 112.5f) card = "E";
    else if (live_hdg < 157.5f) card = "SE";
    else if (live_hdg < 202.5f) card = "S";
    else if (live_hdg < 247.5f) card = "SW";
    else if (live_hdg < 292.5f) card = "W";
    else card = "NW";

    char hdgBuf[20];
    snprintf(hdgBuf, sizeof(hdgBuf), "HDG:%03d\xb0 %s", (int)live_hdg, card);
    oled.drawStr(60, 52, hdgBuf);

    // Bottom control hint
    oled.drawHLine(0, 55, 128);
    oled.drawStr(2, 63, "[OK]APPLY");
    oled.drawStr(68, 63, "[UP/DN]CYCLE");
}



void DisplayManager::drawKeyboardScreen() {
    #include "keyboard.h"
    oled.setFont(u8g2_font_4x6_tr);

    String title = keyboardManager.getTitle();
    oled.drawStr(2, 6, title.c_str());
    oled.drawLine(0, 8, 128, 8);

    // Render input text box
    oled.drawFrame(2, 10, 124, 11);
    String txt = keyboardManager.getText();
    if (keyboardManager.isMasked()) {
        String masked = "";
        for (size_t i = 0; i < txt.length(); i++) masked += "*";
        txt = masked;
    }
    txt += "_"; // cursor
    oled.drawStr(4, 18, txt.c_str());

    // Keyboard Grid
    int rows = keyboardManager.getRowCount();
    int sel_r = keyboardManager.getSelectedRow();
    int sel_c = keyboardManager.getSelectedCol();

    int start_y = 23;
    int row_h = 10;

    for (int r = 0; r < rows; r++) {
        int cols = keyboardManager.getColCount(r);
        int col_w = 124 / cols;
        int y = start_y + (r * row_h);

        for (int c = 0; c < cols; c++) {
            int x = 2 + (c * col_w);
            const char* label = keyboardManager.getKeyLabel(r, c);

            if (r == sel_r && c == sel_c) {
                oled.drawBox(x, y, col_w - 1, row_h - 1);
                oled.setDrawColor(0);
                int lw = oled.getStrWidth(label);
                oled.drawStr(x + (col_w - lw) / 2, y + 7, label);
                oled.setDrawColor(1);
            } else {
                oled.drawFrame(x, y, col_w - 1, row_h - 1);
                int lw = oled.getStrWidth(label);
                oled.drawStr(x + (col_w - lw) / 2, y + 7, label);
            }
        }
    }
}


void DisplayManager::drawWifiScanScreen() {
    oled.setFont(u8g2_font_5x7_tr);
    oled.drawStr(2, 7, "WIFI SCAN");
    oled.drawLine(0, 9, 128, 9);

    if (wifiPortal.isScanning()) {
        oled.setFont(u8g2_font_6x10_tr);
        oled.drawStr(20, 35, "SCANNING...");
        return;
    }

    int count = wifiPortal.getScannedNetworkCount();
    if (count == 0) {
        oled.setFont(u8g2_font_6x10_tr);
        oled.drawStr(10, 35, "NO NETWORKS");
        return;
    }

    const ScannedNetwork* nets = wifiPortal.getScannedNetworks();
    int sel = ui.getSettingsSelection();
    int offset = ui.getSettingsScrollOffset();

    oled.setFont(u8g2_font_6x10_tr);
    int y_pos = 21;

    for (int i = offset; i < offset + 4 && i < count; i++) {
        if (i == sel) {
            oled.drawBox(2, y_pos - 9, 118, 11);
            oled.setDrawColor(0);
        }

        String label = nets[i].ssid;
        if (label.length() > 10) label = label.substring(0, 10);
        oled.drawStr(4, y_pos, label.c_str());

        String meta = String(nets[i].rssi) + "d " + (nets[i].encrypted ? "*" : " ");
        int mw = oled.getStrWidth(meta.c_str());
        oled.drawStr(118 - mw, y_pos, meta.c_str());

        oled.setDrawColor(1);
        y_pos += 12;
    }

    drawScrollBar(offset, count);
}


void DisplayManager::drawFileServerDetailsScreen() {
    oled.setFont(u8g2_font_5x7_tr);
    oled.drawStr(2, 7, "FILE SERVER");
    oled.drawLine(0, 9, 128, 9);

    oled.setFont(u8g2_font_6x10_tr);

    SettingsData& s = settingsManager.get();
    bool running = s.fileserver_enabled && (wifiPortal.getState() == WifiState::CONNECTED || wifiPortal.getState() == WifiState::PORTAL);
    String pwrStr = "Power : " + String(s.fileserver_enabled ? "ON" : "OFF");
    String stStr  = "Status: " + String(running ? "RUNNING" : (s.fileserver_enabled ? "WAITING WIFI" : "OFF"));
    String ip = wifiPortal.getIP();
    String urlStr = "URL   : " + (ip.length() > 0 ? (ip + "/fm") : "q-watch.local/fm");
    String filesStr= "Files : " + String(wifiPortal.getTotalFileCount());

    oled.drawStr(2, 22, pwrStr.c_str());
    oled.drawStr(2, 34, stStr.c_str());
    oled.drawStr(2, 46, urlStr.c_str());
    oled.drawStr(2, 58, filesStr.c_str());
}

void DisplayManager::drawTimeSyncStatusScreen() {
    oled.setFont(u8g2_font_5x7_tr);
    oled.drawStr(2, 7, "SYNC STATUS");
    oled.drawLine(0, 9, 128, 9);

    oled.setFont(u8g2_font_6x10_tr);

    NtpSyncStatus status = qclock.getSyncStatus();
    String stStr = "Status: ";
    switch (status) {
        case NtpSyncStatus::IDLE: stStr += "IDLE"; break;
        case NtpSyncStatus::SYNCING: stStr += "SYNCING..."; break;
        case NtpSyncStatus::SUCCESS: stStr += "SUCCESS"; break;
        case NtpSyncStatus::FAILED: stStr += "FAILED"; break;
    }

    uint32_t last_sync = qclock.getLastSyncTime();
    String lastStr = "Last  : ";
    if (last_sync == 0) {
        lastStr += "Never";
    } else {
        uint32_t ago_sec = (millis() - last_sync) / 1000;
        if (ago_sec < 60) lastStr += String(ago_sec) + "s ago";
        else if (ago_sec < 3600) lastStr += String(ago_sec / 60) + "m ago";
        else lastStr += String(ago_sec / 3600) + "h ago";
    }

    String timeStr = "Time  : " + qclock.getTimeStr();
    String wifiStr = "Wi-Fi : " + String(WiFi.status() == WL_CONNECTED ? "CONNECTED" : "OFFLINE");

    oled.drawStr(2, 22, stStr.c_str());
    oled.drawStr(2, 34, lastStr.c_str());
    oled.drawStr(2, 46, timeStr.c_str());
    oled.drawStr(2, 58, wifiStr.c_str());
}

void DisplayManager::applyDisplaySettings() {
    SettingsData& s = settingsManager.get();
    gdma_enabled = s.gdma_enabled;

    // Contrast Presets: 0: 25% (64), 1: 50% (128), 2: 75% (192), 3: 100% (255)
    uint8_t contrast_val = 255;
    if (s.contrast_idx == 0) contrast_val = 64;
    else if (s.contrast_idx == 1) contrast_val = 128;
    else if (s.contrast_idx == 2) contrast_val = 192;
    else contrast_val = 255;

    oled.setContrast(contrast_val);

#if !QWATCH_M5STICKS3
    // Display Inversion
    if (s.invert_display) {
        oled.sendF("c", 0xA7); // SH1106 Inverse Display
    } else {
        oled.sendF("c", 0xA6); // SH1106 Normal Display
    }
#endif
}

void DisplayManager::setPowerSave(bool enable) {
    if (gdma_enabled) {
        gdmaManager.waitIdle();
    }
#if QWATCH_M5STICKS3
    if (enable) {
        oled.setPowerSave(1);
        oled.clearBuffer();
    } else {
        oled.setPowerSave(0);
    }
#else
    if (enable) {
        oled.clearDisplay();
    }
    oled.setPowerSave(enable ? 1 : 0);
#endif
}

void DisplayManager::setDim(bool dim) {
    display_dimmed = dim;
    if (gdma_enabled) {
        gdmaManager.waitIdle();
    }
    if (dim) {
        oled.setContrast(16); // Ultra-low contrast (saves up to 70% OLED emission power)
    } else {
        applyDisplaySettings();
    }
}

static void drawBmeGraph(U8G2& oled, const float* data, int count, float min_val, float max_val, const char* unit_str) {
    int gx = 4;
    int gy = 58;
    int gw = 120;
    int gh = 24;

    oled.drawFrame(gx, gy - gh, gw, gh);

    if (count < 2) {
        oled.setFont(u8g2_font_4x6_tr);
        oled.drawStr(gx + 30, gy - 10, "RECORDING HISTORY...");
        return;
    }

    if (max_val - min_val < 0.1f) {
        max_val += 1.0f;
        min_val -= 1.0f;
    }

    int prev_x = gx + 1;
    int prev_y = gy - 1 - (int)(((data[0] - min_val) / (max_val - min_val)) * (gh - 2));

    for (int i = 1; i < count; i++) {
        int cx = gx + 1 + (i * (gw - 2)) / (count - 1);
        int cy = gy - 1 - (int)(((data[i] - min_val) / (max_val - min_val)) * (gh - 2));
        if (cy < gy - gh + 1) cy = gy - gh + 1;
        if (cy > gy - 1) cy = gy - 1;

        oled.drawLine(prev_x, prev_y, cx, cy);
        prev_x = cx;
        prev_y = cy;
    }

    oled.setFont(u8g2_font_4x6_tr);
    char buf[16];
    snprintf(buf, sizeof(buf), "MAX:%.1f", max_val);
    oled.drawStr(gx + 2, gy - gh + 6, buf);
    snprintf(buf, sizeof(buf), "MIN:%.1f", min_val);
    oled.drawStr(gx + 75, gy - gh + 6, buf);
}

void DisplayManager::drawAppBme() {
    drawTopStatusBar();
    int page = ui.getBmePage();
    switch (page) {
        case 0: drawBmePage1Pressure(); break;
        case 1: drawBmePage2Humidity(); break;
        case 2: drawBmePage3Temperature(); break;
        case 3: drawBmePage4Altitude(); break;
        case 4: drawBmePage5Info(); break;
    }

    // Page indicator footer (1/5 ... 5/5)
    oled.setFont(u8g2_font_4x6_tr);
    char pg[8];
    snprintf(pg, sizeof(pg), "%d/5", page + 1);
    oled.drawStr(112, 63, pg);
}

#if QWATCH_M5STICKS3
static void drawIpsBmeSparkPage(const char* title, const char* badge, const char* value_str,
                                const float* data, int count, float min_val, float max_val,
                                uint16_t accent_col) {
    const UiThemePalette& th = getUiTheme(settingsManager.get().ips_palette_idx);
    s_ips_canvas.fillScreen(th.bg);
    s_ips_canvas.setTextSize(1);
    drawIpsHeaderBar(title, badge, th, accent_col);

    // Top Value Pill
    drawIpsBentoCard(8, 27, 224, 29, 8, th.card, accent_col);
    s_ips_canvas.setFont(&fonts::Font4);
    s_ips_canvas.setTextDatum(ML_DATUM);
    s_ips_canvas.setTextColor(accent_col);
    s_ips_canvas.drawString(value_str, 16, 42);

    if (count >= 2) {
        char mm[28];
        snprintf(mm, sizeof(mm), "%.1f..%.1f", min_val, max_val);
        s_ips_canvas.setFont(&fonts::Font0);
        s_ips_canvas.setTextDatum(MR_DATUM);
        s_ips_canvas.setTextColor(th.text_secondary);
        s_ips_canvas.drawString(mm, 224, 42);
    }

    // Sparkline Graph Card
    const int gx = 8;
    const int gy = 60;
    const int gw = 224;
    const int gh = 63;
    drawIpsBentoCard(gx, gy, gw, gh, 9, th.card, th.card_border);

    // Subtle grid lines
    s_ips_canvas.drawFastHLine(gx + 6, gy + 16, gw - 12, th.dim);
    s_ips_canvas.drawFastHLine(gx + 6, gy + 32, gw - 12, th.dim);
    s_ips_canvas.drawFastHLine(gx + 6, gy + 48, gw - 12, th.dim);

    if (count < 2) {
        s_ips_canvas.setFont(&fonts::Font2);
        s_ips_canvas.setTextDatum(MC_DATUM);
        s_ips_canvas.setTextColor(th.text_secondary);
        s_ips_canvas.drawString("RECORDING HISTORY...", gx + gw / 2, gy + gh / 2);
    } else {
        float span = max_val - min_val;
        if (span < 0.01f) span = 1.0f;
        const int plot_x = gx + 10;
        const int plot_w = gw - 20;
        const int plot_top = gy + 8;
        const int plot_h = gh - 16;

        int prev_x = plot_x;
        int prev_y = plot_top + plot_h - static_cast<int>(((data[0] - min_val) / span) * plot_h);
        for (int i = 1; i < count; i++) {
            int cx = plot_x + (i * plot_w) / (count - 1);
            int cy = plot_top + plot_h - static_cast<int>(((data[i] - min_val) / span) * plot_h);
            if (cy < plot_top) cy = plot_top;
            if (cy > plot_top + plot_h) cy = plot_top + plot_h;
            s_ips_canvas.drawLine(prev_x, prev_y, cx, cy, accent_col);
            s_ips_canvas.drawLine(prev_x, prev_y + 1, cx, cy + 1, accent_col);
            prev_x = cx;
            prev_y = cy;
        }
        s_ips_canvas.fillSmoothCircle(prev_x, prev_y, 3, th.text_primary);
    }

    s_ips_canvas.setTextDatum(TL_DATUM);
    drawIpsBottomStrip(th);
}
#endif

void DisplayManager::drawBmePage1Pressure() {
    EnvironmentData env = sensors.getEnvData();

    oled.setFont(getTitleFont());
    oled.drawStr(2, 17, "BAROMETER");
    drawBarometerIcon(112, 14);

    oled.setFont(u8g2_font_ncenB12_tr);
    char buf[32];
    snprintf(buf, sizeof(buf), "%.1f hPa", env.pressure);
    oled.drawStr(2, 31, buf);

    // Fetch history
    BMEHistoryEntry history[64];
    bool has_h = sensors.getBmeHistory(history, 64);
    float press_data[64];
    int count = 0;
    float min_val = 2000.0f, max_val = 0.0f;

    if (has_h) {
        int total = sensors.getBmeHistoryCount();
        count = (total < 64) ? total : 64;
        for (int i = 0; i < count; i++) {
            press_data[i] = history[i].press_x10 / 10.0f;
            if (press_data[i] < min_val) min_val = press_data[i];
            if (press_data[i] > max_val) max_val = press_data[i];
        }
    }

    drawBmeGraph(oled, press_data, count, min_val, max_val, "hPa");

#if QWATCH_M5STICKS3
    if (isIpsColorMode()) {
        const UiThemePalette& th = getUiTheme(settingsManager.get().ips_palette_idx);
        drawIpsBmeSparkPage("BAROMETER", "1/5", buf, press_data, count, min_val, max_val, th.accent_cute);
        setIpsFullFrameReady(true);
    }
#endif
}

void DisplayManager::drawBmePage2Humidity() {
    EnvironmentData env = sensors.getEnvData();

    oled.setFont(getTitleFont());
    oled.drawStr(2, 17, "HYGROMETER");
    drawHygrometerIcon(112, 14);

    oled.setFont(u8g2_font_ncenB12_tr);
    char buf[32];
    snprintf(buf, sizeof(buf), "%.1f %%RH", env.humidity);
    oled.drawStr(2, 31, buf);

    BMEHistoryEntry history[64];
    bool has_h = sensors.getBmeHistory(history, 64);
    float hum_data[64];
    int count = 0;
    float min_val = 100.0f, max_val = 0.0f;

    if (has_h) {
        int total = sensors.getBmeHistoryCount();
        count = (total < 64) ? total : 64;
        for (int i = 0; i < count; i++) {
            hum_data[i] = history[i].hum_x10 / 10.0f;
            if (hum_data[i] < min_val) min_val = hum_data[i];
            if (hum_data[i] > max_val) max_val = hum_data[i];
        }
    }

    drawBmeGraph(oled, hum_data, count, min_val, max_val, "%%");

#if QWATCH_M5STICKS3
    if (isIpsColorMode()) {
        const UiThemePalette& th = getUiTheme(settingsManager.get().ips_palette_idx);
        drawIpsBmeSparkPage("HYGROMETER", "2/5", buf, hum_data, count, min_val, max_val, th.accent_secondary);
        setIpsFullFrameReady(true);
    }
#endif
}

void DisplayManager::drawBmePage3Temperature() {
    EnvironmentData env = sensors.getEnvData();

    oled.setFont(getTitleFont());
    oled.drawStr(2, 17, "THERMOMETER");
    drawThermometerIcon(112, 14);

    oled.setFont(u8g2_font_ncenB12_tr);
    char buf[32];
    snprintf(buf, sizeof(buf), "%.1f \260C", env.temperature);
    oled.drawStr(2, 31, buf);

    BMEHistoryEntry history[64];
    bool has_h = sensors.getBmeHistory(history, 64);
    float temp_data[64];
    int count = 0;
    float min_val = 100.0f, max_val = -50.0f;

    if (has_h) {
        int total = sensors.getBmeHistoryCount();
        count = (total < 64) ? total : 64;
        for (int i = 0; i < count; i++) {
            temp_data[i] = history[i].temp_x10 / 10.0f;
            if (temp_data[i] < min_val) min_val = temp_data[i];
            if (temp_data[i] > max_val) max_val = temp_data[i];
        }
    }

    drawBmeGraph(oled, temp_data, count, min_val, max_val, "\260C");

#if QWATCH_M5STICKS3
    if (isIpsColorMode()) {
        const UiThemePalette& th = getUiTheme(settingsManager.get().ips_palette_idx);
        char ips_buf[32];
        snprintf(ips_buf, sizeof(ips_buf), "%.1f C", env.temperature);
        drawIpsBmeSparkPage("THERMOMETER", "3/5", ips_buf, temp_data, count, min_val, max_val, th.warn);
        setIpsFullFrameReady(true);
    }
#endif
}

void DisplayManager::drawBmePage4Altitude() {
    EnvironmentData env = sensors.getEnvData();
    BmeHeightState st = sensors.getHeightState();

    oled.setFont(getTitleFont());
    oled.drawStr(2, 17, "RELATIVE ALTITUDE");

    // Cute twin mountain peaks graphic
    oled.drawTriangle(86, 44, 102, 20, 118, 44);
    oled.drawTriangle(104, 44, 116, 28, 126, 44);
    // Summit flag
    oled.drawVLine(102, 16, 4);
    oled.drawPixel(103, 16);
    oled.drawPixel(104, 17);

    oled.setFont(u8g2_font_logisoso16_tr);
    char buf[32];
    snprintf(buf, sizeof(buf), "%.1f m", env.altitude);
    oled.drawStr(6, 36, buf);

    oled.setFont(u8g2_font_5x7_tr);
    if (st == BmeHeightState::OFF) {
        oled.drawStr(4, 52, "[OK]: SET ZERO / REF");
    } else if (st == BmeHeightState::MEASURING) {
        oled.drawStr(4, 52, "[MEASURING] OK:PAUSE");
    } else if (st == BmeHeightState::PAUSED) {
        oled.drawStr(4, 52, "[PAUSED]    OK:RESUME");
    }

#if QWATCH_M5STICKS3
    if (isIpsColorMode()) {
        const UiThemePalette& th = getUiTheme(settingsManager.get().ips_palette_idx);
        s_ips_canvas.fillScreen(th.bg);
        drawIpsHeaderBar("RELATIVE ALTITUDE", "4/5", th, th.good);

        drawIpsBentoCard(8, 28, 224, 68, 12, th.card, th.card_border);

        // Layered color mountains & snow cap + summit flag
        s_ips_canvas.fillTriangle(142, 90, 178, 38, 214, 90, th.accent_secondary);
        s_ips_canvas.fillTriangle(168, 53, 178, 38, 188, 53, th.text_primary);
        s_ips_canvas.fillTriangle(184, 90, 206, 54, 226, 90, th.good);
        s_ips_canvas.fillTriangle(199, 65, 206, 54, 213, 65, th.text_primary);
        s_ips_canvas.drawFastVLine(178, 30, 9, th.text_primary);
        s_ips_canvas.fillTriangle(179, 30, 179, 36, 187, 33, th.alert);

        s_ips_canvas.setFont(&fonts::Font4);
        s_ips_canvas.setTextDatum(ML_DATUM);
        s_ips_canvas.setTextColor(th.text_primary);
        s_ips_canvas.drawString(buf, 18, 56);

        const char* st_txt = (st == BmeHeightState::MEASURING) ? "MEASURING" : ((st == BmeHeightState::PAUSED) ? "PAUSED" : "READY");
        uint16_t st_col = (st == BmeHeightState::MEASURING) ? th.good : ((st == BmeHeightState::PAUSED) ? th.warn : th.accent_secondary);
        s_ips_canvas.fillSmoothRoundRect(18, 72, 74, 16, 5, st_col);
        s_ips_canvas.setFont(&fonts::Font0);
        s_ips_canvas.setTextDatum(MC_DATUM);
        s_ips_canvas.setTextColor(th.bg);
        s_ips_canvas.drawString(st_txt, 55, 80);

        s_ips_canvas.fillSmoothRoundRect(8, 102, 224, 20, 7, th.bg_alt);
        s_ips_canvas.setTextColor(th.accent_secondary);
        const char* hint = (st == BmeHeightState::OFF) ? "[OK] SET ZERO / REF" : ((st == BmeHeightState::MEASURING) ? "[OK] PAUSE" : "[OK] RESUME");
        s_ips_canvas.drawString(hint, 120, 112);

        s_ips_canvas.setTextDatum(TL_DATUM);
        drawIpsBottomStrip(th);
        setIpsFullFrameReady(true);
    }
#endif
}

void DisplayManager::drawBmePage5Info() {
    oled.setFont(getTitleFont());
    oled.drawStr(2, 14, "SENSOR TUNING");
    oled.drawLine(0, 16, 128, 16);

    oled.setFont(u8g2_font_5x7_tf);
    bool ok = sensors.isBmeOk();
    oled.drawStr(4, 26, ok ? "STATUS: BME280 ACTIVE" : "STATUS: NOT DETECTED");

    char buf[64];
    snprintf(buf, sizeof(buf), "T-OFFSET : %+.1f \260C (UP/DN)", sensors.getTempOffset());
    oled.drawStr(4, 37, buf);

    snprintf(buf, sizeof(buf), "SEA REF  : %.1f hPa", sensors.getReferencePressure());
    oled.drawStr(4, 48, buf);

    oled.setFont(u8g2_font_4x6_tr);
    oled.drawStr(4, 60, "[UP/DN]: OFFSET  [OK]: RESET");

#if QWATCH_M5STICKS3
    if (isIpsColorMode()) {
        const UiThemePalette& th = getUiTheme(settingsManager.get().ips_palette_idx);
        s_ips_canvas.fillScreen(th.bg);
        drawIpsHeaderBar("SENSOR TUNING", "5/5", th, ok ? th.good : th.alert);

        drawIpsBentoCard(8, 28, 224, 22, 7, th.card, ok ? th.good : th.alert);
        s_ips_canvas.setFont(&fonts::Font2);
        s_ips_canvas.setTextDatum(ML_DATUM);
        s_ips_canvas.setTextColor(th.text_secondary);
        s_ips_canvas.drawString("BME280 STATUS", 16, 39);
        drawIpsValueBadge(224, 39, ok ? "ACTIVE" : "OFF", th, true);

        drawIpsBentoCard(8, 54, 224, 22, 7, th.card, th.card_border);
        s_ips_canvas.setTextDatum(ML_DATUM);
        s_ips_canvas.setTextColor(th.text_primary);
        s_ips_canvas.drawString("TEMP OFFSET", 16, 65);
        snprintf(buf, sizeof(buf), "%+.1f C", sensors.getTempOffset());
        drawIpsValueBadge(224, 65, buf, th, true);

        drawIpsBentoCard(8, 80, 224, 22, 7, th.card, th.card_border);
        s_ips_canvas.setTextDatum(ML_DATUM);
        s_ips_canvas.setTextColor(th.text_primary);
        s_ips_canvas.drawString("SEA LEVEL REF", 16, 91);
        snprintf(buf, sizeof(buf), "%.1f hPa", sensors.getReferencePressure());
        drawIpsValueBadge(224, 91, buf, th, true);

        s_ips_canvas.fillSmoothRoundRect(8, 106, 224, 17, 6, th.bg_alt);
        s_ips_canvas.setFont(&fonts::Font0);
        s_ips_canvas.setTextDatum(MC_DATUM);
        s_ips_canvas.setTextColor(th.accent_secondary);
        s_ips_canvas.drawString("[UP/DN] OFFSET   [OK] RESET", 120, 114);

        s_ips_canvas.setTextDatum(TL_DATUM);
        drawIpsBottomStrip(th);
        setIpsFullFrameReady(true);
    }
#endif
}


void DisplayManager::drawAppAudio() {
    oled.setFont(u8g2_font_6x10_tr);
    SoundSubmenu sub = ui.getSoundSubmenu();

    if (sub == SoundSubmenu::MAIN) {
        drawStandardMenu("SOUND SYSTEM", ui.sound_main_items, UICore::SOUND_MAIN_ITEM_COUNT, ui.getSoundSelection(), ui.getSoundScrollOffset());
    } else if (sub == SoundSubmenu::SETTINGS) {
        String vals[5];
        vals[0] = soundManager.isMasterSwitchOn() ? "ON" : "OFF";
        vals[1] = String(soundManager.getVolumePct()) + "%";
        vals[2] = soundManager.isButtonSoundsEnabled() ? "ON" : "OFF";
        vals[3] = soundManager.isNotificationsEnabled() ? "ON" : "OFF";
        vals[4] = SOUND_STYLE_OPTIONS[(int)soundManager.getStyle()];
        drawStandardMenu("SOUND SETTINGS", ui.sound_settings_items, UICore::SOUND_SETTINGS_ITEM_COUNT, ui.getSoundSelection(), ui.getSoundScrollOffset(), vals);
    } else if (sub == SoundSubmenu::EFFECTS) {
        drawStandardMenu("SOUND EFFECTS", ui.sound_effects_items, UICore::SOUND_EFFECTS_ITEM_COUNT, ui.getSoundSelection(), ui.getSoundScrollOffset());
    } else if (sub == SoundSubmenu::CREATOR_LIST) {
        FileInfo entries[16];
        size_t count = fileManager.listDir("/sounds", entries, 16);
        const char* items[17];
        items[0] = "+ New Melody";
        for (size_t i = 0; i < count; i++) {
            items[i + 1] = entries[i].name.c_str();
        }
        drawStandardMenu("MELODY CREATOR", items, count + 1, ui.getSoundSelection(), ui.getSoundScrollOffset());
    } else if (sub == SoundSubmenu::CREATOR_EDIT) {
        oled.setFont(u8g2_font_5x7_tf);
        String title = "MELODY: " + ui.getActiveMelodyName();
        oled.drawStr(2, 17, title.c_str());
        oled.drawLine(0, 19, 128, 19);

        oled.setFont(u8g2_font_6x10_tf);
        int total = ui.getCreatorNoteCount();
        int cursor = ui.getCreatorCursor();
        int field = ui.getCreatorEditField();
        const SoundNote* notes = ui.getCreatorNotes();

        if (total == 0) {
            oled.drawStr(10, 36, "(NO NOTES IN MELODY)");
        } else {
            char buf[32];
            snprintf(buf, sizeof(buf), "%sPOS: %d/%d", (field == 0 ? ">" : " "), cursor + 1, total);
            oled.drawStr(4, 29, buf);

            snprintf(buf, sizeof(buf), "%sFREQ: %d Hz", (field == 1 ? ">" : " "), notes[cursor].freq);
            oled.drawStr(4, 39, buf);

            snprintf(buf, sizeof(buf), "%sDUR : %d ms", (field == 2 ? ">" : " "), notes[cursor].duration);
            oled.drawStr(4, 49, buf);

            const char* actStr = (field == 3) ? "> [INSERT NOTE]" : ((field == 4) ? "> [DELETE NOTE]" : ((field == 5) ? "> [SAVE & PLAY]" : "  [OK: NEXT FIELD]"));
            oled.drawStr(4, 59, actStr);
        }

#if QWATCH_M5STICKS3
        if (isIpsColorMode()) {
            const UiThemePalette& th = getUiTheme(settingsManager.get().ips_palette_idx);
            s_ips_canvas.fillScreen(th.bg);
            drawIpsHeaderBar(("MELODY: " + ui.getActiveMelodyName()).c_str(), "EDIT", th, th.accent_cute);
            if (total == 0) {
                drawIpsBentoCard(14, 38, 212, 64, 12, th.card, th.card_border);
                s_ips_canvas.setFont(&fonts::Font2);
                s_ips_canvas.setTextDatum(MC_DATUM);
                s_ips_canvas.setTextColor(th.text_secondary);
                s_ips_canvas.drawString("(NO NOTES IN MELODY)", 120, 70);
            } else {
                auto drawCEditRow = [&](int y, const char* lbl, const char* val, bool act) {
                    drawIpsBentoCard(8, y, 224, 21, 6, act ? th.card : th.bg_alt, act ? th.accent_primary : th.dim);
                    s_ips_canvas.setFont(&fonts::Font2);
                    s_ips_canvas.setTextDatum(ML_DATUM);
                    s_ips_canvas.setTextColor(act ? th.text_primary : th.text_secondary);
                    s_ips_canvas.drawString(lbl, 16, y + 10);
                    drawIpsValueBadge(224, y + 10, val, th, act);
                };
                char b0[16], b1[16], b2[16];
                snprintf(b0, sizeof(b0), "%d/%d", cursor + 1, total);
                snprintf(b1, sizeof(b1), "%d Hz", notes[cursor].freq);
                snprintf(b2, sizeof(b2), "%d ms", notes[cursor].duration);
                drawCEditRow(27, "NOTE POSITION", b0, field == 0);
                drawCEditRow(51, "FREQUENCY", b1, field == 1);
                drawCEditRow(75, "DURATION", b2, field == 2);
                const char* act_lbl = (field == 3) ? "INSERT NOTE" : ((field == 4) ? "DELETE NOTE" : ((field == 5) ? "SAVE & PLAY" : "OK: NEXT FIELD"));
                s_ips_canvas.fillSmoothRoundRect(8, 100, 224, 22, 7, (field >= 3) ? th.accent_cute : th.bg_alt);
                s_ips_canvas.setFont(&fonts::Font2);
                s_ips_canvas.setTextDatum(MC_DATUM);
                s_ips_canvas.setTextColor((field >= 3) ? th.bg : th.accent_secondary);
                s_ips_canvas.drawString(act_lbl, 120, 111);
            }
            s_ips_canvas.setTextDatum(TL_DATUM);
            drawIpsBottomStrip(th);
            setIpsFullFrameReady(true);
        }
#endif
    } else if (sub == SoundSubmenu::COMPOSER) {
        oled.setFont(u8g2_font_6x10_tf);
        oled.drawStr(10, 12, "BASIC COMPOSER");
        oled.drawLine(0, 15, 128, 15);

        static const char* const n_names[] = { "C", "D", "E", "F", "G", "A", "B", "RES" };
        static const char* const d_names[] = { "1/8", "1/4", "1/2", "1/1" };

        String noteStr = "NOTE: " + String(n_names[ui.getComposerNoteIdx()]);
        String durStr  = "DUR:  " + String(d_names[ui.getComposerDurIdx()]);
        String seqStr  = "SEQ:  " + String(ui.getComposerCount()) + " NOTES";

        oled.drawStr(4, 28, noteStr.c_str());
        oled.drawStr(4, 40, durStr.c_str());
        oled.drawStr(4, 52, seqStr.c_str());

        oled.setFont(u8g2_font_4x6_tr);
        oled.drawStr(4, 62, "OK:ADD L-OK:PLAY&SAVE");

#if QWATCH_M5STICKS3
        if (isIpsColorMode()) {
            const UiThemePalette& th = getUiTheme(settingsManager.get().ips_palette_idx);
            s_ips_canvas.fillScreen(th.bg);
            char sb[16];
            snprintf(sb, sizeof(sb), "%d NTS", ui.getComposerCount());
            drawIpsHeaderBar("BASIC COMPOSER", sb, th, th.accent_primary);

            drawIpsBentoCard(8, 28, 108, 62, 11, th.card, th.accent_primary);
            s_ips_canvas.setFont(&fonts::Font0);
            s_ips_canvas.setTextDatum(MC_DATUM);
            s_ips_canvas.setTextColor(th.text_secondary);
            s_ips_canvas.drawString("NOTE [UP]", 62, 42);
            s_ips_canvas.setFont(&fonts::Font4);
            s_ips_canvas.setTextColor(th.accent_primary);
            s_ips_canvas.drawString(n_names[ui.getComposerNoteIdx()], 62, 68);

            drawIpsBentoCard(124, 28, 108, 62, 11, th.card, th.accent_secondary);
            s_ips_canvas.setFont(&fonts::Font0);
            s_ips_canvas.setTextColor(th.text_secondary);
            s_ips_canvas.drawString("DURATION [DN]", 178, 42);
            s_ips_canvas.setFont(&fonts::Font4);
            s_ips_canvas.setTextColor(th.accent_secondary);
            s_ips_canvas.drawString(d_names[ui.getComposerDurIdx()], 178, 68);

            s_ips_canvas.fillSmoothRoundRect(8, 98, 224, 24, 7, th.bg_alt);
            s_ips_canvas.setFont(&fonts::Font0);
            s_ips_canvas.setTextColor(th.good);
            s_ips_canvas.drawString("[OK] ADD NOTE   [HOLD OK] PLAY & SAVE", 120, 110);
            s_ips_canvas.setTextDatum(TL_DATUM);
            drawIpsBottomStrip(th);
            setIpsFullFrameReady(true);
        }
#endif
    } else if (sub == SoundSubmenu::LAB) {
        drawStandardMenu("SOUND LAB", ui.sound_lab_items, UICore::SOUND_LAB_ITEM_COUNT, ui.getSoundSelection(), ui.getSoundScrollOffset());
    } else if (sub == SoundSubmenu::METRONOME) {
        oled.setFont(u8g2_font_6x10_tf);
        oled.drawStr(25, 12, "METRONOME");
        oled.drawLine(0, 15, 128, 15);

        String bpmStr = "BPM: " + String(ui.getMetronomeBpm());
        oled.drawStr(35, 30, bpmStr.c_str());

        int beat = ui.getMetronomeBeat();
        for (int i = 1; i <= 4; i++) {
            int x = 28 + (i - 1) * 20;
            if (i == beat && ui.isMetronomeActive()) {
                oled.drawDisc(x, 48, 5);
            } else {
                oled.drawCircle(x, 48, 5);
            }
        }

        oled.drawStr(22, 62, ui.isMetronomeActive() ? "[RUNNING]" : "[STOPPED]");

#if QWATCH_M5STICKS3
        if (isIpsColorMode()) {
            const UiThemePalette& th = getUiTheme(settingsManager.get().ips_palette_idx);
            s_ips_canvas.fillScreen(th.bg);
            bool active = ui.isMetronomeActive();
            drawIpsHeaderBar("METRONOME", active ? "RUN" : "STOP", th, active ? th.good : th.warn);

            drawIpsBentoCard(14, 28, 212, 42, 10, th.card, th.accent_primary);
            char bpm_b[16];
            snprintf(bpm_b, sizeof(bpm_b), "%d BPM", ui.getMetronomeBpm());
            s_ips_canvas.setFont(&fonts::Font4);
            s_ips_canvas.setTextDatum(MC_DATUM);
            s_ips_canvas.setTextColor(th.text_primary);
            s_ips_canvas.drawString(bpm_b, 120, 49);

            for (int i = 1; i <= 4; i++) {
                int ox = 48 + (i - 1) * 48;
                bool lit = (i == beat && active);
                uint16_t ocol = (i == 1) ? th.warn : th.good;
                if (lit) {
                    s_ips_canvas.fillSmoothCircle(ox, 90, 13, ocol);
                    s_ips_canvas.setTextColor(th.bg);
                } else {
                    s_ips_canvas.fillSmoothCircle(ox, 90, 13, th.card);
                    s_ips_canvas.drawCircle(ox, 90, 13, th.dim);
                    s_ips_canvas.setTextColor(th.text_secondary);
                }
                s_ips_canvas.setFont(&fonts::Font2);
                char bn[4];
                snprintf(bn, sizeof(bn), "%d", i);
                s_ips_canvas.drawString(bn, ox, 90);
            }

            s_ips_canvas.setFont(&fonts::Font0);
            s_ips_canvas.setTextColor(th.accent_secondary);
            s_ips_canvas.drawString("[UP/DN] BPM   [OK] START/STOP", 120, 117);
            s_ips_canvas.setTextDatum(TL_DATUM);
            drawIpsBottomStrip(th);
            setIpsFullFrameReady(true);
        }
#endif
    } else if (sub == SoundSubmenu::MORSE) {
        oled.setFont(u8g2_font_6x10_tf);
        oled.drawStr(15, 12, "MORSE SOUNDER");
        oled.drawLine(0, 15, 128, 15);

        oled.drawStr(10, 30, "UP:   TX CQ CQ");
        oled.drawStr(10, 42, "DN:   TX SOS");
        oled.drawStr(10, 54, "OK:   CUSTOM TEXT");

#if QWATCH_M5STICKS3
        if (isIpsColorMode()) {
            const UiThemePalette& th = getUiTheme(settingsManager.get().ips_palette_idx);
            s_ips_canvas.fillScreen(th.bg);
            drawIpsHeaderBar("MORSE SOUNDER", "CW", th, th.warn);
            auto drawMorseCard = [&](int y, const char* key, const char* desc, uint16_t col) {
                drawIpsBentoCard(10, y, 220, 28, 8, th.card, col);
                s_ips_canvas.fillSmoothRoundRect(16, y + 6, 44, 16, 5, col);
                s_ips_canvas.setFont(&fonts::Font0);
                s_ips_canvas.setTextDatum(MC_DATUM);
                s_ips_canvas.setTextColor(th.bg);
                s_ips_canvas.drawString(key, 38, y + 14);
                s_ips_canvas.setFont(&fonts::Font2);
                s_ips_canvas.setTextDatum(ML_DATUM);
                s_ips_canvas.setTextColor(th.text_primary);
                s_ips_canvas.drawString(desc, 70, y + 14);
            };
            drawMorseCard(28, "UP", "TX CQ CQ", th.accent_secondary);
            drawMorseCard(61, "DN", "TX SOS", th.alert);
            drawMorseCard(94, "OK", "CUSTOM TEXT", th.good);
            s_ips_canvas.setTextDatum(TL_DATUM);
            drawIpsBottomStrip(th);
            setIpsFullFrameReady(true);
        }
#endif
    } else if (sub == SoundSubmenu::POLY_SYNTH) {
        drawPolySynth();
    } else if (sub == SoundSubmenu::TUNES) {
        drawJukebox();
    } else if (sub == SoundSubmenu::BEAT_MAKER) {
        drawBeatMaker();
    }

    drawToastOverlay();
}

void DisplayManager::drawPolySynth() {
    oled.setFont(u8g2_font_5x7_tf);

    // Title / Song status header
    char title[32];
    snprintf(title, sizeof(title), "SYNTH: %s", polySynth.getSongName(polySynth.getActiveSong()));
    oled.drawStr(2, 9, title);
    oled.drawStr(98, 9, polySynth.isPlaying() ? "[PLAY]" : "[STOP]");
    oled.drawLine(0, 11, 128, 11);

    // 4 Polyphonic Voices Telemetry
    for (uint8_t ch = 0; ch < PolySynth::NUM_CHANNELS; ch++) {
        int y = 20 + ch * 9;
        uint16_t freq = polySynth.getChannelFreq(ch);
        uint8_t vol = polySynth.getChannelVolume(ch);

        const char* sw = "SQ50";
        switch (polySynth.getWaveType(ch)) {
            case WaveType::SQUARE_50: sw = "SQ50"; break;
            case WaveType::PULSE_25:  sw = "PL25"; break;
            case WaveType::PULSE_12:  sw = "PL12"; break;
            case WaveType::TRIANGLE:  sw = "TRIA"; break;
            case WaveType::SAWTOOTH:  sw = "SAWT"; break;
            case WaveType::NOISE:     sw = "NOIS"; break;
            default: sw = "WAVE"; break;
        }

        char row[32];
        if (polySynth.isMuted(ch)) {
            snprintf(row, sizeof(row), "C%u:[MUTE] %s", ch + 1, sw);
        } else if (freq > 0) {
            snprintf(row, sizeof(row), "C%u:%4uHz %s", ch + 1, freq, sw);
        } else {
            snprintf(row, sizeof(row), "C%u: ----Hz %s", ch + 1, sw);
        }
        oled.drawStr(2, y, row);

        // Amplitude / volume level bar on right
        oled.drawFrame(98, y - 6, 28, 6);
        if (vol > 0 && freq > 0 && !polySynth.isMuted(ch)) {
            int fill = (vol * 26) / 15;
            if (fill > 26) fill = 26;
            if (fill < 2) fill = 2;
            oled.drawBox(99, y - 5, fill, 4);
        }
    }

    oled.drawLine(0, 53, 128, 53);

    // Controls footer or 16-step beat progression
    if (polySynth.isPlaying()) {
        uint16_t step = polySynth.getSongStep();
        for (uint16_t s = 0; s < 16; s++) {
            int x = 4 + s * 7;
            if (s == step) {
                oled.drawBox(x, 56, 5, 5);
            } else {
                oled.drawFrame(x, 56, 5, 5);
            }
        }
    } else {
        oled.drawStr(4, 62, "OK:PLAY/STP  UP/DN:SONG");
    }

#if QWATCH_M5STICKS3
    if (isIpsColorMode()) {
        const UiThemePalette& th = getUiTheme(settingsManager.get().ips_palette_idx);
        s_ips_canvas.fillScreen(th.bg);
        drawIpsHeaderBar(polySynth.getSongName(polySynth.getActiveSong()), polySynth.isPlaying() ? "PLAY" : "STOP", th, polySynth.isPlaying() ? th.good : th.warn);

        const uint16_t ch_cols[4] = {th.accent_primary, th.accent_secondary, th.good, th.warn};
        for (uint8_t ch = 0; ch < PolySynth::NUM_CHANNELS; ch++) {
            int ry = 26 + ch * 18;
            bool muted = polySynth.isMuted(ch);
            uint16_t freq = polySynth.getChannelFreq(ch);
            uint8_t vol = polySynth.getChannelVolume(ch);
            uint16_t col = muted ? th.dim : ch_cols[ch];

            drawIpsBentoCard(6, ry, 152, 16, 4, th.card, muted ? th.dim : col);
            char cb[24];
            if (muted) snprintf(cb, sizeof(cb), "C%u MUTE", ch + 1);
            else if (freq > 0) snprintf(cb, sizeof(cb), "C%u %4uHz", ch + 1, freq);
            else snprintf(cb, sizeof(cb), "C%u ----Hz", ch + 1);
            s_ips_canvas.setFont(&fonts::Font0);
            s_ips_canvas.setTextDatum(ML_DATUM);
            s_ips_canvas.setTextColor(muted ? th.text_secondary : th.text_primary);
            s_ips_canvas.drawString(cb, 11, ry + 8);

            s_ips_canvas.fillRoundRect(92, ry + 4, 60, 7, 2, th.bg_alt);
            if (vol > 0 && freq > 0 && !muted) {
                int fw = (vol * 60) / 15;
                if (fw > 60) fw = 60;
                s_ips_canvas.fillRoundRect(92, ry + 4, fw, 7, 2, col);
            }
        }

        // Live Oscilloscope Card (Right)
        const int ox = 164, oy = 26, ow = 70, oh = 70;
        drawIpsBentoCard(ox, oy, ow, oh, 8, th.card, th.accent_primary);
        s_ips_canvas.drawFastHLine(ox + 4, oy + oh / 2, ow - 8, th.dim);
        const uint8_t* osc = polySynth.getLastRenderedBuffer();
        if (osc && (polySynth.isPlaying() || polySynth.isAnyVoiceActive())) {
            int px = ox + 4;
            int py = oy + oh - 6 - ((static_cast<int>(osc[0]) * (oh - 12)) / 255);
            for (int i = 1; i < 64; i++) {
                int cx = ox + 4 + (i * (ow - 8)) / 63;
                int cy = oy + oh - 6 - ((static_cast<int>(osc[i]) * (oh - 12)) / 255);
                s_ips_canvas.drawLine(px, py, cx, cy, th.accent_cute);
                px = cx;
                py = cy;
            }
        }
        s_ips_canvas.setFont(&fonts::Font0);
        s_ips_canvas.setTextDatum(MC_DATUM);
        s_ips_canvas.setTextColor(th.text_secondary);
        s_ips_canvas.drawString("I2S PCM", ox + ow / 2, oy + oh - 8);

        // 16-Step Sequence Bar or Controls
        if (polySynth.isPlaying()) {
            uint16_t step = polySynth.getSongStep();
            for (uint16_t s = 0; s < 16; s++) {
                int bx = 8 + s * 14;
                if (s == step) {
                    s_ips_canvas.fillSmoothRoundRect(bx, 102, 11, 18, 3, th.accent_primary);
                } else {
                    s_ips_canvas.fillSmoothRoundRect(bx, 104, 11, 14, 3, (s % 4 == 0) ? th.card_border : th.bg_alt);
                }
            }
        } else {
            s_ips_canvas.fillSmoothRoundRect(6, 102, 228, 20, 6, th.bg_alt);
            s_ips_canvas.setTextColor(th.accent_secondary);
            s_ips_canvas.drawString("[OK] PLAY/STOP  [HOLD] MUTE  [U/D] SONG", 120, 112);
        }

        s_ips_canvas.setTextDatum(TL_DATUM);
        drawIpsBottomStrip(th);
        setIpsFullFrameReady(true);
    }
#endif
}

void DisplayManager::drawAppMochi() {
    mochiPet.render(oled);
#if QWATCH_M5STICKS3
    if (isIpsColorMode()) {
        if (mochiPet.getSubmode() == MochiSubmode::INTERACTIVE && mochiPet.isPlayingAnim()) {
            if (animEngine.isColorFormat()) {
                // QANC frame already drawn into s_ips_canvas by animEngine.drawFrame()
                s_ips_canvas.fillSmoothRoundRect(6, 5, 76, 15, 4, uiRgb565(12, 18, 34));
                s_ips_canvas.setFont(&fonts::Font0);
                s_ips_canvas.setTextDatum(MC_DATUM);
                s_ips_canvas.setTextColor(uiRgb565(255, 224, 140));
                s_ips_canvas.drawString(mochiPet.getEmoteName(mochiPet.getEmote()), 44, 12);
                s_ips_canvas.setTextDatum(TL_DATUM);
                setDirectColorActive(false);
                setIpsFullFrameReady(true);
            }
            return;
        }
        mochiPet.renderIps(s_ips_canvas);
        setDirectColorActive(false);
        setIpsFullFrameReady(true);
    }
#endif
}

void DisplayManager::drawAppWireless() {
    switch (ui.getReconSubmenu()) {
        case ReconSubmenu::MAIN:
            drawReconMainMenu();
            break;
        case ReconSubmenu::BLE_LIST:
            drawBleList();
            break;
        case ReconSubmenu::BLE_RADAR:
            drawBleRadar();
            break;
        case ReconSubmenu::WIFI_SPECTRUM:
            drawWifiSpectrum();
            break;
        case ReconSubmenu::DEAUTH_DETECT:
            drawDeauthDetect();
            break;
        case ReconSubmenu::PKT_MONITOR:
            drawPacketMonitor();
            break;
    }
}

void DisplayManager::drawReconMainMenu() {
    drawStandardMenu("TACTICAL RECON", ui.recon_main_items, UICore::RECON_MAIN_ITEM_COUNT, ui.getReconSelection(), ui.getReconScrollOffset());
}

void DisplayManager::drawBleList() {
    drawTopStatusBar();

    oled.setFont(u8g2_font_5x7_tf);
    int count = wirelessRecon.getBleTargetCount();
    char header[32];
    snprintf(header, sizeof(header), "BLE SCAN (%d)", count);
    oled.drawStr(0, 18, header);
    oled.drawHLine(0, 21, 128);

    if (count == 0) {
        oled.setFont(u8g2_font_6x10_tf);
        oled.drawStr(12, 38, "NO TARGETS FOUND");
        oled.setFont(u8g2_font_5x7_tf);
        oled.drawStr(12, 52, "[OK]: START SCAN");
        return;
    }

    int sel = ui.getBleListSelection();
    int offset = ui.getBleListScrollOffset();

    for (int i = 0; i < 4; i++) {
        int idx = offset + i;
        if (idx >= count) break;

        const BleTarget* tgt = wirelessRecon.getBleTarget(idx);
        if (!tgt) continue;

        int y = 31 + (i * 10);

        if (idx == sel) {
            oled.drawBox(0, y - 9, 120, 11);
            oled.setDrawColor(0);
            oled.setFont(u8g2_font_6x10_tf);
            oled.drawStr(2, y, tgt->name[0] ? tgt->name : tgt->mac);

            char rssi_str[12];
            snprintf(rssi_str, sizeof(rssi_str), "%ddB", tgt->rssi);
            int rw = oled.getStrWidth(rssi_str);
            oled.drawStr(118 - rw, y, rssi_str);
            oled.setDrawColor(1);
        } else {
            oled.setFont(u8g2_font_6x10_tf);
            oled.drawStr(2, y, tgt->name[0] ? tgt->name : tgt->mac);

            char rssi_str[12];
            snprintf(rssi_str, sizeof(rssi_str), "%ddB", tgt->rssi);
            int rw = oled.getStrWidth(rssi_str);
            oled.drawStr(118 - rw, y, rssi_str);
        }
    }

    drawScrollBar(offset, count);

#if QWATCH_M5STICKS3
    if (isIpsColorMode()) {
        const UiThemePalette& th = getUiTheme(settingsManager.get().ips_palette_idx);
        s_ips_canvas.fillScreen(th.bg);
        char hbadge[20];
        snprintf(hbadge, sizeof(hbadge), "%d DEV", count);
        drawIpsHeaderBar("BLE SCANNER", hbadge, th, wirelessRecon.isBleScanning() ? th.good : th.accent_secondary);

        if (count == 0) {
            s_ips_canvas.fillSmoothRoundRect(16, 32, 208, 78, 10, th.card);
            s_ips_canvas.drawRoundRect(16, 32, 208, 78, 10, th.accent_secondary);
            s_ips_canvas.setFont(&fonts::Font2);
            s_ips_canvas.setTextDatum(MC_DATUM);
            s_ips_canvas.setTextColor(th.text_primary);
            s_ips_canvas.drawString("NO BLE TARGETS", 120, 56);
            s_ips_canvas.fillSmoothRoundRect(52, 76, 136, 22, 6, th.accent_secondary);
            s_ips_canvas.setFont(&fonts::Font0);
            s_ips_canvas.setTextColor(th.bg);
            s_ips_canvas.drawString("[OK] START BLE SCAN", 120, 87);
        } else {
            for (int i = 0; i < 4; i++) {
                int idx = offset + i;
                if (idx >= count) break;
                const BleTarget* tgt = wirelessRecon.getBleTarget(idx);
                if (!tgt) continue;

                int ry = 27 + i * 24;
                bool is_sel = (idx == sel);
                uint16_t sig_col = (tgt->rssi >= -65) ? th.good : ((tgt->rssi >= -80) ? th.warn : th.alert);

                s_ips_canvas.fillSmoothRoundRect(6, ry, 218, 21, 6, is_sel ? th.card : th.bg_alt);
                if (is_sel) s_ips_canvas.drawRoundRect(6, ry, 218, 21, 6, th.accent_primary);
                s_ips_canvas.fillRoundRect(9, ry + 4, 3, 13, 1, sig_col);

                s_ips_canvas.setFont(&fonts::Font2);
                s_ips_canvas.setTextDatum(ML_DATUM);
                s_ips_canvas.setTextColor(is_sel ? th.text_primary : th.text_secondary);
                char disp_name[22];
                const char* raw_nm = tgt->name[0] ? tgt->name : tgt->mac;
                snprintf(disp_name, sizeof(disp_name), "%.16s", raw_nm);
                s_ips_canvas.drawString(disp_name, 16, ry + 10);

                // RSSI pill + 4-bar indicator
                char rbuf[12];
                snprintf(rbuf, sizeof(rbuf), "%ddB", tgt->rssi);
                s_ips_canvas.fillSmoothRoundRect(162, ry + 3, 56, 15, 4, th.bg);
                s_ips_canvas.setFont(&fonts::Font0);
                s_ips_canvas.setTextDatum(MC_DATUM);
                s_ips_canvas.setTextColor(sig_col);
                s_ips_canvas.drawString(rbuf, 190, ry + 10);
            }
            if (count > 4) {
                s_ips_canvas.fillRoundRect(229, 28, 5, 92, 2, th.bg_alt);
                int th_h = (92 * 4) / count;
                if (th_h < 16) th_h = 16;
                int max_off = count - 4;
                int th_y = 28 + ((offset * (92 - th_h)) / (max_off > 0 ? max_off : 1));
                s_ips_canvas.fillRoundRect(229, th_y, 5, th_h, 2, th.accent_primary);
            }
        }
        s_ips_canvas.setTextDatum(TL_DATUM);
        drawIpsBottomStrip(th);
        setIpsFullFrameReady(true);
    }
#endif
}

void DisplayManager::drawBleRadar() {
    int cx = 30;
    int cy = 34;

    // Draw tactical radar reticle
    oled.drawCircle(cx, cy, 26);
    oled.drawCircle(cx, cy, 17);
    oled.drawCircle(cx, cy, 8);
    oled.drawHLine(cx - 26, cy, 53);
    oled.drawVLine(cx, cy - 26, 53);

    // Rotating sweep line
    float sweep = ui.getRadarSweepAngle();
    int sx = cx + (int)(26.0f * cosf(sweep));
    int sy = cy + (int)(26.0f * sinf(sweep));
    oled.drawLine(cx, cy, sx, sy);

    // Target blip and lock brackets
    if (wirelessRecon.hasTargetLock()) {
        const BleTarget* tgt = wirelessRecon.getLockedTarget();
        if (tgt) {
            float dist = wirelessRecon.getTargetEstimatedDistance(tgt->rssi);
            float norm = (dist > 12.0f ? 12.0f : dist) / 12.0f;
            int blip_r = (int)(norm * 20.0f) + 4;

            int hash = ((uint8_t)tgt->mac[15] * 13 + (uint8_t)tgt->mac[16] * 7) % 360;
            float bearing = hash * 0.0174532925f;
            int bx = cx + (int)(blip_r * cosf(bearing));
            int by = cy + (int)(blip_r * sinf(bearing));

            oled.drawDisc(bx, by, 2);
            oled.drawFrame(bx - 3, by - 3, 7, 7);
        }
    }

    // Right side: Target HUD info
    oled.setFont(u8g2_font_5x7_tf);
    oled.drawStr(62, 13, "RADAR LOCK");
    oled.drawHLine(60, 15, 68);

    if (wirelessRecon.hasTargetLock()) {
        const BleTarget* tgt = wirelessRecon.getLockedTarget();
        if (tgt) {
            char name_buf[14];
            if (tgt->name[0]) {
                strncpy(name_buf, tgt->name, 11);
                name_buf[11] = '\0';
            } else {
                strncpy(name_buf, tgt->mac + 9, 8);
                name_buf[8] = '\0';
            }
            oled.drawStr(62, 25, name_buf);

            float dist = wirelessRecon.getTargetEstimatedDistance(tgt->rssi);
            char d_buf[16];
            if (dist < 10.0f) {
                snprintf(d_buf, sizeof(d_buf), "D: %.1fm", dist);
            } else {
                snprintf(d_buf, sizeof(d_buf), "D: >10m");
            }
            oled.drawStr(62, 35, d_buf);

            char rssi_buf[16];
            snprintf(rssi_buf, sizeof(rssi_buf), "SIG: %ddB", tgt->rssi);
            oled.drawStr(62, 45, rssi_buf);

            oled.drawFrame(62, 49, 62, 6);
            int bar_w = (tgt->rssi + 100) * 58 / 65;
            if (bar_w < 0) bar_w = 0;
            if (bar_w > 58) bar_w = 58;
            if (bar_w > 0) oled.drawBox(64, 51, bar_w, 2);

            oled.setFont(u8g2_font_4x6_tr);
            oled.drawStr(62, 62, "OK: CYCLE TGT");
        }
    } else {
        oled.drawStr(62, 28, "NO TARGET");
        oled.drawStr(62, 40, "LOCKED");
    }

#if QWATCH_M5STICKS3
    if (isIpsColorMode()) {
        const UiThemePalette& th = getUiTheme(settingsManager.get().ips_palette_idx);
        s_ips_canvas.fillScreen(th.bg);
        bool locked = wirelessRecon.hasTargetLock();
        const BleTarget* tgt = locked ? wirelessRecon.getLockedTarget() : nullptr;
        drawIpsHeaderBar("BLE RADAR", tgt ? "LOCKED" : "SCAN", th, tgt ? th.good : th.accent_secondary);

        // Left circular radar scope
        const int rcx = 56, rcy = 74, rrad = 44;
        s_ips_canvas.fillSmoothCircle(rcx, rcy, rrad + 2, th.bg_alt);
        s_ips_canvas.drawCircle(rcx, rcy, rrad, th.good);
        s_ips_canvas.drawCircle(rcx, rcy, 30, th.card_border);
        s_ips_canvas.drawCircle(rcx, rcy, 15, th.card_border);
        s_ips_canvas.drawFastHLine(rcx - rrad, rcy, rrad * 2, th.card_border);
        s_ips_canvas.drawFastVLine(rcx, rcy - rrad, rrad * 2, th.card_border);

        // Sweep trail + bright leading beam
        for (int t = 3; t >= 1; t--) {
            float ta = sweep - (float)t * 0.14f;
            s_ips_canvas.drawLine(rcx, rcy, rcx + (int)(rrad * cosf(ta)), rcy + (int)(rrad * sinf(ta)), th.card);
        }
        s_ips_canvas.drawLine(rcx, rcy, rcx + (int)(rrad * cosf(sweep)), rcy + (int)(rrad * sinf(sweep)), th.good);

        // Right HUD Panel
        s_ips_canvas.fillSmoothRoundRect(110, 27, 122, 94, 8, th.card);
        s_ips_canvas.drawRoundRect(110, 27, 122, 94, 8, tgt ? th.good : th.card_border);

        if (tgt) {
            float dist = wirelessRecon.getTargetEstimatedDistance(tgt->rssi);
            float norm = (dist > 12.0f ? 12.0f : dist) / 12.0f;
            int blip_r = (int)(norm * 34.0f) + 6;
            int hash = ((uint8_t)tgt->mac[15] * 13 + (uint8_t)tgt->mac[16] * 7) % 360;
            float bearing = hash * 0.0174532925f;
            int bpx = rcx + (int)(blip_r * cosf(bearing));
            int bpy = rcy + (int)(blip_r * sinf(bearing));
            uint16_t bcol = (tgt->rssi >= -65) ? th.good : ((tgt->rssi >= -80) ? th.warn : th.alert);
            s_ips_canvas.fillCircle(bpx, bpy, 4, bcol);
            s_ips_canvas.drawRect(bpx - 6, bpy - 6, 13, 13, th.text_primary);

            s_ips_canvas.setFont(&fonts::Font2);
            s_ips_canvas.setTextDatum(TL_DATUM);
            s_ips_canvas.setTextColor(th.text_primary);
            char nm[16];
            snprintf(nm, sizeof(nm), "%.13s", tgt->name[0] ? tgt->name : (tgt->mac + 6));
            s_ips_canvas.drawString(nm, 118, 34);

            char dbuf[20];
            if (dist < 10.0f) snprintf(dbuf, sizeof(dbuf), "DIST %.1fm", dist);
            else snprintf(dbuf, sizeof(dbuf), "DIST >10m");
            s_ips_canvas.setFont(&fonts::Font0);
            s_ips_canvas.setTextColor(th.accent_secondary);
            s_ips_canvas.drawString(dbuf, 118, 56);

            char rbuf[20];
            snprintf(rbuf, sizeof(rbuf), "RSSI %d dBm", tgt->rssi);
            s_ips_canvas.setTextColor(bcol);
            s_ips_canvas.drawString(rbuf, 118, 70);

            int fill_w = (tgt->rssi + 100) * 104 / 65;
            if (fill_w < 0) fill_w = 0;
            if (fill_w > 104) fill_w = 104;
            s_ips_canvas.fillRoundRect(118, 83, 106, 9, 3, th.bg);
            if (fill_w > 2) s_ips_canvas.fillRoundRect(119, 84, fill_w, 7, 2, bcol);

            s_ips_canvas.setTextColor(th.text_secondary);
            s_ips_canvas.drawString("[OK] CYCLE TARGET", 118, 102);
        } else {
            s_ips_canvas.setFont(&fonts::Font2);
            s_ips_canvas.setTextDatum(MC_DATUM);
            s_ips_canvas.setTextColor(th.text_secondary);
            s_ips_canvas.drawString("NO TARGET", 171, 64);
            s_ips_canvas.setFont(&fonts::Font0);
            s_ips_canvas.drawString("[OK] SCAN / LOCK", 171, 86);
        }

        s_ips_canvas.setTextDatum(TL_DATUM);
        drawIpsBottomStrip(th);
        setIpsFullFrameReady(true);
    }
#endif
}

void DisplayManager::drawWifiSpectrum() {
    oled.setFont(u8g2_font_5x7_tf);
    char hdr[32];
    snprintf(hdr, sizeof(hdr), "2.4G SPECTRUM APs:%u", wirelessRecon.getTotalApsFound());
    oled.drawStr(2, 11, hdr);

    uint8_t best_ch = wirelessRecon.getBestChannel();
    char rec_buf[18];
    snprintf(rec_buf, sizeof(rec_buf), "REC: CH%u", best_ch);
    int rw = oled.getStrWidth(rec_buf);
    oled.drawStr(126 - rw, 11, rec_buf);
    oled.drawHLine(0, 13, 128);

    const WifiChannelStat* stats = wirelessRecon.getChannelStats();
    int start_x = 4;
    int bar_w = 7;
    int spacing = 2;

    for (int i = 0; i < 13; i++) {
        uint8_t ch = i + 1;
        int x = start_x + i * (bar_w + spacing);
        uint16_t ap_count = stats[i].ap_count;
        int bar_h = ap_count * 5;
        if (bar_h > 32) bar_h = 32;
        if (bar_h < 1 && ap_count > 0) bar_h = 1;

        if (bar_h > 0) oled.drawBox(x, 49 - bar_h, bar_w, bar_h);

        if (ch == best_ch) {
            oled.drawPixel(x + 3, 49 - bar_h - 3);
            oled.drawPixel(x + 2, 49 - bar_h - 2);
            oled.drawPixel(x + 4, 49 - bar_h - 2);
        }
    }

    oled.drawHLine(0, 50, 128);

    oled.setFont(u8g2_font_4x6_tr);
    oled.drawStr(start_x + 0 * 9 + 2, 58, "1");
    oled.drawStr(start_x + 5 * 9 + 2, 58, "6");
    oled.drawStr(start_x + 10 * 9, 58, "11");

    for (int i = 0; i < 13; i++) {
        int x = start_x + i * 9 + 3;
        oled.drawVLine(x, 51, 2);
    }

    oled.drawStr(2, 64, "[OK]: RESCAN CHANNELS");

#if QWATCH_M5STICKS3
    if (isIpsColorMode()) {
        const UiThemePalette& th = getUiTheme(settingsManager.get().ips_palette_idx);
        s_ips_canvas.fillScreen(th.bg);
        char sbadge[24];
        snprintf(sbadge, sizeof(sbadge), "%uAP BEST:%u", wirelessRecon.getTotalApsFound(), best_ch);
        drawIpsHeaderBar("2.4G SPECTRUM", sbadge, th, th.good);

        s_ips_canvas.fillSmoothRoundRect(6, 26, 228, 82, 8, th.bg_alt);
        s_ips_canvas.drawFastHLine(12, 54, 216, th.card);
        s_ips_canvas.drawFastHLine(12, 78, 216, th.card);
        s_ips_canvas.drawFastHLine(12, 102, 216, th.card_border);

        for (int i = 0; i < 13; i++) {
            uint8_t ch = i + 1;
            int bx = 12 + i * 17;
            uint16_t ap_count = stats[i].ap_count;
            int bh = ap_count * 10;
            if (bh > 64) bh = 64;
            if (bh < 3 && ap_count > 0) bh = 3;

            uint16_t bcol = (ap_count <= 2) ? th.good : ((ap_count <= 5) ? th.warn : th.alert);
            if (bh > 0) {
                s_ips_canvas.fillSmoothRoundRect(bx, 102 - bh, 12, bh, 3, bcol);
            } else {
                s_ips_canvas.fillRoundRect(bx, 99, 12, 3, 1, th.card_border);
            }
            if (ch == best_ch) {
                int ty = 102 - bh - 5;
                s_ips_canvas.fillTriangle(bx + 6, ty - 5, bx + 2, ty, bx + 10, ty, th.good);
            }
        }

        s_ips_canvas.setFont(&fonts::Font0);
        s_ips_canvas.setTextDatum(MC_DATUM);
        for (int i = 0; i < 13; i++) {
            char cnum[4];
            snprintf(cnum, sizeof(cnum), "%d", i + 1);
            s_ips_canvas.setTextColor((i + 1 == best_ch) ? th.good : th.text_secondary);
            s_ips_canvas.drawString(cnum, 18 + i * 17, 114);
        }

        s_ips_canvas.setTextDatum(TL_DATUM);
        drawIpsBottomStrip(th);
        setIpsFullFrameReady(true);
    }
#endif
}

void DisplayManager::drawDeauthDetect() {
    if (wirelessRecon.isAttackDetected()) {
        oled.drawBox(0, 0, 128, 13);
        oled.setDrawColor(0);
        oled.setFont(u8g2_font_6x10_tf);
        oled.drawStr(8, 10, "! DEAUTH ATTACK !");
        oled.setDrawColor(1);

        oled.setFont(u8g2_font_5x7_tf);
        const DeauthAttackEvent& evt = wirelessRecon.getLastAttackEvent();
        char buf[36];
        snprintf(buf, sizeof(buf), "RATE: %u/s  TOT: %u", wirelessRecon.getDeauthRatePerSec(), wirelessRecon.getDeauthCount());
        oled.drawStr(2, 23, buf);

        char src_str[18], tgt_str[18];
        WirelessRecon::formatMac(evt.source_mac.bytes, src_str, sizeof(src_str));
        WirelessRecon::formatMac(evt.target_mac.bytes, tgt_str, sizeof(tgt_str));

        snprintf(buf, sizeof(buf), "ATK: %s", src_str);
        oled.drawStr(2, 34, buf);
        snprintf(buf, sizeof(buf), "VIC: %s", tgt_str);
        oled.drawStr(2, 45, buf);
        snprintf(buf, sizeof(buf), "SIG: %ddB  RC: 0x%02X", evt.rssi, evt.reason_code);
        oled.drawStr(2, 56, buf);

        oled.setFont(u8g2_font_4x6_tr);
        oled.drawStr(2, 64, "UP/DN: CH   OK: RESET");
    } else {
        drawTopStatusBar();

        oled.setFont(u8g2_font_5x7_tf);
        oled.drawStr(0, 18, "802.11 IDS SENTRY");
        oled.drawHLine(0, 21, 128);

        oled.setFont(u8g2_font_6x10_tf);
        oled.drawStr(4, 33, "STATUS: ALL CLEAR");

        oled.setFont(u8g2_font_5x7_tf);
        char buf[32];
        snprintf(buf, sizeof(buf), "CH: %u (PROMISCUOUS)", wirelessRecon.getActiveChannel());
        oled.drawStr(4, 44, buf);
        snprintf(buf, sizeof(buf), "LOGGED DEAUTHS: %u", wirelessRecon.getDeauthCount());
        oled.drawStr(4, 54, buf);

        oled.setFont(u8g2_font_4x6_tr);
        oled.drawStr(4, 63, "UP/DN: CH   OK: RESET");
    }

#if QWATCH_M5STICKS3
    if (isIpsColorMode()) {
        const UiThemePalette& th = getUiTheme(settingsManager.get().ips_palette_idx);
        s_ips_canvas.fillScreen(th.bg);
        bool atk = wirelessRecon.isAttackDetected();
        char dbadge[16];
        snprintf(dbadge, sizeof(dbadge), "CH %u", wirelessRecon.getActiveChannel());
        drawIpsHeaderBar(atk ? "! DEAUTH ALERT !" : "802.11 SENTRY", dbadge, th, atk ? th.alert : th.good);

        if (atk) {
            const DeauthAttackEvent& evt = wirelessRecon.getLastAttackEvent();
            char src_str[18], tgt_str[18], buf[36];
            WirelessRecon::formatMac(evt.source_mac.bytes, src_str, sizeof(src_str));
            WirelessRecon::formatMac(evt.target_mac.bytes, tgt_str, sizeof(tgt_str));

            s_ips_canvas.fillSmoothRoundRect(8, 27, 224, 94, 8, th.card);
            s_ips_canvas.drawRoundRect(8, 27, 224, 94, 8, th.alert);

            s_ips_canvas.setFont(&fonts::Font2);
            s_ips_canvas.setTextColor(th.alert);
            snprintf(buf, sizeof(buf), "RATE %u/s  TOT %u", wirelessRecon.getDeauthRatePerSec(), wirelessRecon.getDeauthCount());
            s_ips_canvas.drawString(buf, 16, 33);

            s_ips_canvas.setFont(&fonts::Font0);
            s_ips_canvas.setTextColor(th.warn);
            snprintf(buf, sizeof(buf), "ATK: %s", src_str);
            s_ips_canvas.drawString(buf, 16, 56);
            s_ips_canvas.setTextColor(th.accent_secondary);
            snprintf(buf, sizeof(buf), "VIC: %s", tgt_str);
            s_ips_canvas.drawString(buf, 16, 70);
            s_ips_canvas.setTextColor(th.text_primary);
            snprintf(buf, sizeof(buf), "RSSI: %d dBm   REASON: 0x%02X", evt.rssi, evt.reason_code);
            s_ips_canvas.drawString(buf, 16, 86);
            s_ips_canvas.setTextColor(th.text_secondary);
            s_ips_canvas.drawString("[UP/DN] CH   [OK] RESET STATS", 16, 104);
        } else {
            s_ips_canvas.fillSmoothRoundRect(8, 27, 224, 94, 8, th.card);
            s_ips_canvas.drawRoundRect(8, 27, 224, 94, 8, th.good);

            s_ips_canvas.fillSmoothRoundRect(16, 35, 118, 22, 6, th.good);
            s_ips_canvas.setFont(&fonts::Font2);
            s_ips_canvas.setTextDatum(MC_DATUM);
            s_ips_canvas.setTextColor(th.bg);
            s_ips_canvas.drawString("ALL CLEAR", 75, 46);

            s_ips_canvas.setTextDatum(TL_DATUM);
            s_ips_canvas.setFont(&fonts::Font2);
            s_ips_canvas.setTextColor(th.text_primary);
            char b1[32], b2[32];
            snprintf(b1, sizeof(b1), "PROMISCUOUS: CH %u", wirelessRecon.getActiveChannel());
            snprintf(b2, sizeof(b2), "DEAUTHS LOGGED: %u", wirelessRecon.getDeauthCount());
            s_ips_canvas.drawString(b1, 16, 65);
            s_ips_canvas.setTextColor(wirelessRecon.getDeauthCount() > 0 ? th.warn : th.accent_secondary);
            s_ips_canvas.drawString(b2, 16, 84);

            s_ips_canvas.setFont(&fonts::Font0);
            s_ips_canvas.setTextColor(th.text_secondary);
            s_ips_canvas.drawString("[UP/DN] CH   [OK] RESET STATS", 16, 106);
        }

        s_ips_canvas.setTextDatum(TL_DATUM);
        drawIpsBottomStrip(th);
        setIpsFullFrameReady(true);
    }
#endif
}

void DisplayManager::drawPacketMonitor() {
    oled.setFont(u8g2_font_5x7_tf);
    char hdr[32];
    snprintf(hdr, sizeof(hdr), "PKT MON CH%u", wirelessRecon.getActiveChannel());
    oled.drawStr(2, 9, hdr);

    char rate_str[24];
    snprintf(rate_str, sizeof(rate_str), "%u pkts/s", wirelessRecon.getCurrentPacketRate());
    int rw = oled.getStrWidth(rate_str);
    oled.drawStr(126 - rw, 9, rate_str);
    oled.drawHLine(0, 11, 128);

    const uint8_t* history = wirelessRecon.getPacketRateHistory();
    for (int i = 0; i < 64; i++) {
        uint8_t val = history[i];
        int h = (val > 30 ? 30 : val);
        if (h > 0) {
            oled.drawVLine(i * 2, 44 - h, h);
            oled.drawVLine(i * 2 + 1, 44 - h, h);
        }
    }
    oled.drawHLine(0, 45, 128);

    uint8_t mgmt, ctrl, data;
    wirelessRecon.getPacketTypePercentages(mgmt, ctrl, data);
    char brk[36];
    snprintf(brk, sizeof(brk), "M:%u%% C:%u%% D:%u%%", mgmt, ctrl, data);
    oled.setFont(u8g2_font_5x7_tf);
    oled.drawStr(2, 54, brk);

    char tot[20];
    snprintf(tot, sizeof(tot), "N:%u", wirelessRecon.getTotalPackets());
    int tw = oled.getStrWidth(tot);
    oled.drawStr(126 - tw, 54, tot);

    oled.drawFrame(2, 57, 124, 6);
    int mgmt_w = (mgmt * 120) / 100;
    int ctrl_w = (ctrl * 120) / 100;
    int data_w = 120 - mgmt_w - ctrl_w;
    if (mgmt_w > 0) oled.drawBox(4, 59, mgmt_w, 2);
    if (ctrl_w > 0) {
        for (int x = 4 + mgmt_w; x < 4 + mgmt_w + ctrl_w; x += 2) {
            oled.drawPixel(x, 59);
            oled.drawPixel(x, 60);
        }
    }
    if (data_w > 0) oled.drawBox(4 + mgmt_w + ctrl_w, 59, data_w, 2);

#if QWATCH_M5STICKS3
    if (isIpsColorMode()) {
        const UiThemePalette& th = getUiTheme(settingsManager.get().ips_palette_idx);
        s_ips_canvas.fillScreen(th.bg);
        char phdr[24], pbadge[20];
        snprintf(phdr, sizeof(phdr), "PKT MON CH%u", wirelessRecon.getActiveChannel());
        snprintf(pbadge, sizeof(pbadge), "%u /s", wirelessRecon.getCurrentPacketRate());
        drawIpsHeaderBar(phdr, pbadge, th, th.accent_primary);

        // Live 64-sample packet sparkline chart
        s_ips_canvas.fillSmoothRoundRect(6, 26, 228, 56, 6, th.bg_alt);
        s_ips_canvas.drawFastHLine(10, 54, 220, th.card);
        for (int i = 0; i < 64; i++) {
            uint8_t val = history[i];
            int bh = (val > 48) ? 48 : val;
            if (bh > 0) {
                int px = 11 + (i * 218) / 64;
                uint16_t col = (val > 25) ? th.alert : ((val > 12) ? th.warn : th.accent_secondary);
                s_ips_canvas.fillRect(px, 79 - bh, 2, bh, col);
            }
        }

        // 3-color stacked MGMT / CTRL / DATA composition bar
        const int bar_w = 224;
        int mw = (mgmt * bar_w) / 100;
        int cw = (ctrl * bar_w) / 100;
        int dw = bar_w - mw - cw;
        s_ips_canvas.fillRoundRect(8, 87, bar_w, 10, 4, th.bg_alt);
        if (mw > 0) s_ips_canvas.fillRect(8, 87, mw, 10, th.accent_primary);
        if (cw > 0) s_ips_canvas.fillRect(8 + mw, 87, cw, 10, th.warn);
        if (dw > 0) s_ips_canvas.fillRect(8 + mw + cw, 87, dw, 10, th.good);
        s_ips_canvas.drawRoundRect(8, 87, bar_w, 10, 4, th.card_border);

        // Legend & totals
        s_ips_canvas.setFont(&fonts::Font0);
        char l1[20], l2[20], l3[20], l4[20];
        snprintf(l1, sizeof(l1), "M:%u%%", mgmt);
        snprintf(l2, sizeof(l2), "C:%u%%", ctrl);
        snprintf(l3, sizeof(l3), "D:%u%%", data);
        snprintf(l4, sizeof(l4), "TOT:%u", wirelessRecon.getTotalPackets());
        s_ips_canvas.setTextColor(th.accent_primary); s_ips_canvas.drawString(l1, 10, 104);
        s_ips_canvas.setTextColor(th.warn);           s_ips_canvas.drawString(l2, 62, 104);
        s_ips_canvas.setTextColor(th.good);           s_ips_canvas.drawString(l3, 114, 104);
        s_ips_canvas.setTextColor(th.text_primary);   s_ips_canvas.drawString(l4, 168, 104);

        s_ips_canvas.setTextDatum(TL_DATUM);
        drawIpsBottomStrip(th);
        setIpsFullFrameReady(true);
    }
#endif
}

void DisplayManager::drawAppVibration() {
    oled.setFont(u8g2_font_5x7_tf);
    char title_buf[24];
    snprintf(title_buf, sizeof(title_buf), "HAPTIC LAB [PIN %d]", VIBRATOR_PIN);
    oled.drawStr(2, 9, title_buf);
    oled.drawHLine(0, 11, 128);

    int total_items = UICore::VIBE_MENU_ITEM_COUNT;
    int sel = ui.getVibeSelection();
    int offset = ui.getVibeOffset();

    // Prepare values column
    String vals[UICore::VIBE_MENU_ITEM_COUNT];
    vals[0] = vibrationManager.isMasterSwitchOn() ? "ON" : "OFF";
    for (int i = 0; i < 7; i++) {
        if (vibrationManager.isVibrating() && static_cast<int>(vibrationManager.getCurrentPattern()) == i) {
            vals[i + 1] = "RUN";
        } else {
            vals[i + 1] = "";
        }
    }
    vals[8] = String(vibrationManager.getIntensity()) + "%";
    vals[9] = vibrationManager.isButtonHapticsEnabled() ? "ON" : "OFF";

    // Draw 4 menu items (Y = 12 to 48)
    for (int i = 0; i < 4; i++) {
        int idx = offset + i;
        if (idx >= total_items) break;

        int y = 20 + (i * 9);
        bool is_selected = (idx == sel);

        if (is_selected) {
            oled.drawBox(0, y - 8, 122, 9);
            oled.setDrawColor(0);
        } else {
            oled.setDrawColor(1);
        }

        oled.setFont(u8g2_font_5x7_tf);
        oled.drawStr(3, y - 1, ui.vibe_menu_items[idx]);

        if (vals[idx].length() > 0) {
            int vw = oled.getStrWidth(vals[idx].c_str());
            oled.drawStr(120 - vw, y - 1, vals[idx].c_str());
        }

        oled.setDrawColor(1);
    }

    // Scrollbar (height 36px, y = 13 to 49)
    if (total_items > 4) {
        int sb_track_h = 36;
        int sb_thumb_h = max(6, (4 * sb_track_h) / total_items);
        int max_offset = total_items - 4;
        int sb_thumb_y = 13 + (offset * (sb_track_h - sb_thumb_h)) / max_offset;
        oled.drawVLine(126, 13, sb_track_h);
        oled.drawBox(125, sb_thumb_y, 3, sb_thumb_h);
    }

    // Footer divider line
    oled.drawHLine(0, 50, 128);

    // Footer Live Haptic HUD (Y = 52 to 64)
    oled.setFont(u8g2_font_5x7_tf);
    if (vibrationManager.isVibrating()) {
        oled.drawBox(2, 53, 26, 10);
        oled.setDrawColor(0);
        oled.drawStr(4, 61, "VIB");
        oled.setDrawColor(1);

        // Animated oscillating wave
        uint32_t t = millis();
        int phase = (t / 30) % 8;
        for (int x = 33; x < 85; x += 4) {
            int dy = ((x + phase * 4) % 8 < 4) ? -3 : 3;
            oled.drawLine(x, 58 + dy, x + 4, 58 - dy);
        }
    } else {
        oled.drawFrame(2, 53, 26, 10);
        oled.drawStr(4, 61, "IDLE");
        oled.drawHLine(33, 58, 52);
    }

    // Right tag: Transistor driver notice
    oled.drawStr(89, 61, "2N2222A");
}

void DisplayManager::drawCuteWeatherIcon(int x, int y, const String& cond) {
    String c = cond;
    c.toLowerCase();

    if (c.indexOf("clear") >= 0 || c.indexOf("sun") >= 0) {
        // Cute smiling sun
        oled.drawDisc(x + 10, y + 10, 5);
        oled.setDrawColor(0);
        // Eyes
        oled.drawPixel(x + 8, y + 9);
        oled.drawPixel(x + 12, y + 9);
        // Smile
        oled.drawPixel(x + 9, y + 11);
        oled.drawPixel(x + 10, y + 12);
        oled.drawPixel(x + 11, y + 11);
        oled.setDrawColor(1);
        // Cardinal rays
        oled.drawVLine(x + 10, y + 2, 2);
        oled.drawVLine(x + 10, y + 16, 2);
        oled.drawHLine(x + 2, y + 10, 2);
        oled.drawHLine(x + 16, y + 10, 2);
        // Diagonal dots
        oled.drawPixel(x + 4, y + 4);
        oled.drawPixel(x + 16, y + 4);
        oled.drawPixel(x + 4, y + 16);
        oled.drawPixel(x + 16, y + 16);
    } else if (c.indexOf("rain") >= 0 || c.indexOf("drizzle") >= 0) {
        // Cute cloud with raindrops
        oled.drawDisc(x + 6, y + 9, 4);
        oled.drawDisc(x + 11, y + 7, 5);
        oled.drawDisc(x + 16, y + 9, 4);
        oled.drawBox(x + 6, y + 9, 11, 4);
        // Raindrops
        oled.drawLine(x + 5, y + 15, x + 3, y + 18);
        oled.drawLine(x + 10, y + 15, x + 8, y + 18);
        oled.drawLine(x + 15, y + 15, x + 13, y + 18);
    } else if (c.indexOf("snow") >= 0) {
        // Cute cloud with snowflakes
        oled.drawDisc(x + 6, y + 9, 4);
        oled.drawDisc(x + 11, y + 7, 5);
        oled.drawDisc(x + 16, y + 9, 4);
        oled.drawBox(x + 6, y + 9, 11, 4);
        // Snow asterisks
        oled.drawPixel(x + 5, y + 15);
        oled.drawPixel(x + 4, y + 16);
        oled.drawPixel(x + 6, y + 16);
        oled.drawPixel(x + 5, y + 17);
        oled.drawPixel(x + 13, y + 15);
        oled.drawPixel(x + 12, y + 16);
        oled.drawPixel(x + 14, y + 16);
        oled.drawPixel(x + 13, y + 17);
    } else if (c.indexOf("thunder") >= 0 || c.indexOf("storm") >= 0) {
        // Cloud with cute lightning bolt
        oled.drawDisc(x + 6, y + 8, 4);
        oled.drawDisc(x + 11, y + 6, 5);
        oled.drawDisc(x + 16, y + 8, 4);
        oled.drawBox(x + 6, y + 8, 11, 4);
        // Lightning bolt
        oled.drawLine(x + 12, y + 13, x + 9, y + 16);
        oled.drawLine(x + 9, y + 16, x + 12, y + 16);
        oled.drawLine(x + 12, y + 16, x + 8, y + 20);
    } else {
        // Default: Cute fluffy cloud with smiling face
        oled.drawDisc(x + 5, y + 11, 5);
        oled.drawDisc(x + 11, y + 8, 6);
        oled.drawDisc(x + 17, y + 11, 5);
        oled.drawBox(x + 5, y + 11, 13, 5);
        // Cute sleepy / smiling face
        oled.setDrawColor(0);
        oled.drawPixel(x + 9, y + 10);
        oled.drawPixel(x + 13, y + 10);
        oled.drawPixel(x + 10, y + 12);
        oled.drawPixel(x + 11, y + 13);
        oled.drawPixel(x + 12, y + 12);
        oled.setDrawColor(1);
    }
}

void DisplayManager::drawThermometerIcon(int x, int y) {
    // Stem outline
    oled.drawFrame(x + 3, y + 1, 4, 10);
    // Bulb at bottom
    oled.drawDisc(x + 4, y + 12, 3);
    // Mercury level
    oled.drawVLine(x + 4, y + 5, 6);
    oled.drawVLine(x + 5, y + 5, 6);
    // Graduation ticks
    oled.drawPixel(x + 8, y + 3);
    oled.drawPixel(x + 8, y + 6);
    oled.drawPixel(x + 8, y + 9);
}

void DisplayManager::drawBarometerIcon(int x, int y) {
    // Circular gauge
    oled.drawCircle(x + 7, y + 7, 6);
    // Dial ticks at 12, 9, 3 o'clock
    oled.drawPixel(x + 7, y + 2);
    oled.drawPixel(x + 2, y + 7);
    oled.drawPixel(x + 12, y + 7);
    // Needle pointing up-right
    oled.drawLine(x + 7, y + 7, x + 10, y + 4);
    // Center pivot
    oled.drawDisc(x + 7, y + 7, 1);
}

void DisplayManager::drawHygrometerIcon(int x, int y) {
    // Water droplet
    oled.drawLine(x + 6, y + 1, x + 2, y + 8);
    oled.drawLine(x + 6, y + 1, x + 10, y + 8);
    oled.drawCircle(x + 6, y + 9, 4);
    // Fill lower half
    oled.drawDisc(x + 6, y + 10, 2);
    // Shine reflection
    oled.drawPixel(x + 5, y + 7);
}

void DisplayManager::drawBeatMaker() {
    oled.setFont(getTitleFont());
    oled.drawStr(2, 8, "BEAT MAKER");

    uint8_t cur_trk = ui.getBeatCursorTrack();
    uint8_t cur_stp = ui.getBeatCursorStep();
    uint8_t play_stp = ui.getBeatStep();
    bool playing = ui.isBeatPlaying();
    uint8_t kit_idx = soundManager.getDrumKit();
    const char* kit_name = soundManager.getDrumKitName(kit_idx);

    char hdr_buf[20];
    snprintf(hdr_buf, sizeof(hdr_buf), "%s %dB", kit_name, ui.getBeatBpm());
    oled.drawStr(66, 8, hdr_buf);
    oled.drawHLine(0, 10, 128);

    // Draw playhead tick at top
    if (playing) {
        int px = 18 + play_stp * 6;
        oled.drawVLine(px + 2, 10, 2);
    }

    // 4-row scrolling window over 8 drum/cymbal tracks for 1-bit OLED & Q-Link
    int oled_off = (cur_trk >= 4 && cur_trk < UICore::BEAT_TRACK_COUNT) ? 4 : 0;
    for (int row = 0; row < 4; row++) {
        int t = oled_off + row;
        int y = 13 + row * 8;
        oled.setFont(u8g2_font_4x6_tr);
        oled.drawStr(2, y + 6, soundManager.getDrumShortName(t));

        for (int s = 0; s < 16; s++) {
            int pad_x = 18 + s * 6;
            bool active = ui.isPadActive(t, s);
            bool is_cursor = (cur_trk == t && cur_stp == s);
            bool is_head = (playing && play_stp == s);

            if (active) {
                oled.drawBox(pad_x, y, 5, 6);
                if (is_head) {
                    oled.setDrawColor(0);
                    oled.drawPixel(pad_x + 2, y + 3);
                    oled.setDrawColor(1);
                }
            } else {
                oled.drawFrame(pad_x, y, 5, 6);
                if (s % 4 == 0) {
                    oled.drawPixel(pad_x + 2, y + 3);
                }
            }

            if (is_cursor) {
                oled.drawFrame(pad_x - 1, y - 1, 7, 8);
            }
        }
    }

    // Bank arrow hint (right edge)
    oled.setFont(u8g2_font_4x6_tr);
    oled.drawStr(120, 19, oled_off == 0 ? "1" : "2");
    oled.drawStr(120, 39, oled_off == 0 ? "v" : "^");

    // Bottom 5-button Control Dock (Track index 8)
    oled.drawHLine(0, 47, 128);
    oled.setFont(u8g2_font_4x6_tr);

    uint8_t ctrl_sel = (cur_trk == UICore::BEAT_TRACK_COUNT) ? (cur_stp % 5) : 255;
    char bpm_short[8];
    snprintf(bpm_short, sizeof(bpm_short), "%dB", ui.getBeatBpm());
    const char* oled_lbls[5] = { playing ? "STOP" : "PLAY", bpm_short, kit_name, "PRST", "CLR" };
    for (int b = 0; b < 5; b++) {
        int bx = 2 + b * 25;
        if (ctrl_sel == b) {
            oled.drawRBox(bx, 49, 24, 12, 2);
            oled.setDrawColor(0);
            oled.drawStr(bx + 3, 58, oled_lbls[b]);
            oled.setDrawColor(1);
        } else {
            oled.drawRFrame(bx, 49, 24, 12, 2);
            oled.drawStr(bx + 3, 58, oled_lbls[b]);
        }
    }

#if QWATCH_M5STICKS3
    if (isIpsColorMode()) {
        const UiThemePalette& th = getUiTheme(settingsManager.get().ips_palette_idx);
        s_ips_canvas.fillScreen(th.bg);
        char bbadge[24];
        snprintf(bbadge, sizeof(bbadge), "%dB %s", ui.getBeatBpm(), kit_name);
        drawIpsHeaderBar("BEAT MAKER", bbadge, th, playing ? th.good : th.accent_primary);

        const uint16_t trk_cols[UICore::BEAT_TRACK_COUNT] = {
            th.alert,                  // 0: KD Kick
            th.warn,                   // 1: SD Snare
            uiRgb565(255, 145, 75),    // 2: CP Clap
            th.accent_cute,            // 3: TM Tom
            th.accent_secondary,       // 4: CH Closed Hat
            uiRgb565(90, 225, 255),    // 5: OH Open Hat
            uiRgb565(255, 215, 80),    // 6: CR Crash Cymbal
            th.good                    // 7: SY Synth/Bell
        };

        for (int t = 0; t < UICore::BEAT_TRACK_COUNT; t++) {
            int ry = 25 + t * 9;
            s_ips_canvas.setFont(&fonts::Font0);
            s_ips_canvas.setTextDatum(ML_DATUM);
            s_ips_canvas.setTextColor(cur_trk == t ? th.text_primary : trk_cols[t]);
            s_ips_canvas.drawString(soundManager.getDrumShortName(t), 5, ry + 4);

            for (int s = 0; s < 16; s++) {
                int px = 26 + s * 13;
                bool active = ui.isPadActive(t, s);
                bool is_cursor = (cur_trk == t && cur_stp == s);
                bool is_head = (playing && play_stp == s);
                if (active) {
                    uint16_t pcol = is_head ? th.text_primary : trk_cols[t];
                    s_ips_canvas.fillSmoothRoundRect(px, ry + 1, 11, 7, 2, pcol);
                } else {
                    s_ips_canvas.fillSmoothRoundRect(px, ry + 1, 11, 7, 2, is_head ? th.card_border : th.bg_alt);
                    if (s % 4 == 0) s_ips_canvas.drawPixel(px + 5, ry + 4, trk_cols[t]);
                }
                if (is_cursor) {
                    s_ips_canvas.drawRoundRect(px - 1, ry, 13, 9, 2, th.text_primary);
                }
            }
        }

        // Bottom 5-Button Action Dock (PLAY/STOP, BPM, KIT, PRST, CLR)
        const char* btn_lbls[5] = { playing ? "STOP" : "PLAY", bpm_short, kit_name, "PRST", "CLR" };
        const uint16_t btn_cols[5] = {
            playing ? th.alert : th.good,
            th.accent_secondary,
            th.accent_primary,
            th.accent_cute,
            th.warn
        };
        for (int b = 0; b < 5; b++) {
            int bx = 7 + b * 46;
            bool bsel = (ctrl_sel == b);
            s_ips_canvas.fillSmoothRoundRect(bx, 101, 43, 21, 5, bsel ? btn_cols[b] : th.card);
            if (!bsel) s_ips_canvas.drawRoundRect(bx, 101, 43, 21, 5, btn_cols[b]);
            s_ips_canvas.setFont(&fonts::Font0);
            s_ips_canvas.setTextDatum(MC_DATUM);
            s_ips_canvas.setTextColor(bsel ? th.bg : th.text_primary);
            s_ips_canvas.drawString(btn_lbls[b], bx + 21, 111);
        }

        s_ips_canvas.setTextDatum(TL_DATUM);
        drawIpsBottomStrip(th);
        setIpsFullFrameReady(true);
    }
#endif
}

void DisplayManager::drawJukebox() {
    oled.setFont(getTitleFont());
    oled.drawStr(2, 7, "JUKEBOX TUNES \247");
    oled.drawLine(0, 9, 128, 9);
    oled.setFont(getMenuFont());

    const int JUKEBOX_COUNT = 6;
    const char* tune_names[JUKEBOX_COUNT] = {
        "Mario Bros Theme",
        "We Wish You Xmas",
        "Happy Birthday",
        "Tetris (Korobeiniki)",
        "Star Wars March",
        "Nokia Ringtone"
    };

    int sel = ui.getJukeboxTune();
    int offset = 0;
    if (sel >= 4) offset = sel - 3;

    int y_pos = 21;
    for (int i = offset; i < offset + 4 && i < JUKEBOX_COUNT; i++) {
        bool is_selected = (i == sel);
        if (is_selected) {
            oled.drawRBox(2, y_pos - 9, 124, 11, 2);
            oled.setDrawColor(0);
        } else {
            oled.setDrawColor(1);
        }

        if (is_selected && ui.isJukeboxPlaying()) {
            oled.drawStr(4, y_pos, "\226");
        } else {
            oled.drawStr(4, y_pos, "\247");
        }
        oled.drawStr(14, y_pos, tune_names[i]);
        oled.setDrawColor(1);
        y_pos += 12;
    }

    drawScrollBar(offset, JUKEBOX_COUNT);

#if QWATCH_M5STICKS3
    if (isIpsColorMode()) {
        const char* vals[JUKEBOX_COUNT] = {"", "", "", "", "", ""};
        for (int i = 0; i < JUKEBOX_COUNT; i++) {
            if (i == 5) vals[i] = ">";
            else if (i == sel && ui.isJukeboxPlaying()) vals[i] = "RUN";
        }
        drawIpsStandardMenuImpl("JUKEBOX TUNES", tune_names, JUKEBOX_COUNT, sel, offset, nullptr, vals);
        setIpsFullFrameReady(true);
    }
#endif
}

void DisplayManager::drawManualTimeSet() {
    oled.setFont(getTitleFont());
    oled.drawStr(2, 7, "MANUAL TIME SET");
    oled.drawLine(0, 9, 128, 9);

    int field = ui.getTimeEditField();
    int h = ui.getManualHour();
    int m = ui.getManualMinute();
    int s = ui.getManualSecond();
    int yr = ui.getManualYear();
    int mo = ui.getManualMonth();
    int d = ui.getManualDay();

    // Time row: HH : MM : SS
    char time_str[8];
    oled.setFont(u8g2_font_7x14_mr);

    // Hour box (field 0)
    snprintf(time_str, sizeof(time_str), "%02d", h);
    if (field == 0) {
        oled.drawRBox(14, 13, 20, 16, 2);
        oled.setDrawColor(0);
        oled.drawStr(17, 26, time_str);
        oled.setDrawColor(1);
    } else {
        oled.drawRFrame(14, 13, 20, 16, 2);
        oled.drawStr(17, 26, time_str);
    }

    oled.drawStr(37, 25, ":");

    // Minute box (field 1)
    snprintf(time_str, sizeof(time_str), "%02d", m);
    if (field == 1) {
        oled.drawRBox(44, 13, 20, 16, 2);
        oled.setDrawColor(0);
        oled.drawStr(47, 26, time_str);
        oled.setDrawColor(1);
    } else {
        oled.drawRFrame(44, 13, 20, 16, 2);
        oled.drawStr(47, 26, time_str);
    }

    oled.drawStr(67, 25, ":");

    // Second box (field 2)
    snprintf(time_str, sizeof(time_str), "%02d", s);
    if (field == 2) {
        oled.drawRBox(74, 13, 20, 16, 2);
        oled.setDrawColor(0);
        oled.drawStr(77, 26, time_str);
        oled.setDrawColor(1);
    } else {
        oled.drawRFrame(74, 13, 20, 16, 2);
        oled.drawStr(77, 26, time_str);
    }

    // Date row: YYYY - MM - DD
    oled.setFont(u8g2_font_6x10_tr);
    char date_str[8];

    // Year (field 3)
    snprintf(date_str, sizeof(date_str), "%04d", yr);
    if (field == 3) {
        oled.drawRBox(14, 32, 30, 13, 2);
        oled.setDrawColor(0);
        oled.drawStr(17, 42, date_str);
        oled.setDrawColor(1);
    } else {
        oled.drawRFrame(14, 32, 30, 13, 2);
        oled.drawStr(17, 42, date_str);
    }

    oled.drawStr(47, 42, "-");

    // Month (field 4)
    snprintf(date_str, sizeof(date_str), "%02d", mo);
    if (field == 4) {
        oled.drawRBox(54, 32, 18, 13, 2);
        oled.setDrawColor(0);
        oled.drawStr(57, 42, date_str);
        oled.setDrawColor(1);
    } else {
        oled.drawRFrame(54, 32, 18, 13, 2);
        oled.drawStr(57, 42, date_str);
    }

    oled.drawStr(75, 42, "-");

    // Day (field 5)
    snprintf(date_str, sizeof(date_str), "%02d", d);
    if (field == 5) {
        oled.drawRBox(82, 32, 18, 13, 2);
        oled.setDrawColor(0);
        oled.drawStr(85, 42, date_str);
        oled.setDrawColor(1);
    } else {
        oled.drawRFrame(82, 32, 18, 13, 2);
        oled.drawStr(85, 42, date_str);
    }

    // Action buttons: [SAVE] (field 6) and [CANCEL] (field 7)
    oled.setFont(u8g2_font_5x7_tf);
    if (field == 6) {
        oled.drawRBox(22, 49, 36, 12, 2);
        oled.setDrawColor(0);
        oled.drawStr(28, 58, "SAVE");
        oled.setDrawColor(1);
    } else {
        oled.drawRFrame(22, 49, 36, 12, 2);
        oled.drawStr(28, 58, "SAVE");
    }

    if (field == 7) {
        oled.drawRBox(70, 49, 42, 12, 2);
        oled.setDrawColor(0);
        oled.drawStr(74, 58, "CANCEL");
        oled.setDrawColor(1);
    } else {
        oled.drawRFrame(70, 49, 42, 12, 2);
        oled.drawStr(74, 58, "CANCEL");
    }
}

const uint8_t* DisplayManager::getTitleFont() const {
    uint8_t style = settingsManager.get().font_style_idx;
    if (style == 0) return u8g2_font_profont10_mr;
    if (style == 1) return u8g2_font_4x6_tr;
    return u8g2_font_5x7_tr;
}

const uint8_t* DisplayManager::getMenuFont() const {
    uint8_t style = settingsManager.get().font_style_idx;
    uint8_t sz = settingsManager.get().font_size_idx;
    if (sz == 1) { // Large
        if (style == 0) return u8g2_font_ncenB10_tr;
        if (style == 1) return u8g2_font_6x10_tf;
        return u8g2_font_6x10_tr;
    } else if (sz == 2) { // Compact
        if (style == 0) return u8g2_font_profont10_mr;
        if (style == 1) return u8g2_font_4x6_tr;
        return u8g2_font_5x7_tr;
    }
    // Regular
    if (style == 0) return u8g2_font_profont11_mr;
    if (style == 1) return u8g2_font_5x7_tf;
    return u8g2_font_6x10_tr;
}

const uint8_t* DisplayManager::getSmallFont() const {
    uint8_t style = settingsManager.get().font_style_idx;
    if (style == 0) return u8g2_font_profont10_mr;
    if (style == 1) return u8g2_font_4x6_tr;
    return u8g2_font_4x6_tr;
}



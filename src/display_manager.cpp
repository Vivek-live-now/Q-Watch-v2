#include "display_manager.h"
#include "button_manager.h"
#include "clock_manager.h"
#include "power_manager.h"
#include "imu_manager.h"
#include "settings_manager.h"
#include "hw_config.h"
#include <algorithm>
#include <cmath>
#include <cstdio>

DisplayManager displayManager;

static const char* const MENU_ITEMS[] = {
    "Watch Face",
    "Theme Color",
    "Battery & PMIC",
    "IMU Telemetry",
    "Set Time & Date",
    "24h / 12h Format",
    "Flip Screen",
    "System About"
};
static constexpr int MENU_COUNT = sizeof(MENU_ITEMS) / sizeof(MENU_ITEMS[0]);

static const char* const FACE_NAMES[] = {"DIGITAL", "ANALOG", "CASIO", "TACTICAL"};
static const char* const THEME_NAMES[] = {"CYAN", "GREEN", "AMBER", "WHITE"};

void DisplayManager::begin() {
    applyRotation();
    canvas.setColorDepth(16);
    canvas.createSprite(QWatchV2::DISPLAY_WIDTH, QWatchV2::DISPLAY_HEIGHT);
    force_redraw = true;
}

void DisplayManager::applyRotation() {
    M5.Display.setRotation(settingsManager.get().rotation);
}

uint16_t DisplayManager::accentColor() const {
    switch (static_cast<ThemeColor>(settingsManager.get().theme_color)) {
        case ThemeColor::THEME_GREEN: return M5.Display.color565(0, 255, 110);
        case ThemeColor::THEME_AMBER: return M5.Display.color565(255, 180, 0);
        case ThemeColor::THEME_WHITE: return M5.Display.color565(235, 240, 245);
        case ThemeColor::THEME_CYAN:
        default:                      return M5.Display.color565(0, 235, 255);
    }
}

uint16_t DisplayManager::dimAccentColor() const {
    switch (static_cast<ThemeColor>(settingsManager.get().theme_color)) {
        case ThemeColor::THEME_GREEN: return M5.Display.color565(0, 95, 45);
        case ThemeColor::THEME_AMBER: return M5.Display.color565(105, 70, 0);
        case ThemeColor::THEME_WHITE: return M5.Display.color565(90, 95, 105);
        case ThemeColor::THEME_CYAN:
        default:                      return M5.Display.color565(0, 95, 110);
    }
}

void DisplayManager::enterTimeEdit() {
    edit_h  = qclock.getHour();
    edit_m  = qclock.getMinute();
    edit_d  = qclock.getDay();
    edit_mo = qclock.getMonth();
    edit_y  = qclock.getYear();
    time_edit_field = 0;
}

void DisplayManager::handleInput() {
    ButtonEvent up     = btnManager.getEvent(BTN_ID_UP);
    ButtonEvent ok     = btnManager.getEvent(BTN_ID_OK);
    ButtonEvent dn     = btnManager.getEvent(BTN_ID_DN);
    ButtonEvent cancel = btnManager.getEvent(BTN_ID_CANCEL);

    if (up == BTN_EVT_NONE && ok == BTN_EVT_NONE && dn == BTN_EVT_NONE && cancel == BTN_EVT_NONE) {
        return;
    }

    // Wake dimmed display on any input
    if (powerManager.isDimmed()) {
        powerManager.setDimmed(false);
        force_redraw = true;
        return;
    }

    force_redraw = true;

    switch (screen) {
        case AppScreen::HOME:
            if (up != BTN_EVT_NONE) {
                settingsManager.cycleWatchFace(1);
            } else if (dn != BTN_EVT_NONE) {
                settingsManager.cycleTheme(1);
            } else if (ok != BTN_EVT_NONE) {
                screen = AppScreen::MENU;
            } else if (cancel != BTN_EVT_NONE) {
                powerManager.setDimmed(true);
            }
            break;

        case AppScreen::MENU:
            if (up != BTN_EVT_NONE) {
                menu_idx = (menu_idx - 1 + MENU_COUNT) % MENU_COUNT;
            } else if (dn != BTN_EVT_NONE) {
                menu_idx = (menu_idx + 1) % MENU_COUNT;
            } else if (cancel != BTN_EVT_NONE) {
                screen = AppScreen::HOME;
            } else if (ok != BTN_EVT_NONE) {
                switch (menu_idx) {
                    case 0: settingsManager.cycleWatchFace(1); break;
                    case 1: settingsManager.cycleTheme(1); break;
                    case 2: screen = AppScreen::BATTERY; break;
                    case 3: screen = AppScreen::IMU; break;
                    case 4: enterTimeEdit(); screen = AppScreen::TIME_SET; break;
                    case 5:
                        settingsManager.get().format_24hr = !settingsManager.get().format_24hr;
                        settingsManager.save();
                        break;
                    case 6:
                        settingsManager.toggleRotation();
                        applyRotation();
                        break;
                    case 7: screen = AppScreen::ABOUT; break;
                }
            }
            break;

        case AppScreen::BATTERY:
            if (up != BTN_EVT_NONE) {
                int b = settingsManager.get().brightness + 25;
                settingsManager.get().brightness = static_cast<uint8_t>(std::min(255, b));
                settingsManager.save();
                powerManager.applyBrightness(settingsManager.get().brightness);
            } else if (dn != BTN_EVT_NONE) {
                int b = settingsManager.get().brightness - 25;
                settingsManager.get().brightness = static_cast<uint8_t>(std::max(30, b));
                settingsManager.save();
                powerManager.applyBrightness(settingsManager.get().brightness);
            } else if (cancel != BTN_EVT_NONE || ok != BTN_EVT_NONE) {
                screen = AppScreen::MENU;
            }
            break;

        case AppScreen::IMU:
            if (ok != BTN_EVT_NONE) {
                imuManager.resetSteps();
            } else if (cancel != BTN_EVT_NONE) {
                screen = AppScreen::MENU;
            }
            break;

        case AppScreen::TIME_SET:
            if (up != BTN_EVT_NONE) {
                switch (time_edit_field) {
                    case 0: edit_h = (edit_h + 1) % 24; break;
                    case 1: edit_m = (edit_m + 1) % 60; break;
                    case 2: edit_d = (edit_d % 31) + 1; break;
                    case 3: edit_mo = (edit_mo % 12) + 1; break;
                    case 4: edit_y = (edit_y >= 2035) ? 2024 : (edit_y + 1); break;
                    case 5:
                        qclock.setManualTime(edit_h, edit_m, 0, edit_d, edit_mo, edit_y);
                        screen = AppScreen::MENU;
                        break;
                }
            } else if (dn != BTN_EVT_NONE) {
                switch (time_edit_field) {
                    case 0: edit_h = (edit_h + 23) % 24; break;
                    case 1: edit_m = (edit_m + 59) % 60; break;
                    case 2: edit_d = (edit_d <= 1) ? 31 : (edit_d - 1); break;
                    case 3: edit_mo = (edit_mo <= 1) ? 12 : (edit_mo - 1); break;
                    case 4: edit_y = (edit_y <= 2024) ? 2035 : (edit_y - 1); break;
                    case 5:
                        qclock.setManualTime(edit_h, edit_m, 0, edit_d, edit_mo, edit_y);
                        screen = AppScreen::MENU;
                        break;
                }
            } else if (ok != BTN_EVT_NONE) {
                if (time_edit_field == 5) {
                    qclock.setManualTime(edit_h, edit_m, 0, edit_d, edit_mo, edit_y);
                    screen = AppScreen::MENU;
                } else {
                    time_edit_field = (time_edit_field + 1) % 6;
                }
            } else if (cancel != BTN_EVT_NONE) {
                screen = AppScreen::MENU;
            }
            break;

        case AppScreen::ABOUT:
            if (cancel != BTN_EVT_NONE || ok != BTN_EVT_NONE) {
                screen = AppScreen::MENU;
            }
            break;
    }
}

void DisplayManager::render() {
    if (powerManager.isDimmed()) return;

    uint32_t now = millis();
    uint32_t interval = (screen == AppScreen::IMU) ? 60 : 200;
    if (!force_redraw && (now - last_render_ms < interval)) return;
    last_render_ms = now;
    force_redraw = false;

    canvas.fillSprite(TFT_BLACK);

    switch (screen) {
        case AppScreen::HOME:     drawHome(); break;
        case AppScreen::MENU:     drawMenu(); break;
        case AppScreen::BATTERY:  drawBattery(); break;
        case AppScreen::IMU:      drawImu(); break;
        case AppScreen::TIME_SET: drawTimeSet(); break;
        case AppScreen::ABOUT:    drawAbout(); break;
    }

    canvas.pushSprite(0, 0);
}

void DisplayManager::drawCornerBrackets(uint16_t color) {
    const int w = QWatchV2::DISPLAY_WIDTH;
    const int h = QWatchV2::DISPLAY_HEIGHT;
    const int len = 10;
    canvas.drawFastHLine(2, 2, len, color);
    canvas.drawFastVLine(2, 2, len, color);
    canvas.drawFastHLine(w - 2 - len, 2, len, color);
    canvas.drawFastVLine(w - 3, 2, len, color);
    canvas.drawFastHLine(2, h - 3, len, color);
    canvas.drawFastVLine(2, h - 2 - len, len, color);
    canvas.drawFastHLine(w - 2 - len, h - 3, len, color);
    canvas.drawFastVLine(w - 3, h - 2 - len, len, color);
}

void DisplayManager::drawHome() {
    switch (static_cast<WatchFace>(settingsManager.get().watch_face)) {
        case WatchFace::FACE_ANALOG:  drawHomeAnalog(); break;
        case WatchFace::FACE_RETRO:   drawHomeRetro(); break;
        case WatchFace::FACE_MISSION: drawHomeMission(); break;
        case WatchFace::FACE_DIGITAL:
        default:                      drawHomeDigital(); break;
    }
}

void DisplayManager::drawHomeDigital() {
    const SettingsData& s = settingsManager.get();
    uint16_t acc = accentColor();
    uint16_t dim = dimAccentColor();

    drawCornerBrackets(dim);

    // Top bar
    canvas.setFont(&fonts::Font2);
    canvas.setTextSize(1);
    canvas.setTextColor(acc, TFT_BLACK);
    if (s.show_date) {
        char date_buf[24];
        snprintf(date_buf, sizeof(date_buf), "%s %02d %s",
                 qclock.getDayOfWeekCStr(), qclock.getDay(), qclock.getMonthCStr());
        canvas.setTextDatum(top_left);
        canvas.drawString(date_buf, 8, 6);
    }

    if (s.show_battery) {
        char batt_buf[16];
        snprintf(batt_buf, sizeof(batt_buf), "%s%d%%",
                 powerManager.isCharging() ? "+" : "", powerManager.getBatteryPercent());
        canvas.setTextDatum(top_right);
        canvas.setTextColor(powerManager.isCharging() ? TFT_GREEN : acc, TFT_BLACK);
        canvas.drawString(batt_buf, 232, 6);
    }

    canvas.drawFastHLine(8, 25, 224, dim);

    // Main time
    char t_buf[16];
    qclock.getTimeStr(t_buf, sizeof(t_buf), s.format_24hr);
    canvas.setFont(&fonts::Font4);
    canvas.setTextSize(2);
    canvas.setTextColor(TFT_WHITE, TFT_BLACK);
    canvas.setTextDatum(middle_center);
    canvas.drawString(t_buf, s.format_24hr ? 105 : 98, 66);

    // Seconds badge
    char sec_buf[8];
    qclock.getSecondsStr(sec_buf, sizeof(sec_buf));
    canvas.setFont(&fonts::Font4);
    canvas.setTextSize(1);
    canvas.setTextColor(acc, TFT_BLACK);
    canvas.setTextDatum(middle_center);
    canvas.drawString(sec_buf, 212, 74);

    canvas.drawFastHLine(8, 108, 224, dim);

    // Footer telemetry
    canvas.setFont(&fonts::Font2);
    canvas.setTextSize(1);
    canvas.setTextColor(acc, TFT_BLACK);
    canvas.setTextDatum(bottom_left);
    canvas.drawString("M5S3 v2.0", 8, 129);

    if (s.show_steps) {
        char stp_buf[20];
        snprintf(stp_buf, sizeof(stp_buf), "%lu STP", (unsigned long)imuManager.getSteps());
        canvas.setTextDatum(bottom_right);
        canvas.drawString(stp_buf, 232, 129);
    }
}

void DisplayManager::drawHomeAnalog() {
    uint16_t acc = accentColor();
    uint16_t dim = dimAccentColor();
    const int cx = 120;
    const int cy = 67;
    const int r_outer = 58;

    canvas.drawCircle(cx, cy, r_outer + 2, dim);

    // 12 hour ticks
    for (int i = 0; i < 12; i++) {
        float ang = i * 30.0f * (3.14159265f / 180.0f) - (3.14159265f / 2.0f);
        float r_in = (i % 3 == 0) ? 46.0f : 52.0f;
        int x1 = cx + static_cast<int>(cosf(ang) * r_outer);
        int y1 = cy + static_cast<int>(sinf(ang) * r_outer);
        int x2 = cx + static_cast<int>(cosf(ang) * r_in);
        int y2 = cy + static_cast<int>(sinf(ang) * r_in);
        canvas.drawLine(x1, y1, x2, y2, (i % 3 == 0) ? acc : TFT_LIGHTGREY);
    }

    // Hour hand
    float h_ang = ((qclock.getHour() % 12) + qclock.getMinute() / 60.0f) * 30.0f * (3.14159265f / 180.0f) - (3.14159265f / 2.0f);
    int hx = cx + static_cast<int>(cosf(h_ang) * 30.0f);
    int hy = cy + static_cast<int>(sinf(h_ang) * 30.0f);
    canvas.drawWideLine(cx, cy, hx, hy, 3, TFT_WHITE);

    // Minute hand
    float m_ang = (qclock.getMinute() + qclock.getSecond() / 60.0f) * 6.0f * (3.14159265f / 180.0f) - (3.14159265f / 2.0f);
    int mx = cx + static_cast<int>(cosf(m_ang) * 44.0f);
    int my = cy + static_cast<int>(sinf(m_ang) * 44.0f);
    canvas.drawWideLine(cx, cy, mx, my, 2, TFT_WHITE);

    // Second hand
    float s_ang = qclock.getSecond() * 6.0f * (3.14159265f / 180.0f) - (3.14159265f / 2.0f);
    int sx = cx + static_cast<int>(cosf(s_ang) * 50.0f);
    int sy = cy + static_cast<int>(sinf(s_ang) * 50.0f);
    canvas.drawLine(cx, cy, sx, sy, acc);

    canvas.fillCircle(cx, cy, 4, acc);

    // Side widgets
    canvas.setFont(&fonts::Font2);
    canvas.setTextSize(1);
    canvas.setTextColor(acc, TFT_BLACK);

    char b_buf[12];
    snprintf(b_buf, sizeof(b_buf), "%d%%", powerManager.getBatteryPercent());
    canvas.setTextDatum(top_left);
    canvas.drawString(b_buf, 6, 8);

    char d_buf[12];
    snprintf(d_buf, sizeof(d_buf), "%s %02d", qclock.getDayOfWeekCStr(), qclock.getDay());
    canvas.setTextDatum(bottom_left);
    canvas.drawString(d_buf, 6, 128);

    char s_buf[16];
    snprintf(s_buf, sizeof(s_buf), "%lu", (unsigned long)imuManager.getSteps());
    canvas.setTextDatum(bottom_right);
    canvas.drawString(s_buf, 234, 128);
    canvas.setTextDatum(top_right);
    canvas.drawString("STP", 234, 102);
}

void DisplayManager::drawHomeRetro() {
    const SettingsData& s = settingsManager.get();
    uint16_t acc = accentColor();
    uint16_t dim = dimAccentColor();

    canvas.drawRect(2, 2, 236, 131, acc);
    canvas.drawRect(5, 5, 230, 125, dim);

    // Top DOW pill strip
    static const char* const DOW2[] = {"SU", "MO", "TU", "WE", "TH", "FR", "SA"};
    int cur_dow = qclock.getDayOfWeek();
    canvas.setFont(&fonts::Font2);
    canvas.setTextSize(1);
    canvas.setTextDatum(middle_center);

    for (int i = 0; i < 7; i++) {
        int bx = 22 + i * 25;
        if (i == cur_dow) {
            canvas.fillRect(bx - 11, 10, 22, 18, acc);
            canvas.setTextColor(TFT_BLACK, acc);
        } else {
            canvas.setTextColor(TFT_LIGHTGREY, TFT_BLACK);
        }
        canvas.drawString(DOW2[i], bx, 19);
    }

    canvas.setTextDatum(top_right);
    canvas.setTextColor(acc, TFT_BLACK);
    canvas.drawString(s.format_24hr ? "24H" : "12H", 229, 11);

    canvas.drawFastHLine(8, 32, 224, dim);

    // Large Casio-style digits
    char t_buf[16];
    qclock.getTimeStr(t_buf, sizeof(t_buf), s.format_24hr);
    canvas.setFont(&fonts::Font4);
    canvas.setTextSize(2);
    canvas.setTextColor(TFT_WHITE, TFT_BLACK);
    canvas.setTextDatum(middle_left);
    canvas.drawString(t_buf, 14, 68);

    // Seconds box
    canvas.drawRect(184, 46, 44, 34, acc);
    char sec_buf[8];
    qclock.getSecondsStr(sec_buf, sizeof(sec_buf));
    canvas.setFont(&fonts::Font4);
    canvas.setTextSize(1);
    canvas.setTextColor(acc, TFT_BLACK);
    canvas.setTextDatum(middle_center);
    canvas.drawString(sec_buf, 206, 63);

    canvas.drawFastHLine(8, 102, 224, dim);

    // Bottom strip
    canvas.setFont(&fonts::Font2);
    canvas.setTextSize(1);
    canvas.setTextColor(acc, TFT_BLACK);

    char d_buf[16];
    snprintf(d_buf, sizeof(d_buf), "%02d-%02d", qclock.getMonth(), qclock.getDay());
    canvas.setTextDatum(bottom_left);
    canvas.drawString(d_buf, 12, 125);

    char b_buf[16];
    snprintf(b_buf, sizeof(b_buf), "BAT %d%%", powerManager.getBatteryPercent());
    canvas.setTextDatum(bottom_center);
    canvas.drawString(b_buf, 120, 125);

    char s_buf[16];
    snprintf(s_buf, sizeof(s_buf), "%lu STP", (unsigned long)imuManager.getSteps());
    canvas.setTextDatum(bottom_right);
    canvas.drawString(s_buf, 228, 125);
}

void DisplayManager::drawHomeMission() {
    const SettingsData& s = settingsManager.get();
    uint16_t acc = accentColor();
    uint16_t dim = dimAccentColor();

    drawCornerBrackets(acc);

    // Top tactical telemetry bar
    canvas.setFont(&fonts::Font2);
    canvas.setTextSize(1);
    canvas.setTextColor(acc, TFT_BLACK);
    char top_buf[36];
    snprintf(top_buf, sizeof(top_buf), "PITCH %+.0f  ROLL %+.0f",
             imuManager.getPitchDeg(), imuManager.getRollDeg());
    canvas.setTextDatum(top_left);
    canvas.drawString(top_buf, 10, 7);

    char batt_buf[16];
    snprintf(batt_buf, sizeof(batt_buf), "%d%%", powerManager.getBatteryPercent());
    canvas.setTextDatum(top_right);
    canvas.drawString(batt_buf, 230, 7);

    canvas.drawFastHLine(8, 25, 224, dim);

    // Military HH:MM:SS
    char mil_buf[16];
    snprintf(mil_buf, sizeof(mil_buf), "%02d:%02d:%02d",
             qclock.getHour(), qclock.getMinute(), qclock.getSecond());
    canvas.setFont(&fonts::Font4);
    canvas.setTextSize(1);
    canvas.setTextColor(TFT_WHITE, TFT_BLACK);
    canvas.setTextDatum(middle_center);
    canvas.drawString(mil_buf, 120, 50);

    // Step goal progress bar
    uint32_t stp = imuManager.getSteps();
    uint32_t goal = s.step_goal > 0 ? s.step_goal : 10000;
    char stp_buf[32];
    snprintf(stp_buf, sizeof(stp_buf), "STP %lu / %lu", (unsigned long)stp, (unsigned long)goal);
    canvas.setFont(&fonts::Font2);
    canvas.setTextColor(acc, TFT_BLACK);
    canvas.setTextDatum(top_left);
    canvas.drawString(stp_buf, 10, 72);

    canvas.drawRect(10, 91, 220, 10, acc);
    int bar_w = static_cast<int>(std::min<uint32_t>(216, (stp * 216) / goal));
    if (bar_w > 0) {
        canvas.fillRect(12, 93, bar_w, 6, acc);
    }

    canvas.drawFastHLine(8, 108, 224, dim);

    canvas.setTextDatum(bottom_left);
    canvas.drawString("OP: MISSION READY", 10, 128);

    char d_buf[20];
    qclock.getDateStr(d_buf, sizeof(d_buf));
    canvas.setTextDatum(bottom_right);
    canvas.drawString(d_buf, 230, 128);
}

void DisplayManager::drawMenu() {
    uint16_t acc = accentColor();
    uint16_t dim = dimAccentColor();
    const SettingsData& s = settingsManager.get();

    canvas.setFont(&fonts::Font2);
    canvas.setTextSize(1);
    canvas.setTextColor(acc, TFT_BLACK);
    canvas.setTextDatum(top_left);
    canvas.drawString("Q-WATCH v2 MENU", 8, 5);
    canvas.setTextDatum(top_right);
    canvas.drawString("A:UP/OK  B:DN/BK", 232, 5);
    canvas.drawFastHLine(6, 23, 228, dim);

    const int visible = 5;
    int start = std::max(0, std::min(menu_idx - 2, MENU_COUNT - visible));

    for (int i = 0; i < visible && (start + i) < MENU_COUNT; i++) {
        int idx = start + i;
        int y = 28 + i * 21;
        bool sel = (idx == menu_idx);

        if (sel) {
            canvas.fillRoundRect(6, y, 228, 19, 3, acc);
            canvas.setTextColor(TFT_BLACK, acc);
        } else {
            canvas.setTextColor(TFT_WHITE, TFT_BLACK);
        }

        canvas.setTextDatum(middle_left);
        canvas.drawString(MENU_ITEMS[idx], 12, y + 9);

        // Inline current value tag
        const char* val = nullptr;
        char rot_buf[8];
        if (idx == 0) val = FACE_NAMES[s.watch_face];
        else if (idx == 1) val = THEME_NAMES[s.theme_color];
        else if (idx == 5) val = s.format_24hr ? "24H" : "12H";
        else if (idx == 6) {
            snprintf(rot_buf, sizeof(rot_buf), "R%d", s.rotation);
            val = rot_buf;
        }
        if (val) {
            canvas.setTextDatum(middle_right);
            canvas.drawString(val, 228, y + 9);
        }
    }
}

void DisplayManager::drawBattery() {
    uint16_t acc = accentColor();
    uint16_t dim = dimAccentColor();

    canvas.setFont(&fonts::Font2);
    canvas.setTextColor(acc, TFT_BLACK);
    canvas.setTextDatum(top_left);
    canvas.drawString("BATTERY & PMIC (M5PM1)", 8, 6);
    canvas.drawFastHLine(6, 24, 228, dim);

    int pct = powerManager.getBatteryPercent();
    int mv  = powerManager.getBatteryMilliVolts();
    bool chg = powerManager.isCharging();

    // Battery icon
    canvas.drawRect(14, 38, 86, 40, acc);
    canvas.fillRect(100, 50, 6, 16, acc);
    int fill_w = (pct * 80) / 100;
    uint16_t fill_col = chg ? TFT_GREEN : ((pct <= 20) ? TFT_RED : acc);
    if (fill_w > 0) canvas.fillRect(17, 41, fill_w, 34, fill_col);

    canvas.setFont(&fonts::Font4);
    canvas.setTextColor(TFT_WHITE, TFT_BLACK);
    canvas.setTextDatum(top_left);
    char p_buf[16];
    snprintf(p_buf, sizeof(p_buf), "%d%%", pct);
    canvas.drawString(p_buf, 118, 38);

    canvas.setFont(&fonts::Font2);
    canvas.setTextColor(chg ? TFT_GREEN : TFT_LIGHTGREY, TFT_BLACK);
    char v_buf[32];
    snprintf(v_buf, sizeof(v_buf), "%.2fV  %s", mv / 1000.0f, chg ? "CHARGING" : "DISCHARGING");
    canvas.drawString(v_buf, 118, 68);

    char br_buf[36];
    snprintf(br_buf, sizeof(br_buf), "Brightness: %d / 255 (A:+  B:-)", settingsManager.get().brightness);
    canvas.setTextColor(acc, TFT_BLACK);
    canvas.setTextDatum(bottom_left);
    canvas.drawString(br_buf, 10, 128);
}

void DisplayManager::drawImu() {
    uint16_t acc = accentColor();
    uint16_t dim = dimAccentColor();

    canvas.setFont(&fonts::Font2);
    canvas.setTextColor(acc, TFT_BLACK);
    canvas.setTextDatum(top_left);
    canvas.drawString("IMU TELEMETRY (BMI270)", 8, 6);
    canvas.drawFastHLine(6, 24, 228, dim);

    canvas.setTextColor(TFT_WHITE, TFT_BLACK);
    char buf[40];
    snprintf(buf, sizeof(buf), "ACC  X:%+.2f  Y:%+.2f  Z:%+.2f",
             imuManager.getAccelX(), imuManager.getAccelY(), imuManager.getAccelZ());
    canvas.drawString(buf, 8, 34);

    snprintf(buf, sizeof(buf), "GYRO X:%+.0f  Y:%+.0f  Z:%+.0f",
             imuManager.getGyroX(), imuManager.getGyroY(), imuManager.getGyroZ());
    canvas.drawString(buf, 8, 54);

    snprintf(buf, sizeof(buf), "TILT Pitch:%+.1f  Roll:%+.1f",
             imuManager.getPitchDeg(), imuManager.getRollDeg());
    canvas.setTextColor(acc, TFT_BLACK);
    canvas.drawString(buf, 8, 76);

    snprintf(buf, sizeof(buf), "STEPS: %lu  (Hold A: Reset)", (unsigned long)imuManager.getSteps());
    canvas.setTextColor(TFT_GREEN, TFT_BLACK);
    canvas.setTextDatum(bottom_left);
    canvas.drawString(buf, 8, 128);
}

void DisplayManager::drawTimeSet() {
    uint16_t acc = accentColor();
    uint16_t dim = dimAccentColor();

    canvas.setFont(&fonts::Font2);
    canvas.setTextColor(acc, TFT_BLACK);
    canvas.setTextDatum(top_left);
    canvas.drawString("SET HARDWARE RTC (RX8130)", 8, 6);
    canvas.drawFastHLine(6, 24, 228, dim);

    const char* labels[] = {"Hour", "Min", "Day", "Month", "Year", "SAVE & EXIT"};
    int vals[] = {edit_h, edit_m, edit_d, edit_mo, edit_y, 0};

    for (int i = 0; i < 6; i++) {
        int col = i % 3;
        int row = i / 3;
        int x = 10 + col * 74;
        int y = 34 + row * 42;
        bool sel = (i == time_edit_field);

        if (sel) {
            canvas.fillRoundRect(x, y, 70, 34, 4, acc);
            canvas.setTextColor(TFT_BLACK, acc);
        } else {
            canvas.drawRoundRect(x, y, 70, 34, 4, dim);
            canvas.setTextColor(TFT_WHITE, TFT_BLACK);
        }

        canvas.setTextDatum(top_center);
        if (i < 5) {
            canvas.drawString(labels[i], x + 35, y + 2);
            char v_buf[12];
            snprintf(v_buf, sizeof(v_buf), "%02d", vals[i]);
            canvas.drawString(v_buf, x + 35, y + 17);
        } else {
            canvas.setTextDatum(middle_center);
            canvas.drawString("SAVE", x + 35, y + 17);
        }
    }

    canvas.setTextColor(acc, TFT_BLACK);
    canvas.setTextDatum(bottom_left);
    canvas.drawString("A:+  B:-  Hold A:Next/Save", 8, 130);
}

void DisplayManager::drawAbout() {
    uint16_t acc = accentColor();
    uint16_t dim = dimAccentColor();

    canvas.setFont(&fonts::Font2);
    canvas.setTextColor(acc, TFT_BLACK);
    canvas.setTextDatum(top_left);
    canvas.drawString("SYSTEM ABOUT", 8, 6);
    canvas.drawFastHLine(6, 24, 228, dim);

    canvas.setTextColor(TFT_WHITE, TFT_BLACK);
    canvas.drawString(QWatchV2::DEVICE_NAME, 8, 32);

    char buf[40];
    snprintf(buf, sizeof(buf), "FW: %s", QWatchV2::FW_VERSION);
    canvas.drawString(buf, 8, 52);

    snprintf(buf, sizeof(buf), "Flash: %uMB  PSRAM: %uMB",
             static_cast<unsigned>(ESP.getFlashChipSize() / (1024 * 1024)),
             static_cast<unsigned>(ESP.getPsramSize() / (1024 * 1024)));
    canvas.drawString(buf, 8, 72);

    canvas.setTextColor(acc, TFT_BLACK);
    canvas.drawString("Mode: Zero-Solder Onboard", 8, 94);
    canvas.setTextDatum(bottom_left);
    canvas.drawString("Hold A or B: Back", 8, 128);
}

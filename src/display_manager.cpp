#include "display_manager.h"
#include "button_manager.h"
#include "clock_manager.h"
#include "power_manager.h"
#include "imu_manager.h"
#include "settings_manager.h"
#include "sound_manager.h"
#include "timekeeping_manager.h"
#include "mochi_manager.h"
#include "wifi_recon.h"
#include "hw_config.h"
#include <algorithm>
#include <cmath>
#include <cstdio>

DisplayManager displayManager;

static const char* const MENU_ITEMS[] = {
    "Dasai Mochi Pet",
    "Stopwatch",
    "Countdown Timer",
    "Alarms",
    "Audio Jukebox",
    "MEMS Mic Spectrum",
    "Wi-Fi Spectrum",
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

static const char* const FACE_NAMES[]  = {"DIGITAL", "ANALOG", "CASIO", "TACTICAL"};
static const char* const THEME_NAMES[] = {"CYAN", "GREEN", "AMBER", "WHITE"};

void DisplayManager::begin() {
    applyRotation();
    canvas.setColorDepth(16);
    canvas.createSprite(QWatchV2::DISPLAY_WIDTH, QWatchV2::DISPLAY_HEIGHT);
    last_mochi_ms = millis();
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

void DisplayManager::switchScreen(AppScreen next) {
    if (screen == AppScreen::MIC_SCOPE && next != AppScreen::MIC_SCOPE) {
        soundManager.resumeFromMic();
    }
    if (screen == AppScreen::WIFI_RECON && next != AppScreen::WIFI_RECON) {
        wifiRecon.stop();
    }

    screen = next;
    force_redraw = true;

    if (next == AppScreen::MIC_SCOPE) {
        soundManager.suspendForMic();
    } else if (next == AppScreen::WIFI_RECON) {
        wifiRecon.startScan();
    } else if (next == AppScreen::MOCHI) {
        last_mochi_ms = millis();
        soundManager.playHappyChirp();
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

    // Dismiss ringing alarm or expired timer on any button press
    if (timekeeping.isAlarmRinging()) {
        timekeeping.dismissAlarm();
        soundManager.stop();
        force_redraw = true;
        return;
    }
    if (timekeeping.timerIsExpired() && screen != AppScreen::TIMER) {
        timekeeping.timerClearExpired();
        soundManager.stop();
        force_redraw = true;
        return;
    }

    force_redraw = true;

    switch (screen) {
        case AppScreen::HOME:
            if (up != BTN_EVT_NONE) {
                settingsManager.cycleWatchFace(1);
                soundManager.playNavMove();
            } else if (dn != BTN_EVT_NONE) {
                settingsManager.cycleTheme(1);
                soundManager.playNavMove();
            } else if (ok != BTN_EVT_NONE) {
                soundManager.playNavSelect();
                switchScreen(AppScreen::MENU);
            } else if (cancel != BTN_EVT_NONE) {
                soundManager.playNavBack();
                powerManager.setDimmed(true);
            }
            break;

        case AppScreen::MENU:
            if (up != BTN_EVT_NONE) {
                menu_idx = (menu_idx - 1 + MENU_COUNT) % MENU_COUNT;
                soundManager.playNavMove();
            } else if (dn != BTN_EVT_NONE) {
                menu_idx = (menu_idx + 1) % MENU_COUNT;
                soundManager.playNavMove();
            } else if (cancel != BTN_EVT_NONE) {
                soundManager.playNavBack();
                switchScreen(AppScreen::HOME);
            } else if (ok != BTN_EVT_NONE) {
                soundManager.playNavSelect();
                switch (menu_idx) {
                    case 0:  switchScreen(AppScreen::MOCHI); break;
                    case 1:  switchScreen(AppScreen::STOPWATCH); break;
                    case 2:  switchScreen(AppScreen::TIMER); break;
                    case 3:  switchScreen(AppScreen::ALARMS); break;
                    case 4:  switchScreen(AppScreen::JUKEBOX); break;
                    case 5:  switchScreen(AppScreen::MIC_SCOPE); break;
                    case 6:  switchScreen(AppScreen::WIFI_RECON); break;
                    case 7:  settingsManager.cycleWatchFace(1); break;
                    case 8:  settingsManager.cycleTheme(1); break;
                    case 9:  switchScreen(AppScreen::BATTERY); break;
                    case 10: switchScreen(AppScreen::IMU); break;
                    case 11: enterTimeEdit(); switchScreen(AppScreen::TIME_SET); break;
                    case 12:
                        settingsManager.get().format_24hr = !settingsManager.get().format_24hr;
                        settingsManager.save();
                        break;
                    case 13:
                        settingsManager.toggleRotation();
                        applyRotation();
                        break;
                    case 14: switchScreen(AppScreen::ABOUT); break;
                }
            }
            break;

        case AppScreen::MOCHI:
            if (up != BTN_EVT_NONE) {
                mochiManager.pet();
            } else if (dn != BTN_EVT_NONE) {
                mochiManager.nextEmote();
            } else if (ok != BTN_EVT_NONE) {
                mochiManager.nextHelmet();
            } else if (cancel != BTN_EVT_NONE) {
                soundManager.playNavBack();
                switchScreen(AppScreen::MENU);
            }
            break;

        case AppScreen::STOPWATCH:
            if (up != BTN_EVT_NONE) {
                timekeeping.swStartPause();
                soundManager.playNavSelect();
            } else if (dn != BTN_EVT_NONE) {
                if (timekeeping.swIsRunning()) {
                    timekeeping.swLap();
                } else {
                    timekeeping.swReset();
                }
                soundManager.playNavMove();
            } else if (ok != BTN_EVT_NONE) {
                timekeeping.swReset();
                soundManager.playNavBack();
            } else if (cancel != BTN_EVT_NONE) {
                soundManager.playNavBack();
                switchScreen(AppScreen::MENU);
            }
            break;

        case AppScreen::TIMER:
            if (up != BTN_EVT_NONE) {
                timekeeping.timerStartPause();
                soundManager.playNavSelect();
            } else if (dn != BTN_EVT_NONE) {
                timekeeping.timerNextPreset();
                soundManager.playNavMove();
            } else if (ok != BTN_EVT_NONE) {
                timekeeping.timerReset();
                soundManager.playNavBack();
            } else if (cancel != BTN_EVT_NONE) {
                soundManager.playNavBack();
                switchScreen(AppScreen::MENU);
            }
            break;

        case AppScreen::ALARMS:
            if (up != BTN_EVT_NONE) {
                alarm_sel = (alarm_sel + 1) % TimekeepingManager::ALARM_COUNT;
                soundManager.playNavMove();
            } else if (dn != BTN_EVT_NONE) {
                timekeeping.toggleAlarm(alarm_sel);
                soundManager.playNavSelect();
            } else if (ok != BTN_EVT_NONE) {
                AlarmEntry& a = timekeeping.getAlarm(alarm_sel);
                int total_m = a.hour * 60 + a.minute + 30;
                timekeeping.setAlarmTime(alarm_sel, (total_m / 60) % 24, total_m % 60);
                soundManager.playNavMove();
            } else if (cancel != BTN_EVT_NONE) {
                soundManager.playNavBack();
                switchScreen(AppScreen::MENU);
            }
            break;

        case AppScreen::JUKEBOX:
            if (up != BTN_EVT_NONE) {
                if (soundManager.isPlaying()) {
                    soundManager.stop();
                } else {
                    soundManager.playTuneByIdx(jukebox_sel);
                }
            } else if (dn != BTN_EVT_NONE) {
                jukebox_sel = (jukebox_sel + 1) % SoundManager::TUNE_COUNT;
                soundManager.playTuneByIdx(jukebox_sel);
            } else if (ok != BTN_EVT_NONE) {
                uint8_t next_vol = soundManager.getVolumePct() + 20;
                if (next_vol > 100) next_vol = 0;
                soundManager.setEnabled(next_vol > 0);
                soundManager.setVolumePct(next_vol);
            } else if (cancel != BTN_EVT_NONE) {
                soundManager.stop();
                soundManager.playNavBack();
                switchScreen(AppScreen::MENU);
            }
            break;

        case AppScreen::MIC_SCOPE:
            if (up != BTN_EVT_NONE || dn != BTN_EVT_NONE) {
                mic_waveform_mode = !mic_waveform_mode;
            } else if (ok != BTN_EVT_NONE || cancel != BTN_EVT_NONE) {
                switchScreen(AppScreen::MENU);
                soundManager.playNavBack();
            }
            break;

        case AppScreen::WIFI_RECON:
            if (up != BTN_EVT_NONE) {
                wifiRecon.startScan();
                soundManager.playNavSelect();
            } else if (dn != BTN_EVT_NONE) {
                wifi_list_mode = !wifi_list_mode;
                soundManager.playNavMove();
            } else if (ok != BTN_EVT_NONE || cancel != BTN_EVT_NONE) {
                soundManager.playNavBack();
                switchScreen(AppScreen::MENU);
            }
            break;

        case AppScreen::BATTERY:
            if (up != BTN_EVT_NONE) {
                int b = settingsManager.get().brightness + 25;
                settingsManager.get().brightness = static_cast<uint8_t>(std::min(255, b));
                settingsManager.save();
                powerManager.applyBrightness(settingsManager.get().brightness);
                soundManager.playNavMove();
            } else if (dn != BTN_EVT_NONE) {
                int b = settingsManager.get().brightness - 25;
                settingsManager.get().brightness = static_cast<uint8_t>(std::max(30, b));
                settingsManager.save();
                powerManager.applyBrightness(settingsManager.get().brightness);
                soundManager.playNavMove();
            } else if (cancel != BTN_EVT_NONE || ok != BTN_EVT_NONE) {
                soundManager.playNavBack();
                switchScreen(AppScreen::MENU);
            }
            break;

        case AppScreen::IMU:
            if (ok != BTN_EVT_NONE) {
                imuManager.resetSteps();
                soundManager.playNavSelect();
            } else if (cancel != BTN_EVT_NONE) {
                soundManager.playNavBack();
                switchScreen(AppScreen::MENU);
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
                        switchScreen(AppScreen::MENU);
                        break;
                }
                soundManager.playNavMove();
            } else if (dn != BTN_EVT_NONE) {
                switch (time_edit_field) {
                    case 0: edit_h = (edit_h + 23) % 24; break;
                    case 1: edit_m = (edit_m + 59) % 60; break;
                    case 2: edit_d = (edit_d <= 1) ? 31 : (edit_d - 1); break;
                    case 3: edit_mo = (edit_mo <= 1) ? 12 : (edit_mo - 1); break;
                    case 4: edit_y = (edit_y <= 2024) ? 2035 : (edit_y - 1); break;
                    case 5:
                        qclock.setManualTime(edit_h, edit_m, 0, edit_d, edit_mo, edit_y);
                        switchScreen(AppScreen::MENU);
                        break;
                }
                soundManager.playNavMove();
            } else if (ok != BTN_EVT_NONE) {
                if (time_edit_field == 5) {
                    qclock.setManualTime(edit_h, edit_m, 0, edit_d, edit_mo, edit_y);
                    soundManager.playQBranch();
                    switchScreen(AppScreen::MENU);
                } else {
                    time_edit_field = (time_edit_field + 1) % 6;
                    soundManager.playNavSelect();
                }
            } else if (cancel != BTN_EVT_NONE) {
                soundManager.playNavBack();
                switchScreen(AppScreen::MENU);
            }
            break;

        case AppScreen::ABOUT:
            if (cancel != BTN_EVT_NONE || ok != BTN_EVT_NONE) {
                soundManager.playNavBack();
                switchScreen(AppScreen::MENU);
            }
            break;
    }
}

void DisplayManager::render() {
    if (powerManager.isDimmed()) return;

    uint32_t now = millis();
    if (screen == AppScreen::MOCHI) {
        float dt = (now - last_mochi_ms) / 1000.0f;
        last_mochi_ms = now;
        mochiManager.update(std::min(0.1f, std::max(0.01f, dt)));
    }

    uint32_t interval = 200;
    if (screen == AppScreen::MOCHI || screen == AppScreen::MIC_SCOPE || screen == AppScreen::STOPWATCH) {
        interval = 40;
    } else if (screen == AppScreen::IMU || screen == AppScreen::WIFI_RECON) {
        interval = 80;
    }

    if (!force_redraw && (now - last_render_ms < interval)) return;
    last_render_ms = now;
    force_redraw = false;

    canvas.fillSprite(TFT_BLACK);

    switch (screen) {
        case AppScreen::HOME:       drawHome(); break;
        case AppScreen::MENU:       drawMenu(); break;
        case AppScreen::MOCHI:      drawMochi(); break;
        case AppScreen::STOPWATCH:  drawStopwatch(); break;
        case AppScreen::TIMER:      drawTimer(); break;
        case AppScreen::ALARMS:     drawAlarms(); break;
        case AppScreen::JUKEBOX:    drawJukebox(); break;
        case AppScreen::MIC_SCOPE:  drawMicScope(); break;
        case AppScreen::WIFI_RECON: drawWifiRecon(); break;
        case AppScreen::BATTERY:    drawBattery(); break;
        case AppScreen::IMU:        drawImu(); break;
        case AppScreen::TIME_SET:   drawTimeSet(); break;
        case AppScreen::ABOUT:      drawAbout(); break;
    }

    // Ringing alarm overlay banner
    if (timekeeping.isAlarmRinging()) {
        canvas.fillRoundRect(20, 44, 200, 48, 6, TFT_RED);
        canvas.drawRoundRect(20, 44, 200, 48, 6, TFT_WHITE);
        canvas.setFont(&fonts::Font4);
        canvas.setTextSize(1);
        canvas.setTextColor(TFT_WHITE, TFT_RED);
        canvas.setTextDatum(middle_center);
        canvas.drawString("ALARM RINGING!", 120, 68);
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

    char t_buf[16];
    qclock.getTimeStr(t_buf, sizeof(t_buf), s.format_24hr);
    canvas.setFont(&fonts::Font4);
    canvas.setTextSize(2);
    canvas.setTextColor(TFT_WHITE, TFT_BLACK);
    canvas.setTextDatum(middle_center);
    canvas.drawString(t_buf, s.format_24hr ? 105 : 98, 66);

    char sec_buf[8];
    qclock.getSecondsStr(sec_buf, sizeof(sec_buf));
    canvas.setFont(&fonts::Font4);
    canvas.setTextSize(1);
    canvas.setTextColor(acc, TFT_BLACK);
    canvas.setTextDatum(middle_center);
    canvas.drawString(sec_buf, 212, 74);

    canvas.drawFastHLine(8, 108, 224, dim);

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

    for (int i = 0; i < 12; i++) {
        float ang = i * 30.0f * (3.14159265f / 180.0f) - (3.14159265f / 2.0f);
        float r_in = (i % 3 == 0) ? 46.0f : 52.0f;
        int x1 = cx + static_cast<int>(cosf(ang) * r_outer);
        int y1 = cy + static_cast<int>(sinf(ang) * r_outer);
        int x2 = cx + static_cast<int>(cosf(ang) * r_in);
        int y2 = cy + static_cast<int>(sinf(ang) * r_in);
        canvas.drawLine(x1, y1, x2, y2, (i % 3 == 0) ? acc : TFT_LIGHTGREY);
    }

    float h_ang = ((qclock.getHour() % 12) + qclock.getMinute() / 60.0f) * 30.0f * (3.14159265f / 180.0f) - (3.14159265f / 2.0f);
    int hx = cx + static_cast<int>(cosf(h_ang) * 30.0f);
    int hy = cy + static_cast<int>(sinf(h_ang) * 30.0f);
    canvas.drawWideLine(cx, cy, hx, hy, 3, TFT_WHITE);

    float m_ang = (qclock.getMinute() + qclock.getSecond() / 60.0f) * 6.0f * (3.14159265f / 180.0f) - (3.14159265f / 2.0f);
    int mx = cx + static_cast<int>(cosf(m_ang) * 44.0f);
    int my = cy + static_cast<int>(sinf(m_ang) * 44.0f);
    canvas.drawWideLine(cx, cy, mx, my, 2, TFT_WHITE);

    float s_ang = qclock.getSecond() * 6.0f * (3.14159265f / 180.0f) - (3.14159265f / 2.0f);
    int sx = cx + static_cast<int>(cosf(s_ang) * 50.0f);
    int sy = cy + static_cast<int>(sinf(s_ang) * 50.0f);
    canvas.drawLine(cx, cy, sx, sy, acc);

    canvas.fillCircle(cx, cy, 4, acc);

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

    char t_buf[16];
    qclock.getTimeStr(t_buf, sizeof(t_buf), s.format_24hr);
    canvas.setFont(&fonts::Font4);
    canvas.setTextSize(2);
    canvas.setTextColor(TFT_WHITE, TFT_BLACK);
    canvas.setTextDatum(middle_left);
    canvas.drawString(t_buf, 14, 68);

    canvas.drawRect(184, 46, 44, 34, acc);
    char sec_buf[8];
    qclock.getSecondsStr(sec_buf, sizeof(sec_buf));
    canvas.setFont(&fonts::Font4);
    canvas.setTextSize(1);
    canvas.setTextColor(acc, TFT_BLACK);
    canvas.setTextDatum(middle_center);
    canvas.drawString(sec_buf, 206, 63);

    canvas.drawFastHLine(8, 102, 224, dim);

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

    char mil_buf[16];
    snprintf(mil_buf, sizeof(mil_buf), "%02d:%02d:%02d",
             qclock.getHour(), qclock.getMinute(), qclock.getSecond());
    canvas.setFont(&fonts::Font4);
    canvas.setTextSize(1);
    canvas.setTextColor(TFT_WHITE, TFT_BLACK);
    canvas.setTextDatum(middle_center);
    canvas.drawString(mil_buf, 120, 50);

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
    if (timekeeping.swIsRunning()) {
        canvas.drawString("OP: SW RUNNING", 10, 128);
    } else if (timekeeping.timerIsRunning()) {
        char op_buf[24];
        uint32_t rem = timekeeping.timerRemainingSec();
        snprintf(op_buf, sizeof(op_buf), "OP: TMR %02lu:%02lu",
                 (unsigned long)(rem / 60), (unsigned long)(rem % 60));
        canvas.drawString(op_buf, 10, 128);
    } else {
        canvas.drawString("OP: MISSION READY", 10, 128);
    }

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

        const char* val = nullptr;
        char rot_buf[8];
        if (idx == 7) val = FACE_NAMES[s.watch_face];
        else if (idx == 8) val = THEME_NAMES[s.theme_color];
        else if (idx == 12) val = s.format_24hr ? "24H" : "12H";
        else if (idx == 13) {
            snprintf(rot_buf, sizeof(rot_buf), "R%d", s.rotation);
            val = rot_buf;
        }
        if (val) {
            canvas.setTextDatum(middle_right);
            canvas.drawString(val, 228, y + 9);
        }
    }
}

void DisplayManager::drawMochi() {
    mochiManager.render(canvas, accentColor());
}

void DisplayManager::drawStopwatch() {
    uint16_t acc = accentColor();
    uint16_t dim = dimAccentColor();

    canvas.setFont(&fonts::Font2);
    canvas.setTextColor(acc, TFT_BLACK);
    canvas.setTextDatum(top_left);
    canvas.drawString("CHRONOGRAPH", 8, 6);
    canvas.setTextDatum(top_right);
    canvas.drawString(timekeeping.swIsRunning() ? "RUN" : "IDLE", 232, 6);
    canvas.drawFastHLine(6, 24, 228, dim);

    uint32_t ms = timekeeping.swElapsedMs();
    uint32_t total_s = ms / 1000;
    uint32_t mins = total_s / 60;
    uint32_t secs = total_s % 60;
    uint32_t cs = (ms % 1000) / 10;

    char buf[20];
    snprintf(buf, sizeof(buf), "%02lu:%02lu.%02lu",
             (unsigned long)mins, (unsigned long)secs, (unsigned long)cs);
    canvas.setFont(&fonts::Font4);
    canvas.setTextSize(1);
    canvas.setTextColor(TFT_WHITE, TFT_BLACK);
    canvas.setTextDatum(middle_center);
    canvas.drawString(buf, 120, 48);

    // Recent laps
    canvas.setFont(&fonts::Font2);
    canvas.setTextDatum(top_left);
    int laps = timekeeping.swLapCount();
    int show = std::min(2, laps);
    for (int i = 0; i < show; i++) {
        int idx = laps - 1 - i;
        StopwatchLap lp = timekeeping.swGetLap(idx);
        uint32_t lm = lp.lap_ms / 1000;
        snprintf(buf, sizeof(buf), "L%d  %02lu:%02lu.%02lu", idx + 1,
                 (unsigned long)(lm / 60), (unsigned long)(lm % 60), (unsigned long)((lp.lap_ms % 1000) / 10));
        canvas.setTextColor(acc, TFT_BLACK);
        canvas.drawString(buf, 16, 72 + i * 18);
    }

    canvas.setTextColor(TFT_LIGHTGREY, TFT_BLACK);
    canvas.setTextDatum(bottom_left);
    canvas.drawString("A:Start/Stop  B:Lap/Rst  HoldA:Rst", 6, 131);
}

void DisplayManager::drawTimer() {
    uint16_t acc = accentColor();
    uint16_t dim = dimAccentColor();

    canvas.setFont(&fonts::Font2);
    canvas.setTextColor(acc, TFT_BLACK);
    canvas.setTextDatum(top_left);
    canvas.drawString("COUNTDOWN TIMER", 8, 6);
    canvas.drawFastHLine(6, 24, 228, dim);

    uint32_t rem = timekeeping.timerRemainingSec();
    uint32_t dur = std::max<uint32_t>(1, timekeeping.timerDurationSec());

    char buf[16];
    snprintf(buf, sizeof(buf), "%02lu:%02lu", (unsigned long)(rem / 60), (unsigned long)(rem % 60));
    canvas.setFont(&fonts::Font4);
    canvas.setTextSize(2);
    canvas.setTextColor(timekeeping.timerIsExpired() ? TFT_RED : TFT_WHITE, TFT_BLACK);
    canvas.setTextDatum(middle_center);
    canvas.drawString(buf, 120, 58);

    canvas.drawRect(14, 92, 212, 12, acc);
    int w = static_cast<int>((rem * 208) / dur);
    if (w > 0) {
        canvas.fillRect(16, 94, w, 8, timekeeping.timerIsExpired() ? TFT_RED : acc);
    }

    canvas.setFont(&fonts::Font2);
    canvas.setTextColor(acc, TFT_BLACK);
    canvas.setTextDatum(bottom_left);
    canvas.drawString("A:Start/Stop  B:Preset  HoldA:Rst", 6, 131);
}

void DisplayManager::drawAlarms() {
    uint16_t acc = accentColor();
    uint16_t dim = dimAccentColor();

    canvas.setFont(&fonts::Font2);
    canvas.setTextColor(acc, TFT_BLACK);
    canvas.setTextDatum(top_left);
    canvas.drawString("ALARMS", 8, 6);
    canvas.drawFastHLine(6, 24, 228, dim);

    for (int i = 0; i < TimekeepingManager::ALARM_COUNT; i++) {
        const AlarmEntry& a = timekeeping.getAlarm(i);
        int y = 32 + i * 26;
        bool sel = (i == alarm_sel);

        if (sel) {
            canvas.fillRoundRect(8, y, 224, 22, 4, acc);
            canvas.setTextColor(TFT_BLACK, acc);
        } else {
            canvas.drawRoundRect(8, y, 224, 22, 4, dim);
            canvas.setTextColor(TFT_WHITE, TFT_BLACK);
        }

        char buf[32];
        snprintf(buf, sizeof(buf), "Alarm %d    %02u:%02u", i + 1, a.hour, a.minute);
        canvas.setTextDatum(middle_left);
        canvas.drawString(buf, 16, y + 11);

        canvas.setTextDatum(middle_right);
        canvas.drawString(a.enabled ? "ON" : "OFF", 224, y + 11);
    }

    canvas.setTextColor(acc, TFT_BLACK);
    canvas.setTextDatum(bottom_left);
    canvas.drawString("A:Next  B:Toggle  HoldA:+30m", 8, 131);
}

void DisplayManager::drawJukebox() {
    uint16_t acc = accentColor();
    uint16_t dim = dimAccentColor();

    canvas.setFont(&fonts::Font2);
    canvas.setTextColor(acc, TFT_BLACK);
    canvas.setTextDatum(top_left);
    canvas.drawString("I2S JUKEBOX (1W SPK)", 8, 6);
    canvas.setTextDatum(top_right);
    char vol_buf[16];
    snprintf(vol_buf, sizeof(vol_buf), "VOL %u%%", soundManager.isEnabled() ? soundManager.getVolumePct() : 0);
    canvas.drawString(vol_buf, 232, 6);
    canvas.drawFastHLine(6, 24, 228, dim);

    canvas.setFont(&fonts::Font4);
    canvas.setTextSize(1);
    canvas.setTextColor(TFT_WHITE, TFT_BLACK);
    canvas.setTextDatum(middle_center);
    canvas.drawString(soundManager.getTuneName(jukebox_sel), 120, 56);

    canvas.setFont(&fonts::Font2);
    canvas.setTextColor(soundManager.isPlaying() ? TFT_GREEN : acc, TFT_BLACK);
    canvas.drawString(soundManager.isPlaying() ? ">> PLAYING <<" : "[STOPPED]", 120, 86);

    canvas.setTextColor(acc, TFT_BLACK);
    canvas.setTextDatum(bottom_left);
    canvas.drawString("A:Play/Stop  B:Next  HoldA:Vol", 8, 131);
}

void DisplayManager::drawMicScope() {
    uint16_t acc = accentColor();
    uint16_t dim = dimAccentColor();

    if (M5.Mic.isEnabled() && (millis() - last_mic_ms >= 20)) {
        last_mic_ms = millis();
        if (M5.Mic.record(mic_samples, 256, 16000)) {
            if (!mic_waveform_mode) {
                // 16-bin DFT over first 128 samples (~125 Hz .. ~2000 Hz)
                const int N = 128;
                for (int k = 1; k <= 16; k++) {
                    float re = 0.0f, im = 0.0f;
                    float w = 2.0f * 3.14159265f * k / N;
                    for (int n = 0; n < N; n++) {
                        float x = static_cast<float>(mic_samples[n]) / 32768.0f;
                        re += x * cosf(w * n);
                        im -= x * sinf(w * n);
                    }
                    float mag = sqrtf(re * re + im * im) * 1.4f;
                    float clamped = std::min(1.0f, mag);
                    mic_bands[k - 1] = mic_bands[k - 1] * 0.45f + clamped * 0.55f;
                }
            }
        }
    }

    canvas.setFont(&fonts::Font2);
    canvas.setTextColor(acc, TFT_BLACK);
    canvas.setTextDatum(top_left);
    canvas.drawString(mic_waveform_mode ? "MIC WAVEFORM" : "MIC SPECTRUM (MEMS)", 8, 6);
    canvas.drawFastHLine(6, 24, 228, dim);

    if (mic_waveform_mode) {
        int prev_y = 75;
        for (int x = 0; x < 224; x++) {
            int s = mic_samples[x];
            int y = 75 + std::max(-42, std::min(42, s / 400));
            if (x > 0) canvas.drawLine(8 + x - 1, prev_y, 8 + x, y, acc);
            prev_y = y;
        }
    } else {
        for (int i = 0; i < 16; i++) {
            int h = static_cast<int>(mic_bands[i] * 82.0f);
            int x = 10 + i * 14;
            uint16_t bar_col = (h > 62) ? TFT_RED : ((h > 36) ? TFT_YELLOW : acc);
            if (h > 0) {
                canvas.fillRect(x, 112 - h, 10, h, bar_col);
            }
            canvas.drawFastHLine(x, 113, 10, dim);
        }
    }

    canvas.setTextColor(acc, TFT_BLACK);
    canvas.setTextDatum(bottom_left);
    canvas.drawString("A/B:Mode   Hold A/B:Back", 8, 132);
}

void DisplayManager::drawWifiRecon() {
    uint16_t acc = accentColor();
    uint16_t dim = dimAccentColor();

    canvas.setFont(&fonts::Font2);
    canvas.setTextColor(acc, TFT_BLACK);
    canvas.setTextDatum(top_left);
    char hdr[32];
    snprintf(hdr, sizeof(hdr), "WIFI 2.4G (%d AP)", wifiRecon.getApCount());
    canvas.drawString(hdr, 8, 6);
    canvas.setTextDatum(top_right);
    canvas.drawString(wifiRecon.isScanning() ? "SCANNING..." : "READY", 232, 6);
    canvas.drawFastHLine(6, 24, 228, dim);

    if (wifi_list_mode) {
        int cnt = std::min(4, wifiRecon.getApCount());
        if (cnt == 0) {
            canvas.setTextColor(TFT_LIGHTGREY, TFT_BLACK);
            canvas.setTextDatum(middle_center);
            canvas.drawString(wifiRecon.isScanning() ? "Scanning 2.4 GHz..." : "No APs found", 120, 72);
        } else {
            for (int i = 0; i < cnt; i++) {
                const auto& ap = wifiRecon.getAp(i);
                int y = 30 + i * 21;
                canvas.setTextColor(TFT_WHITE, TFT_BLACK);
                canvas.setTextDatum(top_left);
                char line[24];
                snprintf(line, sizeof(line), "%.16s", ap.ssid);
                canvas.drawString(line, 8, y);

                canvas.setTextColor(ap.open ? TFT_YELLOW : acc, TFT_BLACK);
                canvas.setTextDatum(top_right);
                snprintf(line, sizeof(line), "C%u %lddB", ap.channel, (long)ap.rssi);
                canvas.drawString(line, 232, y);
            }
        }
    } else {
        for (int ch = 1; ch <= 14; ch++) {
            int val = wifiRecon.getChannelDensity(ch);
            int h = (val * 72) / 100;
            int x = 10 + (ch - 1) * 16;
            uint16_t col = (val > 70) ? TFT_RED : ((val > 45) ? TFT_YELLOW : acc);
            if (h > 0) canvas.fillRect(x, 102 - h, 11, h, col);
            canvas.drawFastHLine(x, 103, 11, dim);
            canvas.setFont(&fonts::Font0);
            canvas.setTextColor(TFT_LIGHTGREY, TFT_BLACK);
            canvas.setTextDatum(top_center);
            char cbuf[4];
            snprintf(cbuf, sizeof(cbuf), "%d", ch);
            canvas.drawString(cbuf, x + 5, 106);
        }
    }

    canvas.setFont(&fonts::Font2);
    canvas.setTextColor(acc, TFT_BLACK);
    canvas.setTextDatum(bottom_left);
    canvas.drawString("A:Scan  B:View  HoldA/B:Back", 8, 132);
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

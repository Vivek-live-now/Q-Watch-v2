#include "timekeeping_manager.h"
#include "clock_manager.h"
#include "sound_manager.h"
#include <Preferences.h>
#include <cstdio>

TimekeepingManager timekeeping;

static const uint32_t TIMER_PRESETS[] = {60, 180, 300, 600, 900, 1800};
static constexpr int TIMER_PRESET_COUNT = sizeof(TIMER_PRESETS) / sizeof(TIMER_PRESETS[0]);
static Preferences alarmPrefs;

void TimekeepingManager::begin() {
    loadAlarms();
}

void TimekeepingManager::loadAlarms() {
    alarms[0] = {7, 0, false, false};
    alarms[1] = {8, 30, false, false};
    alarms[2] = {22, 0, false, false};

    if (alarmPrefs.begin("qwatchv2_alm", true)) {
        for (int i = 0; i < ALARM_COUNT; i++) {
            char kh[8], km[8], ke[8];
            snprintf(kh, sizeof(kh), "h%d", i);
            snprintf(km, sizeof(km), "m%d", i);
            snprintf(ke, sizeof(ke), "e%d", i);
            alarms[i].hour    = alarmPrefs.getUChar(kh, alarms[i].hour) % 24;
            alarms[i].minute  = alarmPrefs.getUChar(km, alarms[i].minute) % 60;
            alarms[i].enabled = alarmPrefs.getBool(ke, alarms[i].enabled);
        }
        alarmPrefs.end();
    }
}

void TimekeepingManager::saveAlarms() {
    if (alarmPrefs.begin("qwatchv2_alm", false)) {
        for (int i = 0; i < ALARM_COUNT; i++) {
            char kh[8], km[8], ke[8];
            snprintf(kh, sizeof(kh), "h%d", i);
            snprintf(km, sizeof(km), "m%d", i);
            snprintf(ke, sizeof(ke), "e%d", i);
            alarmPrefs.putUChar(kh, alarms[i].hour);
            alarmPrefs.putUChar(km, alarms[i].minute);
            alarmPrefs.putBool(ke, alarms[i].enabled);
        }
        alarmPrefs.end();
    }
}

void TimekeepingManager::swStartPause() {
    if (sw_running) {
        sw_accum_ms += millis() - sw_start_ms;
        sw_running = false;
    } else {
        sw_start_ms = millis();
        sw_running = true;
    }
}

void TimekeepingManager::swLap() {
    if (!sw_running) return;
    uint32_t total = swElapsedMs();
    uint32_t split = total - sw_last_lap_total;
    sw_last_lap_total = total;
    if (sw_lap_count < MAX_LAPS) {
        sw_laps[sw_lap_count++] = {total, split};
    } else {
        for (int i = 0; i < MAX_LAPS - 1; i++) {
            sw_laps[i] = sw_laps[i + 1];
        }
        sw_laps[MAX_LAPS - 1] = {total, split};
    }
}

void TimekeepingManager::swReset() {
    sw_running = false;
    sw_accum_ms = 0;
    sw_last_lap_total = 0;
    sw_lap_count = 0;
}

uint32_t TimekeepingManager::swElapsedMs() const {
    if (sw_running) {
        return sw_accum_ms + (millis() - sw_start_ms);
    }
    return sw_accum_ms;
}

void TimekeepingManager::timerNextPreset() {
    if (tmr_running) return;
    int next_idx = 0;
    for (int i = 0; i < TIMER_PRESET_COUNT; i++) {
        if (TIMER_PRESETS[i] == tmr_duration_sec) {
            next_idx = (i + 1) % TIMER_PRESET_COUNT;
            break;
        }
    }
    tmr_duration_sec = TIMER_PRESETS[next_idx];
    tmr_remaining_sec = tmr_duration_sec;
    tmr_expired = false;
}

void TimekeepingManager::timerStartPause() {
    if (tmr_expired) {
        timerReset();
        return;
    }
    if (tmr_running) {
        tmr_running = false;
    } else if (tmr_remaining_sec > 0) {
        tmr_running = true;
        tmr_last_tick_ms = millis();
    }
}

void TimekeepingManager::timerReset() {
    tmr_running = false;
    tmr_expired = false;
    tmr_remaining_sec = tmr_duration_sec;
}

void TimekeepingManager::toggleAlarm(int idx) {
    int i = idx % ALARM_COUNT;
    alarms[i].enabled = !alarms[i].enabled;
    alarms[i].triggered_today = false;
    saveAlarms();
}

void TimekeepingManager::setAlarmTime(int idx, uint8_t h, uint8_t m) {
    int i = idx % ALARM_COUNT;
    alarms[i].hour = h % 24;
    alarms[i].minute = m % 60;
    alarms[i].enabled = true;
    alarms[i].triggered_today = false;
    saveAlarms();
}

void TimekeepingManager::dismissAlarm() {
    ringing_idx = -1;
}

void TimekeepingManager::update() {
    uint32_t now = millis();

    // Countdown tick
    if (tmr_running) {
        if (now - tmr_last_tick_ms >= 1000) {
            tmr_last_tick_ms += 1000;
            if (tmr_remaining_sec > 0) {
                tmr_remaining_sec--;
            }
            if (tmr_remaining_sec == 0) {
                tmr_running = false;
                tmr_expired = true;
                soundManager.playAlert();
                tmr_last_beep_ms = now;
            }
        }
    } else if (tmr_expired && (now - tmr_last_beep_ms >= 2200)) {
        tmr_last_beep_ms = now;
        soundManager.playAlert();
    }

    // Alarm check once per minute
    if (qclock.isTimeValid()) {
        int cur_min = qclock.getHour() * 60 + qclock.getMinute();
        if (cur_min != last_checked_min) {
            last_checked_min = cur_min;
            if (cur_min == 0) {
                for (int i = 0; i < ALARM_COUNT; i++) {
                    alarms[i].triggered_today = false;
                }
            }
            for (int i = 0; i < ALARM_COUNT; i++) {
                if (alarms[i].enabled && !alarms[i].triggered_today &&
                    alarms[i].hour == qclock.getHour() &&
                    alarms[i].minute == qclock.getMinute()) {
                    alarms[i].triggered_today = true;
                    ringing_idx = i;
                    last_ring_ms = now;
                    soundManager.playAlert();
                }
            }
        }
    }

    if (ringing_idx >= 0 && (now - last_ring_ms >= 2000)) {
        last_ring_ms = now;
        soundManager.playAlert();
    }
}

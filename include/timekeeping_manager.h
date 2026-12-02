#pragma once

#include <Arduino.h>

struct StopwatchLap {
    uint32_t total_ms;
    uint32_t lap_ms;
};

struct AlarmEntry {
    uint8_t hour;
    uint8_t minute;
    bool enabled;
    bool triggered_today;
};

class TimekeepingManager {
public:
    static constexpr int MAX_LAPS = 8;
    static constexpr int ALARM_COUNT = 3;

    void begin();
    void update();

    // Stopwatch
    void swStartPause();
    void swLap();
    void swReset();
    bool swIsRunning() const { return sw_running; }
    uint32_t swElapsedMs() const;
    int swLapCount() const { return sw_lap_count; }
    StopwatchLap swGetLap(int idx) const { return sw_laps[idx % MAX_LAPS]; }

    // Countdown Timer
    void timerNextPreset();
    void timerStartPause();
    void timerReset();
    bool timerIsRunning() const { return tmr_running; }
    bool timerIsExpired() const { return tmr_expired; }
    void timerClearExpired() { tmr_expired = false; }
    uint32_t timerDurationSec() const { return tmr_duration_sec; }
    uint32_t timerRemainingSec() const { return tmr_remaining_sec; }

    // Alarms
    AlarmEntry& getAlarm(int idx) { return alarms[idx % ALARM_COUNT]; }
    const AlarmEntry& getAlarm(int idx) const { return alarms[idx % ALARM_COUNT]; }
    void toggleAlarm(int idx);
    void setAlarmTime(int idx, uint8_t h, uint8_t m);
    bool isAlarmRinging() const { return ringing_idx >= 0; }
    void dismissAlarm();

private:
    void loadAlarms();
    void saveAlarms();

    // Stopwatch state
    bool sw_running = false;
    uint32_t sw_start_ms = 0;
    uint32_t sw_accum_ms = 0;
    uint32_t sw_last_lap_total = 0;
    StopwatchLap sw_laps[MAX_LAPS] = {};
    int sw_lap_count = 0;

    // Timer state
    uint32_t tmr_duration_sec = 60;
    uint32_t tmr_remaining_sec = 60;
    uint32_t tmr_last_tick_ms = 0;
    uint32_t tmr_last_beep_ms = 0;
    bool tmr_running = false;
    bool tmr_expired = false;

    // Alarms state
    AlarmEntry alarms[ALARM_COUNT] = {};
    int ringing_idx = -1;
    uint32_t last_ring_ms = 0;
    int last_checked_min = -1;
};

extern TimekeepingManager timekeeping;

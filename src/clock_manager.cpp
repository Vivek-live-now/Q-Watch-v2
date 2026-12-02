#include "clock_manager.h"
#include <M5Unified.h>
#include <cstdio>

ClockManager qclock;

static const char* const DOW_NAMES[] = {"SUN", "MON", "TUE", "WED", "THU", "FRI", "SAT"};
static const char* const MONTH_NAMES[] = {"JAN", "FEB", "MAR", "APR", "MAY", "JUN", "JUL", "AUG", "SEP", "OCT", "NOV", "DEC"};

int ClockManager::computeDayOfWeek(int y, int m, int d) {
    // Sakamoto's algorithm (0 = Sunday .. 6 = Saturday)
    static const int t[] = {0, 3, 2, 5, 0, 3, 5, 1, 4, 6, 2, 4};
    if (m < 3) y -= 1;
    return (y + y / 4 - y / 100 + y / 400 + t[m - 1] + d) % 7;
}

void ClockManager::begin() {
    if (M5.Rtc.isEnabled()) {
        auto dt = M5.Rtc.getDateTime();
        if (dt.date.year >= 2024 && dt.date.year <= 2099 && dt.date.month >= 1 && dt.date.month <= 12) {
            year   = dt.date.year;
            month  = dt.date.month;
            day    = dt.date.date;
            hour   = dt.time.hours;
            minute = dt.time.minutes;
            second = dt.time.seconds;
            dow    = computeDayOfWeek(year, month, day);
            time_valid = true;
            return;
        }
    }
    // Seed hardware RTC if uninitialized
    setManualTime(12, 0, 0, 2, 12, 2026);
}

void ClockManager::update() {
    uint32_t now = millis();
    if (now - last_poll_ms < 200) return;
    last_poll_ms = now;

    if (M5.Rtc.isEnabled()) {
        auto dt = M5.Rtc.getDateTime();
        if (dt.date.year >= 2024 && dt.date.year <= 2099 && dt.date.month >= 1 && dt.date.month <= 12) {
            year   = dt.date.year;
            month  = dt.date.month;
            day    = dt.date.date;
            hour   = dt.time.hours;
            minute = dt.time.minutes;
            second = dt.time.seconds;
            dow    = computeDayOfWeek(year, month, day);
            time_valid = true;
        }
    }
}

void ClockManager::setManualTime(int h, int m, int s, int d, int mo, int y) {
    hour   = constrain(h, 0, 23);
    minute = constrain(m, 0, 59);
    second = constrain(s, 0, 59);
    month  = constrain(mo, 1, 12);
    day    = constrain(d, 1, 31);
    year   = constrain(y, 2024, 2099);
    dow    = computeDayOfWeek(year, month, day);
    time_valid = true;

    if (M5.Rtc.isEnabled()) {
        m5::rtc_datetime_t dt;
        dt.date.year    = year;
        dt.date.month   = month;
        dt.date.date    = day;
        dt.date.weekDay = dow;
        dt.time.hours   = hour;
        dt.time.minutes = minute;
        dt.time.seconds = second;
        M5.Rtc.setDateTime(dt);
    }
}

void ClockManager::getTimeStr(char* buf, size_t maxLen, bool format_24hr) const {
    if (!buf || maxLen == 0) return;
    if (format_24hr) {
        snprintf(buf, maxLen, "%02d:%02d", hour, minute);
    } else {
        int h12 = hour % 12;
        if (h12 == 0) h12 = 12;
        snprintf(buf, maxLen, "%02d:%02d%s", h12, minute, (hour >= 12) ? "PM" : "AM");
    }
}

void ClockManager::getSecondsStr(char* buf, size_t maxLen) const {
    if (!buf || maxLen == 0) return;
    snprintf(buf, maxLen, "%02d", second);
}

void ClockManager::getDateStr(char* buf, size_t maxLen) const {
    if (!buf || maxLen == 0) return;
    snprintf(buf, maxLen, "%02d %s %04d", day, getMonthCStr(), year);
}

const char* ClockManager::getDayOfWeekCStr() const {
    return DOW_NAMES[(dow >= 0 && dow < 7) ? dow : 0];
}

const char* ClockManager::getMonthCStr() const {
    return MONTH_NAMES[(month >= 1 && month <= 12) ? (month - 1) : 0];
}

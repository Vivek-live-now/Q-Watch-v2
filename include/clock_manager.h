#pragma once

#include <Arduino.h>

class ClockManager {
public:
    void begin();
    void update();

    bool isTimeValid() const { return time_valid; }

    void setManualTime(int hour, int minute, int second, int day, int month, int year);

    int getHour() const { return hour; }
    int getMinute() const { return minute; }
    int getSecond() const { return second; }
    int getDay() const { return day; }
    int getMonth() const { return month; }
    int getYear() const { return year; }
    int getDayOfWeek() const { return dow; } // 0=SU..6=SA

    void getTimeStr(char* buf, size_t maxLen, bool format_24hr) const;
    void getSecondsStr(char* buf, size_t maxLen) const;
    void getDateStr(char* buf, size_t maxLen) const;
    const char* getDayOfWeekCStr() const;
    const char* getMonthCStr() const;

private:
    bool time_valid = false;
    int hour = 12;
    int minute = 0;
    int second = 0;
    int day = 2;
    int month = 12;
    int year = 2026;
    int dow = 3; // Wed
    uint32_t last_poll_ms = 0;

    static int computeDayOfWeek(int y, int m, int d);
};

extern ClockManager qclock;

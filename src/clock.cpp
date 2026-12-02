#include "wifi_portal.h"
#include "clock.h"
#include "esp_sntp.h"
#include "settings_data.h"
#include "config.h"
#include "hw_config.h"
#include <WiFi.h>
#if QWATCH_M5STICKS3
#include <M5Unified.h>
#endif

Clock qclock;

// POSIX strings matching TIMEZONE_OPTIONS in settings_data.h
static const char* const POSIX_TZ_MAP[] = {
    "IST-5:30",                  // Asia/Kolkata
    "UTC0",                      // UTC
    "GMT0BST,M3.5.0/1,M10.5.0",  // Europe/London
    "CET-1CEST,M3.5.0,M10.5.0/3",// Europe/Berlin
    "EST5EDT,M3.2.0,M11.1.0",    // America/New_York
    "CST6CDT,M3.2.0,M11.1.0",    // America/Chicago
    "MST7MDT,M3.2.0,M11.1.0",    // America/Denver
    "PST8PDT,M3.2.0,M11.1.0",    // America/Los_Angeles
    "GST-4",                     // Asia/Dubai
    "SGT-8",                     // Asia/Singapore
    "JST-9",                     // Asia/Tokyo
    "AEST-10AEDT,M10.1.0,M4.1.0" // Australia/Sydney
};

void Clock::onSntpSync(struct timeval *tv) {
    Serial.println("NTP Time Synced Callback Received!");
    qclock.sync_status = NtpSyncStatus::SUCCESS;
    qclock.last_sync_time = millis();
    qclock.time_set = true;

#if QWATCH_M5STICKS3
    if (M5.Rtc.isEnabled() && tv) {
        struct tm utc_tm;
        gmtime_r(&tv->tv_sec, &utc_tm);
        M5.Rtc.setDateTime(&utc_tm);
    }
#endif

    // Check Wi-Fi Auto-Off mode 1: After Sync
    if (settingsManager.get().wifi_auto_off_idx == 1) {
        Serial.println("Auto-off Wi-Fi after successful NTP sync...");
        wifiPortal.disableWifi();
    }
}

void Clock::begin(const String& timezone) {
    time_set = false;
    sync_status = NtpSyncStatus::IDLE;
    sync_start_time = 0;
    last_sync_time = 0;
    last_time_poll = 0;
    int s_tz = settingsManager.get().timezone_idx;
    if (s_tz >= 0 && s_tz < TIMEZONE_OPTION_COUNT && (timezone.length() == 0 || (timezone == "IST-5:30" && s_tz != 0))) {
        current_tz = POSIX_TZ_MAP[s_tz];
    } else {
        current_tz = timezone.length() > 0 ? timezone : String(getPosixTzForIdx(s_tz));
    }

    sntp_set_time_sync_notification_cb(Clock::onSntpSync);
    configTzTime(current_tz.c_str(), "pool.ntp.org", "time.nist.gov", "time.google.com");

#if QWATCH_M5STICKS3
    // Seed system POSIX clock immediately from hardware RX8130 RTC (UTC)
    if (M5.Rtc.isEnabled()) {
        auto dt = M5.Rtc.getDateTime();
        if (dt.date.year >= 2024 && dt.date.year <= 2099 &&
            dt.date.month >= 1 && dt.date.month <= 12 &&
            dt.date.date >= 1 && dt.date.date <= 31 &&
            dt.time.hours <= 23 && dt.time.minutes <= 59 && dt.time.seconds <= 59) {
            struct tm t;
            memset(&t, 0, sizeof(t));
            t.tm_year = dt.date.year - 1900;
            t.tm_mon  = dt.date.month - 1;
            t.tm_mday = dt.date.date;
            t.tm_hour = dt.time.hours;
            t.tm_min  = dt.time.minutes;
            t.tm_sec  = dt.time.seconds;
            t.tm_isdst = 0;
            setenv("TZ", "UTC0", 1);
            tzset();
            time_t utc_epoch = mktime(&t);
            setenv("TZ", current_tz.c_str(), 1);
            tzset();
            if (utc_epoch != (time_t)-1) {
                struct timeval tv = { utc_epoch, 0 };
                settimeofday(&tv, nullptr);
                getLocalTime(&timeinfo, 0);
                time_set = true;
            }
        }
    }
#endif
}

const char* Clock::getPosixTzForIdx(int idx) {
    if (idx >= 0 && idx < TIMEZONE_OPTION_COUNT) {
        return POSIX_TZ_MAP[idx];
    }
    return "UTC0";
}

int Clock::findTimezoneIdxForPosix(const String& posix_tz) {
    for (int i = 0; i < TIMEZONE_OPTION_COUNT; i++) {
        if (posix_tz == POSIX_TZ_MAP[i]) {
            return i;
        }
    }
    return -1;
}

void Clock::setTimezone(const String& posix_tz) {
    current_tz = posix_tz;
    setenv("TZ", current_tz.c_str(), 1);
    tzset();
    if (time_set) {
        getLocalTime(&timeinfo, 0);
    }
}

void Clock::setTimezoneIdx(int idx) {
    if (idx >= 0 && idx < TIMEZONE_OPTION_COUNT) {
        current_tz = POSIX_TZ_MAP[idx];
        configManager.get().timezone = current_tz;
        configManager.save();
        setenv("TZ", current_tz.c_str(), 1);
        tzset();
        if (time_set) {
            getLocalTime(&timeinfo, 0);
        }
    }
}

void Clock::setEpoch(uint32_t epoch) {
    struct timeval tv = { (time_t)epoch, 0 };
    settimeofday(&tv, nullptr);
    time_set = true;
    last_sync_time = millis();
    sync_status = NtpSyncStatus::SUCCESS;
#if QWATCH_M5STICKS3
    if (M5.Rtc.isEnabled()) {
        time_t t_ep = static_cast<time_t>(epoch);
        struct tm utc_tm;
        gmtime_r(&t_ep, &utc_tm);
        M5.Rtc.setDateTime(&utc_tm);
    }
#endif
}

void Clock::setManualTime(int hour, int minute, int second, int day, int month, int year) {
    struct tm t;
    memset(&t, 0, sizeof(struct tm));
    t.tm_hour = hour;
    t.tm_min = minute;
    t.tm_sec = second;
    t.tm_mday = day;
    t.tm_mon = month - 1;
    t.tm_year = year - 1900;
    t.tm_isdst = -1;
    time_t epoch = mktime(&t);
    if (epoch != (time_t)-1) {
        setEpoch((uint32_t)epoch);
        timeinfo = t;
        time_set = true;
    }
}

void Clock::syncNtp() {
    if (WiFi.status() != WL_CONNECTED) {
        sync_status = NtpSyncStatus::FAILED;
        return;
    }

    Serial.println("Initiating SNTP time sync...");
    sync_status = NtpSyncStatus::SYNCING;
    sync_start_time = millis();

    int tz_idx = settingsManager.get().timezone_idx;
    if (tz_idx >= 0 && tz_idx < TIMEZONE_OPTION_COUNT) {
        current_tz = POSIX_TZ_MAP[tz_idx];
    }
    configTzTime(current_tz.c_str(), "pool.ntp.org", "time.nist.gov", "time.google.com");
}

static uint32_t last_auto_sync_check = 0;

void Clock::loop() {
    uint32_t now = millis();
    if (now - last_time_poll >= 50) {
        last_time_poll = now;
        if (getLocalTime(&timeinfo, 0)) {
            time_set = true;
        }
    }

    if (sync_status == NtpSyncStatus::SYNCING) {
        if (millis() - sync_start_time > 10000) {
            Serial.println("SNTP Sync timed out.");
            sync_status = NtpSyncStatus::FAILED;
        }
    }

    // Periodic 24-hour Auto Sync if enabled and Wi-Fi connected
    if (settingsManager.get().auto_sync && WiFi.status() == WL_CONNECTED) {
        if (millis() - last_auto_sync_check > 60000) {
            last_auto_sync_check = millis();
            if (last_sync_time == 0 || (millis() - last_sync_time > 86400000UL)) {
                syncNtp();
            }
        }
    }
}

bool Clock::isTimeSet() {
    return time_set;
}

void Clock::getTimeStr(char* buf, size_t maxLen) const {
    if (!buf || maxLen == 0) return;
    if (!time_set) {
        snprintf(buf, maxLen, "--:--");
        return;
    }
    bool format_24 = settingsManager.get().format_24hr;
    if (format_24) {
        strftime(buf, maxLen, "%H:%M", &timeinfo);
    } else {
        strftime(buf, maxLen, "%I:%M%p", &timeinfo);
    }
}

String Clock::getTimeStr() {
    char buffer[12];
    getTimeStr(buffer, sizeof(buffer));
    return String(buffer);
}

void Clock::getSecondsStr(char* buf, size_t maxLen) const {
    if (!buf || maxLen == 0) return;
    if (!time_set) {
        snprintf(buf, maxLen, "--");
        return;
    }
    strftime(buf, maxLen, "%S", &timeinfo);
}

String Clock::getSecondsStr() {
    char buffer[4];
    getSecondsStr(buffer, sizeof(buffer));
    return String(buffer);
}

int Clock::getSecond() const {
    return time_set ? timeinfo.tm_sec : -1;
}

const char* Clock::getDayOfWeekCStr() const {
    if (!time_set) return "---";
    static const char* const days[] = {"SUN", "MON", "TUE", "WED", "THU", "FRI", "SAT"};
    int d = getDayOfWeek();
    if (d >= 0 && d < 7) return days[d];
    return "---";
}

String Clock::getDayOfWeekStr() const {
    return String(getDayOfWeekCStr());
}

const char* Clock::getMonthCStr() const {
    if (!time_set) return "---";
    static const char* const months[] = {"JAN", "FEB", "MAR", "APR", "MAY", "JUN", "JUL", "AUG", "SEP", "OCT", "NOV", "DEC"};
    int m = getMonth() - 1;
    if (m >= 0 && m < 12) return months[m];
    return "---";
}

String Clock::getMonthStr() const {
    return String(getMonthCStr());
}

void Clock::getDateStr(char* buf, size_t maxLen) const {
    if (!buf || maxLen == 0) return;
    if (!time_set) {
        snprintf(buf, maxLen, "Syncing...");
        return;
    }
    strftime(buf, maxLen, "%d %b %Y", &timeinfo);
}

String Clock::getDateStr() {
    char buffer[16];
    getDateStr(buffer, sizeof(buffer));
    return String(buffer);
}

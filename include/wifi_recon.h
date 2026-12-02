#pragma once

#include <Arduino.h>

class WifiReconManager {
public:
    static constexpr int MAX_APS = 16;

    struct ApEntry {
        char ssid[33];
        int32_t rssi;
        uint8_t channel;
        bool open;
    };

    void startScan();
    void stop();
    void update();

    bool isScanning() const { return scanning; }
    int getApCount() const { return ap_count; }
    const ApEntry& getAp(int idx) const { return aps[idx % MAX_APS]; }
    int getChannelDensity(int ch) const; // ch = 1..14

private:
    bool scanning = false;
    int ap_count = 0;
    ApEntry aps[MAX_APS] = {};
    int channel_peak[15] = {};
};

extern WifiReconManager wifiRecon;

#include "wifi_recon.h"
#include <WiFi.h>
#include <algorithm>
#include <cstring>

WifiReconManager wifiRecon;

void WifiReconManager::startScan() {
    WiFi.mode(WIFI_STA);
    WiFi.disconnect(false, false);
    WiFi.scanDelete();
    WiFi.scanNetworks(true, true);
    scanning = true;
}

void WifiReconManager::stop() {
    WiFi.scanDelete();
    WiFi.mode(WIFI_OFF);
    scanning = false;
}

void WifiReconManager::update() {
    if (!scanning) return;
    int n = WiFi.scanComplete();
    if (n < 0) return;

    memset(channel_peak, 0, sizeof(channel_peak));
    ap_count = std::min(n, MAX_APS);

    for (int i = 0; i < n; i++) {
        int ch = WiFi.channel(i);
        int rssi = WiFi.RSSI(i);
        if (ch >= 1 && ch <= 14) {
            int strength = std::max(5, std::min(100, rssi + 105));
            if (strength > channel_peak[ch]) {
                channel_peak[ch] = strength;
            }
        }
        if (i < MAX_APS) {
            String ss = WiFi.SSID(i);
            if (ss.length() == 0) {
                snprintf(aps[i].ssid, sizeof(aps[i].ssid), "<hidden>");
            } else {
                strncpy(aps[i].ssid, ss.c_str(), 32);
                aps[i].ssid[32] = '\0';
            }
            aps[i].rssi = rssi;
            aps[i].channel = static_cast<uint8_t>(ch);
            aps[i].open = (WiFi.encryptionType(i) == WIFI_AUTH_OPEN);
        }
    }

    WiFi.scanDelete();
    scanning = false;
}

int WifiReconManager::getChannelDensity(int ch) const {
    if (ch < 1 || ch > 14) return 0;
    return channel_peak[ch];
}

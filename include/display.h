#ifndef DISPLAY_H
#define DISPLAY_H

#include <Arduino.h>
#include <U8g2lib.h>
#include "hw_config.h"
#if QWATCH_M5STICKS3
#include <M5Unified.h>
#include <M5GFX.h>

class U8G2_M5STICK_VIRTUAL : public U8G2 {
public:
    U8G2_M5STICK_VIRTUAL();
    void sendBuffer();
    void setPowerSave(uint8_t is_enable);
    void setContrast(uint8_t value);
    void clearDisplay();
};
#endif
#include "simd_accel.h"
#include "gdma_manager.h"

class DisplayManager {
public:
    DisplayManager() : mag_history_idx(0), display_dimmed(false), gdma_enabled(true), direct_color_active(false), ips_full_frame_ready(false), transition_active(false), transition_type(SIMD_TRANSITION_NONE), transition_start_time(0), transition_duration_ms(120), carousel_last_sel(-1), carousel_anim_start_ms(0), carousel_anim_dir(0) {
        for(int i=0; i<64; i++) mag_history[i] = 0;
    }
public:
    void begin();
    void update();
    void applyDisplaySettings();
    void setPowerSave(bool enable);
    void setDim(bool dim);
    bool isDim() const { return display_dimmed; }
    const uint8_t* getBufferPtr() const;
    size_t getBufferSize() const { return 1024; }
    void invertBuffer();
    void xorBuffer(const uint8_t* mask);
    void andBuffer(const uint8_t* mask);
    void orBuffer(const uint8_t* mask);

    // Hardware GDMA Asynchronous Display Refresh
    bool isGdmaEnabled() const { return gdma_enabled; }
    void setGdmaEnabled(bool enable) { gdma_enabled = enable; }
    void flushAsync();
    const GdmaTransferStats& getGdmaStats() const;

    // Vector Screen Transitions (128-bit SIMD Animation Engine)
    void startTransition(simd_transition_t type, uint16_t duration_ms = 120);
    void captureTransitionSnapshot();
    bool isTransitionActive() const { return transition_active; }

    // Direct 240x135 Color IPS Bypass (AnimEngine color frames & Q-Tunes album art)
    void blitRgb565Frame(const uint16_t* pixels_rgb565, int16_t w = 240, int16_t h = 135, bool push_now = true);
    void blitRgb332Frame(const uint8_t* pixels_rgb332, int16_t w = 240, int16_t h = 135, bool push_now = true);
    void drawColorBootFrame(int frame_idx, int total_frames);
    void setDirectColorActive(bool active) { direct_color_active = active; }
    bool isDirectColorActive() const { return direct_color_active; }
    void setIpsFullFrameReady(bool ready) { ips_full_frame_ready = ready; }
    bool isIpsFullFrameReady() const { return ips_full_frame_ready; }
    bool isIpsColorMode() const;
    bool isCarouselAnimating() const;

    // QApp v2 240x135 RGB565 Canvas Dispatch Primitives
    void qappColorClear(uint16_t color565);
    void qappColorPixel(int16_t x, int16_t y, uint16_t color565);
    void qappColorLine(int16_t x0, int16_t y0, int16_t x1, int16_t y1, uint16_t color565);
    void qappColorRect(int16_t x, int16_t y, int16_t w, int16_t h, uint16_t color565, bool fill);
    void qappColorRoundRect(int16_t x, int16_t y, int16_t w, int16_t h, int16_t r, uint16_t color565, bool fill);
    void qappColorCircle(int16_t x, int16_t y, int16_t r, uint16_t color565, bool fill);
    void qappColorTriangle(int16_t x0, int16_t y0, int16_t x1, int16_t y1, int16_t x2, int16_t y2, uint16_t color565, bool fill);
    void qappColorText(int16_t x, int16_t y, const char* str, uint16_t fg565, uint16_t bg565, uint8_t size);
    void qappColorBitmapRgb565(int16_t x, int16_t y, int16_t w, int16_t h, const uint16_t* pixels_rgb565);
    void qappColorFlush();

private:
    void drawAppHome();
    void drawHomeDigital();
    void drawHomeAnalog();
    void drawHomeRetro();
    void drawHomeMission();
    void drawHomeMochiBuddy();
    void drawHomeKawaiiPill();

    void drawAppClock();
    void drawClockMenu();
    void drawClockFaceSelect();
    void drawClockFaceWidgets();
    void drawClockStopwatch();
    void drawClockTimer();
    void drawClockAlarms();
    void drawClockAlarmEdit();
    void drawClockWorldClock();
    void drawClockPedometer();

    void drawAppWeather();
    void drawWeatherPage1Local();
    void drawWeatherPage2Owm();
    void drawWeatherPage3TempGraph();
    void drawWeatherPage4PressGraph();
    void drawWeatherPage5HumGraph();
    void drawWeatherPage6Settings();
    void drawAppCompass();
    void drawAppCompassMetrics();

    void drawAppCompassCalMenu();
    void drawAppCompassCalSweep();
    void drawAppCompassCalResult();
    void drawAppCompassTelemetry();
    void drawAppCompassDeclination();
    void drawAppCompassOrientation3D();

    float mag_history[64];
    int mag_history_idx;
    void drawAppHealth();
    void drawHealthPage1Live();
    void drawHealthPage2History();
    void drawAppMotion();
    void drawAppMotionMenu();
    void drawAppMotionLevel();
    void drawAppMotionData();
    void drawAppMotionSettings();
    void drawAppMotionOrientation3D();
    void drawAppAirMouse();
    void drawAppMouseSettings();
    void drawAppGestureAi();
    void drawAppGestureAiHud();
    void drawAppGestureAiSettings();
    void drawAppWireframe3D();
    void drawAppIR();
    void drawAppBme();
    void drawBmePage1Pressure();
    void drawBmePage2Humidity();
    void drawBmePage3Temperature();
    void drawBmePage4Altitude();
    void drawBmePage5Info();
    void drawAppBattery();
    void drawBatteryPageHud();
    void drawBatteryPageProfiles();
    void drawBatteryPageSleep();
    void drawBatteryPagePeripherals();
    void drawBatteryPageUlp();
    void drawAppLED();
    void drawAppAudio();
    void drawPolySynth();
    void drawBeatMaker();
    void drawJukebox();
    void drawManualTimeSet();
    void drawAppAbout();
    void drawFileManager();
    void drawAppApps();
    void drawAppAnimList();
    void drawAppAnimPlayer();
    void drawAppWireless();
    void drawAppMochi();
    void drawAppVibration();
    void drawReconMainMenu();
    void drawBleList();
    void drawBleRadar();
    void drawWifiSpectrum();
    void drawDeauthDetect();
    void drawPacketMonitor();
    void drawStorageInfo();

    // Settings Screens Rendering
    void drawAppSettings();
    void drawSettingsMenuWithValues(const char* title, const char** items, const String* values, int item_count, int selection, int offset);
    void drawSettingsMenuWithValues(const char* title, const char** items, const char* const* values, int item_count, int selection, int offset);
    void drawWifiDetailsScreen();
    void drawWifiScanScreen();
    void drawFileServerDetailsScreen();
    void drawTimeSyncStatusScreen();
    void drawResetConfirm();

    // Keyboard Screen Rendering
    void drawKeyboardScreen();

    void drawPortalScreen();
    void drawScrollBar(int offset, int item_count);
    void drawStandardMenu(const char* title, const char** items, int item_count, int selection, int offset);
    void drawStandardMenu(const char* title, const char** items, int item_count, int selection, int offset, const String* values);
    void drawStandardMenu(const char* title, const char** items, int item_count, int selection, int offset, const char* const* values);
    void drawMenu(const char* title, const char** items, int item_count);
    void drawValueEdit(const char* title);

    // Helpers
    void drawTopStatusBar();
    void drawTacticalOverlay();
    void drawToastOverlay();
    void drawIpsToastOverlay();

    // Dynamic Cute Font Getters
    const uint8_t* getTitleFont() const;
    const uint8_t* getMenuFont() const;
    const uint8_t* getSmallFont() const;

    // Cute Pixel-Art Icons
    void drawCuteWeatherIcon(int x, int y, const String& cond);
    void drawThermometerIcon(int x, int y);
    void drawBarometerIcon(int x, int y);
    void drawHygrometerIcon(int x, int y);

    bool display_dimmed;
    bool gdma_enabled;
    bool direct_color_active;
    bool ips_full_frame_ready;
    bool transition_active;
    simd_transition_t transition_type;
    uint32_t transition_start_time;
    uint16_t transition_duration_ms;
    uint8_t transition_old_buf[1024] __attribute__((aligned(16)));
    uint8_t transition_mask_buf[1024] __attribute__((aligned(16)));
    int carousel_last_sel;
    uint32_t carousel_anim_start_ms;
    int carousel_anim_dir;
};

extern DisplayManager displayManager;
#if QWATCH_M5STICKS3
extern U8G2_M5STICK_VIRTUAL oled;
#else
extern U8G2_SH1106_128X64_NONAME_F_4W_HW_SPI oled;
#endif

#endif

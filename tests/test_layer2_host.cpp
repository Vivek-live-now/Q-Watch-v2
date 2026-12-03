#include <assert.h>
#include <math.h>
#include <stdio.h>
#include <string.h>
#include "button_manager.h"
#include "power_manager.h"
#include "settings_data.h"

// Minimal host stub for SettingsManager (used by PowerManager)
SettingsManager settingsManager;
SettingsManager::SettingsManager() {}
void SettingsManager::begin() {}
void SettingsManager::load() {}
void SettingsManager::save() {}

static void test_button_manager_option_a() {
    printf("[1/2] Testing ButtonManager Option A zero-solder ergonomics...\n");
    ButtonManager bm;
    bm.begin();

    // 1. Instant single-tap BtnA (< 280ms) -> UP SHORT_PRESS, no OK event
    bm.processM5InputsForTest(true, true, false, false, false, false, 100);
    assert(bm.isPressed(BTN_ID_UP));
    assert(!bm.isPressed(BTN_ID_OK));
    bm.processM5InputsForTest(false, false, true, false, false, false, 220);
    assert(!bm.isPressed(BTN_ID_UP));
    assert(bm.getEvent(BTN_ID_UP) == BTN_EVT_SHORT_PRESS);
    assert(bm.getEvent(BTN_ID_OK) == BTN_EVT_NONE);
    assert(!bm.hasAnyEvent());

    // 2. Instant single-tap BtnB (< 280ms) -> DN SHORT_PRESS, no CANCEL event
    bm.processM5InputsForTest(false, false, false, true, true, false, 1000);
    assert(bm.isPressed(BTN_ID_DN));
    assert(!bm.isPressed(BTN_ID_CANCEL));
    bm.processM5InputsForTest(false, false, false, false, false, true, 1150);
    assert(bm.getEvent(BTN_ID_DN) == BTN_EVT_SHORT_PRESS);
    assert(bm.getEvent(BTN_ID_CANCEL) == BTN_EVT_NONE);

    // 3. Hold BtnA >= 280ms -> OK SHORT_PRESS fires immediately at 280ms (no blind release window or UP fire)
    bm.processM5InputsForTest(true, true, false, false, false, false, 2000);
    bm.processM5InputsForTest(true, false, false, false, false, false, 2280);
    assert(!bm.isPressed(BTN_ID_UP));
    assert(bm.isPressed(BTN_ID_OK));
    assert(bm.getEvent(BTN_ID_OK) == BTN_EVT_SHORT_PRESS);
    assert(bm.getEvent(BTN_ID_UP) == BTN_EVT_NONE);
    bm.processM5InputsForTest(false, false, true, false, false, false, 2500);
    assert(bm.getEvent(BTN_ID_OK) == BTN_EVT_NONE);
    assert(bm.getEvent(BTN_ID_UP) == BTN_EVT_NONE);

    // 4. Hold BtnA >= 1000ms -> consumes OK SHORT at 280ms, emits OK LONG_PRESS at 1000ms, no stray release event
    bm.processM5InputsForTest(true, true, false, false, false, false, 3000);
    bm.processM5InputsForTest(true, false, false, false, false, false, 3280);
    assert(bm.getEvent(BTN_ID_OK) == BTN_EVT_SHORT_PRESS);
    bm.processM5InputsForTest(true, false, false, false, false, false, 4000);
    assert(bm.getEvent(BTN_ID_OK) == BTN_EVT_LONG_PRESS);
    bm.processM5InputsForTest(false, false, true, false, false, false, 4300);
    assert(bm.getEvent(BTN_ID_OK) == BTN_EVT_NONE);
    assert(bm.getEvent(BTN_ID_UP) == BTN_EVT_NONE);

    // 5. Hold BtnB >= 280ms -> CANCEL SHORT_PRESS immediate; >= 1000ms -> CANCEL LONG_PRESS
    bm.processM5InputsForTest(false, false, false, true, true, false, 5000);
    bm.processM5InputsForTest(false, false, false, true, false, false, 5280);
    assert(bm.getEvent(BTN_ID_CANCEL) == BTN_EVT_SHORT_PRESS);
    assert(bm.getEvent(BTN_ID_DN) == BTN_EVT_NONE);
    bm.processM5InputsForTest(false, false, false, false, false, true, 5400);
    assert(bm.getEvent(BTN_ID_CANCEL) == BTN_EVT_NONE);

    bm.processM5InputsForTest(false, false, false, true, true, false, 6000);
    bm.processM5InputsForTest(false, false, false, true, false, false, 6280);
    assert(bm.getEvent(BTN_ID_CANCEL) == BTN_EVT_SHORT_PRESS);
    bm.processM5InputsForTest(false, false, false, true, false, false, 7000);
    assert(bm.getEvent(BTN_ID_CANCEL) == BTN_EVT_LONG_PRESS);
    bm.processM5InputsForTest(false, false, false, false, false, true, 7250);
    assert(bm.getEvent(BTN_ID_CANCEL) == BTN_EVT_NONE);

    // 6. Tap BtnA (UP) and immediately hold BtnA (>=280ms) -> must select OK reliably (never hijacked)
    bm.processM5InputsForTest(true, true, false, false, false, false, 8000);
    bm.processM5InputsForTest(false, false, true, false, false, false, 8080);
    assert(bm.getEvent(BTN_ID_UP) == BTN_EVT_SHORT_PRESS);

    bm.processM5InputsForTest(true, true, false, false, false, false, 8200);
    bm.processM5InputsForTest(true, false, false, false, false, false, 8480);
    assert(bm.getEvent(BTN_ID_OK) == BTN_EVT_SHORT_PRESS);
    assert(bm.getEvent(BTN_ID_UP) == BTN_EVT_NONE);
    bm.processM5InputsForTest(false, false, true, false, false, false, 8600);
    assert(!bm.hasAnyEvent());

    // 7. Edge synthesis fallback: missed transient wasPressed flag still registers press & hold OK
    bm.processM5InputsForTest(true, false, false, false, false, false, 9000);
    bm.processM5InputsForTest(true, false, false, false, false, false, 9280);
    assert(bm.getEvent(BTN_ID_OK) == BTN_EVT_SHORT_PRESS);
    bm.processM5InputsForTest(false, false, false, false, false, false, 9400);
    assert(!bm.hasAnyEvent());

    // 8. Rapid double-tap BtnB (< 280ms each) must emit 2 DN SHORT_PRESS events (no dropped clicks)
    bm.processM5InputsForTest(false, false, false, true, true, false, 10000);
    bm.processM5InputsForTest(false, false, false, false, false, true, 10080);
    assert(bm.getEvent(BTN_ID_DN) == BTN_EVT_SHORT_PRESS);
    bm.processM5InputsForTest(false, false, false, true, true, false, 10200);
    bm.processM5InputsForTest(false, false, false, false, false, true, 10280);
    assert(bm.getEvent(BTN_ID_DN) == BTN_EVT_SHORT_PRESS);

    // 9. Chord: Hold BtnB + press BtnA -> COMBO_EVT_CANCEL_OK, no stray events on release, cleared by getComboEvent()
    bm.processM5InputsForTest(false, false, false, true, true, false, 11000);
    bm.processM5InputsForTest(true, true, false, true, false, false, 11100);
    assert(bm.hasAnyEvent());
    assert(bm.getComboEvent() == COMBO_EVT_CANCEL_OK);
    assert(!bm.hasAnyEvent());
    bm.processM5InputsForTest(false, false, true, false, false, true, 11200);
    assert(!bm.hasAnyEvent());

    printf("  [PASS] ButtonManager Option A 280ms immediate OK/CANCEL, UP->OK sequence, edge synthesis, and combo verified.\n");
}

static void test_power_manager_250mah() {
    printf("[2/2] Testing PowerManager 250 mAh M5StickS3 runtime & profile model...\n");
    powerManager.begin();

    // BALANCED default: 4.2 mA, 250 mAh -> ~59.52h -> "2.5d"
    powerManager.setProfile(PowerProfile::BALANCED);
    assert(powerManager.getTargetCpuFreqMhz() == 160);
    assert(powerManager.getSleepEngine() == SleepEngine::LIGHT_SLEEP);
    assert(fabsf(powerManager.getEstimatedCurrentMa() - 4.2f) < 0.01f);
    assert(fabsf(powerManager.calculateEstimatedRuntimeHours(4.20f, 100) - (250.0f / 4.2f)) < 0.01f);

    char buf[16];
    powerManager.formatRuntimeEstimate(buf, sizeof(buf), 4.20f, 100);
    assert(strcmp(buf, "2.5d") == 0);
    assert(powerManager.calculateEstimatedRuntimeHours(3.15f, 20) == 0.0f);
    powerManager.formatRuntimeEstimate(buf, sizeof(buf), 3.15f, 20);
    assert(strcmp(buf, "LOW BAT") == 0);
    powerManager.formatRuntimeEstimate(buf, sizeof(buf), 3.70f, 5);
    assert(strcmp(buf, "LOW BAT") == 0);

    // PERFORMANCE: 32.0 mA, 250 mAh -> 7.8125h -> "7.8h"
    powerManager.setProfile(PowerProfile::PERFORMANCE);
    assert(powerManager.getTargetCpuFreqMhz() == 240);
    assert(powerManager.getSleepEngine() == SleepEngine::DISPLAY_OFF);
    powerManager.formatProfileRuntimeEstimate(PowerProfile::PERFORMANCE, buf, sizeof(buf));
    assert(strcmp(buf, "7.8h") == 0);

    // ENDURANCE: 0.85 mA, 250 mAh -> 294.12h -> "12.3d"
    powerManager.setProfile(PowerProfile::ENDURANCE);
    assert(powerManager.getTargetCpuFreqMhz() == 80);
    assert(powerManager.getSleepEngine() == SleepEngine::DEEP_SLEEP);
    powerManager.formatProfileRuntimeEstimate(PowerProfile::ENDURANCE, buf, sizeof(buf));
    assert(strcmp(buf, "12.3d") == 0);

    // CUSTOM
    powerManager.formatProfileRuntimeEstimate(PowerProfile::CUSTOM, buf, sizeof(buf));
    assert(strcmp(buf, "--") == 0);

    printf("  [PASS] PowerManager 250 mAh runtime estimation and profile state verified.\n");
}

int main() {
    printf("=== Q-Watch v2 Layer 2 Host Test Suite ===\n");
    test_button_manager_option_a();
    test_power_manager_250mah();
    printf("[PASS] All Layer 2 host tests passed.\n");
    return 0;
}

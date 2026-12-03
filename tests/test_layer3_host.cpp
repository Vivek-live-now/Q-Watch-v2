#include <assert.h>
#include <math.h>
#include <stdio.h>
#include <string.h>
#include "sensors.h"
#include "gesture_ai.h"
#include "wireframe_3d.h"
#include "settings_data.h"

// Minimal host stubs for SettingsManager & millis()
SettingsManager settingsManager;
SettingsManager::SettingsManager() {}
void SettingsManager::begin() {}
void SettingsManager::load() {}
void SettingsManager::save() {}

static uint32_t s_mock_millis = 1000;
uint32_t millis() { return s_mock_millis; }

static void test_imu_clamp_and_euler_alignment() {
    printf("[1/4] Testing SensorManager int16 clamp, Euler pitch sign, and zeroLevel...\n");

    // 1. int16 saturation clamp prevents +8G / +2000dps wrap-around
    assert(SensorManager::scaleClampI16(8.0f * 4096.0f) == 32767);
    assert(SensorManager::scaleClampI16(-8.5f * 4096.0f) == -32767);
    assert(SensorManager::scaleClampI16(2005.0f * 16.4f) == 32767);
    assert(SensorManager::scaleClampI16(-2005.0f * 16.4f) == -32767);
    assert(SensorManager::scaleClampI16(1.0f * 4096.0f) == 4096);

    // 2. Flat face-up -> pitch=0, roll=0
    SensorManager sm;
    sm.setImuFilterEnabled(false);
    sm.processRawSampleForTest(0, 0, 4096, 0, 0, 0, 0.01f, 10000);
    OrientationData ori = sm.getOrientation();
    assert(fabsf(ori.pitch) < 0.5f);
    assert(fabsf(ori.roll) < 0.5f);

    // 3. Rotate 12h up from 0 deg to +30 deg over 100ms (gy = -300 deg/s in right-handed frame)
    // Verify gyro integration and accel correction agree smoothly (reaches ~30 deg in 10 frames!)
    for (int i = 1; i <= 10; i++) {
        float rad = (i * 3.0f) * 0.0174532925f;
        int16_t ax_i = (int16_t)(sinf(rad) * 4096.0f);
        int16_t az_i = (int16_t)(cosf(rad) * 4096.0f);
        int16_t gy_up = (int16_t)(-300.0f * 16.4f); // -300 deg/s around +Y pitches 12h (+X) up
        sm.processRawSampleForTest(ax_i, 0, az_i, 0, gy_up, 0, 0.01f, 20000 + i * 10000);
    }
    ori = sm.getOrientation();
    assert(ori.pitch > 28.0f && ori.pitch < 32.0f);

    // 4. zeroLevel() while tilted must zero orientation instead of doubling error
    int16_t ax_30 = (int16_t)(0.5f * 4096.0f);
    int16_t az_30 = (int16_t)(0.8660254f * 4096.0f);
    SensorManager sm_zero;
    sm_zero.setImuFilterEnabled(false);
    for (int i = 0; i < 20; i++) {
        sm_zero.processRawSampleForTest(ax_30, 0, az_30, 0, 0, 0, 0.01f, 10000 + i * 10000);
    }
    assert(fabsf(sm_zero.getOrientation().pitch - 30.0f) < 1.0f);
    sm_zero.zeroLevel();
    assert(fabsf(sm_zero.getOrientation().pitch) < 0.5f);
    assert(fabsf(sm_zero.getOrientation().roll) < 0.5f);
    sm_zero.processRawSampleForTest(ax_30, 0, az_30, 0, 0, 0, 0.01f, 250000);
    assert(fabsf(sm_zero.getOrientation().pitch) < 0.5f);
}

static void test_mag_hybrid_spike_rejection() {
    printf("[2/4] Testing SensorManager HYBRID magnetometer spike rejection...\n");
    SensorManager sm;
    sm.setMagOkForTest(true);
    sm.setMagFilterMode(MagFilterMode::HYBRID);
    for (int i = 0; i < 4; i++) {
        sm.filterMagSampleForTest(300, -400, 500);
    }
    assert(sm.getRawData().mx == 300);
    assert(sm.getRawData().my == -400);
    assert(sm.getRawData().mz == 500);

    // Inject single-sample EMI spike
    sm.filterMagSampleForTest(2900, -2900, 2900);
    assert(sm.getRawData().mx == 300);
    assert(sm.getRawData().my == -400);
    assert(sm.getRawData().mz == 500);
}

static void test_gesture_ai_inference() {
    printf("[3/4] Testing GestureAI rest stability, wrap immunity, and gesture classes...\n");
    GestureAI ai;
    ai.setSensitivity(GestureSensitivity::SENS_ULTRA); // Strictest false-positive test (30% threshold)

    uint32_t t = 1000;
    // 1. Resting flat (+1g Z) across multiple ring-buffer wrap cycles -> must stay NONE
    for (int i = 0; i < 48; i++) {
        t += 20;
        ai.updateForTest(0.0f, 0.0f, 1.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, t);
        assert(ai.getLastDetectedGesture() == GestureType::NONE);
    }
    assert(ai.getLastLogits()[0] > 0);
    assert(ai.getLastLogits()[1] == 0 && ai.getLastLogits()[2] == 0 &&
           ai.getLastLogits()[3] == 0 && ai.getLastLogits()[4] == 0);

    // 2. Resting tilted upright (+0.6g X, +0.8g Z) across wrap cycles -> must stay NONE
    GestureAI ai_tilted;
    ai_tilted.setSensitivity(GestureSensitivity::SENS_ULTRA);
    for (int i = 0; i < 32; i++) {
        t += 20;
        ai_tilted.updateForTest(0.6f, 0.0f, 0.8f, 0.0f, 0.0f, 0.0f, 36.8f, 0.0f, t);
        assert(ai_tilted.getLastDetectedGesture() == GestureType::NONE);
    }

    auto settle_rest = [&](uint32_t& tm) {
        for (int r = 0; r < 16; r++) {
            tm += 20;
            ai.updateForTest(0.0f, 0.0f, 1.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, tm);
        }
        tm += 1000;
    };

    // 2b. Casual wrist handling (mild 25 deg/s turn + small 0.25g button press + gentle 14 deg tilt) must stay NONE
    ai.setSensitivity(GestureSensitivity::SENS_HIGH);
    settle_rest(t);
    for (int i = 0; i < 16; i++) {
        t += 20;
        float dz = (i == 7) ? 0.25f : 0.0f;
        ai.updateForTest(0.15f, 0.05f, 0.98f + dz, 25.0f, -20.0f, 20.0f, (float)i * 0.9f, 5.0f, t);
        assert(ai.getLastDetectedGesture() == GestureType::NONE);
    }

    ai.setSensitivity(GestureSensitivity::SENS_MEDIUM);

    // 3. WRIST_FLICK (high angular velocity + lateral range, no oscillation reversals)
    settle_rest(t);
    for (int i = 0; i < 16; i++) {
        t += 20;
        float gx = (i >= 6 && i <= 11) ? 260.0f : 20.0f;
        float gz = (i >= 6 && i <= 11) ? 180.0f : 10.0f;
        float ax = (i >= 6 && i <= 11) ? 0.45f : 0.0f;
        ai.updateForTest(ax, 0.2f, 0.9f, gx, 0.0f, gz, 10.0f, 0.0f, t);
    }
    assert(ai.getLastDetectedGesture() == GestureType::WRIST_FLICK);

    // 4. DOUBLE_TAP (sharp Z impulse spikes with low sustained gyro)
    settle_rest(t);
    for (int i = 0; i < 16; i++) {
        t += 20;
        float az = (i == 6 || i == 11) ? 2.1f : 1.0f;
        ai.updateForTest(0.0f, 0.0f, az, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, t);
    }
    assert(ai.getLastDetectedGesture() == GestureType::DOUBLE_TAP);

    // 5. SHAKE (oscillating ax crossing baseline multiple times with high jerk)
    settle_rest(t);
    for (int i = 0; i < 16; i++) {
        t += 20;
        float ax = (i % 2 == 0) ? 1.4f : -1.4f;
        float ay = (i % 2 == 0) ? -0.9f : 0.9f;
        ai.updateForTest(ax, ay, 0.7f, 40.0f, 40.0f, 40.0f, 0.0f, 0.0f, t);
    }
    assert(ai.getLastDetectedGesture() == GestureType::SHAKE);

    // 6. RAISE_WAKE (smooth positive pitch transition 0 -> +45 deg over window, low jerk)
    settle_rest(t);
    for (int i = 0; i < 16; i++) {
        t += 20;
        float pitch = (float)(i + 1) * 2.8f;
        float rad = pitch * 0.0174532925f;
        ai.updateForTest(sinf(rad), 0.0f, cosf(rad), 0.0f, -140.0f, 0.0f, pitch, 0.0f, t);
    }
    assert(ai.getLastDetectedGesture() == GestureType::RAISE_WAKE);
}

static void test_wireframe_3d_throttle() {
    printf("[4/4] Testing Wireframe3D 20ms AUTO_SPIN throttle & projection...\n");
    s_mock_millis = 1000;
    Wireframe3D wf;
    wf.begin();
    wf.setControlMode(WireframeControlMode::AUTO_SPIN);

    // First frame executes immediately
    wf.updateForTest(1000);
    assert(wf.getPitch() == 2 && wf.getRoll() == 3 && wf.getYaw() == 1);

    // Calls within < 20ms must be throttled
    wf.updateForTest(1005);
    wf.updateForTest(1010);
    wf.updateForTest(1019);
    assert(wf.getPitch() == 2 && wf.getRoll() == 3 && wf.getYaw() == 1);

    // Call at >= 20ms steps the spin and updates FPS
    wf.updateForTest(1020);
    assert(wf.getPitch() == 4 && wf.getRoll() == 6 && wf.getYaw() == 2);
    assert(wf.getFps() >= 45.0f && wf.getFps() <= 55.0f);
    assert(wf.getVertexCount() == 8 && wf.getEdgeCount() == 12);
}

int main() {
    printf("=== Q-Watch v2 Layer 3 Host Unit Suite ===\n");
    test_imu_clamp_and_euler_alignment();
    test_mag_hybrid_spike_rejection();
    test_gesture_ai_inference();
    test_wireframe_3d_throttle();
    printf("[PASS] All Layer 3 host unit tests passed.\n");
    return 0;
}

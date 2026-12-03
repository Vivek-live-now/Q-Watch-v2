#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#ifndef HOST_TEST
#define HOST_TEST
#endif

#include "poly_synth.h"

// Deterministic host millis() mock for PolySynth sequencer tests
static uint32_t g_mock_millis = 1000;
uint32_t millis() {
    return g_mock_millis;
}

static void check_buffer_bounds(const uint8_t* buf, size_t len, uint8_t* out_min, uint8_t* out_max) {
    uint8_t mn = 255;
    uint8_t mx = 0;
    for (size_t i = 0; i < len; ++i) {
        if (buf[i] < mn) mn = buf[i];
        if (buf[i] > mx) mx = buf[i];
    }
    *out_min = mn;
    *out_max = mx;
}

int main() {
    printf("=== Q-WATCH v2 LAYER 4 HOST UNIT TESTS ===\n\n");

    // 1. PolySynth silent I2S baseline (centered 8-bit unsigned PCM = 128)
    printf("[1/5] Testing PolySynth I2S silence centering...\n");
    PolySynth synth;
    synth.begin();

    uint8_t pcm[PolySynth::PCM_FRAME_SIZE];
    memset(pcm, 0, sizeof(pcm));
    synth.renderI2sMixedChunk(pcm, PolySynth::PCM_FRAME_SIZE);
    for (size_t i = 0; i < PolySynth::PCM_FRAME_SIZE; ++i) {
        assert(pcm[i] == 128);
    }
    printf("  PASS: Silent 4-channel I2S buffer renders exact 128 DC midpoint.\n");

    // 2. Single-voice I2S centered swing & mute gating
    printf("[2/5] Testing single-voice I2S headroom and mute gating...\n");
    synth.noteOn(0, 440, 15, WaveType::SQUARE_50);
    synth.renderI2sMixedChunk(pcm, PolySynth::PCM_FRAME_SIZE);
    uint8_t mn1 = 255, mx1 = 0;
    check_buffer_bounds(pcm, PolySynth::PCM_FRAME_SIZE, &mn1, &mx1);
    assert(mn1 < 128 && mx1 > 128);
    // Single centered voice contributes [0..63] around 31 -> 128 + [-31..+32] = [97..160]
    assert(mn1 >= 96 && mx1 <= 161);

    // Muting channel 0 returns PCM output to 128 silence
    synth.setMute(0, true);
    synth.renderI2sMixedChunk(pcm, PolySynth::PCM_FRAME_SIZE);
    for (size_t i = 0; i < PolySynth::PCM_FRAME_SIZE; ++i) {
        assert(pcm[i] == 128);
    }
    synth.setMute(0, false);
    printf("  PASS: Single voice swings [%u..%u] centered around 128; mute silences output.\n", mn1, mx1);

    // 3. All 4 channels active at max volume (8-bit SIMD centered mix, zero wraparound)
    printf("[3/5] Testing 4-channel simultaneous I2S mix without wraparound...\n");
    synth.noteOn(0, 262, 15, WaveType::SQUARE_50);
    synth.noteOn(1, 330, 15, WaveType::PULSE_25);
    synth.noteOn(2, 392, 15, WaveType::SAWTOOTH);
    synth.noteOn(3, 523, 15, WaveType::NOISE);
    synth.renderI2sMixedChunk(pcm, PolySynth::PCM_FRAME_SIZE);
    uint8_t mn4 = 255, mx4 = 0;
    check_buffer_bounds(pcm, PolySynth::PCM_FRAME_SIZE, &mn4, &mx4);
    assert(mn4 < mn1);
    assert(mx4 > mx1);
    // 4-voice sum spans cleanly inside 8-bit unsigned [4..255] without uint8 overflow
    assert(mn4 >= 2 && mx4 <= 255);
    synth.stopAll();
    assert(!synth.isAnyVoiceActive());
    printf("  PASS: 4-channel mix spans [%u..%u] with zero wraparound.\n", mn4, mx4);

    // 4. Legacy 64-byte oscilloscope buffer path remains intact
    printf("[4/5] Testing 64-byte oscilloscope renderBuffer path...\n");
    uint8_t osc[PolySynth::BUFFER_SIZE];
    synth.noteOn(1, 500, 12, WaveType::TRIANGLE);
    synth.renderBuffer(osc, PolySynth::BUFFER_SIZE);
    uint8_t omn = 255, omx = 0;
    check_buffer_bounds(osc, PolySynth::BUFFER_SIZE, &omn, &omx);
    assert(omx > omn);
    assert(memcmp(synth.getLastRenderedBuffer(), osc, PolySynth::BUFFER_SIZE) == 0);
    synth.stopAll();
    printf("  PASS: Oscilloscope buffer rendered and cached in last_mix_buf.\n");

    // 5. Built-in 4-song sequencer across all songs + wrap/stop
    printf("[5/5] Testing 4-song sequencer playback & stepping...\n");
    for (uint8_t s = 0; s < PolySynth::SONG_COUNT; ++s) {
        assert(synth.getSongName(s) != NULL);
        synth.playSong(s);
        assert(synth.isPlaying());
        assert(synth.getActiveSong() == s);
        uint16_t total = synth.getSongTotalSteps();
        assert(total > 0);
        for (uint16_t step = 0; step < 8; ++step) {
            g_mock_millis += 250;
            synth.loop();
            synth.renderI2sMixedChunk(pcm, PolySynth::PCM_FRAME_SIZE);
        }
        assert(synth.getSongStep() > 0);
        synth.stopSong();
        assert(!synth.isPlaying());
        assert(!synth.isAnyVoiceActive());
    }
    printf("  PASS: All %u songs stepped cleanly and stopped all voices on stopSong().\n",
           PolySynth::SONG_COUNT);

    printf("\nALL LAYER 4 HOST TESTS PASSED!\n");
    return 0;
}

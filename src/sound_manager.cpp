#include "sound_manager.h"
#include "hw_config.h"
#include "settings_data.h"
#include "file_manager.h"

#if QWATCH_M5STICKS3
#include <M5Unified.h>
#include <math.h>
#endif

#if defined(ESP32) || defined(ARDUINO_ARCH_ESP32)
#include <driver/gpio.h>
#endif

SoundManager soundManager;

// Predefined musical effects sequences (tuned for M5StickS3 ES8311 + 1W speaker)
const SoundNote seq_boot[] = { {523, 75}, {659, 75}, {784, 85}, {1175, 160} };
const SoundNote seq_wake[] = { {587, 55}, {880, 95} };
const SoundNote seq_sleep[] = { {784, 60}, {523, 105} };
const SoundNote seq_notify[] = { {1047, 70}, {0, 35}, {1319, 110} };
const SoundNote seq_warning[] = { {659, 95}, {0, 40}, {523, 95}, {0, 40}, {659, 110} };
const SoundNote seq_alert[] = { {988, 75}, {0, 30}, {1319, 75}, {0, 30}, {988, 120} };
const SoundNote seq_qbranch[] = { {659, 75}, {698, 75}, {740, 75}, {988, 150} };

// UI Navigation Sequences (subtle, crisp intervals instead of harsh piezo beeps)
const SoundNote seq_mod_move[] = { {880, 14} };
const SoundNote seq_mod_sel[] = { {880, 22}, {1319, 42} };
const SoundNote seq_mod_back[] = { {988, 22}, {659, 38} };

const SoundNote seq_tac_move[] = { {587, 12} };
const SoundNote seq_tac_sel[] = { {784, 18}, {1047, 30} };
const SoundNote seq_tac_back[] = { {659, 16}, {494, 24} };

const SoundNote seq_ret_move[] = { {659, 20} };
const SoundNote seq_ret_sel[] = { {784, 28}, {1047, 40} };
const SoundNote seq_ret_back[] = { {784, 28}, {523, 40} };

// Crisp three-step launch chime
const SoundNote seq_app_launch[] = { {659, 35}, {988, 45}, {1319, 95} };

// Iconic & Cute Jukebox Tunes
const SoundNote seq_mario[] = {
    {659, 100}, {0, 40}, {659, 100}, {0, 80}, {659, 100}, {0, 80}, {523, 100}, {0, 40},
    {659, 120}, {0, 80}, {784, 150}, {0, 150}, {392, 150}, {0, 150},
    {523, 120}, {0, 60}, {392, 120}, {0, 60}, {330, 120}, {0, 60},
    {440, 120}, {0, 40}, {494, 120}, {0, 40}, {466, 100}, {440, 120},
    {392, 100}, {659, 120}, {784, 120}, {880, 150}, {698, 100}, {784, 100},
    {659, 120}, {523, 100}, {587, 100}, {494, 180}
};
const uint8_t seq_mario_len = sizeof(seq_mario) / sizeof(seq_mario[0]);

const SoundNote seq_xmas[] = {
    {294, 200}, {392, 200}, {392, 100}, {440, 100}, {392, 100}, {370, 100}, {330, 200}, {330, 200},
    {330, 200}, {440, 200}, {440, 100}, {494, 100}, {440, 100}, {392, 100}, {370, 200}, {294, 200},
    {294, 200}, {494, 200}, {494, 100}, {523, 100}, {494, 100}, {440, 100}, {392, 200}, {330, 200},
    {294, 100}, {294, 100}, {330, 200}, {440, 200}, {370, 200}, {392, 400}
};
const uint8_t seq_xmas_len = sizeof(seq_xmas) / sizeof(seq_xmas[0]);

const SoundNote seq_birthday[] = {
    {262, 180}, {0, 20}, {262, 100}, {294, 250}, {262, 250}, {349, 250}, {330, 450},
    {262, 180}, {0, 20}, {262, 100}, {294, 250}, {262, 250}, {392, 250}, {349, 450},
    {262, 180}, {0, 20}, {262, 100}, {523, 250}, {440, 250}, {349, 250}, {330, 250}, {294, 250},
    {466, 180}, {0, 20}, {466, 100}, {440, 250}, {349, 250}, {392, 250}, {349, 500}
};
const uint8_t seq_birthday_len = sizeof(seq_birthday) / sizeof(seq_birthday[0]);

const SoundNote seq_tetris[] = {
    {659, 250}, {494, 125}, {523, 125}, {587, 250}, {523, 125}, {494, 125},
    {440, 250}, {440, 125}, {523, 125}, {659, 250}, {587, 125}, {523, 125},
    {494, 375}, {523, 125}, {587, 250}, {659, 250},
    {523, 250}, {440, 250}, {440, 350}
};
const uint8_t seq_tetris_len = sizeof(seq_tetris) / sizeof(seq_tetris[0]);

const SoundNote seq_starwars[] = {
    {440, 300}, {440, 300}, {440, 300}, {349, 200}, {523, 100},
    {440, 300}, {349, 200}, {523, 100}, {440, 500},
    {659, 300}, {659, 300}, {659, 300}, {698, 200}, {523, 100},
    {415, 300}, {349, 200}, {523, 100}, {440, 500}
};
const uint8_t seq_starwars_len = sizeof(seq_starwars) / sizeof(seq_starwars[0]);

static const char* const TUNE_NAMES[5] = {
    "SUPER MARIO",
    "MERRY XMAS",
    "HAPPY BIRTHDAY",
    "TETRIS THEME",
    "STAR WARS"
};

#define BUZZER_LEDC_CHANNEL 0
#define BUZZER_LEDC_RES_BITS 8

SoundManager::SoundManager() :
    current_sequence(nullptr),
    sequence_length(0),
    current_note_index(0),
    note_start_time(0),
    active_duty_pct(0),
    drum_kit_idx(0),
    is_playing(false),
    is_tone_active(false),
    ir_rx_muted(false)
{}

void SoundManager::setIrRxMute(bool muted) {
    if (muted) {
        stop();
    }
    ir_rx_muted = muted;
}

void SoundManager::reinitHardware() {
    if (ir_rx_muted) return;
#if QWATCH_M5STICKS3
    if (M5.Speaker.isEnabled()) {
        M5.Speaker.stop();
        int vol = getVolumePct();
        M5.Speaker.setVolume(isMasterSwitchOn() ? static_cast<uint8_t>((vol * 255) / 100) : 0);
    }
#elif defined(ESP32) || defined(ARDUINO_ARCH_ESP32)
    gpio_deep_sleep_hold_dis();
    gpio_hold_dis((gpio_num_t)BUZZER_PIN);
    pinMode(BUZZER_PIN, OUTPUT);
    ledcSetup(BUZZER_LEDC_CHANNEL, 2700, BUZZER_LEDC_RES_BITS);
    ledcAttachPin(BUZZER_PIN, BUZZER_LEDC_CHANNEL);
    ledcWrite(BUZZER_LEDC_CHANNEL, 0);
#endif
    is_playing = false;
    is_tone_active = false;
    active_duty_pct = 0;
}

void SoundManager::begin() {
    reinitHardware();
}

bool SoundManager::isMasterSwitchOn() const {
    return settingsManager.get().sound_master_on;
}

void SoundManager::setMasterSwitch(bool state) {
    settingsManager.get().sound_master_on = state;
    settingsManager.save();
#if QWATCH_M5STICKS3
    if (M5.Speaker.isEnabled()) {
        M5.Speaker.setVolume(state ? static_cast<uint8_t>((getVolumePct() * 255) / 100) : 0);
    }
#endif
    if (!state) {
        stop();
    }
}

int SoundManager::getVolumePct() const {
    return settingsManager.get().volume_pct;
}

void SoundManager::setVolumePct(int pct) {
    if (pct < 0) pct = 0;
    if (pct > 100) pct = 100;
    settingsManager.get().volume_pct = pct;
    settingsManager.save();
#if QWATCH_M5STICKS3
    if (M5.Speaker.isEnabled()) {
        M5.Speaker.setVolume(isMasterSwitchOn() ? static_cast<uint8_t>((pct * 255) / 100) : 0);
    }
#endif
}

bool SoundManager::isButtonSoundsEnabled() const {
    return settingsManager.get().button_sounds_on;
}

void SoundManager::setButtonSoundsEnabled(bool enabled) {
    settingsManager.get().button_sounds_on = enabled;
    settingsManager.save();
}

bool SoundManager::isNotificationsEnabled() const {
    return settingsManager.get().notifications_on;
}

void SoundManager::setNotificationsEnabled(bool enabled) {
    settingsManager.get().notifications_on = enabled;
    settingsManager.save();
}

SoundStyle SoundManager::getStyle() const {
    return (SoundStyle)settingsManager.get().sound_style_idx;
}

void SoundManager::setStyle(SoundStyle style) {
    settingsManager.get().sound_style_idx = (int)style;
    settingsManager.save();
}

void SoundManager::stop() {
#if QWATCH_M5STICKS3
    if (M5.Speaker.isEnabled()) {
        M5.Speaker.stop(0);
        M5.Speaker.stop(2);
        M5.Speaker.stop(3);
        M5.Speaker.stop(4);
        M5.Speaker.stop(5);
        M5.Speaker.stop(6);
        M5.Speaker.stop(7);
    }
#else
    ledcWrite(BUZZER_LEDC_CHANNEL, 0);
#endif
    is_playing = false;
    is_tone_active = false;
    active_duty_pct = 0;
}

static const char* const DRUM_KIT_NAMES[SoundManager::DRUM_KIT_COUNT] = {
    "808", "ACOU", "CHIP", "EDM"
};
static const char* const DRUM_SHORT_NAMES[SoundManager::DRUM_COUNT] = {
    "KD", "SD", "CP", "TM", "CH", "OH", "CR", "SY"
};

#if QWATCH_M5STICKS3
static constexpr uint32_t SPK_PCM_RATE = 16000;
static constexpr size_t SPK_PCM_MAX_SAMPLES = 8000; // 500 ms at 16 kHz
static uint8_t s_spk_pcm_buf[SPK_PCM_MAX_SAMPLES];
static int8_t s_wave_luts[3][256]; // 0: MODERN, 1: TACTICAL, 2: RETRO
static bool s_lut_ready = false;

static constexpr size_t KICK_PCM_SAMPLES  = 1600; // 100 ms @ 16 kHz
static constexpr size_t SNARE_PCM_SAMPLES = 1440; // 90 ms @ 16 kHz
static constexpr size_t CLAP_PCM_SAMPLES  = 1760; // 110 ms @ 16 kHz
static constexpr size_t TOM_PCM_SAMPLES   = 1760; // 110 ms @ 16 kHz
static constexpr size_t CH_PCM_SAMPLES    = 720;  // 45 ms @ 16 kHz
static constexpr size_t OH_PCM_SAMPLES    = 3040; // 190 ms @ 16 kHz
static constexpr size_t CRASH_PCM_SAMPLES = 4800; // 300 ms @ 16 kHz
static constexpr size_t PLUCK_PCM_SAMPLES = 1760; // 110 ms @ 16 kHz

static uint8_t s_kick_pcm[KICK_PCM_SAMPLES];
static uint8_t s_snare_pcm[SNARE_PCM_SAMPLES];
static uint8_t s_clap_pcm[CLAP_PCM_SAMPLES];
static uint8_t s_tom_pcm[TOM_PCM_SAMPLES];
static uint8_t s_ch_pcm[CH_PCM_SAMPLES];
static uint8_t s_oh_pcm[OH_PCM_SAMPLES];
static uint8_t s_crash_pcm[CRASH_PCM_SAMPLES];
static uint8_t s_pluck_pcm[PLUCK_PCM_SAMPLES];
static uint8_t s_drums_built_kit = 0xFF;

static uint8_t clamp_u8_pcm(int v) {
    if (v < 2) return 2;
    if (v > 253) return 253;
    return static_cast<uint8_t>(v);
}

static void ensure_sine_lut() {
    if (s_lut_ready) return;
    for (int i = 0; i < 256; i++) {
        float rad = (2.0f * 3.14159265f * (float)i) / 256.0f;
        // 0: MODERN — warm Rhodes/bell harmonic blend
        float w_mod = 0.72f * sinf(rad) + 0.20f * sinf(2.0f * rad) + 0.08f * sinf(3.0f * rad);
        // 1: TACTICAL — crisp telemetry chime with clean odd harmonic sheen
        float w_tac = 0.76f * sinf(rad) + 0.16f * sinf(3.0f * rad) + 0.08f * sinf(4.0f * rad);
        // 2: RETRO — smooth band-limited 25% pulse-chiptune blend
        float w_ret = 0.62f * sinf(rad) + 0.26f * sinf(2.0f * rad) + 0.14f * sinf(3.0f * rad) + 0.06f * sinf(5.0f * rad);

        auto clamp_lut = [](float w) -> int8_t {
            int v = (int)lroundf(w * 110.0f);
            if (v > 115) v = 115;
            if (v < -115) v = -115;
            return (int8_t)v;
        };
        s_wave_luts[0][i] = clamp_lut(w_mod);
        s_wave_luts[1][i] = clamp_lut(w_tac);
        s_wave_luts[2][i] = clamp_lut(w_ret);
    }
    s_lut_ready = true;
}

static void ensure_drum_samples(uint8_t kit) {
    kit %= SoundManager::DRUM_KIT_COUNT;
    if (s_drums_built_kit == kit) return;

    const float two_pi = 2.0f * 3.14159265f;

    // 1. Kick (0:808 deep, 1:Acoustic punch, 2:Chiptune sweep, 3:EDM club)
    float k_start = (kit == 0) ? 158.0f : ((kit == 1) ? 130.0f : ((kit == 2) ? 195.0f : 175.0f));
    float k_end   = (kit == 0) ? 44.0f  : ((kit == 1) ? 54.0f  : ((kit == 2) ? 58.0f  : 48.0f));
    float k_decay = (kit == 0) ? 24.0f  : ((kit == 1) ? 32.0f  : ((kit == 2) ? 35.0f  : 27.0f));
    float phase = 0.0f;
    for (size_t i = 0; i < KICK_PCM_SAMPLES; i++) {
        float t = (float)i / (float)SPK_PCM_RATE;
        float freq = k_end + (k_start - k_end) * expf(-t * 48.0f);
        phase += (two_pi * freq) / (float)SPK_PCM_RATE;
        float env = expf(-t * k_decay);
        if (i < 24) env *= (float)i / 24.0f;
        float body = 0.85f * sinf(phase) + 0.20f * sinf(phase * 2.0f);
        if (kit == 2) body = (sinf(phase) >= 0.0f) ? 0.82f : -0.82f; // Chiptune pulse kick
        s_kick_pcm[i] = clamp_u8_pcm(128 + (int)lroundf(body * env * 116.0f));
    }

    // 2. Snare (body + LFSR wire noise)
    uint16_t lfsr = 0xACE1u;
    float s_phase = 0.0f;
    float s_freq = (kit == 1) ? 205.0f : ((kit == 3) ? 220.0f : 185.0f);
    for (size_t i = 0; i < SNARE_PCM_SAMPLES; i++) {
        float t = (float)i / (float)SPK_PCM_RATE;
        s_phase += (two_pi * s_freq) / (float)SPK_PCM_RATE;
        lfsr = (lfsr >> 1) ^ (-(lfsr & 1) & 0xB400u);
        float noise = ((float)((int)(lfsr & 0xFF) - 128)) / 128.0f;
        float body = (kit == 2) ? 0.0f : (sinf(s_phase) * expf(-t * 42.0f));
        float snap = noise * expf(-t * ((kit == 2) ? 45.0f : 32.0f));
        float mix = 0.45f * body + 0.68f * snap;
        if (i < 16) mix *= (float)i / 16.0f;
        s_snare_pcm[i] = clamp_u8_pcm(128 + (int)lroundf(mix * 114.0f));
    }

    // 3. Hand Clap (3 rapid micro-burst transients + reverb noise tail)
    uint16_t c_lfsr = 0xD41Fu;
    float c_lp = 0.0f;
    for (size_t i = 0; i < CLAP_PCM_SAMPLES; i++) {
        float t = (float)i / (float)SPK_PCM_RATE;
        c_lfsr = (c_lfsr >> 1) ^ (-(c_lfsr & 1) & 0xB400u);
        float n = ((float)((int)(c_lfsr & 0xFF) - 128)) / 128.0f;
        c_lp = c_lp * 0.45f + n * 0.55f;
        float burst = 0.0f;
        if (t < 0.010f) burst = 1.0f;
        else if (t >= 0.011f && t < 0.021f) burst = 0.90f;
        else if (t >= 0.022f && t < 0.032f) burst = 0.85f;
        else burst = expf(-(t - 0.030f) * 34.0f);
        s_clap_pcm[i] = clamp_u8_pcm(128 + (int)lroundf(c_lp * burst * 114.0f));
    }

    // 4. Rack / Floor Tom (resonant pitch sweep)
    float tom_start = (kit == 0) ? 215.0f : ((kit == 1) ? 180.0f : 260.0f);
    float tom_end   = (kit == 0) ? 92.0f  : ((kit == 1) ? 84.0f  : 110.0f);
    float t_phase = 0.0f;
    for (size_t i = 0; i < TOM_PCM_SAMPLES; i++) {
        float t = (float)i / (float)SPK_PCM_RATE;
        float tf = tom_end + (tom_start - tom_end) * expf(-t * 28.0f);
        t_phase += (two_pi * tf) / (float)SPK_PCM_RATE;
        float env = expf(-t * 20.0f);
        if (i < 20) env *= (float)i / 20.0f;
        float w = 0.85f * sinf(t_phase) + 0.15f * sinf(t_phase * 2.0f);
        s_tom_pcm[i] = clamp_u8_pcm(128 + (int)lroundf(w * env * 112.0f));
    }

    // 5. Metallic Cymbal & Hat Cluster Helper (kit-tuned inharmonic partials + HP noise)
    const float metal_scale = (kit == 1) ? 1.15f : ((kit == 3) ? 1.08f : 1.0f);
    const float chip_metal = (kit == 2) ? 0.0f : 1.0f;
    auto synth_cymbal = [&](uint8_t* dst, size_t n_samples, float decay_rate, float noise_mix, float metal_mix) {
        static const float kMetalFreqs[6] = {205.3f, 304.4f, 369.6f, 522.7f, 800.0f, 1186.0f};
        float mp[6] = {0};
        uint16_t h_lfsr = 0xBEEFu;
        float prev_n = 0.0f;
        for (size_t i = 0; i < n_samples; i++) {
            float t = (float)i / (float)SPK_PCM_RATE;
            h_lfsr = (h_lfsr >> 1) ^ (-(h_lfsr & 1) & 0xB400u);
            float n = ((float)((int)(h_lfsr & 0xFF) - 128)) / 128.0f;
            float hp = (n - prev_n) * 0.55f;
            prev_n = n;

            float msum = 0.0f;
            if (chip_metal > 0.0f) {
                for (int k = 0; k < 6; k++) {
                    mp[k] += (two_pi * kMetalFreqs[k] * metal_scale) / (float)SPK_PCM_RATE;
                    if (mp[k] > two_pi) mp[k] -= two_pi;
                    msum += (mp[k] < 3.14159f) ? 1.0f : -1.0f;
                }
                msum /= 6.0f;
            }

            float env = expf(-t * decay_rate);
            if (i < 16) env *= (float)i / 16.0f;
            float eff_noise = (chip_metal == 0.0f) ? 0.95f : noise_mix;
            float sig = eff_noise * hp + (metal_mix * chip_metal) * msum;
            dst[i] = clamp_u8_pcm(128 + (int)lroundf(sig * env * 108.0f));
        }
    };

    synth_cymbal(s_ch_pcm, CH_PCM_SAMPLES, 82.0f, 0.65f, 0.35f);     // Closed Hi-Hat (45ms)
    synth_cymbal(s_oh_pcm, OH_PCM_SAMPLES, 17.5f, 0.52f, 0.48f);     // Open Hi-Hat (190ms)
    synth_cymbal(s_crash_pcm, CRASH_PCM_SAMPLES, 11.0f, 0.68f, 0.38f); // Crash Cymbal (300ms)

    s_drums_built_kit = kit;
}
#endif

void SoundManager::applyPwmTone(uint16_t freq, uint8_t duty_pct, uint32_t duration_ms) {
#if QWATCH_M5STICKS3
    if (ir_rx_muted || !M5.Speaker.isEnabled()) return;
    if (freq == 0 || duty_pct == 0 || !isMasterSwitchOn() || getVolumePct() == 0) {
        M5.Speaker.stop(0);
        return;
    }
    uint8_t spk_vol = static_cast<uint8_t>((getVolumePct() * 255) / 100);
    M5.Speaker.setVolume(spk_vol);

    if (duration_ms == 0) {
        // Continuous tone mode (e.g. Synth / PolySynth non-I2S fallback)
        M5.Speaker.tone(static_cast<float>(freq), UINT32_MAX, 0, true);
        return;
    }

    ensure_sine_lut();
    int lut_sel = 0;
    SoundStyle st = getStyle();
    if (st == SoundStyle::TACTICAL) lut_sel = 1;
    else if (st == SoundStyle::RETRO) lut_sel = 2;

    size_t count = ((size_t)duration_ms * SPK_PCM_RATE) / 1000;
    if (count < 64) count = 64;
    if (count > SPK_PCM_MAX_SAMPLES) count = SPK_PCM_MAX_SAMPLES;

    // Synthesize warm harmonic PCM with clickless 3ms attack + natural decay envelope
    uint32_t phase = 0;
    uint32_t phase_inc = (uint32_t)(((uint64_t)freq << 32) / SPK_PCM_RATE);
    size_t attack_len = (SPK_PCM_RATE * 3) / 1000;  // 3 ms soft attack
    size_t release_len = (SPK_PCM_RATE * 5) / 1000; // 5 ms soft tail
    if (attack_len > count / 4) attack_len = count / 4;
    if (release_len > count / 3) release_len = count / 3;

    // Gentle duty scaling keeps chimes smooth rather than clipped
    uint32_t duty_scale = (duty_pct >= 50) ? 256 : (uint32_t)(128 + ((uint32_t)duty_pct * 128) / 50);

    for (size_t i = 0; i < count; i++) {
        uint8_t lut_idx = (uint8_t)(phase >> 24);
        int32_t sample = s_wave_luts[lut_sel][lut_idx];

        // Exponential decay down to ~35% sustain across note duration for warm bell character
        uint32_t decay_q8 = 256 - (uint32_t)((i * 155) / count);
        uint32_t env_q8 = decay_q8;
        if (i < attack_len && attack_len > 0) {
            env_q8 = (env_q8 * (uint32_t)i) / (uint32_t)attack_len;
        }
        size_t from_end = count - 1 - i;
        if (from_end < release_len && release_len > 0) {
            env_q8 = (env_q8 * (uint32_t)from_end) / (uint32_t)release_len;
        }

        int32_t out = 128 + ((sample * (int32_t)env_q8 * (int32_t)duty_scale) >> 16);
        if (out < 0) out = 0;
        if (out > 255) out = 255;
        s_spk_pcm_buf[i] = (uint8_t)out;
        phase += phase_inc;
    }

    M5.Speaker.playRaw(s_spk_pcm_buf, count, SPK_PCM_RATE, false, 1, 0, true);
#else
    (void)duration_ms;
    if (freq == 0 || duty_pct == 0) {
        ledcWrite(BUZZER_LEDC_CHANNEL, 0);
        return;
    }
    ledcWriteTone(BUZZER_LEDC_CHANNEL, freq);
    uint32_t duty_val = (uint32_t)duty_pct * 255 / 100;
    ledcWrite(BUZZER_LEDC_CHANNEL, duty_val);
#endif
}

void SoundManager::playSequence(const SoundNote* sequence, uint8_t length) {
    if (ir_rx_muted || !isMasterSwitchOn() || getStyle() == SoundStyle::SILENT || getVolumePct() == 0) return;
    current_sequence = sequence;
    sequence_length = length;
    current_note_index = 0;
    note_start_time = millis();
    is_playing = true;
    startCurrentNote();
}

void SoundManager::playTone(uint16_t freq, uint16_t duration_ms, uint8_t duty_pct) {
    if (ir_rx_muted || !isMasterSwitchOn() || getVolumePct() == 0) return;
    active_duty_pct = duty_pct;
    dynamic_sequence[0] = { freq, duration_ms };
    playSequence(dynamic_sequence, 1);
}

void SoundManager::setToneDuty(uint16_t freq, uint8_t duty_pct) {
    applyPwmTone(freq, duty_pct);
}

void SoundManager::startCurrentNote() {
    if (current_note_index >= sequence_length) {
        stop();
        return;
    }

    uint16_t raw_freq = current_sequence[current_note_index].freq;
    int vol = getVolumePct();

    if (raw_freq > 0 && vol > 0) {
        uint8_t duty = 0;
        if (active_duty_pct > 0) {
            duty = active_duty_pct;
        } else {
            duty = (uint8_t)(vol * 50 / 100);
            if (duty == 0) duty = 1;
        }
        applyPwmTone(raw_freq, duty, current_sequence[current_note_index].duration);
        is_tone_active = true;
    } else {
        applyPwmTone(0, 0, 0);
        is_tone_active = false;
    }
    note_start_time = millis();
}

void SoundManager::loop() {
    if (!is_playing) return;

    uint32_t elapsed = millis() - note_start_time;

    if (elapsed >= current_sequence[current_note_index].duration) {
        current_note_index++;
        if (current_note_index >= sequence_length) {
            stop();
        } else {
            active_duty_pct = 0; // Reset explicit duty for subsequent notes in sequence
            startCurrentNote();
        }
    }
}

void SoundManager::playBoot() { playSequence(seq_boot, sizeof(seq_boot) / sizeof(seq_boot[0])); }
void SoundManager::playWake() { playSequence(seq_wake, sizeof(seq_wake) / sizeof(seq_wake[0])); }
void SoundManager::playSleep() { playSequence(seq_sleep, sizeof(seq_sleep) / sizeof(seq_sleep[0])); }
void SoundManager::playNotification() { if (isNotificationsEnabled()) playSequence(seq_notify, sizeof(seq_notify) / sizeof(seq_notify[0])); }
void SoundManager::playWarning() { playSequence(seq_warning, sizeof(seq_warning) / sizeof(seq_warning[0])); }
void SoundManager::playAlert() { playSequence(seq_alert, sizeof(seq_alert) / sizeof(seq_alert[0])); }
void SoundManager::playQBranch() { playSequence(seq_qbranch, sizeof(seq_qbranch) / sizeof(seq_qbranch[0])); }

void SoundManager::playMario() { playSequence(seq_mario, seq_mario_len); }
void SoundManager::playChristmas() { playSequence(seq_xmas, seq_xmas_len); }
void SoundManager::playBirthday() { playSequence(seq_birthday, seq_birthday_len); }
void SoundManager::playTetris() { playSequence(seq_tetris, seq_tetris_len); }
void SoundManager::playStarWars() { playSequence(seq_starwars, seq_starwars_len); }

void SoundManager::playTuneByIdx(uint8_t idx) {
    switch (idx) {
        case 0: playMario(); break;
        case 1: playChristmas(); break;
        case 2: playBirthday(); break;
        case 3: playTetris(); break;
        case 4: playStarWars(); break;
    }
}

const char* SoundManager::getTuneName(uint8_t idx) const {
    if (idx < TUNE_COUNT) return TUNE_NAMES[idx];
    return "UNKNOWN";
}

void SoundManager::setDrumKit(uint8_t kit_idx) {
    drum_kit_idx = kit_idx % DRUM_KIT_COUNT;
#if QWATCH_M5STICKS3
    s_drums_built_kit = 0xFF;
#endif
}

const char* SoundManager::getDrumKitName(uint8_t kit_idx) const {
    return DRUM_KIT_NAMES[kit_idx % DRUM_KIT_COUNT];
}

const char* SoundManager::getDrumShortName(uint8_t drum_id) const {
    return DRUM_SHORT_NAMES[drum_id % DRUM_COUNT];
}

void SoundManager::playDrum(uint8_t drum_id, uint8_t step_variant) {
    if (ir_rx_muted || !isMasterSwitchOn() || getVolumePct() == 0) return;
    drum_id %= DRUM_COUNT;
#if QWATCH_M5STICKS3
    if (!M5.Speaker.isEnabled()) return;
    ensure_drum_samples(drum_kit_idx);
    M5.Speaker.setVolume(static_cast<uint8_t>((getVolumePct() * 255) / 100));

    switch (drum_id) {
        case DRUM_KICK:
            M5.Speaker.playRaw(s_kick_pcm, KICK_PCM_SAMPLES, SPK_PCM_RATE, false, 1, 2, true);
            break;
        case DRUM_SNARE:
            M5.Speaker.playRaw(s_snare_pcm, SNARE_PCM_SAMPLES, SPK_PCM_RATE, false, 1, 3, true);
            break;
        case DRUM_CLAP:
            M5.Speaker.playRaw(s_clap_pcm, CLAP_PCM_SAMPLES, SPK_PCM_RATE, false, 1, 4, true);
            break;
        case DRUM_TOM: {
            // Subtle step pitch shift for rack/mid/floor tom fills
            static const uint32_t TOM_RATES[4] = { 18500, 16000, 14000, 12200 };
            M5.Speaker.playRaw(s_tom_pcm, TOM_PCM_SAMPLES, TOM_RATES[step_variant % 4], false, 1, 5, true);
            break;
        }
        case DRUM_CH:
            M5.Speaker.playRaw(s_ch_pcm, CH_PCM_SAMPLES, SPK_PCM_RATE, false, 1, 6, true);
            break;
        case DRUM_OH:
            // Plays on ch 6 so Open Hi-Hat naturally chokes Closed Hi-Hat
            M5.Speaker.playRaw(s_oh_pcm, OH_PCM_SAMPLES, SPK_PCM_RATE, false, 1, 6, true);
            break;
        case DRUM_CRASH:
            M5.Speaker.playRaw(s_crash_pcm, CRASH_PCM_SAMPLES, SPK_PCM_RATE, false, 1, 7, true);
            break;
        case DRUM_PERC:
        default: {
            ensure_sine_lut();
            if (drum_kit_idx == 0) {
                // Iconic 808 Metallic Cowbell (540 Hz + 800 Hz)
                uint32_t p1 = 0, p2 = 0;
                uint32_t i1 = (uint32_t)(((uint64_t)540 << 32) / SPK_PCM_RATE);
                uint32_t i2 = (uint32_t)(((uint64_t)800 << 32) / SPK_PCM_RATE);
                for (size_t i = 0; i < PLUCK_PCM_SAMPLES; i++) {
                    float t = (float)i / (float)SPK_PCM_RATE;
                    float env = expf(-t * 28.0f);
                    if (i < 16) env *= (float)i / 16.0f;
                    int32_t m = ((int32_t)s_wave_luts[2][(uint8_t)(p1 >> 24)] +
                                 (int32_t)s_wave_luts[2][(uint8_t)(p2 >> 24)]) >> 1;
                    s_pluck_pcm[i] = clamp_u8_pcm(128 + (int)lroundf((float)m * env * 0.90f));
                    p1 += i1;
                    p2 += i2;
                }
            } else {
                static const uint16_t SYNTH_PENTATONIC[8] = { 523, 587, 659, 784, 880, 1046, 1174, 1318 };
                uint16_t freq = SYNTH_PENTATONIC[step_variant % 8];
                uint32_t phase = 0;
                uint32_t phase_inc = (uint32_t)(((uint64_t)freq << 32) / SPK_PCM_RATE);
                int lut = (drum_kit_idx == 2) ? 2 : 0;
                for (size_t i = 0; i < PLUCK_PCM_SAMPLES; i++) {
                    int32_t s = s_wave_luts[lut][(uint8_t)(phase >> 24)];
                    float t = (float)i / (float)SPK_PCM_RATE;
                    float env = expf(-t * 22.0f);
                    if (i < 24) env *= (float)i / 24.0f;
                    s_pluck_pcm[i] = clamp_u8_pcm(128 + (int)lroundf((float)s * env * 0.90f));
                    phase += phase_inc;
                }
            }
            M5.Speaker.playRaw(s_pluck_pcm, PLUCK_PCM_SAMPLES, SPK_PCM_RATE, false, 1, 0, true);
            break;
        }
    }
#else
    switch (drum_id) {
        case DRUM_KICK: { static const SoundNote s[] = {{160, 15}, {110, 15}, {60, 20}}; playSequence(s, 3); break; }
        case DRUM_SNARE: { static const SoundNote s[] = {{1800, 12}, {900, 12}, {450, 15}}; playSequence(s, 3); break; }
        case DRUM_CLAP: { static const SoundNote s[] = {{1400, 10}, {0, 8}, {1600, 14}}; playSequence(s, 3); break; }
        case DRUM_TOM: { static const SoundNote s[] = {{220, 18}, {140, 22}}; playSequence(s, 2); break; }
        case DRUM_CH: { static const SoundNote s[] = {{6200, 8}}; playSequence(s, 1); break; }
        case DRUM_OH: { static const SoundNote s[] = {{5200, 32}}; playSequence(s, 1); break; }
        case DRUM_CRASH: { static const SoundNote s[] = {{4200, 45}, {3600, 40}}; playSequence(s, 2); break; }
        default: {
            static const uint16_t SYNTH_PENTATONIC[8] = { 523, 587, 659, 784, 880, 1046, 1174, 1318 };
            playTone(SYNTH_PENTATONIC[step_variant % 8], 60);
            break;
        }
    }
#endif
}

void SoundManager::playKick() { playDrum(DRUM_KICK); }
void SoundManager::playSnare() { playDrum(DRUM_SNARE); }
void SoundManager::playHiHat() { playDrum(DRUM_CH); }
void SoundManager::playSynthNote(uint8_t note_idx) { playDrum(DRUM_PERC, note_idx); }

void SoundManager::playNavMove() {
    if (!isButtonSoundsEnabled()) return;
    SoundStyle st = getStyle();
    if (st == SoundStyle::MODERN) playSequence(seq_mod_move, sizeof(seq_mod_move) / sizeof(seq_mod_move[0]));
    else if (st == SoundStyle::TACTICAL) playSequence(seq_tac_move, sizeof(seq_tac_move) / sizeof(seq_tac_move[0]));
    else if (st == SoundStyle::RETRO) playSequence(seq_ret_move, sizeof(seq_ret_move) / sizeof(seq_ret_move[0]));
}

void SoundManager::playNavSelect() {
    if (!isButtonSoundsEnabled()) return;
    SoundStyle st = getStyle();
    if (st == SoundStyle::MODERN) playSequence(seq_mod_sel, sizeof(seq_mod_sel) / sizeof(seq_mod_sel[0]));
    else if (st == SoundStyle::TACTICAL) playSequence(seq_tac_sel, sizeof(seq_tac_sel) / sizeof(seq_tac_sel[0]));
    else if (st == SoundStyle::RETRO) playSequence(seq_ret_sel, sizeof(seq_ret_sel) / sizeof(seq_ret_sel[0]));
}

void SoundManager::playNavBack() {
    if (!isButtonSoundsEnabled()) return;
    SoundStyle st = getStyle();
    if (st == SoundStyle::MODERN) playSequence(seq_mod_back, sizeof(seq_mod_back) / sizeof(seq_mod_back[0]));
    else if (st == SoundStyle::TACTICAL) playSequence(seq_tac_back, sizeof(seq_tac_back) / sizeof(seq_tac_back[0]));
    else if (st == SoundStyle::RETRO) playSequence(seq_ret_back, sizeof(seq_ret_back) / sizeof(seq_ret_back[0]));
}

void SoundManager::playAppLaunch() {
    if (!isButtonSoundsEnabled()) return;
    playSequence(seq_app_launch, sizeof(seq_app_launch) / sizeof(seq_app_launch[0]));
}

void SoundManager::playMorse(const String& text) {
    uint8_t idx = 0;
    uint16_t dot = 70;
    uint16_t dash = 210;
    uint16_t element_gap = 70;
    uint16_t letter_gap = 210;

    String upper = text;
    upper.toUpperCase();

    for (size_t i = 0; i < upper.length() && idx < 60; i++) {
        char c = upper.charAt(i);
        if (c == ' ') {
            dynamic_sequence[idx++] = { 0, (uint16_t)(letter_gap * 2) };
            continue;
        }

        const char* code = "";
        switch (c) {
            case 'A': code = ".-"; break;
            case 'B': code = "-..."; break;
            case 'C': code = "-.-."; break;
            case 'D': code = "-.."; break;
            case 'E': code = "."; break;
            case 'F': code = "..-."; break;
            case 'G': code = "--."; break;
            case 'H': code = "...."; break;
            case 'I': code = ".."; break;
            case 'J': code = ".---"; break;
            case 'K': code = "-.-"; break;
            case 'L': code = ".-.."; break;
            case 'M': code = "--"; break;
            case 'N': code = "-."; break;
            case 'O': code = "---"; break;
            case 'P': code = ".--."; break;
            case 'Q': code = "--.-"; break;
            case 'R': code = ".-."; break;
            case 'S': code = "..."; break;
            case 'T': code = "-"; break;
            case 'U': code = "..-"; break;
            case 'V': code = "...-"; break;
            case 'W': code = ".--"; break;
            case 'X': code = "-..-"; break;
            case 'Y': code = "-.--"; break;
            case 'Z': code = "--.."; break;
            case '1': code = ".----"; break;
            case '2': code = "..---"; break;
            case '3': code = "...--"; break;
            case '4': code = "....-"; break;
            case '5': code = "....."; break;
            case '6': code = "-...."; break;
            case '7': code = "--..."; break;
            case '8': code = "---.."; break;
            case '9': code = "----."; break;
            case '0': code = "-----"; break;
            default: continue;
        }

        for (size_t j = 0; code[j] != '\0' && idx < 60; j++) {
            uint16_t dur = (code[j] == '.') ? dot : dash;
            dynamic_sequence[idx++] = { 988, dur };
            dynamic_sequence[idx++] = { 0, element_gap };
        }
        dynamic_sequence[idx++] = { 0, letter_gap };
    }

    if (idx > 0) {
        playSequence(dynamic_sequence, idx);
    }
}

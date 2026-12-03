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
    }
#else
    ledcWrite(BUZZER_LEDC_CHANNEL, 0);
#endif
    is_playing = false;
    is_tone_active = false;
    active_duty_pct = 0;
}

#if QWATCH_M5STICKS3
static constexpr uint32_t SPK_PCM_RATE = 16000;
static constexpr size_t SPK_PCM_MAX_SAMPLES = 8000; // 500 ms at 16 kHz
static uint8_t s_spk_pcm_buf[SPK_PCM_MAX_SAMPLES];
static int8_t s_sine_lut[256];
static bool s_lut_ready = false;

static void ensure_sine_lut() {
    if (s_lut_ready) return;
    for (int i = 0; i < 256; i++) {
        float rad = (2.0f * 3.14159265f * (float)i) / 256.0f;
        float wave = 0.72f * sinf(rad) + 0.20f * sinf(2.0f * rad) + 0.08f * sinf(3.0f * rad);
        int v = (int)lroundf(wave * 110.0f);
        if (v > 115) v = 115;
        if (v < -115) v = -115;
        s_sine_lut[i] = (int8_t)v;
    }
    s_lut_ready = true;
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
        int32_t sample = s_sine_lut[lut_idx];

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

void SoundManager::playKick() {
    if (!isMasterSwitchOn() || getVolumePct() == 0) return;
    static const SoundNote seq_kick[] = { {160, 15}, {110, 15}, {60, 20} };
    playSequence(seq_kick, 3);
}

void SoundManager::playSnare() {
    if (!isMasterSwitchOn() || getVolumePct() == 0) return;
    static const SoundNote seq_snare[] = { {1800, 12}, {900, 12}, {450, 15} };
    playSequence(seq_snare, 3);
}

void SoundManager::playHiHat() {
    if (!isMasterSwitchOn() || getVolumePct() == 0) return;
    static const SoundNote seq_hat[] = { {6200, 8} };
    playSequence(seq_hat, 1);
}

void SoundManager::playSynthNote(uint8_t note_idx) {
    if (!isMasterSwitchOn() || getVolumePct() == 0) return;
    static const uint16_t SYNTH_PENTATONIC[8] = { 523, 587, 659, 784, 880, 1046, 1174, 1318 };
    playTone(SYNTH_PENTATONIC[note_idx % 8], 60);
}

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

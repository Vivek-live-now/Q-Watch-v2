#include "sound_manager.h"
#include "settings_manager.h"
#include <M5Unified.h>
#include <algorithm>

SoundManager soundManager;

static const SoundNote seq_boot[]     = {{1800, 70}, {2200, 70}, {2700, 140}};
static const SoundNote seq_qbranch[]  = {{2200, 70}, {2700, 90}, {2400, 70}, {3100, 150}};
static const SoundNote seq_alert[]    = {{2900, 80}, {0, 40}, {2900, 80}, {0, 40}, {3100, 140}};
static const SoundNote seq_happy[]    = {{1200, 50}, {1600, 60}, {2100, 80}};
static const SoundNote seq_love[]     = {{1047, 70}, {1319, 70}, {1568, 80}, {2093, 120}};
static const SoundNote seq_dizzy[]    = {{900, 60}, {650, 60}, {1000, 60}, {500, 90}};
static const SoundNote seq_gundam[]   = {{1500, 40}, {0, 20}, {2400, 90}};

static const SoundNote seq_mario[] = {
    {659, 100}, {0, 40}, {659, 100}, {0, 80}, {659, 100}, {0, 80}, {523, 100}, {0, 40},
    {659, 120}, {0, 80}, {784, 150}, {0, 150}, {392, 150}, {0, 150},
    {523, 120}, {0, 60}, {392, 120}, {0, 60}, {330, 120}, {0, 60},
    {440, 120}, {0, 40}, {494, 120}, {0, 40}, {466, 100}, {440, 120},
    {392, 100}, {659, 120}, {784, 120}, {880, 150}, {698, 100}, {784, 100},
    {659, 120}, {523, 100}, {587, 100}, {494, 180}
};

static const SoundNote seq_xmas[] = {
    {294, 200}, {392, 200}, {392, 100}, {440, 100}, {392, 100}, {370, 100}, {330, 200}, {330, 200},
    {330, 200}, {440, 200}, {440, 100}, {494, 100}, {440, 100}, {392, 100}, {370, 200}, {294, 200},
    {294, 200}, {494, 200}, {494, 100}, {523, 100}, {494, 100}, {440, 100}, {392, 200}, {330, 200},
    {294, 100}, {294, 100}, {330, 200}, {440, 200}, {370, 200}, {392, 400}
};

static const SoundNote seq_birthday[] = {
    {262, 180}, {0, 20}, {262, 100}, {294, 250}, {262, 250}, {349, 250}, {330, 450},
    {262, 180}, {0, 20}, {262, 100}, {294, 250}, {262, 250}, {392, 250}, {349, 450},
    {262, 180}, {0, 20}, {262, 100}, {523, 250}, {440, 250}, {349, 250}, {330, 250}, {294, 250},
    {466, 180}, {0, 20}, {466, 100}, {440, 250}, {349, 250}, {392, 250}, {349, 500}
};

static const SoundNote seq_tetris[] = {
    {659, 250}, {494, 125}, {523, 125}, {587, 250}, {523, 125}, {494, 125},
    {440, 250}, {440, 125}, {523, 125}, {659, 250}, {587, 125}, {523, 125},
    {494, 375}, {523, 125}, {587, 250}, {659, 250},
    {523, 250}, {440, 250}, {440, 350}
};

static const SoundNote seq_starwars[] = {
    {440, 300}, {440, 300}, {440, 300}, {349, 200}, {523, 100},
    {440, 300}, {349, 200}, {523, 100}, {440, 500},
    {659, 300}, {659, 300}, {659, 300}, {698, 200}, {523, 100},
    {415, 300}, {349, 200}, {523, 100}, {440, 500}
};

static const char* const TUNE_NAMES[] = {
    "SUPER MARIO",
    "MERRY XMAS",
    "HAPPY BIRTHDAY",
    "TETRIS THEME",
    "STAR WARS"
};

void SoundManager::begin() {
    mic_active = false;
    playing = false;
    applyVolume();
}

void SoundManager::suspendForMic() {
    stop();
    if (!mic_active) {
        M5.Speaker.end();
        M5.Mic.begin();
        mic_active = true;
    }
}

void SoundManager::resumeFromMic() {
    if (mic_active) {
        while (M5.Mic.isRecording()) {
            delay(1);
        }
        M5.Mic.end();
        M5.Speaker.begin();
        mic_active = false;
        applyVolume();
    }
}

void SoundManager::applyVolume() {
    if (mic_active) return;
    uint8_t vol = isEnabled() ? static_cast<uint8_t>((getVolumePct() * 255) / 100) : 0;
    M5.Speaker.setVolume(vol);
}

void SoundManager::setEnabled(bool en) {
    settingsManager.get().sound_enabled = en;
    settingsManager.save();
    if (!en) stop();
    applyVolume();
}

bool SoundManager::isEnabled() const {
    return settingsManager.get().sound_enabled;
}

void SoundManager::setVolumePct(uint8_t pct) {
    settingsManager.get().volume_pct = std::min<uint8_t>(100, pct);
    settingsManager.save();
    applyVolume();
}

uint8_t SoundManager::getVolumePct() const {
    return settingsManager.get().volume_pct;
}

void SoundManager::stop() {
    playing = false;
    current_seq = nullptr;
    if (!mic_active) {
        M5.Speaker.stop();
    }
}

void SoundManager::playTone(uint16_t freq, uint16_t duration_ms) {
    single_note[0] = {freq, duration_ms};
    playSequence(single_note, 1);
}

void SoundManager::playSequence(const SoundNote* seq, uint8_t len) {
    if (mic_active || !isEnabled() || getVolumePct() == 0 || !seq || len == 0) return;
    current_seq = seq;
    seq_len = len;
    note_idx = 0;
    playing = true;
    startCurrentNote();
}

void SoundManager::startCurrentNote() {
    if (!playing || !current_seq || note_idx >= seq_len) {
        playing = false;
        return;
    }
    const SoundNote& n = current_seq[note_idx];
    note_start_ms = millis();
    if (n.freq > 0) {
        M5.Speaker.tone(static_cast<float>(n.freq), n.duration);
    }
}

void SoundManager::update() {
    if (!playing || mic_active || !current_seq) return;
    const SoundNote& n = current_seq[note_idx];
    if (millis() - note_start_ms >= n.duration) {
        note_idx++;
        if (note_idx >= seq_len) {
            playing = false;
            current_seq = nullptr;
        } else {
            startCurrentNote();
        }
    }
}

void SoundManager::playBoot()       { playSequence(seq_boot, sizeof(seq_boot) / sizeof(SoundNote)); }
void SoundManager::playQBranch()    { playSequence(seq_qbranch, sizeof(seq_qbranch) / sizeof(SoundNote)); }
void SoundManager::playAlert()      { playSequence(seq_alert, sizeof(seq_alert) / sizeof(SoundNote)); }
void SoundManager::playHappyChirp() { playSequence(seq_happy, sizeof(seq_happy) / sizeof(SoundNote)); }
void SoundManager::playLoveChime()  { playSequence(seq_love, sizeof(seq_love) / sizeof(SoundNote)); }
void SoundManager::playDizzySfx()   { playSequence(seq_dizzy, sizeof(seq_dizzy) / sizeof(SoundNote)); }
void SoundManager::playGundamBeep() { playSequence(seq_gundam, sizeof(seq_gundam) / sizeof(SoundNote)); }

void SoundManager::playNavMove()    { playTone(2100, 14); }
void SoundManager::playNavSelect()  { playTone(2600, 24); }
void SoundManager::playNavBack()    { playTone(1500, 26); }

void SoundManager::playTuneByIdx(uint8_t idx) {
    active_tune_idx = idx % TUNE_COUNT;
    switch (active_tune_idx) {
        case 0: playSequence(seq_mario, sizeof(seq_mario) / sizeof(SoundNote)); break;
        case 1: playSequence(seq_xmas, sizeof(seq_xmas) / sizeof(SoundNote)); break;
        case 2: playSequence(seq_birthday, sizeof(seq_birthday) / sizeof(SoundNote)); break;
        case 3: playSequence(seq_tetris, sizeof(seq_tetris) / sizeof(SoundNote)); break;
        case 4: playSequence(seq_starwars, sizeof(seq_starwars) / sizeof(SoundNote)); break;
    }
}

const char* SoundManager::getTuneName(uint8_t idx) const {
    return TUNE_NAMES[idx % TUNE_COUNT];
}

#pragma once

#include <stdint.h>

struct SoundNote {
    uint16_t freq;
    uint16_t duration;
};

class SoundManager {
public:
    static constexpr uint8_t TUNE_COUNT = 5;

    void begin();
    void update();
    void stop();

    // Exclusive I2S bus coordination with M5.Mic
    void suspendForMic();
    void resumeFromMic();
    bool isSuspendedForMic() const { return mic_active; }

    // Volume & master switch
    void applyVolume();
    void setEnabled(bool en);
    bool isEnabled() const;
    void setVolumePct(uint8_t pct);
    uint8_t getVolumePct() const;

    // Non-blocking playback
    void playTone(uint16_t freq, uint16_t duration_ms);
    void playSequence(const SoundNote* seq, uint8_t len);

    // System SFX
    void playBoot();
    void playNavMove();
    void playNavSelect();
    void playNavBack();
    void playAlert();
    void playQBranch();
    void playHappyChirp();
    void playLoveChime();
    void playDizzySfx();
    void playGundamBeep();

    // Jukebox
    void playTuneByIdx(uint8_t idx);
    const char* getTuneName(uint8_t idx) const;
    bool isPlaying() const { return playing; }
    uint8_t getCurrentTuneIdx() const { return active_tune_idx; }

private:
    void startCurrentNote();

    SoundNote single_note[1] = {{0, 0}};
    const SoundNote* current_seq = nullptr;
    uint8_t seq_len = 0;
    uint8_t note_idx = 0;
    uint32_t note_start_ms = 0;
    bool playing = false;
    bool mic_active = false;
    uint8_t active_tune_idx = 0;
};

extern SoundManager soundManager;

#ifndef SOUND_MANAGER_H
#define SOUND_MANAGER_H

#include <Arduino.h>

struct SoundNote {
    uint16_t freq;
    uint16_t duration;
};

enum class SoundStyle {
    SILENT = 0,
    MODERN = 1,
    TACTICAL = 2,
    RETRO = 3
};

class SoundManager {
public:
    SoundManager();
    void begin();
    void loop();
    void reinitHardware();

    // Direct Tone Control & SW Volume / Duty Control
    void playTone(uint16_t freq, uint16_t duration_ms, uint8_t duty_pct = 0);
    void setToneDuty(uint16_t freq, uint8_t duty_pct);
    void stop();

    // Sound Effects
    void playBoot();
    void playWake();
    void playSleep();
    void playNotification();
    void playWarning();
    void playAlert();
    void playQBranch();

    // UI Navigation Feedback
    void playNavMove();
    void playNavSelect();
    void playNavBack();
    void playAppLaunch();

    // Dynamic Melody Sequence Playback
    void playSequence(const SoundNote* sequence, uint8_t length);

    // Iconic & Cute Tunes (Jukebox)
    void playMario();
    void playChristmas();
    void playBirthday();
    void playTetris();
    void playStarWars();
    void playTuneByIdx(uint8_t idx);
    const char* getTuneName(uint8_t idx) const;
    static const uint8_t TUNE_COUNT = 5;

    // Drum Machine Synthesizer (Beat Maker — 8 Instruments x 4 Kits)
    enum DrumId : uint8_t {
        DRUM_KICK = 0,
        DRUM_SNARE = 1,
        DRUM_CLAP = 2,
        DRUM_TOM = 3,
        DRUM_CH = 4,
        DRUM_OH = 5,
        DRUM_CRASH = 6,
        DRUM_PERC = 7,
        DRUM_COUNT = 8
    };
    static const uint8_t DRUM_KIT_COUNT = 4;

    void setDrumKit(uint8_t kit_idx);
    uint8_t getDrumKit() const { return drum_kit_idx; }
    const char* getDrumKitName(uint8_t kit_idx) const;
    const char* getDrumShortName(uint8_t drum_id) const;
    void playDrum(uint8_t drum_id, uint8_t step_variant = 0);
    void playKick();
    void playSnare();
    void playHiHat();
    void playSynthNote(uint8_t note_idx);

    // Morse Code Playback
    void playMorse(const String& text);

    // Settings Sync & Controls
    void setMasterSwitch(bool state);
    bool isMasterSwitchOn() const;

    void setVolumePct(int pct);
    int getVolumePct() const;

    void setButtonSoundsEnabled(bool enabled);
    bool isButtonSoundsEnabled() const;

    void setNotificationsEnabled(bool enabled);
    bool isNotificationsEnabled() const;

    void setStyle(SoundStyle style);
    SoundStyle getStyle() const;

    bool isPlaying() const { return is_playing; }
    void setIrRxMute(bool muted);
    bool isIrRxMuted() const { return ir_rx_muted; }

private:
    void startCurrentNote();
    void applyPwmTone(uint16_t freq, uint8_t duty_pct, uint32_t duration_ms = 0);

    SoundNote dynamic_sequence[64];
    const SoundNote* current_sequence;
    uint8_t sequence_length;
    uint8_t current_note_index;
    uint32_t note_start_time;
    uint8_t active_duty_pct;
    uint8_t drum_kit_idx;
    bool is_playing;
    bool is_tone_active;
    bool ir_rx_muted;
};

extern SoundManager soundManager;

#endif

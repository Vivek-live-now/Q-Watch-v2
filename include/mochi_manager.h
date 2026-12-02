#pragma once

#include <M5GFX.h>
#include <stdint.h>

enum class MochiEmote : uint8_t {
    MOCHI_HAPPY = 0,
    MOCHI_LOVE,
    MOCHI_LAUGH,
    MOCHI_EXCITED,
    MOCHI_RELAXED,
    MOCHI_PROUD,
    MOCHI_ANGRY,
    MOCHI_CONFUSED,
    MOCHI_EMBARRASSED,
    MOCHI_SLEEPING,
    MOCHI_DIZZY,
    MOCHI_DRIVING,
    MOCHI_MUSIC,
    MOCHI_GUNDAM,
    MOCHI_COUNT
};

enum class MochiHelmet : uint8_t {
    HELMET_CLASSIC = 0,
    HELMET_GUNDAM,
    HELMET_CYBER,
    HELMET_NEKO,
    HELMET_TACTICAL,
    HELMET_COUNT
};

class MochiManager {
public:
    void begin();
    void update(float dt);
    void render(M5Canvas& canvas, uint16_t accent);

    void pet();
    void nextEmote();
    void nextHelmet();
    void toggleHud() { show_hud = !show_hud; }
    bool isHudShown() const { return show_hud; }

    MochiEmote getEmote() const { return emote; }
    MochiHelmet getHelmet() const { return helmet; }
    const char* getEmoteName() const;
    const char* getHelmetName() const;
    uint8_t getHappiness() const { return happiness; }
    uint8_t getLevel() const { return level; }

private:
    void drawHelmet(M5Canvas& c, int cx, int cy, uint16_t accent);
    void drawEyes(M5Canvas& c, int cx, int cy, uint16_t accent);
    void drawMouthAndFx(M5Canvas& c, int cx, int cy, uint16_t accent);
    void savePrefs();

    MochiEmote emote = MochiEmote::MOCHI_HAPPY;
    MochiEmote base_emote = MochiEmote::MOCHI_HAPPY;
    MochiHelmet helmet = MochiHelmet::HELMET_GUNDAM;
    bool show_hud = false;

    uint8_t happiness = 88;
    uint8_t level = 1;
    uint16_t xp = 0;

    float pupil_dx = 0.0f;
    float pupil_dy = 0.0f;
    float anim_phase = 0.0f;
    float blink_timer = 0.0f;
    bool blinking = false;
    float override_timer = 0.0f;
    float dizzy_timer = 0.0f;
    float pet_timer = 0.0f;
    float idle_timer = 0.0f;
};

extern MochiManager mochiManager;

#include "mochi_pet.h"
#if defined(ARDUINO) && QWATCH_M5STICKS3
#include "ui_theme.h"
#include "settings_data.h"
#endif

MochiPet mochiPet;

static const char* EMOTE_NAMES[] = {
    "HAPPY", "LOVE", "LAUGH", "EXCITED", "RELAXED", "CONTENT",
    "PROUD", "ANGRY", "FRUSTRATED", "CONFUSED", "EMBARRASSED",
    "SLEEPY", "SLEEPING", "DIZZY", "DRIVING", "MUSIC", "GUNDAM"
};

static const char* HELMET_NAMES[] = {
    "CLASSIC", "GUNDAM", "CYBER", "NEKO", "TACTICAL"
};

static const int MAX_MOCHI_STATIC_ANIMS = 96;
static char s_mochi_static_anims[MAX_MOCHI_STATIC_ANIMS][24];
static int s_mochi_static_count = 0;

static inline float clampf(float val, float min_val, float max_val) {
    if (val < min_val) return min_val;
    if (val > max_val) return max_val;
    return val;
}

MochiPet::MochiPet()
    : current_emote(MochiEmote::HAPPY),
      base_emote(MochiEmote::HAPPY),
      current_helmet(MochiHelmet::CLASSIC),
      submode(MochiSubmode::INTERACTIVE),
      last_sound(MochiSound::NONE),
      happiness(85),
      hunger(80),
      friendship_level(1),
      friendship_xp(0),
      is_sleeping(false),
      is_muted(false),
      pupil_dx(0.0f),
      pupil_dy(0.0f),
      target_pupil_dx(0.0f),
      target_pupil_dy(0.0f),
      head_lean(0.0f),
      is_dizzy(false),
      dizzy_timer(0.0f),
      idle_timer(0.0f),
      hunger_timer(0.0f),
      anim_timer(0.0f),
      blink_timer(0.0f),
      is_blinking(false),
      blink_phase(0.0f),
      breath_phase(0.0f),
      heart_pulse(1.0f),
      star_orbit_angle(0.0f),
      note_float_y(0.0f),
      zzz_offset(0.0f),
      feeding_active(false),
      snack_x(120.0f),
      snack_y(38.0f),
      chew_counter(0),
      feeding_timer(0.0f),
      petting_active(false),
      petting_timer(0.0f),
      mini_play_active(false),
      mini_play_timer(0.0f),
      hud_dock_sel(0),
      emote_override_timer(0.0f),
      picker_selection(0),
      picker_offset(0),
      is_playing_anim(false),
      auto_play_timer(0.0f)
{
    wind_line_x[0] = 128.0f;
    wind_line_x[1] = 96.0f;
    wind_line_x[2] = 64.0f;
    wind_line_x[3] = 32.0f;
}

void MochiPet::begin() {
    loadMochiAnims();
    updateMoodLed();
    triggerSound(MochiSound::HAPPY_CHIRP);
    playAnim("happy", false);
}

bool MochiPet::playAnim(const char* name, bool loop) {
    if (!name || strlen(name) == 0) return false;
    char path[64];
    snprintf(path, sizeof(path), "/mochi/%s.anim", name);
    if (playAnimFile(path, loop)) return true;
    snprintf(path, sizeof(path), "/mochi/%s", name);
    if (playAnimFile(path, loop)) return true;
    snprintf(path, sizeof(path), "/anim/%s.anim", name);
    if (playAnimFile(path, loop)) return true;
    snprintf(path, sizeof(path), "/anim/%s", name);
    return playAnimFile(path, loop);
}

bool MochiPet::playAnimFile(const char* filepath, bool loop) {
#ifdef ARDUINO
    if (animEngine.open(filepath)) {
        animEngine.setLoop(loop);
        animEngine.play();
        is_playing_anim = true;
        return true;
    }
#else
    (void)filepath; (void)loop;
    is_playing_anim = true;
    return true;
#endif
    return false;
}

void MochiPet::stopAnim() {
#ifdef ARDUINO
    if (is_playing_anim) {
        animEngine.stop();
        animEngine.close();
    }
#endif
    is_playing_anim = false;
}

const char* MochiPet::getEmoteName(MochiEmote emote) const {
    uint8_t idx = static_cast<uint8_t>(emote);
    if (idx < static_cast<uint8_t>(MochiEmote::COUNT)) {
        return EMOTE_NAMES[idx];
    }
    return "UNKNOWN";
}

const char* MochiPet::getHelmetName(MochiHelmet helmet) const {
    uint8_t idx = static_cast<uint8_t>(helmet);
    if (idx < static_cast<uint8_t>(MochiHelmet::COUNT)) {
        return HELMET_NAMES[idx];
    }
    return "UNKNOWN";
}

void MochiPet::setEmote(MochiEmote emote, uint32_t duration_ms) {
    current_emote = emote;
    if (duration_ms > 0) {
        emote_override_timer = duration_ms / 1000.0f;
    } else {
        base_emote = emote;
        emote_override_timer = 0.0f;
    }
    updateMoodLed();
}

void MochiPet::nextEmote() {
    uint8_t next = (static_cast<uint8_t>(current_emote) + 1) % static_cast<uint8_t>(MochiEmote::COUNT);
    setEmote(static_cast<MochiEmote>(next));
    auto_play_timer = 0.0f;
    stopAnim();
}

void MochiPet::prevEmote() {
    uint8_t total = static_cast<uint8_t>(MochiEmote::COUNT);
    uint8_t prev = (static_cast<uint8_t>(current_emote) + total - 1) % total;
    setEmote(static_cast<MochiEmote>(prev));
    auto_play_timer = 0.0f;
    stopAnim();
}

void MochiPet::setHelmet(MochiHelmet helmet) {
    if (static_cast<uint8_t>(helmet) < static_cast<uint8_t>(MochiHelmet::COUNT)) {
        current_helmet = helmet;
        if (current_helmet == MochiHelmet::GUNDAM) {
            triggerSound(MochiSound::GUNDAM_BEEP);
        } else {
            triggerSound(MochiSound::HAPPY_CHIRP);
        }
        updateMoodLed();
    }
}

void MochiPet::nextHelmet() {
    uint8_t next = (static_cast<uint8_t>(current_helmet) + 1) % static_cast<uint8_t>(MochiHelmet::COUNT);
    setHelmet(static_cast<MochiHelmet>(next));
}

void MochiPet::prevHelmet() {
    uint8_t total = static_cast<uint8_t>(MochiHelmet::COUNT);
    uint8_t prev = (static_cast<uint8_t>(current_helmet) + total - 1) % total;
    setHelmet(static_cast<MochiHelmet>(prev));
}

void MochiPet::toggleHud() {
    stopAnim();
    if (submode == MochiSubmode::INTERACTIVE) {
        submode = MochiSubmode::STATS_HUD;
    } else if (submode == MochiSubmode::STATS_HUD) {
        submode = MochiSubmode::INTERACTIVE;
    }
}

void MochiPet::cycleHudDock(int delta) {
    int cur = static_cast<int>(hud_dock_sel) + delta;
    while (cur < 0) cur += 5;
    hud_dock_sel = static_cast<uint8_t>(cur % 5);
}

void MochiPet::play() {
    if (is_sleeping) {
        wakeUp();
        return;
    }
    stopAnim();
    mini_play_active = true;
    mini_play_timer = 2.2f;
    auto_play_timer = 0.0f;
    happiness = (happiness + 12 > 100) ? 100 : (happiness + 12);
    if (hunger > 6) hunger -= 3;
    friendship_xp += 12;
    if (friendship_xp >= static_cast<uint16_t>(friendship_level * 100)) {
        friendship_xp -= friendship_level * 100;
        if (friendship_level < 10) friendship_level++;
    }
    setEmote(MochiEmote::EXCITED, 2200);
    triggerSound(MochiSound::GIGGLE);
}

void MochiPet::pet() {
    if (is_sleeping) {
        wakeUp();
        return;
    }
    petting_active = true;
    petting_timer = 1.8f;
    auto_play_timer = 0.0f;
    happiness = (happiness + 15 > 100) ? 100 : (happiness + 15);
    friendship_xp += 10;
    if (friendship_xp >= static_cast<uint16_t>(friendship_level * 100)) {
        friendship_xp -= friendship_level * 100;
        if (friendship_level < 10) friendship_level++;
    }

    playAnim("love");
    setEmote(MochiEmote::LOVE, 1800);
    triggerSound(MochiSound::LOVE_CHIME);
}

void MochiPet::feed() {
    if (is_sleeping) {
        wakeUp();
        return;
    }
    feeding_active = true;
    feeding_timer = 2.5f;
    auto_play_timer = 0.0f;
    snack_x = 118.0f;
    snack_y = 38.0f;
    chew_counter = 0;
    playAnim("sushi");
    setEmote(MochiEmote::EXCITED, 2500);
    triggerSound(MochiSound::HAPPY_CHIRP);
}

void MochiPet::toggleSleep() {
    if (is_sleeping) {
        wakeUp();
    } else {
        is_sleeping = true;
        auto_play_timer = 0.0f;
        stopAnim();
        setEmote(MochiEmote::SLEEPING);
        triggerSound(MochiSound::SNORE);
    }
}

void MochiPet::wakeUp() {
    if (is_sleeping) {
        is_sleeping = false;
        idle_timer = 0.0f;
        auto_play_timer = 0.0f;
        setEmote(MochiEmote::HAPPY, 1500);
        triggerSound(MochiSound::WAKEUP);
    }
}

void MochiPet::updatePhysics(float pitch, float roll, float ax, float ay, float az, float gx, float gy, float gz) {
    // 1. Pupil Gaze Follows Watch Tilt
    target_pupil_dx = clampf(roll * 0.25f, -7.0f, 7.0f);
    target_pupil_dy = clampf(-pitch * 0.25f, -5.0f, 5.0f);

    // Smooth filter (exponential ease)
    pupil_dx += (target_pupil_dx - pupil_dx) * 0.25f;
    pupil_dy += (target_pupil_dy - pupil_dy) * 0.25f;

    // Head banking in cornering
    head_lean = clampf(roll * 0.12f, -8.0f, 8.0f);

    // 2. Gyro motion detection (wake Mochi if moved)
    float gyro_mag = fabsf(gx) + fabsf(gy) + fabsf(gz);
    if (gyro_mag > 20.0f) {
        if (is_sleeping) {
            wakeUp();
        }
        idle_timer = 0.0f;
        auto_play_timer = 0.0f;
    }

    // 3. Shake Detection (triggers Dizzy mode)
    float accel_mag = sqrtf(ax * ax + ay * ay + az * az);
    if (accel_mag > 2.2f && !is_dizzy && !is_sleeping) {
        is_dizzy = true;
        dizzy_timer = 3.5f;
        auto_play_timer = 0.0f;
        playAnim("dizzy");
        setEmote(MochiEmote::DIZZY, 3500);
        triggerSound(MochiSound::DIZZY_STUMBLE);
    }

    // 4. Freefall / Zero-G detection
    if (accel_mag < 0.25f && !is_sleeping && !is_dizzy && current_emote != MochiEmote::CONFUSED) {
        setEmote(MochiEmote::CONFUSED, 2000);
    }
}

void MochiPet::update(float dt) {
    if (dt <= 0.0f) dt = 0.033f;
    anim_timer += dt;

#ifdef ARDUINO
    // 0. Update Animation Engine if playing .anim file
    if (is_playing_anim) {
        if (!animEngine.update() || !animEngine.isPlaying()) {
            stopAnim();
        }
    }
#endif

    // 1. Breathing Cycle (~0.8 Hz)
    breath_phase = sinf(anim_timer * 3.5f) * 1.5f;

    // 2. Heart Pulse for LOVE emote
    heart_pulse = 1.0f + 0.25f * sinf(anim_timer * 8.0f);

    // 3. Star orbit for DIZZY emote
    star_orbit_angle += dt * 4.0f;
    if (star_orbit_angle > 6.28318f) star_orbit_angle -= 6.28318f;

    // 4. Floating Music Notes
    note_float_y += dt * 14.0f;
    if (note_float_y > 32.0f) note_float_y = 0.0f;

    // 5. Sleeping Zzz Drift
    if (current_emote == MochiEmote::SLEEPING) {
        zzz_offset += dt * 12.0f;
        if (zzz_offset > 24.0f) zzz_offset = 0.0f;
    }

    // 6. Driving Wind Streaks
    for (int i = 0; i < 4; i++) {
        wind_line_x[i] -= dt * (80.0f + i * 20.0f);
        if (wind_line_x[i] < -20.0f) {
            wind_line_x[i] = 130.0f + (i * 15.0f);
        }
    }

    // 7. Natural Eye Blinking State Machine
    if (!is_sleeping && current_emote != MochiEmote::LAUGH && current_emote != MochiEmote::SLEEPY) {
        blink_timer += dt;
        if (!is_blinking && blink_timer > 3.8f) {
            is_blinking = true;
            blink_phase = 0.0f;
            blink_timer = 0.0f;
        } else if (is_blinking) {
            blink_phase += dt * 7.0f; // blink lasts ~0.14 sec
            if (blink_phase >= 1.0f) {
                is_blinking = false;
                blink_phase = 0.0f;
            }
        }
    }

    // 8. Dizzy Countdown
    if (is_dizzy) {
        dizzy_timer -= dt;
        if (dizzy_timer <= 0.0f) {
            is_dizzy = false;
            setEmote(base_emote);
        }
    }

    // 9. Emote Override Timer
    if (emote_override_timer > 0.0f) {
        emote_override_timer -= dt;
        if (emote_override_timer <= 0.0f) {
            current_emote = base_emote;
            updateMoodLed();
        }
    }

    // 10. Feeding State Machine
    if (feeding_active) {
        feeding_timer -= dt;
        if (snack_x > 68.0f) {
            snack_x -= dt * 45.0f; // Snack glides towards mouth
        } else {
            // Snack reached mouth, chew!
            chew_counter++;
            if (chew_counter % 8 == 0) {
                triggerSound(MochiSound::EATING_MUNCH);
            }
        }

        if (feeding_timer <= 0.0f) {
            feeding_active = false;
            hunger = (hunger + 35 > 100) ? 100 : (hunger + 35);
            happiness = (happiness + 10 > 100) ? 100 : (happiness + 10);
            friendship_xp += 15;
            if (friendship_xp >= static_cast<uint16_t>(friendship_level * 100)) {
                friendship_xp -= friendship_level * 100;
                if (friendship_level < 10) friendship_level++;
            }
            setEmote(MochiEmote::CONTENT, 1500);
            triggerSound(MochiSound::HAPPY_CHIRP);
        }
    }

    // 11. Petting & Mini-Play Animation
    if (petting_active) {
        petting_timer -= dt;
        if (petting_timer <= 0.0f) {
            petting_active = false;
        }
    }
    if (mini_play_active) {
        mini_play_timer -= dt;
        if (mini_play_timer <= 0.0f) {
            mini_play_active = false;
        }
    }

    // 12. Idle Timer -> Auto Sleep & Idle Animations
    if (!is_sleeping && !feeding_active && !petting_active && !mini_play_active) {
        idle_timer += dt;
        auto_play_timer += dt;
        if (auto_play_timer > 25.0f && !is_playing_anim && submode == MochiSubmode::INTERACTIVE) {
            auto_play_timer = 0.0f;
            if (s_mochi_static_count > 0 && (rand() % 2 == 0)) {
                int rIdx = rand() % s_mochi_static_count;
                playAnim(s_mochi_static_anims[rIdx]);
            } else {
                static const char* const idle_anims[] = {
                    "wink", "smile", "sparkle", "giggle", "playful", "relaxed", "hello", "dancing"
                };
                int idx = static_cast<int>(anim_timer) % 8;
                playAnim(idle_anims[idx]);
            }
        }
        if (idle_timer > 22.0f && current_emote != MochiEmote::SLEEPY) {
            setEmote(MochiEmote::SLEEPY);
        }
        if (idle_timer > 30.0f) {
            is_sleeping = true;
            setEmote(MochiEmote::SLEEPING);
            triggerSound(MochiSound::SNORE);
        }
    }

    // 13. Hunger & Happiness Natural Decay (every 45 seconds)
    hunger_timer += dt;
    if (hunger_timer > 45.0f) {
        hunger_timer = 0.0f;
        if (hunger > 5) hunger -= 2;
        if (happiness > 10) happiness -= 1;
        if (hunger < 25 && !is_sleeping) {
            setEmote(MochiEmote::FRUSTRATED);
        }
    }
}

void MochiPet::loadMochiAnims() {
    s_mochi_static_count = 0;
    picker_selection = 0;
    picker_offset = 0;
#ifdef ARDUINO
    auto scanFolder = [](const char* path) {
        if (!LittleFS.exists(path)) {
            LittleFS.mkdir(path);
            return;
        }
        File dir = LittleFS.open(path);
        if (!dir || !dir.isDirectory()) {
            if (dir) dir.close();
            return;
        }
        File file = dir.openNextFile();
        while (file && s_mochi_static_count < MAX_MOCHI_STATIC_ANIMS) {
            String fname = String(file.name());
            int lastSlash = fname.lastIndexOf('/');
            if (lastSlash >= 0) fname = fname.substring(lastSlash + 1);
            String lower = fname;
            lower.toLowerCase();
            if (!file.isDirectory() && lower.endsWith(".anim")) {
                String base = fname.substring(0, fname.length() - 5);
                bool exists = false;
                for (int i = 0; i < s_mochi_static_count; i++) {
                    if (strcasecmp(s_mochi_static_anims[i], base.c_str()) == 0) {
                        exists = true;
                        break;
                    }
                }
                if (!exists) {
                    strncpy(s_mochi_static_anims[s_mochi_static_count], base.c_str(), sizeof(s_mochi_static_anims[0]) - 1);
                    s_mochi_static_anims[s_mochi_static_count][sizeof(s_mochi_static_anims[0]) - 1] = '\0';
                    s_mochi_static_count++;
                }
            }
            file.close();
            file = dir.openNextFile();
        }
        if (file) file.close();
        dir.close();
    };

    scanFolder("/mochi");
    scanFolder("/anim");
#endif
}

int MochiPet::getMochiAnimCount() const {
    return s_mochi_static_count;
}

const char* MochiPet::getMochiAnimName(int idx) const {
    if (idx >= 0 && idx < s_mochi_static_count) {
        return s_mochi_static_anims[idx];
    }
    return "";
}

void MochiPet::pickerUp() {
    int max_items = 0;
    if (submode == MochiSubmode::EMOTE_PICKER) max_items = static_cast<int>(MochiEmote::COUNT);
    else if (submode == MochiSubmode::HELMET_PICKER) max_items = static_cast<int>(MochiHelmet::COUNT);
    else if (submode == MochiSubmode::ANIM_PICKER) max_items = s_mochi_static_count;

    if (max_items <= 0) return;

    if (picker_selection == 0) {
        picker_selection = max_items - 1;
        picker_offset = (max_items > 4) ? max_items - 4 : 0;
    } else {
        picker_selection--;
        if (picker_selection < picker_offset) picker_offset = picker_selection;
    }
}

void MochiPet::pickerDown() {
    int max_items = 0;
    if (submode == MochiSubmode::EMOTE_PICKER) max_items = static_cast<int>(MochiEmote::COUNT);
    else if (submode == MochiSubmode::HELMET_PICKER) max_items = static_cast<int>(MochiHelmet::COUNT);
    else if (submode == MochiSubmode::ANIM_PICKER) max_items = s_mochi_static_count;

    if (max_items <= 0) return;

    if (picker_selection >= max_items - 1) {
        picker_selection = 0;
        picker_offset = 0;
    } else {
        picker_selection++;
        if (picker_selection >= picker_offset + 4) picker_offset = picker_selection - 3;
    }
}

void MochiPet::pickerSelect() {
    if (submode == MochiSubmode::EMOTE_PICKER) {
        setEmote(static_cast<MochiEmote>(picker_selection));
        submode = MochiSubmode::INTERACTIVE;
        triggerSound(MochiSound::HAPPY_CHIRP);
        auto_play_timer = 0.0f;
        stopAnim();
    } else if (submode == MochiSubmode::HELMET_PICKER) {
        setHelmet(static_cast<MochiHelmet>(picker_selection));
        submode = MochiSubmode::INTERACTIVE;
        auto_play_timer = 0.0f;
        stopAnim();
    } else if (submode == MochiSubmode::ANIM_PICKER) {
        if (s_mochi_static_count > 0 && picker_selection < s_mochi_static_count) {
            char name[32];
            strncpy(name, s_mochi_static_anims[picker_selection], sizeof(name) - 1);
            name[sizeof(name) - 1] = '\0';
            submode = MochiSubmode::INTERACTIVE;
            auto_play_timer = 0.0f;
            playAnim(name, true);
        }
    }
}

void MochiPet::triggerSound(MochiSound sound) {
    last_sound = sound;
    if (is_muted) return;

#ifdef ARDUINO
    static const SoundNote seq_happy_chirp[]  = { {523, 60}, {0, 20}, {659, 70}, {0, 20}, {784, 90} };
    static const SoundNote seq_love_chime[]   = { {659, 80}, {0, 15}, {880, 120} };
    static const SoundNote seq_giggle[]       = { {880, 40}, {0, 15}, {988, 40}, {0, 15}, {1046, 50} };
    static const SoundNote seq_wakeup[]       = { {440, 80}, {0, 20}, {880, 100} };
    static const SoundNote seq_dizzy[]        = { {784, 50}, {0, 15}, {659, 50}, {0, 15}, {523, 70} };
    static const SoundNote seq_driving_rev[]  = { {294, 90}, {0, 15}, {392, 110} };
    static const SoundNote seq_gundam_beep[]  = { {1046, 60}, {0, 15}, {1318, 90} };

    switch(sound) {
        case MochiSound::HAPPY_CHIRP:   soundManager.playSequence(seq_happy_chirp, 5); break;
        case MochiSound::LOVE_CHIME:    soundManager.playSequence(seq_love_chime, 3); break;
        case MochiSound::GIGGLE:        soundManager.playSequence(seq_giggle, 5); break;
        case MochiSound::EATING_MUNCH:  soundManager.playTone(380, 35); break;
        case MochiSound::PURR:          soundManager.playTone(220, 120); break;
        case MochiSound::SNORE:         soundManager.playTone(165, 180); break;
        case MochiSound::WAKEUP:        soundManager.playSequence(seq_wakeup, 3); break;
        case MochiSound::ANGRY_GROWL:   soundManager.playTone(130, 200); break;
        case MochiSound::DIZZY_STUMBLE: soundManager.playSequence(seq_dizzy, 5); break;
        case MochiSound::DRIVING_REV:   soundManager.playSequence(seq_driving_rev, 3); break;
        case MochiSound::GUNDAM_BEEP:   soundManager.playSequence(seq_gundam_beep, 3); break;
        default: break;
    }
#endif
}

void MochiPet::updateMoodLed() {
#ifdef ARDUINO
    CRGB color;
    switch(current_emote) {
        case MochiEmote::HAPPY:
        case MochiEmote::CONTENT:
            color = CRGB(255, 160, 20); // Warm Golden Amber
            break;
        case MochiEmote::LOVE:
            color = CRGB(255, 20, 80);  // Vivid Pink/Red
            break;
        case MochiEmote::LAUGH:
        case MochiEmote::EXCITED:
            color = CRGB(255, 220, 0);  // Cheerful Bright Yellow
            break;
        case MochiEmote::ANGRY:
            color = CRGB(255, 0, 0);    // Crimson
            break;
        case MochiEmote::SLEEPING:
            color = CRGB(0, 40, 80);    // Soft Dim Moon Blue
            break;
        case MochiEmote::GUNDAM:
            color = CRGB(0, 120, 255);  // Mobile Suit Blue
            break;
        case MochiEmote::MUSIC:
            color = CRGB(180, 0, 255);  // Purple
            break;
        case MochiEmote::DRIVING:
            color = CRGB(255, 80, 0);   // Turbo Orange
            break;
        default:
            color = CRGB(0, 180, 100);  // Emerald Mint
            break;
    }
    ledManager.setColor(color);
#endif
}

#ifdef ARDUINO
// -------------------------------------------------------------
// ARDUINO OLED PROCEDURAL VECTOR RENDERING ENGINE
// -------------------------------------------------------------
void MochiPet::render(U8G2& display) {
    if (submode == MochiSubmode::INTERACTIVE && is_playing_anim) {
        animEngine.drawFrame(0, 0);
        return;
    }

    if (submode == MochiSubmode::STATS_HUD) {
        // === STATS & TAMAGOTCHI COCKPIT ===
        display.setFont(u8g2_font_6x10_tf);
        display.setDrawColor(1);
        display.drawStr(4, 10, "DASAI MOCHI");
        
        char buf[24];
        snprintf(buf, sizeof(buf), "LV.%d", friendship_level);
        display.drawStr(98, 10, buf);
        display.drawHLine(0, 13, 128);

        // Happiness gauge
        display.drawStr(4, 25, "HAP");
        display.drawFrame(30, 17, 65, 8);
        int hap_w = (happiness * 61) / 100;
        if (hap_w > 0) display.drawBox(32, 19, hap_w, 4);
        snprintf(buf, sizeof(buf), "%d%%", happiness);
        display.drawStr(98, 25, buf);

        // Hunger gauge
        display.drawStr(4, 37, "HNG");
        display.drawFrame(30, 29, 65, 8);
        int hng_w = (hunger * 61) / 100;
        if (hng_w > 0) display.drawBox(32, 31, hng_w, 4);
        snprintf(buf, sizeof(buf), "%d%%", hunger);
        display.drawStr(98, 37, buf);

        // Mood & Helmet
        snprintf(buf, sizeof(buf), "MOOD: %s", getEmoteName(current_emote));
        display.drawStr(4, 49, buf);
        static const char* const dock_names[5] = { "PLAY", "ANIMS", "HELMET", "SLEEP", "MUTE" };
        snprintf(buf, sizeof(buf), "H:%s >%s", getHelmetName(current_helmet), dock_names[hud_dock_sel % 5]);
        display.drawStr(4, 60, buf);
        return;
    }

    if (submode == MochiSubmode::ANIM_PICKER) {
        display.setFont(u8g2_font_6x10_tf);
        display.setDrawColor(1);
        display.drawStr(4, 10, "MOCHI ANIMS");
        display.drawHLine(0, 13, 128);

        if (s_mochi_static_count == 0) {
            display.setFont(u8g2_font_5x7_tf);
            display.drawStr(8, 30, "NO ANIMS IN /mochi");
            display.drawStr(8, 42, "Deploy from Market");
            display.drawStr(8, 54, "or Android Studio");
            return;
        }

        for (int i = 0; i < 4; i++) {
            int idx = picker_offset + i;
            if (idx >= s_mochi_static_count) break;
            int y = 23 + (i * 12);
            const char* name = s_mochi_static_anims[idx];

            if (idx == picker_selection) {
                display.drawBox(2, y - 9, 124, 11);
                display.setDrawColor(0);
                display.drawStr(4, y, name);
                display.setDrawColor(1);
            } else {
                display.drawStr(4, y, name);
            }
        }
        return;
    }

    if (submode == MochiSubmode::EMOTE_PICKER || submode == MochiSubmode::HELMET_PICKER) {
        display.setFont(u8g2_font_6x10_tf);
        display.setDrawColor(1);
        const char* title = (submode == MochiSubmode::EMOTE_PICKER) ? "SELECT EMOTE" : "SELECT HELMET";
        display.drawStr(4, 10, title);
        display.drawHLine(0, 13, 128);

        int total = (submode == MochiSubmode::EMOTE_PICKER) ? static_cast<int>(MochiEmote::COUNT) : static_cast<int>(MochiHelmet::COUNT);
        for (int i = 0; i < 4; i++) {
            int idx = picker_offset + i;
            if (idx >= total) break;
            int y = 23 + (i * 12);
            const char* name = (submode == MochiSubmode::EMOTE_PICKER) 
                ? getEmoteName(static_cast<MochiEmote>(idx)) 
                : getHelmetName(static_cast<MochiHelmet>(idx));

            if (idx == picker_selection) {
                display.drawBox(2, y - 9, 86, 11);
                display.setDrawColor(0);
                display.drawStr(4, y, name);
                display.setDrawColor(1);
            } else {
                display.drawStr(4, y, name);
            }
        }

        // Mini preview box on right
        display.drawFrame(92, 16, 34, 45);
        display.drawStr(95, 26, "PREV");
        display.drawRFrame(96, 32, 26, 24, 4);
        display.drawBox(101, 38, 4, 8);
        display.drawBox(113, 38, 4, 8);
        return;
    }

    // === FULL-SCREEN INTERACTIVE PET MODE ===
    int16_t cx = 64 + static_cast<int16_t>(head_lean);
    int16_t cy = 32 + static_cast<int16_t>(breath_phase);

    // 1. Digital Helmet / Outer Visor
    switch (current_helmet) {
        case MochiHelmet::CLASSIC:
            // Sleek aerodynamic helmet shell
            display.drawRFrame(cx - 44, cy - 22, 88, 44, 8);
            display.drawBox(cx - 6, cy - 24, 12, 3); // top air vent
            break;

        case MochiHelmet::GUNDAM:
            // RX-78 Gundam Faceplate & V-Fin
            display.drawRFrame(cx - 44, cy - 22, 88, 44, 6);
            // V-Fin Crest
            display.drawLine(cx - 4, cy - 22, cx - 24, cy - 31);
            display.drawLine(cx + 4, cy - 22, cx + 24, cy - 31);
            display.drawBox(cx - 4, cy - 26, 8, 5); // Forehead camera
            // Cheek vents
            display.drawLine(cx - 38, cy + 8, cx - 30, cy + 14);
            display.drawLine(cx - 38, cy + 12, cx - 30, cy + 18);
            display.drawLine(cx + 38, cy + 8, cx + 30, cy + 14);
            display.drawLine(cx + 38, cy + 12, cx + 30, cy + 18);
            // Red Chin
            display.drawBox(cx - 4, cy + 22, 8, 4);
            break;

        case MochiHelmet::CYBER:
            // Cyberpunk HUD brackets
            display.drawFrame(cx - 44, cy - 22, 88, 44);
            display.drawBox(cx - 44, cy - 22, 6, 2);
            display.drawBox(cx - 44, cy - 22, 2, 6);
            display.drawBox(cx + 38, cy - 22, 6, 2);
            display.drawBox(cx + 42, cy - 22, 2, 6);
            display.drawBox(cx - 44, cy + 20, 6, 2);
            display.drawBox(cx - 44, cy + 16, 2, 6);
            display.drawBox(cx + 38, cy + 20, 6, 2);
            display.drawBox(cx + 42, cy + 16, 2, 6);
            break;

        case MochiHelmet::NEKO:
            // Cute Cat Ears
            display.drawRFrame(cx - 44, cy - 22, 88, 44, 8);
            display.drawTriangle(cx - 36, cy - 22, cx - 28, cy - 31, cx - 18, cy - 22);
            display.drawTriangle(cx + 18, cy - 22, cx + 28, cy - 31, cx + 36, cy - 22);
            break;

        case MochiHelmet::TACTICAL:
            // 007 Night-Vision Reticle Bezel
            display.drawRFrame(cx - 44, cy - 22, 88, 44, 4);
            display.drawLine(cx - 46, cy, cx - 40, cy);
            display.drawLine(cx + 40, cy, cx + 46, cy);
            display.drawLine(cx, cy - 24, cx, cy - 18);
            display.drawLine(cx, cy + 18, cx, cy + 24);
            break;

        default:
            display.drawRFrame(cx - 44, cy - 22, 88, 44, 8);
            break;
    }

    // 2. Authentic Dasai Mochi Eyes & Pupils
    int16_t lx = cx - 36 + static_cast<int16_t>(pupil_dx);
    int16_t rx = cx + 16 + static_cast<int16_t>(pupil_dx);
    int16_t ey = cy - 11 + static_cast<int16_t>(pupil_dy);
    int16_t my = cy + 12;

    if (is_blinking) {
        // Natural multi-stage organic squashing blink
        if (blink_phase < 0.25f || blink_phase >= 0.70f) {
            mochi_draw_u8g2(display, lx, ey + 6, MOCHI_EYE_BLINK_HALF_W, MOCHI_EYE_BLINK_HALF_H, mochi_eye_blink_half);
            mochi_draw_u8g2(display, rx, ey + 6, MOCHI_EYE_BLINK_HALF_W, MOCHI_EYE_BLINK_HALF_H, mochi_eye_blink_half);
        } else {
            mochi_draw_u8g2(display, lx, ey + 11, MOCHI_EYE_BLINK_SLIT_W, MOCHI_EYE_BLINK_SLIT_H, mochi_eye_blink_slit);
            mochi_draw_u8g2(display, rx, ey + 11, MOCHI_EYE_BLINK_SLIT_W, MOCHI_EYE_BLINK_SLIT_H, mochi_eye_blink_slit);
        }
    } else {
        switch (current_emote) {
            case MochiEmote::HAPPY:
                mochi_draw_u8g2(display, cx - 39 + static_cast<int16_t>(pupil_dx), ey + 3, MOCHI_EYE_HAPPY_L_W, MOCHI_EYE_HAPPY_L_H, mochi_eye_happy_l);
                mochi_draw_u8g2(display, cx + 13 + static_cast<int16_t>(pupil_dx), ey + 3, MOCHI_EYE_HAPPY_R_W, MOCHI_EYE_HAPPY_R_H, mochi_eye_happy_r);
                mochi_draw_u8g2(display, cx - 10, my, MOCHI_MOUTH_HAPPY_W, MOCHI_MOUTH_HAPPY_H, mochi_mouth_happy);
                // Cute blush marks
                display.drawLine(cx - 28, cy + 9, cx - 24, cy + 13);
                display.drawLine(cx - 24, cy + 9, cx - 20, cy + 13);
                display.drawLine(cx + 20, cy + 9, cx + 24, cy + 13);
                display.drawLine(cx + 24, cy + 9, cx + 28, cy + 13);
                break;

            case MochiEmote::LOVE: {
                int pulse_shift = (heart_pulse > 1.1f) ? -1 : 0;
                mochi_draw_u8g2(display, cx - 37 + static_cast<int16_t>(pupil_dx), ey + 3 + pulse_shift, MOCHI_EYE_LOVE_W, MOCHI_EYE_LOVE_H, mochi_eye_love);
                mochi_draw_u8g2(display, cx + 15 + static_cast<int16_t>(pupil_dx), ey + 3 + pulse_shift, MOCHI_EYE_LOVE_W, MOCHI_EYE_LOVE_H, mochi_eye_love);
                mochi_draw_u8g2(display, cx - 10, my, MOCHI_MOUTH_HAPPY_W, MOCHI_MOUTH_HAPPY_H, mochi_mouth_happy);
                // Cute blush marks
                display.drawLine(cx - 28, cy + 9, cx - 24, cy + 13);
                display.drawLine(cx - 24, cy + 9, cx - 20, cy + 13);
                display.drawLine(cx + 20, cy + 9, cx + 24, cy + 13);
                display.drawLine(cx + 24, cy + 9, cx + 28, cy + 13);
                break;
            }

            case MochiEmote::LAUGH:
                mochi_draw_u8g2(display, cx - 38 + static_cast<int16_t>(pupil_dx), ey + 2, MOCHI_EYE_LAUGH_L_W, MOCHI_EYE_LAUGH_L_H, mochi_eye_laugh_l);
                mochi_draw_u8g2(display, cx + 14 + static_cast<int16_t>(pupil_dx), ey + 2, MOCHI_EYE_LAUGH_R_W, MOCHI_EYE_LAUGH_R_H, mochi_eye_laugh_r);
                mochi_draw_u8g2(display, cx - 12, my, MOCHI_MOUTH_LAUGH_W, MOCHI_MOUTH_LAUGH_H, mochi_mouth_laugh);
                // Cheeks
                display.drawLine(cx - 28, cy + 9, cx - 24, cy + 13);
                display.drawLine(cx - 24, cy + 9, cx - 20, cy + 13);
                display.drawLine(cx + 20, cy + 9, cx + 24, cy + 13);
                display.drawLine(cx + 24, cy + 9, cx + 28, cy + 13);
                break;

            case MochiEmote::EXCITED:
                // Wink: Left squint, Right wide open surprised eye
                mochi_draw_u8g2(display, cx - 38 + static_cast<int16_t>(pupil_dx), ey + 2, MOCHI_EYE_LAUGH_L_W, MOCHI_EYE_LAUGH_L_H, mochi_eye_laugh_l);
                mochi_draw_u8g2(display, rx, ey - 3, MOCHI_EYE_SURPRISED_W, MOCHI_EYE_SURPRISED_H, mochi_eye_surprised);
                mochi_draw_u8g2(display, cx - 10, my, MOCHI_MOUTH_HAPPY_W, MOCHI_MOUTH_HAPPY_H, mochi_mouth_happy);
                break;

            case MochiEmote::ANGRY:
                mochi_draw_u8g2(display, cx - 38 + static_cast<int16_t>(pupil_dx), ey + 1, MOCHI_EYE_ANGRY_L_W, MOCHI_EYE_ANGRY_L_H, mochi_eye_angry_l);
                mochi_draw_u8g2(display, cx + 14 + static_cast<int16_t>(pupil_dx), ey + 1, MOCHI_EYE_ANGRY_R_W, MOCHI_EYE_ANGRY_R_H, mochi_eye_angry_r);
                mochi_draw_u8g2(display, cx - 8, my + 1, MOCHI_MOUTH_ANGRY_W, MOCHI_MOUTH_ANGRY_H, mochi_mouth_angry);
                break;

            case MochiEmote::SLEEPY:
                mochi_draw_u8g2(display, lx, ey + 8, MOCHI_EYE_SLEEPY_W, MOCHI_EYE_SLEEPY_H, mochi_eye_sleepy);
                mochi_draw_u8g2(display, rx, ey + 8, MOCHI_EYE_SLEEPY_W, MOCHI_EYE_SLEEPY_H, mochi_eye_sleepy);
                mochi_draw_u8g2(display, cx - 8, my - 2, MOCHI_MOUTH_YAWN_W, MOCHI_MOUTH_YAWN_H, mochi_mouth_yawn);
                break;

            case MochiEmote::SLEEPING:
                mochi_draw_u8g2(display, lx, ey + 11, MOCHI_EYE_BLINK_SLIT_W, MOCHI_EYE_BLINK_SLIT_H, mochi_eye_blink_slit);
                mochi_draw_u8g2(display, rx, ey + 11, MOCHI_EYE_BLINK_SLIT_W, MOCHI_EYE_BLINK_SLIT_H, mochi_eye_blink_slit);
                mochi_draw_u8g2(display, cx - 7, my, MOCHI_MOUTH_RESTING_W, MOCHI_MOUTH_RESTING_H, mochi_mouth_resting);
                // Floating Zzz
                display.drawStr(cx + 20, cy - 10 - static_cast<int>(zzz_offset), "z");
                display.drawStr(cx + 28, cy - 16 - static_cast<int>(zzz_offset), "Z");
                break;

            case MochiEmote::DIZZY: {
                mochi_draw_u8g2(display, cx - 37 + static_cast<int16_t>(pupil_dx), ey + 2, MOCHI_EYE_DIZZY_W, MOCHI_EYE_DIZZY_H, mochi_eye_dizzy);
                mochi_draw_u8g2(display, cx + 15 + static_cast<int16_t>(pupil_dx), ey + 2, MOCHI_EYE_DIZZY_W, MOCHI_EYE_DIZZY_H, mochi_eye_dizzy);
                mochi_draw_u8g2(display, cx - 7, my, MOCHI_MOUTH_RESTING_W, MOCHI_MOUTH_RESTING_H, mochi_mouth_resting);
                // Orbiting Stars
                int16_t s1x = cx + static_cast<int16_t>(cosf(star_orbit_angle) * 24.0f);
                int16_t s1y = cy - 18 + static_cast<int16_t>(sinf(star_orbit_angle) * 6.0f);
                display.drawPixel(s1x, s1y); display.drawPixel(s1x - 1, s1y); display.drawPixel(s1x + 1, s1y);
                display.drawPixel(s1x, s1y - 1); display.drawPixel(s1x, s1y + 1);
                int16_t s2x = cx - static_cast<int16_t>(cosf(star_orbit_angle) * 24.0f);
                int16_t s2y = cy - 18 - static_cast<int16_t>(sinf(star_orbit_angle) * 6.0f);
                display.drawPixel(s2x, s2y); display.drawPixel(s2x - 1, s2y); display.drawPixel(s2x + 1, s2y);
                display.drawPixel(s2x, s2y - 1); display.drawPixel(s2x, s2y + 1);
                break;
            }

            case MochiEmote::CONFUSED:
                mochi_draw_u8g2(display, lx, ey - 3, MOCHI_EYE_SURPRISED_W, MOCHI_EYE_SURPRISED_H, mochi_eye_surprised);
                mochi_draw_u8g2(display, rx, ey, MOCHI_EYE_CAPSULE_W, MOCHI_EYE_CAPSULE_H, mochi_eye_capsule);
                display.drawStr(rx + 26, cy - 6, "?");
                mochi_draw_u8g2(display, cx - 7, my, MOCHI_MOUTH_RESTING_W, MOCHI_MOUTH_RESTING_H, mochi_mouth_resting);
                break;

            case MochiEmote::PROUD:
                mochi_draw_u8g2(display, lx, ey, MOCHI_EYE_CAPSULE_W, MOCHI_EYE_CAPSULE_H, mochi_eye_capsule);
                mochi_draw_u8g2(display, rx, ey, MOCHI_EYE_CAPSULE_W, MOCHI_EYE_CAPSULE_H, mochi_eye_capsule);
                display.drawLine(lx - 2, ey - 4, lx + 22, ey - 7);
                display.drawLine(rx + 2, ey - 7, rx + 26, ey - 4);
                mochi_draw_u8g2(display, cx - 10, my, MOCHI_MOUTH_HAPPY_W, MOCHI_MOUTH_HAPPY_H, mochi_mouth_happy);
                break;

            case MochiEmote::FRUSTRATED:
                mochi_draw_u8g2(display, lx, ey, MOCHI_EYE_CAPSULE_W, MOCHI_EYE_CAPSULE_H, mochi_eye_capsule);
                mochi_draw_u8g2(display, rx, ey, MOCHI_EYE_CAPSULE_W, MOCHI_EYE_CAPSULE_H, mochi_eye_capsule);
                display.drawHLine(lx, ey - 4, 24);
                display.drawHLine(rx, ey - 4, 24);
                // Dripping sweat bead
                display.drawDisc(cx - 32, cy - 8, 2);
                display.drawLine(cx - 32, cy - 11, cx - 32, cy - 8);
                mochi_draw_u8g2(display, cx - 8, my + 1, MOCHI_MOUTH_ANGRY_W, MOCHI_MOUTH_ANGRY_H, mochi_mouth_angry);
                break;

            case MochiEmote::EMBARRASSED:
                mochi_draw_u8g2(display, lx, ey, MOCHI_EYE_CAPSULE_W, MOCHI_EYE_CAPSULE_H, mochi_eye_capsule);
                mochi_draw_u8g2(display, rx, ey, MOCHI_EYE_CAPSULE_W, MOCHI_EYE_CAPSULE_H, mochi_eye_capsule);
                display.drawLine(cx - 32, cy + 6, cx - 28, cy + 11);
                display.drawLine(cx - 28, cy + 6, cx - 24, cy + 11);
                display.drawLine(cx + 24, cy + 6, cx + 28, cy + 11);
                display.drawLine(cx + 28, cy + 6, cx + 32, cy + 11);
                mochi_draw_u8g2(display, cx - 7, my, MOCHI_MOUTH_RESTING_W, MOCHI_MOUTH_RESTING_H, mochi_mouth_resting);
                break;

            case MochiEmote::DRIVING:
                mochi_draw_u8g2(display, lx, ey, MOCHI_EYE_CAPSULE_W, MOCHI_EYE_CAPSULE_H, mochi_eye_capsule);
                mochi_draw_u8g2(display, rx, ey, MOCHI_EYE_CAPSULE_W, MOCHI_EYE_CAPSULE_H, mochi_eye_capsule);
                mochi_draw_u8g2(display, cx - 7, my, MOCHI_MOUTH_RESTING_W, MOCHI_MOUTH_RESTING_H, mochi_mouth_resting);
                for (int i = 0; i < 4; i++) {
                    int16_t wx = static_cast<int16_t>(wind_line_x[i]);
                    display.drawHLine(wx, 8 + i * 14, 20);
                }
                break;

            case MochiEmote::MUSIC:
                mochi_draw_u8g2(display, cx - 39 + static_cast<int16_t>(pupil_dx), ey + 3, MOCHI_EYE_HAPPY_L_W, MOCHI_EYE_HAPPY_L_H, mochi_eye_happy_l);
                mochi_draw_u8g2(display, cx + 13 + static_cast<int16_t>(pupil_dx), ey + 3, MOCHI_EYE_HAPPY_R_W, MOCHI_EYE_HAPPY_R_H, mochi_eye_happy_r);
                mochi_draw_u8g2(display, cx - 10, my, MOCHI_MOUTH_HAPPY_W, MOCHI_MOUTH_HAPPY_H, mochi_mouth_happy);
                {
                    int16_t ny = cy - static_cast<int16_t>(note_float_y);
                    display.drawDisc(cx + 28, ny, 2);
                    display.drawVLine(cx + 30, ny - 6, 6);
                    display.drawHLine(cx + 30, ny - 6, 4);
                }
                break;

            case MochiEmote::GUNDAM:
                display.drawBox(lx, ey + 8, 24, 8);
                display.drawBox(rx, ey + 8, 24, 8);
                display.drawLine(cx - 38, cy + 12, cx + 38, cy + 12);
                break;

            default:
                mochi_draw_u8g2(display, lx, ey, MOCHI_EYE_CAPSULE_W, MOCHI_EYE_CAPSULE_H, mochi_eye_capsule);
                mochi_draw_u8g2(display, rx, ey, MOCHI_EYE_CAPSULE_W, MOCHI_EYE_CAPSULE_H, mochi_eye_capsule);
                mochi_draw_u8g2(display, cx - 7, my, MOCHI_MOUTH_RESTING_W, MOCHI_MOUTH_RESTING_H, mochi_mouth_resting);
                break;
        }
    }

    // 3. Feeding Snack Sprite & Munching
    if (feeding_active) {
        if (snack_x <= 68.0f && (chew_counter / 4) % 2 == 0) {
            display.drawDisc(cx, my + 2, 4); // open chewing mouth
        }
        int16_t sx = static_cast<int16_t>(snack_x);
        int16_t sy = static_cast<int16_t>(snack_y);
        display.drawTriangle(sx, sy - 5, sx - 5, sy + 4, sx + 5, sy + 4);
        display.drawBox(sx - 2, sy + 1, 4, 3);
    }

    // 4. Petting Floating Hearts
    if (petting_active) {
        int16_t hx = cx - 18 + static_cast<int16_t>(sinf(anim_timer * 10.0f) * 6.0f);
        int16_t hy = cy - 24;
        display.drawDisc(hx - 2, hy, 2);
        display.drawDisc(hx + 2, hy, 2);
        display.drawTriangle(hx - 4, hy + 1, hx + 4, hy + 1, hx, hy + 5);
    }
}

#if QWATCH_M5STICKS3
void MochiPet::renderIps(M5Canvas& canvas) {
    const UiThemePalette& th = getUiTheme(settingsManager.get().ips_palette_idx);
    canvas.setTextSize(1);

    // 1. STATS & TAMAGOTCHI COCKPIT
    if (submode == MochiSubmode::STATS_HUD) {
        canvas.fillScreen(th.bg);
        canvas.fillSmoothRoundRect(4, 3, 232, 18, 5, th.card);
        canvas.setFont(&fonts::Font0);
        canvas.setTextDatum(ML_DATUM);
        canvas.setTextColor(th.accent_primary);
        canvas.drawString("DASAI MOCHI COCKPIT", 10, 12);

        char lv_buf[20];
        snprintf(lv_buf, sizeof(lv_buf), "LV.%u  XP:%u", friendship_level, friendship_xp);
        canvas.setTextDatum(MR_DATUM);
        canvas.setTextColor(th.warn);
        canvas.drawString(lv_buf, 230, 12);

        // HAP & HNG Gauges
        canvas.fillSmoothRoundRect(6, 25, 228, 44, 7, th.card);
        canvas.drawRoundRect(6, 25, 228, 44, 7, th.card_border);

        canvas.setFont(&fonts::Font0);
        canvas.setTextDatum(ML_DATUM);
        canvas.setTextColor(th.accent_cute);
        canvas.drawString("HAPPY", 14, 36);
        canvas.fillRoundRect(54, 32, 138, 8, 3, th.bg_alt);
        int hw = (happiness * 136) / 100;
        if (hw > 2) canvas.fillRoundRect(55, 33, hw, 6, 2, th.good);
        char pbuf[10];
        snprintf(pbuf, sizeof(pbuf), "%u%%", happiness);
        canvas.setTextDatum(MR_DATUM);
        canvas.setTextColor(th.text_primary);
        canvas.drawString(pbuf, 226, 36);

        canvas.setTextDatum(ML_DATUM);
        canvas.setTextColor(th.warn);
        canvas.drawString("HUNGRY", 14, 54);
        canvas.fillRoundRect(54, 50, 138, 8, 3, th.bg_alt);
        int hgw = (hunger * 136) / 100;
        if (hgw > 2) canvas.fillRoundRect(55, 51, hgw, 6, 2, (hunger < 30) ? th.alert : th.warn);
        snprintf(pbuf, sizeof(pbuf), "%u%%", hunger);
        canvas.setTextDatum(MR_DATUM);
        canvas.setTextColor(th.text_primary);
        canvas.drawString(pbuf, 226, 54);

        // Active mood & helmet badges
        canvas.fillSmoothRoundRect(6, 73, 112, 22, 6, th.bg_alt);
        canvas.fillSmoothRoundRect(122, 73, 112, 22, 6, th.bg_alt);
        canvas.setTextDatum(MC_DATUM);
        canvas.setTextColor(th.accent_secondary);
        canvas.drawString(getEmoteName(current_emote), 62, 84);
        canvas.setTextColor(th.accent_primary);
        canvas.drawString(getHelmetName(current_helmet), 178, 84);

        // 5-Pill Action Dock: PLAY | ANIMS | HELM | SLEEP | MUTE
        const char* dock_lbls[5] = {
            "PLAY",
            "ANIMS",
            "HELMET",
            is_sleeping ? "WAKE" : "SLEEP",
            is_muted ? "MUTED" : "SOUND"
        };
        const uint16_t dock_cols[5] = {
            th.good, th.accent_secondary, th.accent_primary, th.accent_cute, th.warn
        };
        for (int b = 0; b < 5; b++) {
            int bx = 6 + b * 46;
            bool bsel = (hud_dock_sel == b);
            canvas.fillSmoothRoundRect(bx, 100, 44, 24, 5, bsel ? dock_cols[b] : th.card);
            if (!bsel) canvas.drawRoundRect(bx, 100, 44, 24, 5, dock_cols[b]);
            canvas.setTextColor(bsel ? th.bg : th.text_primary);
            canvas.drawString(dock_lbls[b], bx + 22, 112);
        }
        canvas.setTextDatum(TL_DATUM);
        return;
    }

    // 2. COLOR PICKERS (EMOTE, HELMET, ANIM)
    if (submode == MochiSubmode::EMOTE_PICKER || submode == MochiSubmode::HELMET_PICKER || submode == MochiSubmode::ANIM_PICKER) {
        canvas.fillScreen(th.bg);
        const char* title = (submode == MochiSubmode::EMOTE_PICKER) ? "SELECT MOOD"
                          : (submode == MochiSubmode::HELMET_PICKER) ? "SELECT HELMET"
                          : "MOCHI ANIMS";
        canvas.fillSmoothRoundRect(4, 3, 232, 18, 5, th.card);
        canvas.setFont(&fonts::Font0);
        canvas.setTextDatum(ML_DATUM);
        canvas.setTextColor(th.accent_primary);
        canvas.drawString(title, 10, 12);

        int total = (submode == MochiSubmode::EMOTE_PICKER) ? static_cast<int>(MochiEmote::COUNT)
                  : (submode == MochiSubmode::HELMET_PICKER) ? static_cast<int>(MochiHelmet::COUNT)
                  : s_mochi_static_count;
        if (total == 0) {
            canvas.fillSmoothRoundRect(18, 40, 204, 56, 8, th.card);
            canvas.setTextDatum(MC_DATUM);
            canvas.setTextColor(th.text_primary);
            canvas.drawString("NO .ANIM IN /mochi", 120, 62);
            canvas.setTextColor(th.text_secondary);
            canvas.drawString("Upload color .anim via Q-Link", 120, 78);
            canvas.setTextDatum(TL_DATUM);
            return;
        }

        int list_w = (submode == MochiSubmode::ANIM_PICKER) ? 224 : 148;
        for (int i = 0; i < 4; i++) {
            int idx = picker_offset + i;
            if (idx >= total) break;
            int ry = 27 + i * 25;
            bool is_sel = (idx == picker_selection);
            const char* name = (submode == MochiSubmode::EMOTE_PICKER) ? getEmoteName(static_cast<MochiEmote>(idx))
                             : (submode == MochiSubmode::HELMET_PICKER) ? getHelmetName(static_cast<MochiHelmet>(idx))
                             : s_mochi_static_anims[idx];
            canvas.fillSmoothRoundRect(6, ry, list_w, 22, 6, is_sel ? th.card : th.bg_alt);
            if (is_sel) {
                canvas.drawRoundRect(6, ry, list_w, 22, 6, th.accent_primary);
                canvas.fillRoundRect(9, ry + 4, 3, 14, 1, th.accent_cute);
            }
            canvas.setFont(&fonts::Font2);
            canvas.setTextDatum(ML_DATUM);
            canvas.setTextColor(is_sel ? th.text_primary : th.text_secondary);
            canvas.drawString(name, 16, ry + 11);
        }

        // Live Color Preview Card for Helmet / Emote
        if (submode != MochiSubmode::ANIM_PICKER) {
            canvas.fillSmoothRoundRect(160, 27, 74, 97, 8, th.card);
            canvas.drawRoundRect(160, 27, 74, 97, 8, th.accent_secondary);
            canvas.setFont(&fonts::Font0);
            canvas.setTextDatum(MC_DATUM);
            canvas.setTextColor(th.text_secondary);
            canvas.drawString("PREVIEW", 197, 38);

            MochiHelmet hprev = (submode == MochiSubmode::HELMET_PICKER) ? static_cast<MochiHelmet>(picker_selection) : current_helmet;
            uint16_t shell_col = (hprev == MochiHelmet::NEKO) ? th.accent_primary
                               : (hprev == MochiHelmet::GUNDAM) ? uiRgb565(240, 246, 255)
                               : (hprev == MochiHelmet::CYBER) ? uiRgb565(36, 44, 72)
                               : (hprev == MochiHelmet::TACTICAL) ? uiRgb565(28, 38, 34)
                               : uiRgb565(216, 228, 244);
            canvas.fillSmoothRoundRect(169, 54, 56, 40, 9, shell_col);
            canvas.fillSmoothRoundRect(173, 59, 48, 30, 6, th.bg);
            if (hprev == MochiHelmet::GUNDAM) {
                canvas.fillTriangle(197, 54, 175, 43, 193, 54, th.warn);
                canvas.fillTriangle(197, 54, 219, 43, 201, 54, th.warn);
            } else if (hprev == MochiHelmet::NEKO) {
                canvas.fillTriangle(174, 54, 180, 42, 188, 54, shell_col);
                canvas.fillTriangle(206, 54, 214, 42, 220, 54, shell_col);
            }
            canvas.fillSmoothRoundRect(181, 67, 8, 12, 3, th.accent_secondary);
            canvas.fillSmoothRoundRect(205, 67, 8, 12, 3, th.accent_secondary);
        }
        canvas.setTextDatum(TL_DATUM);
        return;
    }

    // 3. INTERACTIVE COLOR MOCHI PET STAGE (240x135)
    uint16_t mood_glow = th.accent_secondary;
    uint16_t backdrop  = th.bg;
    switch (current_emote) {
        case MochiEmote::LOVE:
            mood_glow = th.accent_primary;
            backdrop = uiRgb565(24, 10, 28);
            break;
        case MochiEmote::ANGRY:
        case MochiEmote::FRUSTRATED:
            mood_glow = th.alert;
            backdrop = uiRgb565(24, 10, 14);
            break;
        case MochiEmote::SLEEPING:
        case MochiEmote::SLEEPY:
            mood_glow = uiRgb565(132, 168, 255);
            backdrop = uiRgb565(8, 12, 28);
            break;
        case MochiEmote::GUNDAM:
        case MochiEmote::DRIVING:
            mood_glow = uiRgb565(0, 228, 255);
            backdrop = uiRgb565(8, 16, 32);
            break;
        case MochiEmote::MUSIC:
        case MochiEmote::DIZZY:
            mood_glow = uiRgb565(204, 144, 255);
            backdrop = uiRgb565(16, 12, 32);
            break;
        default:
            mood_glow = th.accent_cute;
            break;
    }
    canvas.fillScreen(backdrop);
    canvas.fillSmoothCircle(120, 62, 62, th.bg_alt);

    int16_t cx = 120 + static_cast<int16_t>(head_lean * 2.0f);
    int16_t cy = 62 + static_cast<int16_t>(breath_phase * 2.0f);
    if (mini_play_active) {
        cy -= static_cast<int16_t>(fabsf(sinf(anim_timer * 12.0f)) * 7.0f);
    }

    // Helmet outer metallic/pastel shell
    uint16_t shell_col = th.card;
    uint16_t trim_col  = mood_glow;
    switch (current_helmet) {
        case MochiHelmet::CLASSIC:
            shell_col = uiRgb565(214, 226, 244);
            trim_col  = th.accent_secondary;
            canvas.fillSmoothRoundRect(cx - 72, cy - 38, 144, 76, 18, shell_col);
            canvas.fillRoundRect(cx - 14, cy - 42, 28, 6, 2, trim_col);
            break;
        case MochiHelmet::GUNDAM:
            shell_col = uiRgb565(238, 244, 254);
            trim_col  = uiRgb565(255, 212, 56);
            canvas.fillSmoothRoundRect(cx - 72, cy - 38, 144, 76, 14, shell_col);
            // RX-78 V-Fin Crest & red chin
            canvas.fillTriangle(cx - 6, cy - 38, cx - 44, cy - 54, cx - 14, cy - 34, trim_col);
            canvas.fillTriangle(cx + 6, cy - 38, cx + 44, cy - 54, cx + 14, cy - 34, trim_col);
            canvas.fillRoundRect(cx - 7, cy - 44, 14, 9, 2, th.good);
            canvas.fillRoundRect(cx - 10, cy + 36, 20, 8, 3, uiRgb565(236, 48, 72));
            break;
        case MochiHelmet::CYBER:
            shell_col = uiRgb565(28, 34, 62);
            trim_col  = th.accent_secondary;
            canvas.fillSmoothRoundRect(cx - 72, cy - 38, 144, 76, 10, shell_col);
            canvas.drawRoundRect(cx - 72, cy - 38, 144, 76, 10, th.accent_primary);
            break;
        case MochiHelmet::NEKO:
            shell_col = th.accent_primary;
            trim_col  = uiRgb565(255, 206, 228);
            canvas.fillTriangle(cx - 58, cy - 34, cx - 44, cy - 56, cx - 26, cy - 34, shell_col);
            canvas.fillTriangle(cx + 26, cy - 34, cx + 44, cy - 56, cx + 58, cy - 34, shell_col);
            canvas.fillTriangle(cx - 50, cy - 35, cx - 43, cy - 49, cx - 33, cy - 35, trim_col);
            canvas.fillTriangle(cx + 33, cy - 35, cx + 43, cy - 49, cx + 50, cy - 35, trim_col);
            canvas.fillSmoothRoundRect(cx - 72, cy - 38, 144, 76, 18, shell_col);
            break;
        case MochiHelmet::TACTICAL:
        default:
            shell_col = uiRgb565(26, 36, 34);
            trim_col  = th.good;
            canvas.fillSmoothRoundRect(cx - 72, cy - 38, 144, 76, 12, shell_col);
            canvas.drawFastHLine(cx - 78, cy, 10, th.good);
            canvas.drawFastHLine(cx + 68, cy, 10, th.good);
            break;
    }

    // Inner dark glass visor + curved top gloss reflection
    canvas.fillSmoothRoundRect(cx - 65, cy - 31, 130, 62, 13, th.bg);
    canvas.drawRoundRect(cx - 65, cy - 31, 130, 62, 13, trim_col);
    canvas.drawFastHLine(cx - 50, cy - 28, 100, uiRgb565(72, 92, 128));

    int16_t lx = cx - 34 + static_cast<int16_t>(pupil_dx * 2.2f);
    int16_t rx = cx + 34 + static_cast<int16_t>(pupil_dx * 2.2f);
    int16_t ey = cy - 6 + static_cast<int16_t>(pupil_dy * 1.8f);
    int16_t my = cy + 16;

    uint16_t eye_c = mood_glow;
    uint16_t blush_c = uiRgb565(255, 118, 168);
    uint16_t white_c = uiRgb565(255, 252, 255);

    auto drawHeart = [&](int16_t hx, int16_t hy, int16_t r, uint16_t col) {
        canvas.fillCircle(hx - r / 2, hy, r / 2 + 1, col);
        canvas.fillCircle(hx + r / 2, hy, r / 2 + 1, col);
        canvas.fillTriangle(hx - r - 1, hy + 1, hx + r + 1, hy + 1, hx, hy + r + 3, col);
    };

    if (is_blinking) {
        canvas.fillRoundRect(lx - 14, ey - 2, 28, 5, 2, eye_c);
        canvas.fillRoundRect(rx - 14, ey - 2, 28, 5, 2, eye_c);
    } else {
        switch (current_emote) {
            case MochiEmote::HAPPY:
            case MochiEmote::CONTENT:
            case MochiEmote::MUSIC:
                canvas.drawArc(lx, ey + 6, 12, 15, 195, 345, eye_c);
                canvas.drawArc(rx, ey + 6, 12, 15, 195, 345, eye_c);
                canvas.fillSmoothRoundRect(cx - 50, cy + 6, 16, 7, 3, blush_c);
                canvas.fillSmoothRoundRect(cx + 34, cy + 6, 16, 7, 3, blush_c);
                canvas.drawArc(cx, my - 4, 8, 10, 15, 165, white_c);
                break;

            case MochiEmote::LOVE: {
                int16_t hr = (heart_pulse > 1.1f) ? 10 : 8;
                drawHeart(lx, ey - 2, hr, th.accent_primary);
                drawHeart(rx, ey - 2, hr, th.accent_primary);
                canvas.fillSmoothRoundRect(cx - 50, cy + 7, 16, 7, 3, blush_c);
                canvas.fillSmoothRoundRect(cx + 34, cy + 7, 16, 7, 3, blush_c);
                canvas.drawArc(cx, my - 4, 8, 10, 15, 165, white_c);
                break;
            }

            case MochiEmote::LAUGH:
            case MochiEmote::EXCITED:
                canvas.drawLine(lx - 12, ey - 6, lx + 10, ey, eye_c);
                canvas.drawLine(lx - 12, ey + 6, lx + 10, ey, eye_c);
                if (current_emote == MochiEmote::EXCITED) {
                    canvas.fillSmoothCircle(rx, ey, 12, eye_c);
                    canvas.fillCircle(rx - 4, ey - 4, 3, white_c);
                } else {
                    canvas.drawLine(rx + 12, ey - 6, rx - 10, ey, eye_c);
                    canvas.drawLine(rx + 12, ey + 6, rx - 10, ey, eye_c);
                }
                canvas.fillArc(cx, my - 2, 0, 12, 0, 180, uiRgb565(255, 118, 148));
                break;

            case MochiEmote::ANGRY:
            case MochiEmote::FRUSTRATED:
                canvas.fillSmoothRoundRect(lx - 13, ey - 8, 26, 16, 5, th.alert);
                canvas.fillSmoothRoundRect(rx - 13, ey - 8, 26, 16, 5, th.alert);
                canvas.fillTriangle(lx - 15, ey - 12, lx + 16, ey - 2, lx + 16, ey - 12, th.bg);
                canvas.fillTriangle(rx + 15, ey - 12, rx - 16, ey - 2, rx - 16, ey - 12, th.bg);
                canvas.drawLine(cx - 10, my + 2, cx + 10, my + 2, white_c);
                if (current_emote == MochiEmote::FRUSTRATED) {
                    canvas.fillCircle(cx - 52, cy - 12, 4, th.accent_secondary);
                }
                break;

            case MochiEmote::SLEEPING:
            case MochiEmote::SLEEPY:
                canvas.fillRoundRect(lx - 13, ey + 2, 26, 4, 2, eye_c);
                canvas.fillRoundRect(rx - 13, ey + 2, 26, 4, 2, eye_c);
                if (current_emote == MochiEmote::SLEEPY) {
                    canvas.fillCircle(cx, my, 6, blush_c);
                } else {
                    canvas.drawFastHLine(cx - 8, my, 16, white_c);
                    canvas.setFont(&fonts::Font0);
                    canvas.setTextColor(uiRgb565(140, 180, 255));
                    canvas.drawString("z", cx + 38, cy - 16 - static_cast<int>(zzz_offset * 0.6f));
                    canvas.drawString("Z", cx + 50, cy - 26 - static_cast<int>(zzz_offset * 0.8f));
                }
                break;

            case MochiEmote::DIZZY:
                canvas.drawCircle(lx, ey, 11, th.warn);
                canvas.drawCircle(lx, ey, 5, th.accent_primary);
                canvas.drawCircle(rx, ey, 11, th.warn);
                canvas.drawCircle(rx, ey, 5, th.accent_primary);
                canvas.drawFastHLine(cx - 8, my, 16, white_c);
                {
                    int16_t s1x = cx + static_cast<int16_t>(cosf(star_orbit_angle) * 44.0f);
                    int16_t s1y = cy - 42 + static_cast<int16_t>(sinf(star_orbit_angle) * 6.0f);
                    canvas.fillCircle(s1x, s1y, 3, th.warn);
                    canvas.fillCircle(cx * 2 - s1x, s1y, 3, th.accent_secondary);
                }
                break;

            case MochiEmote::GUNDAM:
                canvas.fillSmoothRoundRect(lx - 15, ey - 5, 30, 11, 3, uiRgb565(0, 236, 255));
                canvas.fillSmoothRoundRect(rx - 15, ey - 5, 30, 11, 3, uiRgb565(0, 236, 255));
                canvas.drawFastHLine(cx - 46, my, 92, uiRgb565(100, 160, 220));
                break;

            default:
                // Big glossy capsule eyes
                canvas.fillSmoothRoundRect(lx - 13, ey - 14, 26, 28, 9, eye_c);
                canvas.fillSmoothRoundRect(rx - 13, ey - 14, 26, 28, 9, eye_c);
                canvas.fillCircle(lx - 5, ey - 7, 3, white_c);
                canvas.fillCircle(rx - 5, ey - 7, 3, white_c);
                canvas.fillSmoothRoundRect(cx - 48, cy + 8, 14, 6, 3, blush_c);
                canvas.fillSmoothRoundRect(cx + 34, cy + 8, 14, 6, 3, blush_c);
                canvas.drawArc(cx, my - 4, 7, 9, 20, 160, white_c);
                break;
        }
    }

    // Extra Mood Particles (Music Notes / Turbo Wind / Petting Hearts / Feeding Sushi / Play Star)
    if (current_emote == MochiEmote::MUSIC) {
        int16_t ny = cy - 10 - static_cast<int16_t>(note_float_y * 0.9f);
        canvas.fillCircle(cx + 54, ny, 4, th.accent_primary);
        canvas.drawFastVLine(cx + 58, ny - 12, 12, th.accent_primary);
        canvas.drawFastHLine(cx + 58, ny - 12, 6, th.accent_primary);
    } else if (current_emote == MochiEmote::DRIVING) {
        for (int i = 0; i < 4; i++) {
            int16_t wx = static_cast<int16_t>(wind_line_x[i] * 1.85f);
            canvas.drawFastHLine(wx, 18 + i * 24, 34, th.accent_secondary);
        }
    }

    if (feeding_active) {
        if (snack_x <= 68.0f && (chew_counter / 4) % 2 == 0) {
            canvas.fillCircle(cx, my, 8, uiRgb565(255, 118, 148));
        }
        int16_t sx = static_cast<int16_t>(snack_x * 1.85f);
        int16_t sy = static_cast<int16_t>(snack_y * 1.8f);
        canvas.fillSmoothRoundRect(sx - 10, sy - 6, 20, 12, 4, white_c); // Sushi rice
        canvas.fillSmoothRoundRect(sx - 11, sy - 9, 22, 6, 3, uiRgb565(255, 124, 82)); // Salmon
        canvas.fillRect(sx - 2, sy - 9, 4, 15, uiRgb565(24, 36, 32)); // Nori band
    }

    if (petting_active) {
        int16_t hx = cx - 32 + static_cast<int16_t>(sinf(anim_timer * 10.0f) * 10.0f);
        int16_t hy = cy - 42;
        drawHeart(hx, hy, 7, th.accent_primary);
        drawHeart(cx + 36, hy + 4, 6, th.warn);
    }

    if (mini_play_active) {
        int16_t px = cx + static_cast<int16_t>(cosf(anim_timer * 9.0f) * 52.0f);
        int16_t py = cy - 28 + static_cast<int16_t>(sinf(anim_timer * 14.0f) * 14.0f);
        canvas.fillCircle(px, py, 6, th.warn);
        canvas.fillCircle(px - 2, py - 2, 2, white_c);
    }

    // Top-left LV + Emote chip
    canvas.fillSmoothRoundRect(5, 4, 86, 15, 4, th.card);
    canvas.setFont(&fonts::Font0);
    canvas.setTextDatum(ML_DATUM);
    canvas.setTextColor(th.warn);
    char hdr[20];
    snprintf(hdr, sizeof(hdr), "LV.%u", friendship_level);
    canvas.drawString(hdr, 9, 11);
    canvas.setTextColor(mood_glow);
    canvas.drawString(getEmoteName(current_emote), 36, 11);

    // Bottom discoverable Action Bar
    canvas.fillSmoothRoundRect(6, 116, 228, 16, 5, th.card);
    canvas.setTextDatum(MC_DATUM);
    canvas.setTextColor(th.text_secondary);
    canvas.drawString("[OK]PET  [HOLD]FEED  [UP/DN]MOOD  [BACK]HUD", 120, 124);
    canvas.setTextDatum(TL_DATUM);
}
#endif
#endif

// -------------------------------------------------------------
// HEADLESS BUFFER RENDERING (For Host Automated Test Harness)
// -------------------------------------------------------------
void MochiPet::renderToBuffer(uint8_t* buffer, int width, int height) {
    if (!buffer || width <= 0 || height <= 0) return;
    memset(buffer, 0, (width * height) / 8);

    auto set_pixel = [buffer, width, height](int x, int y) {
        if (x >= 0 && x < width && y >= 0 && y < height) {
            int byte_idx = (y * (width / 8)) + (x / 8);
            buffer[byte_idx] |= (1 << (7 - (x % 8)));
        }
    };

    int16_t cx = 64 + static_cast<int16_t>(head_lean);
    int16_t cy = 32 + static_cast<int16_t>(breath_phase);

    // Draw helmet box outline
    for (int x = cx - 40; x <= cx + 40; x++) {
        set_pixel(x, cy - 20);
        set_pixel(x, cy + 20);
    }
    for (int y = cy - 20; y <= cy + 20; y++) {
        set_pixel(cx - 40, y);
        set_pixel(cx + 40, y);
    }

    int16_t lx = cx - 36 + static_cast<int16_t>(pupil_dx);
    int16_t rx = cx + 16 + static_cast<int16_t>(pupil_dx);
    int16_t ey = cy - 11 + static_cast<int16_t>(pupil_dy);

    switch (current_emote) {
        case MochiEmote::HAPPY:
            mochi_blit_mono(buffer, width, height, cx - 39 + static_cast<int16_t>(pupil_dx), ey + 3, MOCHI_EYE_HAPPY_L_W, MOCHI_EYE_HAPPY_L_H, mochi_eye_happy_l);
            mochi_blit_mono(buffer, width, height, cx + 13 + static_cast<int16_t>(pupil_dx), ey + 3, MOCHI_EYE_HAPPY_R_W, MOCHI_EYE_HAPPY_R_H, mochi_eye_happy_r);
            mochi_blit_mono(buffer, width, height, cx - 10, cy + 11, MOCHI_MOUTH_HAPPY_W, MOCHI_MOUTH_HAPPY_H, mochi_mouth_happy);
            break;
        case MochiEmote::LOVE:
            mochi_blit_mono(buffer, width, height, cx - 37 + static_cast<int16_t>(pupil_dx), ey + 3, MOCHI_EYE_LOVE_W, MOCHI_EYE_LOVE_H, mochi_eye_love);
            mochi_blit_mono(buffer, width, height, cx + 15 + static_cast<int16_t>(pupil_dx), ey + 3, MOCHI_EYE_LOVE_W, MOCHI_EYE_LOVE_H, mochi_eye_love);
            mochi_blit_mono(buffer, width, height, cx - 10, cy + 11, MOCHI_MOUTH_HAPPY_W, MOCHI_MOUTH_HAPPY_H, mochi_mouth_happy);
            break;
        case MochiEmote::LAUGH:
            mochi_blit_mono(buffer, width, height, cx - 38 + static_cast<int16_t>(pupil_dx), ey + 2, MOCHI_EYE_LAUGH_L_W, MOCHI_EYE_LAUGH_L_H, mochi_eye_laugh_l);
            mochi_blit_mono(buffer, width, height, cx + 14 + static_cast<int16_t>(pupil_dx), ey + 2, MOCHI_EYE_LAUGH_R_W, MOCHI_EYE_LAUGH_R_H, mochi_eye_laugh_r);
            mochi_blit_mono(buffer, width, height, cx - 12, cy + 11, MOCHI_MOUTH_LAUGH_W, MOCHI_MOUTH_LAUGH_H, mochi_mouth_laugh);
            break;
        case MochiEmote::ANGRY:
            mochi_blit_mono(buffer, width, height, cx - 38 + static_cast<int16_t>(pupil_dx), ey + 1, MOCHI_EYE_ANGRY_L_W, MOCHI_EYE_ANGRY_L_H, mochi_eye_angry_l);
            mochi_blit_mono(buffer, width, height, cx + 14 + static_cast<int16_t>(pupil_dx), ey + 1, MOCHI_EYE_ANGRY_R_W, MOCHI_EYE_ANGRY_R_H, mochi_eye_angry_r);
            mochi_blit_mono(buffer, width, height, cx - 8, cy + 12, MOCHI_MOUTH_ANGRY_W, MOCHI_MOUTH_ANGRY_H, mochi_mouth_angry);
            break;
        case MochiEmote::SLEEPY:
            mochi_blit_mono(buffer, width, height, lx, ey + 8, MOCHI_EYE_SLEEPY_W, MOCHI_EYE_SLEEPY_H, mochi_eye_sleepy);
            mochi_blit_mono(buffer, width, height, rx, ey + 8, MOCHI_EYE_SLEEPY_W, MOCHI_EYE_SLEEPY_H, mochi_eye_sleepy);
            mochi_blit_mono(buffer, width, height, cx - 8, cy + 9, MOCHI_MOUTH_YAWN_W, MOCHI_MOUTH_YAWN_H, mochi_mouth_yawn);
            break;
        case MochiEmote::SLEEPING:
            mochi_blit_mono(buffer, width, height, lx, ey + 11, MOCHI_EYE_BLINK_SLIT_W, MOCHI_EYE_BLINK_SLIT_H, mochi_eye_blink_slit);
            mochi_blit_mono(buffer, width, height, rx, ey + 11, MOCHI_EYE_BLINK_SLIT_W, MOCHI_EYE_BLINK_SLIT_H, mochi_eye_blink_slit);
            mochi_blit_mono(buffer, width, height, cx - 7, cy + 11, MOCHI_MOUTH_RESTING_W, MOCHI_MOUTH_RESTING_H, mochi_mouth_resting);
            break;
        case MochiEmote::DIZZY:
            mochi_blit_mono(buffer, width, height, cx - 37 + static_cast<int16_t>(pupil_dx), ey + 2, MOCHI_EYE_DIZZY_W, MOCHI_EYE_DIZZY_H, mochi_eye_dizzy);
            mochi_blit_mono(buffer, width, height, cx + 15 + static_cast<int16_t>(pupil_dx), ey + 2, MOCHI_EYE_DIZZY_W, MOCHI_EYE_DIZZY_H, mochi_eye_dizzy);
            mochi_blit_mono(buffer, width, height, cx - 7, cy + 11, MOCHI_MOUTH_RESTING_W, MOCHI_MOUTH_RESTING_H, mochi_mouth_resting);
            break;
        default:
            mochi_blit_mono(buffer, width, height, lx, ey, MOCHI_EYE_CAPSULE_W, MOCHI_EYE_CAPSULE_H, mochi_eye_capsule);
            mochi_blit_mono(buffer, width, height, rx, ey, MOCHI_EYE_CAPSULE_W, MOCHI_EYE_CAPSULE_H, mochi_eye_capsule);
            mochi_blit_mono(buffer, width, height, cx - 7, cy + 11, MOCHI_MOUTH_RESTING_W, MOCHI_MOUTH_RESTING_H, mochi_mouth_resting);
            break;
    }
}

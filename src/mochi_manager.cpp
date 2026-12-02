#include "mochi_manager.h"
#include "imu_manager.h"
#include "sound_manager.h"
#include <Preferences.h>
#include <algorithm>
#include <cmath>
#include <cstdio>

MochiManager mochiManager;

static Preferences mochiPrefs;

static const char* const MOCHI_EMOTE_NAMES[] = {
    "HAPPY", "LOVE", "LAUGH", "EXCITED", "RELAXED",
    "PROUD", "ANGRY", "CONFUSED", "SHY", "SLEEPING",
    "DIZZY", "DRIVING", "MUSIC", "GUNDAM"
};

static const char* const MOCHI_HELMET_NAMES[] = {
    "CLASSIC", "GUNDAM", "CYBER", "NEKO", "TACTICAL"
};

void MochiManager::begin() {
    if (mochiPrefs.begin("qwatch_mochi", true)) {
        uint8_t h = mochiPrefs.getUChar("helmet", static_cast<uint8_t>(MochiHelmet::HELMET_GUNDAM));
        if (h < static_cast<uint8_t>(MochiHelmet::HELMET_COUNT)) {
            helmet = static_cast<MochiHelmet>(h);
        }
        happiness = mochiPrefs.getUChar("happy", 88);
        level     = mochiPrefs.getUChar("lvl", 1);
        xp        = mochiPrefs.getUShort("xp", 0);
        mochiPrefs.end();
    }
}

void MochiManager::savePrefs() {
    if (mochiPrefs.begin("qwatch_mochi", false)) {
        mochiPrefs.putUChar("helmet", static_cast<uint8_t>(helmet));
        mochiPrefs.putUChar("happy", happiness);
        mochiPrefs.putUChar("lvl", level);
        mochiPrefs.putUShort("xp", xp);
        mochiPrefs.end();
    }
}

const char* MochiManager::getEmoteName() const {
    return MOCHI_EMOTE_NAMES[static_cast<uint8_t>(emote) % static_cast<uint8_t>(MochiEmote::MOCHI_COUNT)];
}

const char* MochiManager::getHelmetName() const {
    return MOCHI_HELMET_NAMES[static_cast<uint8_t>(helmet) % static_cast<uint8_t>(MochiHelmet::HELMET_COUNT)];
}

void MochiManager::pet() {
    happiness = static_cast<uint8_t>(std::min(100, happiness + 5));
    xp += 15;
    if (xp >= 100 && level < 10) {
        xp -= 100;
        level++;
    }
    pet_timer = 1.6f;
    override_timer = 2.0f;
    emote = MochiEmote::MOCHI_LOVE;
    idle_timer = 0.0f;
    soundManager.playLoveChime();
    savePrefs();
}

void MochiManager::nextEmote() {
    uint8_t next = (static_cast<uint8_t>(base_emote) + 1) % static_cast<uint8_t>(MochiEmote::MOCHI_COUNT);
    base_emote = static_cast<MochiEmote>(next);
    emote = base_emote;
    override_timer = 0.0f;
    idle_timer = 0.0f;
    if (emote == MochiEmote::MOCHI_GUNDAM) {
        soundManager.playGundamBeep();
    } else {
        soundManager.playHappyChirp();
    }
}

void MochiManager::nextHelmet() {
    uint8_t next = (static_cast<uint8_t>(helmet) + 1) % static_cast<uint8_t>(MochiHelmet::HELMET_COUNT);
    helmet = static_cast<MochiHelmet>(next);
    if (helmet == MochiHelmet::HELMET_GUNDAM) {
        soundManager.playGundamBeep();
    } else {
        soundManager.playNavSelect();
    }
    savePrefs();
}

void MochiManager::update(float dt) {
    anim_phase += dt;

    // Blink cycle
    blink_timer += dt;
    if (!blinking && blink_timer > 3.6f) {
        blinking = true;
        blink_timer = 0.0f;
    } else if (blinking && blink_timer > 0.14f) {
        blinking = false;
        blink_timer = 0.0f;
    }

    // IMU reactivity from onboard BMI270
    if (imuManager.isAvailable()) {
        float ax = imuManager.getAccelX();
        float ay = imuManager.getAccelY();
        float az = imuManager.getAccelZ();
        float mag = sqrtf(ax * ax + ay * ay + az * az);

        float target_dx = std::max(-10.0f, std::min(10.0f, -ay * 11.0f));
        float target_dy = std::max(-7.0f, std::min(7.0f, ax * 8.0f));
        pupil_dx += (target_dx - pupil_dx) * 0.25f;
        pupil_dy += (target_dy - pupil_dy) * 0.25f;

        if (mag > 2.25f && dizzy_timer <= 0.0f) {
            dizzy_timer = 2.6f;
            emote = MochiEmote::MOCHI_DIZZY;
            soundManager.playDizzySfx();
            idle_timer = 0.0f;
        }

        if (fabsf(imuManager.getGyroX()) > 15.0f || fabsf(imuManager.getGyroY()) > 15.0f) {
            idle_timer = 0.0f;
        } else {
            idle_timer += dt;
        }
    }

    if (pet_timer > 0.0f) pet_timer = std::max(0.0f, pet_timer - dt);
    if (dizzy_timer > 0.0f) {
        dizzy_timer = std::max(0.0f, dizzy_timer - dt);
        if (dizzy_timer <= 0.0f && override_timer <= 0.0f) {
            emote = base_emote;
        }
    }
    if (override_timer > 0.0f) {
        override_timer = std::max(0.0f, override_timer - dt);
        if (override_timer <= 0.0f && dizzy_timer <= 0.0f) {
            emote = base_emote;
        }
    }
}

void MochiManager::drawHelmet(M5Canvas& c, int cx, int cy, uint16_t accent) {
    // Visor screen frame (156x88 centered around cx, cy)
    int vx = cx - 78;
    int vy = cy - 42;
    int vw = 156;
    int vh = 86;

    switch (helmet) {
        case MochiHelmet::HELMET_GUNDAM: {
            uint16_t rx_blue  = c.color565(30, 110, 255);
            uint16_t rx_gold  = c.color565(255, 205, 0);
            uint16_t rx_red   = c.color565(240, 45, 55);
            uint16_t rx_green = c.color565(0, 255, 130);

            // Outer white mobile suit helmet shell
            c.drawRoundRect(vx - 3, vy - 3, vw + 6, vh + 6, 14, TFT_WHITE);
            c.drawRoundRect(vx, vy, vw, vh, 12, rx_blue);

            // V-fin gold crest
            c.fillTriangle(cx, vy - 2, cx - 44, vy - 18, cx - 10, vy - 6, rx_gold);
            c.fillTriangle(cx, vy - 2, cx + 44, vy - 18, cx + 10, vy - 6, rx_gold);
            c.fillRect(cx - 8, vy - 11, 16, 10, rx_red);
            c.fillRect(cx - 4, vy - 9, 8, 5, rx_green);

            // Cheek vents
            c.drawFastHLine(vx + 6, cy + 12, 12, TFT_LIGHTGREY);
            c.drawFastHLine(vx + 6, cy + 18, 12, TFT_LIGHTGREY);
            c.drawFastHLine(vx + vw - 18, cy + 12, 12, TFT_LIGHTGREY);
            c.drawFastHLine(vx + vw - 18, cy + 18, 12, TFT_LIGHTGREY);

            // Red chin block
            c.fillRoundRect(cx - 14, vy + vh - 3, 28, 7, 2, rx_red);
            break;
        }
        case MochiHelmet::HELMET_CYBER: {
            c.drawRoundRect(vx, vy, vw, vh, 8, accent);
            c.drawFastHLine(vx + 10, vy - 5, vw - 20, accent);
            c.drawFastVLine(vx - 5, vy + 12, vh - 24, accent);
            c.drawFastVLine(vx + vw + 5, vy + 12, vh - 24, accent);
            break;
        }
        case MochiHelmet::HELMET_NEKO: {
            uint16_t pink = c.color565(255, 110, 180);
            c.drawRoundRect(vx, vy, vw, vh, 16, TFT_WHITE);
            // Cat ears
            c.fillTriangle(cx - 56, vy, cx - 42, vy - 20, cx - 22, vy, TFT_WHITE);
            c.fillTriangle(cx - 50, vy - 2, cx - 42, vy - 14, cx - 29, vy - 2, pink);
            c.fillTriangle(cx + 22, vy, cx + 42, vy - 20, cx + 56, vy, TFT_WHITE);
            c.fillTriangle(cx + 29, vy - 2, cx + 42, vy - 14, cx + 50, vy - 2, pink);
            break;
        }
        case MochiHelmet::HELMET_TACTICAL: {
            uint16_t nvg = c.color565(0, 255, 120);
            c.drawRoundRect(vx, vy, vw, vh, 10, nvg);
            c.drawCircle(cx - 32, cy - 2, 24, c.color565(0, 90, 45));
            c.drawCircle(cx + 32, cy - 2, 24, c.color565(0, 90, 45));
            c.drawFastHLine(vx + 6, cy - 2, 10, nvg);
            c.drawFastHLine(vx + vw - 16, cy - 2, 10, nvg);
            break;
        }
        case MochiHelmet::HELMET_CLASSIC:
        default: {
            c.drawRoundRect(vx, vy, vw, vh, 18, TFT_WHITE);
            c.drawRoundRect(vx + 2, vy + 2, vw - 4, vh - 4, 16, accent);
            c.fillRoundRect(cx - 22, vy - 4, 44, 5, 2, TFT_WHITE);
            break;
        }
    }
}

void MochiManager::drawEyes(M5Canvas& c, int cx, int cy, uint16_t accent) {
    int lx = cx - 32 + static_cast<int>(pupil_dx);
    int rx = cx + 32 + static_cast<int>(pupil_dx);
    int ey = cy - 4 + static_cast<int>(pupil_dy);

    if (blinking && emote != MochiEmote::MOCHI_SLEEPING && emote != MochiEmote::MOCHI_DIZZY) {
        c.fillRect(lx - 11, ey - 1, 22, 3, TFT_WHITE);
        c.fillRect(rx - 11, ey - 1, 22, 3, TFT_WHITE);
        return;
    }

    switch (emote) {
        case MochiEmote::MOCHI_LOVE: {
            uint16_t heart_col = c.color565(255, 60, 100);
            int s = 8 + static_cast<int>(2.0f * sinf(anim_phase * 7.0f));
            for (int side = 0; side < 2; side++) {
                int hx = (side == 0) ? lx : rx;
                c.fillCircle(hx - s / 2, ey - 2, s / 2 + 1, heart_col);
                c.fillCircle(hx + s / 2, ey - 2, s / 2 + 1, heart_col);
                c.fillTriangle(hx - s - 1, ey, hx + s + 1, ey, hx, ey + s + 3, heart_col);
            }
            break;
        }
        case MochiEmote::MOCHI_LAUGH:
            // > <
            c.drawWideLine(lx - 10, ey - 7, lx + 4, ey, 3, TFT_WHITE);
            c.drawWideLine(lx + 4, ey, lx - 10, ey + 7, 3, TFT_WHITE);
            c.drawWideLine(rx + 10, ey - 7, rx - 4, ey, 3, TFT_WHITE);
            c.drawWideLine(rx - 4, ey, rx + 10, ey + 7, 3, TFT_WHITE);
            break;

        case MochiEmote::MOCHI_EXCITED:
            // > ^
            c.drawWideLine(lx - 10, ey - 7, lx + 4, ey, 3, TFT_WHITE);
            c.drawWideLine(lx + 4, ey, lx - 10, ey + 7, 3, TFT_WHITE);
            c.drawWideLine(rx - 9, ey + 4, rx, ey - 7, 3, TFT_WHITE);
            c.drawWideLine(rx, ey - 7, rx + 9, ey + 4, 3, TFT_WHITE);
            break;

        case MochiEmote::MOCHI_RELAXED:
        case MochiEmote::MOCHI_SLEEPING:
            c.drawWideLine(lx - 11, ey + 2, lx + 11, ey + 2, 3, accent);
            c.drawWideLine(rx - 11, ey + 2, rx + 11, ey + 2, 3, accent);
            break;

        case MochiEmote::MOCHI_ANGRY: {
            uint16_t red = c.color565(255, 50, 50);
            c.fillCircle(lx, ey + 2, 9, red);
            c.fillCircle(rx, ey + 2, 9, red);
            c.drawWideLine(lx - 12, ey - 10, lx + 10, ey - 4, 3, TFT_WHITE);
            c.drawWideLine(rx + 12, ey - 10, rx - 10, ey - 4, 3, TFT_WHITE);
            break;
        }
        case MochiEmote::MOCHI_DIZZY: {
            uint16_t yel = c.color565(255, 220, 0);
            c.drawCircle(lx, ey, 11, TFT_WHITE);
            c.drawCircle(lx, ey, 6, yel);
            c.drawCircle(rx, ey, 11, TFT_WHITE);
            c.drawCircle(rx, ey, 6, yel);
            int ox = static_cast<int>(10.0f * cosf(anim_phase * 8.0f));
            int oy = static_cast<int>(10.0f * sinf(anim_phase * 8.0f));
            c.fillCircle(lx + ox, ey + oy, 3, accent);
            c.fillCircle(rx - ox, ey - oy, 3, accent);
            break;
        }
        case MochiEmote::MOCHI_GUNDAM: {
            uint16_t vis = c.color565(0, 255, 130);
            c.fillTriangle(lx - 14, ey - 4, lx + 10, ey - 1, lx + 4, ey + 7, vis);
            c.fillTriangle(rx + 14, ey - 4, rx - 10, ey - 1, rx - 4, ey + 7, vis);
            break;
        }
        case MochiEmote::MOCHI_CONFUSED:
            c.fillCircle(lx, ey, 11, TFT_WHITE);
            c.fillCircle(rx, ey + 2, 6, TFT_WHITE);
            c.setFont(&fonts::Font2);
            c.setTextColor(TFT_YELLOW, TFT_BLACK);
            c.drawString("?", rx + 14, ey - 18);
            break;

        case MochiEmote::MOCHI_EMBARRASSED: {
            uint16_t pink = c.color565(255, 100, 160);
            c.fillCircle(lx, ey + 3, 8, TFT_WHITE);
            c.fillCircle(rx, ey + 3, 8, TFT_WHITE);
            c.drawLine(lx - 14, ey + 15, lx - 8, ey + 20, pink);
            c.drawLine(lx - 9, ey + 15, lx - 3, ey + 20, pink);
            c.drawLine(rx + 4, ey + 15, rx + 10, ey + 20, pink);
            c.drawLine(rx + 9, ey + 15, rx + 15, ey + 20, pink);
            break;
        }
        case MochiEmote::MOCHI_DRIVING:
            c.fillRoundRect(lx - 14, ey - 4, 28, 8, 3, accent);
            c.fillRoundRect(rx - 14, ey - 4, 28, 8, 3, accent);
            break;

        default: {
            // Classic glowing rounded Mochi eyes + cute blush
            c.fillCircle(lx, ey, 10, TFT_WHITE);
            c.fillCircle(rx, ey, 10, TFT_WHITE);
            c.fillCircle(lx - 3, ey - 3, 3, accent);
            c.fillCircle(rx - 3, ey - 3, 3, accent);
            uint16_t blush = c.color565(255, 110, 160);
            c.fillRoundRect(lx - 16, ey + 13, 12, 4, 2, blush);
            c.fillRoundRect(rx + 4, ey + 13, 12, 4, 2, blush);
            break;
        }
    }
}

void MochiManager::drawMouthAndFx(M5Canvas& c, int cx, int cy, uint16_t accent) {
    // Cute mouth
    if (emote == MochiEmote::MOCHI_HAPPY || emote == MochiEmote::MOCHI_LAUGH || emote == MochiEmote::MOCHI_LOVE) {
        c.fillRoundRect(cx - 8, cy + 16, 16, 4, 2, TFT_WHITE);
    } else if (emote == MochiEmote::MOCHI_PROUD) {
        c.drawWideLine(cx - 6, cy + 18, cx + 8, cy + 15, 2, TFT_WHITE);
    } else {
        c.fillRect(cx - 5, cy + 17, 10, 3, TFT_WHITE);
    }

    // Floating Zzz
    if (emote == MochiEmote::MOCHI_SLEEPING) {
        int zoff = static_cast<int>(fmodf(anim_phase * 14.0f, 22.0f));
        c.setFont(&fonts::Font2);
        c.setTextColor(accent, TFT_BLACK);
        c.drawString("Z", cx + 42, cy - 18 - zoff);
        c.drawString("z", cx + 52, cy - 26 - zoff);
    }

    // Floating musical notes
    if (emote == MochiEmote::MOCHI_MUSIC) {
        int dy = static_cast<int>(4.0f * sinf(anim_phase * 5.0f));
        c.setFont(&fonts::Font2);
        c.setTextColor(TFT_YELLOW, TFT_BLACK);
        c.drawString("*", cx - 58, cy - 28 + dy);
        c.drawString("*", cx + 52, cy - 24 - dy);
    }

    // Petting heart particle
    if (pet_timer > 0.0f) {
        int py = cy - 26 - static_cast<int>((1.6f - pet_timer) * 14.0f);
        uint16_t hc = c.color565(255, 70, 120);
        c.fillCircle(cx - 3, py, 3, hc);
        c.fillCircle(cx + 3, py, 3, hc);
        c.fillTriangle(cx - 6, py + 1, cx + 6, py + 1, cx, py + 8, hc);
    }
}

void MochiManager::render(M5Canvas& c, uint16_t accent) {
    int bounce = (emote == MochiEmote::MOCHI_HAPPY || emote == MochiEmote::MOCHI_EXCITED || emote == MochiEmote::MOCHI_MUSIC)
                     ? static_cast<int>(2.5f * sinf(anim_phase * 5.0f))
                     : 0;
    const int cx = 120;
    const int cy = 66 + bounce;

    drawHelmet(c, cx, cy, accent);
    drawEyes(c, cx, cy, accent);
    drawMouthAndFx(c, cx, cy, accent);

    // Subtle bottom status pill
    c.setFont(&fonts::Font0);
    c.setTextColor(accent, TFT_BLACK);
    c.setTextDatum(bottom_left);
    char info[48];
    snprintf(info, sizeof(info), "%s | %s", getHelmetName(), getEmoteName());
    c.drawString(info, 6, 132);

    c.setTextDatum(bottom_right);
    if (show_hud) {
        snprintf(info, sizeof(info), "LV%u  HP:%u%%", level, happiness);
    } else {
        snprintf(info, sizeof(info), "A:Pet/Helm  B:Mood");
    }
    c.drawString(info, 234, 132);
}

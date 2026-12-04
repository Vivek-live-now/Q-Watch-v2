#include "breakout.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>

static const QWatchAPI* g_api = NULL;

#define BRICK_ROWS 4
#define BRICK_COLS 8
#define TOTAL_BRICKS (BRICK_ROWS * BRICK_COLS)
#define BREAKOUT_SAVE_PATH "/apps/breakout.dat"

typedef struct {
    bool alive;
    uint8_t points;
} Brick;

static Brick s_bricks[BRICK_ROWS][BRICK_COLS];
static int   s_bricks_left = TOTAL_BRICKS;

static float s_paddle_x = 55.0f;
static float s_paddle_w = 18.0f;
static float s_ball_x = 64.0f;
static float s_ball_y = 48.0f;
static float s_ball_vx = 35.0f;
static float s_ball_vy = -45.0f;
static bool  s_ball_launched = false;

static int   s_score = 0;
static int   s_high_score = 0;
static int   s_lives = 3;
static bool  s_game_over = false;
static bool  s_level_clear = false;

static float s_neutral_roll = 0.0f;
static bool  s_tare_done = false;
static float s_btn_override_timer = 0.0f;

static const QAppHeader s_breakout_header = {
    .magic = QAPP_MAGIC,
    .api_version = QAPP_API_VERSION,
    .required_caps = (QAPP_CAP_DISPLAY | QAPP_CAP_BUTTONS | QAPP_CAP_MPU | QAPP_CAP_AUDIO | QAPP_CAP_RGB_LED | QAPP_CAP_STORAGE),
    .name = "Breakout 007",
    .version = "1.0.0",
    .author = "Q-Watch Lab",
    .required_psram = 2048,
    .init = breakout_init,
    .update = breakout_update,
    .render = breakout_render,
    .on_button = breakout_on_button,
    .teardown = breakout_teardown
};

const QAppHeader* get_breakout_header(void) {
    return &s_breakout_header;
}

static void load_high_score(void) {
    if (!g_api || !g_api->file_read) return;
    int saved = 0;
    int res = g_api->file_read(BREAKOUT_SAVE_PATH, &saved, sizeof(saved));
    if (res == (int)sizeof(saved) && saved >= 0 && saved < 1000000) {
        s_high_score = saved;
    }
}

static void save_high_score(void) {
    if (!g_api || !g_api->file_write) return;
    if (s_score > s_high_score) s_high_score = s_score;
    g_api->file_write(BREAKOUT_SAVE_PATH, &s_high_score, sizeof(s_high_score));
}

static void init_bricks(void) {
    s_bricks_left = TOTAL_BRICKS;
    for (int r = 0; r < BRICK_ROWS; r++) {
        for (int c = 0; c < BRICK_COLS; c++) {
            s_bricks[r][c].alive = true;
            s_bricks[r][c].points = (uint8_t)((BRICK_ROWS - r) * 10);
        }
    }
}

static void reset_ball(void) {
    s_ball_launched = false;
    s_ball_x = s_paddle_x + s_paddle_w * 0.5f;
    s_ball_y = 54.0f;
    s_ball_vx = 35.0f;
    s_ball_vy = -45.0f;
}

int breakout_init(const QWatchAPI* api) {
    if (!api) return QAPP_ERR_INVALID_PARAM;
    g_api = api;

    s_paddle_x = 55.0f;
    s_paddle_w = 18.0f;
    s_score = 0;
    s_lives = 3;
    s_game_over = false;
    s_level_clear = false;
    s_tare_done = false;
    s_btn_override_timer = 0.0f;

    load_high_score();
    init_bricks();
    reset_ball();

    if (g_api->set_led)   g_api->set_led(0, 70, 70); // Cyan LED
    if (g_api->play_tone) g_api->play_tone(523, 60);

    return QAPP_OK;
}

void breakout_update(float dt) {
    if (!g_api) return;
    if (dt <= 0.0f || dt > 0.2f) dt = 0.016f;

    if (!s_tare_done) {
        QTelemetry telem;
        g_api->get_telemetry(&telem);
        s_neutral_roll = telem.roll;
        s_tare_done = true;
    }

    if (s_game_over || s_level_clear) return;

    // Continuous button holding checks
    if (g_api->get_button_state) {
        uint8_t btns = g_api->get_button_state();
        if (btns & QBTN_UP) {
            s_paddle_x -= 60.0f * dt;
            s_btn_override_timer = 0.35f;
        }
        if (btns & QBTN_DOWN) {
            s_paddle_x += 60.0f * dt;
            s_btn_override_timer = 0.35f;
        }
    }

    if (s_btn_override_timer > 0.0f) {
        s_btn_override_timer -= dt;
    } else {
        // Rate-of-change (dy/dx via gyro rate) + proportional tilt fusion steering
        QTelemetry telem;
        g_api->get_telemetry(&telem);
        float d_roll = telem.roll - s_neutral_roll;
        const float DEADBAND = 2.5f;
        float prop_roll = 0.0f;
        if (fabsf(d_roll) > DEADBAND) {
            prop_roll = (d_roll > 0.0f ? (d_roll - DEADBAND) : (d_roll + DEADBAND));
        }
        float steer = (prop_roll * 1.5f) + (telem.gyro_x * 0.35f);
        if (fabsf(steer) > 1.0f) {
            s_paddle_x += steer * dt;
        }
    }

    // Clamp paddle to playfield boundaries
    if (s_paddle_x < 2.0f) s_paddle_x = 2.0f;
    if (s_paddle_x + s_paddle_w > 125.0f) s_paddle_x = 125.0f - s_paddle_w;

    if (!s_ball_launched) {
        s_ball_x = s_paddle_x + s_paddle_w * 0.5f;
        s_ball_y = 54.0f;
        return;
    }

    // Ball movement
    s_ball_x += s_ball_vx * dt;
    s_ball_y += s_ball_vy * dt;

    // Wall bounces
    if (s_ball_x <= 3.0f) {
        s_ball_x = 3.0f;
        s_ball_vx = -s_ball_vx;
        if (g_api->play_tone) g_api->play_tone(330, 15);
    }
    if (s_ball_x >= 124.0f) {
        s_ball_x = 124.0f;
        s_ball_vx = -s_ball_vx;
        if (g_api->play_tone) g_api->play_tone(330, 15);
    }
    if (s_ball_y <= 12.0f) {
        s_ball_y = 12.0f;
        s_ball_vy = -s_ball_vy;
        if (g_api->play_tone) g_api->play_tone(330, 15);
    }

    // Paddle collision
    if (s_ball_y >= 54.0f && s_ball_y <= 58.0f && s_ball_vy > 0.0f) {
        if (s_ball_x >= s_paddle_x - 1.0f && s_ball_x <= s_paddle_x + s_paddle_w + 1.0f) {
            s_ball_y = 54.0f;
            s_ball_vy = -s_ball_vy;

            // Angle deflection based on hit position relative to center of paddle
            float hit_offset = (s_ball_x - (s_paddle_x + s_paddle_w * 0.5f)) / (s_paddle_w * 0.5f);
            s_ball_vx = hit_offset * 50.0f;
            if (fabsf(s_ball_vx) < 15.0f) s_ball_vx = (s_ball_vx >= 0.0f) ? 15.0f : -15.0f;

            if (g_api->play_tone) g_api->play_tone(440, 20);
        }
    }

    // Bottom loss
    if (s_ball_y > 64.0f) {
        s_lives--;
        if (g_api->play_tone) g_api->play_tone(130, 150);
        if (g_api->set_led)   g_api->set_led(80, 0, 0); // Red
        if (s_lives <= 0) {
            s_game_over = true;
            save_high_score();
        } else {
            reset_ball();
        }
        return;
    }

    // Brick collisions
    // Bricks occupy x=6 to 122, y=14 to 34 (4 rows, 8 cols, each brick 14x4 px with 1px gap)
    for (int r = 0; r < BRICK_ROWS; r++) {
        for (int c = 0; c < BRICK_COLS; c++) {
            if (!s_bricks[r][c].alive) continue;

            int16_t bx = 6 + c * 15;
            int16_t by = 14 + r * 5;
            int16_t bw = 13;
            int16_t bh = 4;

            if (s_ball_x >= (float)bx && s_ball_x <= (float)(bx + bw) &&
                s_ball_y >= (float)by && s_ball_y <= (float)(by + bh)) {
                s_bricks[r][c].alive = false;
                s_bricks_left--;
                s_score += s_bricks[r][c].points;
                if (s_score > s_high_score) s_high_score = s_score;

                s_ball_vy = -s_ball_vy;

                uint16_t tone = 523 + (uint16_t)((BRICK_ROWS - r) * 150);
                if (g_api->play_tone) g_api->play_tone(tone, 25);

                if (s_bricks_left <= 0) {
                    s_level_clear = true;
                    if (g_api->play_tone) g_api->play_tone(1046, 200);
                    save_high_score();
                }
                return;
            }
        }
    }
}

static bool breakout_has_color(void) {
    return (g_api && g_api->api_version >= 2U && g_api->is_color_display && g_api->is_color_display() && g_api->color_clear);
}

static void breakout_render_color(void) {
    const uint16_t bg_c     = QRGB565(10, 14, 30);
    const uint16_t hud_bg   = QRGB565(18, 24, 50);
    const uint16_t frame_c  = QRGB565(96, 156, 255);
    const uint16_t paddle_c = QRGB565(0, 238, 255);
    const uint16_t ball_c   = QRGB565(255, 224, 96);
    const uint16_t text_c   = QRGB565(240, 248, 255);
    const uint16_t life_c   = QRGB565(255, 84, 118);
    static const uint16_t ROW_COLS[5] = {
        QRGB565(255, 86, 116),
        QRGB565(255, 162, 68),
        QRGB565(255, 220, 74),
        QRGB565(92, 238, 148),
        QRGB565(96, 206, 255)
    };

    g_api->color_clear(bg_c);
    g_api->color_rect(0, 0, 240, 18, hud_bg, true);
    g_api->color_line(0, 18, 239, 18, frame_c);

    char hud[32];
    snprintf(hud, sizeof(hud), "%04d  HI:%04d", s_score, s_high_score);
    g_api->color_text(8, 5, hud, text_c, text_c, 0);
    for (int l = 0; l < s_lives; l++) {
        g_api->color_circle(224 - l * 12, 9, 4, life_c, true);
    }

    g_api->color_round_rect(6, 20, 228, 112, 4, frame_c, false);

    // Bricks (scale 8 cols inside 8..232)
    for (int r = 0; r < BRICK_ROWS; r++) {
        uint16_t rc = ROW_COLS[r % 5];
        for (int c = 0; c < BRICK_COLS; c++) {
            if (!s_bricks[r][c].alive) continue;
            int16_t bx = (int16_t)(12 + c * 27);
            int16_t by = (int16_t)(26 + r * 10);
            g_api->color_round_rect(bx, by, 24, 8, 2, rc, true);
        }
    }

    // Paddle & Ball (map x: 0..128 -> 8..232, y: 10..64 -> 22..130)
    int16_t px = (int16_t)(8.0f + s_paddle_x * 1.75f);
    int16_t pw = (int16_t)(s_paddle_w * 1.75f);
    g_api->color_round_rect(px, 116, pw, 6, 3, paddle_c, true);

    int16_t bx = (int16_t)(8.0f + s_ball_x * 1.75f);
    int16_t by = (int16_t)(22.0f + (s_ball_y - 10.0f) * 2.0f);
    g_api->color_circle(bx, by, 3, ball_c, true);

    if (!s_ball_launched && !s_game_over && !s_level_clear) {
        g_api->color_round_rect(54, 88, 132, 20, 6, hud_bg, true);
        g_api->color_round_rect(54, 88, 132, 20, 6, paddle_c, false);
        g_api->color_text(74, 94, "[OK] TO SERVE", text_c, hud_bg, 0);
    } else if (s_game_over || s_level_clear) {
        uint16_t oc = s_game_over ? life_c : ROW_COLS[3];
        g_api->color_round_rect(42, 44, 156, 48, 8, hud_bg, true);
        g_api->color_round_rect(42, 44, 156, 48, 8, oc, false);
        g_api->color_text(s_game_over ? 76 : 58, 52, s_game_over ? "GAME OVER" : "STAGE CLEAR!", oc, hud_bg, 1);
        g_api->color_text(68, 72, s_game_over ? "[OK] TO RESTART" : "[OK] NEXT ROUND", text_c, hud_bg, 0);
    }

    g_api->color_flush();
}

void breakout_render(void) {
    if (!g_api) return;
    if (breakout_has_color()) {
        breakout_render_color();
        return;
    }
    g_api->clear_screen();

    // Top HUD
    char hud[32];
    snprintf(hud, sizeof(hud), "%04d HI:%04d  L:%d", s_score, s_high_score, s_lives);
    g_api->draw_string(2, 0, hud, 0);

    // Border frame
    g_api->draw_rect(0, 10, 128, 54, 1, false);

    // Draw Bricks
    for (int r = 0; r < BRICK_ROWS; r++) {
        for (int c = 0; c < BRICK_COLS; c++) {
            if (!s_bricks[r][c].alive) continue;
            int16_t bx = 6 + c * 15;
            int16_t by = 14 + r * 5;
            g_api->draw_rect(bx, by, 13, 4, 1, (r % 2 == 0));
        }
    }

    // Draw Paddle
    int16_t px = (int16_t)s_paddle_x;
    g_api->draw_rect(px, 57, (int16_t)s_paddle_w, 3, 1, true);

    // Draw Ball (2x2)
    int16_t bx = (int16_t)s_ball_x;
    int16_t by = (int16_t)s_ball_y;
    g_api->draw_rect(bx - 1, by - 1, 2, 2, 1, true);

    // Overlays
    if (!s_ball_launched && !s_game_over && !s_level_clear) {
        g_api->draw_string(32, 44, "[OK] TO SERVE", 0);
    } else if (s_game_over) {
        g_api->draw_rect(24, 20, 80, 24, 0, true);
        g_api->draw_rect(24, 20, 80, 24, 1, false);
        g_api->draw_string(36, 24, "GAME OVER", 0);
        g_api->draw_string(28, 33, "[OK] RESTART", 0);
    } else if (s_level_clear) {
        g_api->draw_rect(24, 20, 80, 24, 0, true);
        g_api->draw_rect(24, 20, 80, 24, 1, false);
        g_api->draw_string(30, 24, "LEVEL CLEARED!", 0);
        g_api->draw_string(28, 33, "[OK] NEXT ROUND", 0);
    }

    g_api->flush_display();
}

void breakout_on_button(uint8_t btn, QButtonEvent evt) {
    if (evt != QEVT_BTN_DOWN && evt != QEVT_BTN_SHORT_CLICK) return;

    if (btn == QBTN_CANCEL) {
        if (g_api && g_api->exit_app) g_api->exit_app();
        return;
    }

    if (s_game_over) {
        if (btn == QBTN_OK) breakout_init(g_api);
        return;
    }

    if (s_level_clear) {
        if (btn == QBTN_OK) {
            init_bricks();
            reset_ball();
            s_level_clear = false;
        }
        return;
    }

    if (btn == QBTN_OK) {
        if (!s_ball_launched) {
            s_ball_launched = true;
            if (g_api->play_tone) g_api->play_tone(660, 40);
        }
        return;
    }

    if (btn == QBTN_UP) {
        s_paddle_x -= 10.0f;
        s_btn_override_timer = 0.35f;
        if (g_api->play_tone) g_api->play_tone(350, 10);
    } else if (btn == QBTN_DOWN) {
        s_paddle_x += 10.0f;
        s_btn_override_timer = 0.35f;
        if (g_api->play_tone) g_api->play_tone(350, 10);
    }
}

void breakout_teardown(void) {
    if (g_api) {
        if (g_api->set_led)   g_api->set_led(0, 0, 0);
        if (g_api->stop_tone) g_api->stop_tone();
    }
    save_high_score();
    g_api = NULL;
}

int  breakout_get_score(void)       { return s_score; }
int  breakout_get_lives(void)       { return s_lives; }
int  breakout_get_bricks_left(void) { return s_bricks_left; }
bool breakout_is_game_over(void)    { return s_game_over; }

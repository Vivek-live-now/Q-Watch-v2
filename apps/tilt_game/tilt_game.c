#include "tilt_game.h"
#include <stdio.h>
#include <string.h>
#include <math.h>

static const QWatchAPI* g_api = NULL;

static float s_ball_x = 64.0f;
static float s_ball_y = 32.0f;
static float s_vel_x = 0.0f;
static float s_vel_y = 0.0f;
static int   s_score = 0;

static int16_t s_target_x = 30;
static int16_t s_target_y = 20;

// Unified calibration tare
static float s_neutral_roll = 0.0f;
static float s_neutral_pitch = 0.0f;
static bool  s_tare_calibrated = false;

static const QAppHeader s_tilt_game_header = {
    .magic = QAPP_MAGIC,
    .api_version = QAPP_API_VERSION,
    .required_caps = (QAPP_CAP_DISPLAY | QAPP_CAP_BUTTONS | QAPP_CAP_MPU | QAPP_CAP_AUDIO | QAPP_CAP_RGB_LED),
    .name = "Tilt Ball",
    .version = "1.0.0",
    .author = "007 Agent",
    .required_psram = 2048,
    .init = tilt_game_init,
    .update = tilt_game_update,
    .render = tilt_game_render,
    .on_button = tilt_game_on_button,
    .teardown = tilt_game_teardown
};

const QAppHeader* get_tilt_game_header(void) {
    return &s_tilt_game_header;
}

int tilt_game_init(const QWatchAPI* api) {
    if (!api) return QAPP_ERR_INVALID_PARAM;
    g_api = api;

    s_ball_x = 64.0f;
    s_ball_y = 32.0f;
    s_vel_x = 0.0f;
    s_vel_y = 0.0f;
    s_score = 0;
    s_target_x = 30;
    s_target_y = 20;
    s_neutral_roll = 0.0f;
    s_neutral_pitch = 0.0f;
    s_tare_calibrated = false;

    if (g_api->set_led) {
        g_api->set_led(0, 40, 0); // Green startup LED
    }
    return QAPP_OK;
}

void tilt_game_update(float dt) {
    if (!g_api) return;

    QTelemetry telem;
    memset(&telem, 0, sizeof(telem));
    g_api->get_telemetry(&telem);

    // Tare neutral wrist posture on first frame
    if (!s_tare_calibrated) {
        s_neutral_roll = telem.roll;
        s_neutral_pitch = telem.pitch;
        s_tare_calibrated = true;
    }

    float diff_roll = telem.roll - s_neutral_roll;
    float diff_pitch = telem.pitch - s_neutral_pitch;

    // Apply tight deadband so resting hand jitter does not drift ball
    const float DEADBAND = 2.0f;
    if (fabsf(diff_roll) < DEADBAND) diff_roll = 0.0f;
    else diff_roll = (diff_roll > 0.0f) ? (diff_roll - DEADBAND) : (diff_roll + DEADBAND);

    if (fabsf(diff_pitch) < DEADBAND) diff_pitch = 0.0f;
    else diff_pitch = (diff_pitch > 0.0f) ? (diff_pitch - DEADBAND) : (diff_pitch + DEADBAND);

    // Rate-of-change (dy/dx via gyro angular rate) + proportional tilt fusion
    // Roll moves X (+roll tilts right), Pitch moves Y (+pitch tilts down)
    float ax = (diff_roll * 0.12f) + (telem.gyro_x * 0.04f);
    float ay = (diff_pitch * 0.12f) + (telem.gyro_y * 0.04f);

    // Velocity update with active damping
    s_vel_x = (s_vel_x + ax * dt) * 0.94f;
    s_vel_y = (s_vel_y + ay * dt) * 0.94f;

    s_ball_x += s_vel_x;
    s_ball_y += s_vel_y;

    // Boundaries on 128x64 display
    if (s_ball_x < 4.0f) {
        s_ball_x = 4.0f;
        s_vel_x = -s_vel_x * 0.6f;
        if (g_api->play_tone) g_api->play_tone(400, 20);
    }
    if (s_ball_x > 123.0f) {
        s_ball_x = 123.0f;
        s_vel_x = -s_vel_x * 0.6f;
        if (g_api->play_tone) g_api->play_tone(400, 20);
    }
    if (s_ball_y < 4.0f) {
        s_ball_y = 4.0f;
        s_vel_y = -s_vel_y * 0.6f;
        if (g_api->play_tone) g_api->play_tone(400, 20);
    }
    if (s_ball_y > 59.0f) {
        s_ball_y = 59.0f;
        s_vel_y = -s_vel_y * 0.6f;
        if (g_api->play_tone) g_api->play_tone(400, 20);
    }

    // Target collision check (radius 4)
    float dx = s_ball_x - (float)s_target_x;
    float dy = s_ball_y - (float)s_target_y;
    if ((dx * dx + dy * dy) < 25.0f) {
        s_score++;
        if (g_api->play_tone) g_api->play_tone(1200, 60);
        if (g_api->set_led)   g_api->set_led(0, 0, 80); // Blue flash on score

        if (g_api->random_range) {
            s_target_x = (int16_t)g_api->random_range(12, 115);
            s_target_y = (int16_t)g_api->random_range(12, 52);
        } else {
            s_target_x = 64;
            s_target_y = 32;
        }
    }
}

static bool tilt_has_color(void) {
    return (g_api && g_api->api_version >= 2U && g_api->is_color_display && g_api->is_color_display() && g_api->color_clear);
}

void tilt_game_render(void) {
    if (!g_api) return;

    if (tilt_has_color()) {
        const uint16_t bg_c     = QRGB565(10, 16, 30);
        const uint16_t grid_c   = QRGB565(22, 34, 58);
        const uint16_t frame_c  = QRGB565(0, 224, 255);
        const uint16_t tgt_c    = QRGB565(72, 255, 156);
        const uint16_t ball_c   = QRGB565(255, 196, 68);
        const uint16_t hi_c     = QRGB565(255, 250, 220);
        const uint16_t hud_bg   = QRGB565(18, 28, 52);

        g_api->color_clear(bg_c);
        for (int gx = 30; gx < 240; gx += 30) g_api->color_line((int16_t)gx, 2, (int16_t)gx, 132, grid_c);
        for (int gy = 27; gy < 135; gy += 27) g_api->color_line(2, (int16_t)gy, 237, (int16_t)gy, grid_c);
        g_api->color_round_rect(2, 2, 236, 131, 6, frame_c, false);

        int16_t tx = (int16_t)(((int32_t)s_target_x * 236) / 128);
        int16_t ty = (int16_t)(((int32_t)s_target_y * 131) / 64);
        g_api->color_circle(tx, ty, 9, tgt_c, false);
        g_api->color_round_rect(tx - 4, ty - 4, 9, 9, 2, tgt_c, true);

        int16_t bx = (int16_t)((s_ball_x * 236.0f) / 128.0f);
        int16_t by = (int16_t)((s_ball_y * 131.0f) / 64.0f);
        g_api->color_circle(bx, by, 6, ball_c, true);
        g_api->color_circle(bx - 2, by - 2, 2, hi_c, true);

        char hud[24];
        snprintf(hud, sizeof(hud), "PTS:%d", s_score);
        g_api->color_round_rect(6, 5, 68, 16, 4, hud_bg, true);
        g_api->color_round_rect(6, 5, 68, 16, 4, frame_c, false);
        g_api->color_text(12, 9, hud, hi_c, hud_bg, 0);

        g_api->color_flush();
        return;
    }

    g_api->clear_screen();

    // Boundary frame
    g_api->draw_rect(0, 0, 128, 64, 1, false);

    // Target square
    g_api->draw_rect(s_target_x - 2, s_target_y - 2, 5, 5, 1, true);

    // Player ball circle
    g_api->draw_circle((int16_t)s_ball_x, (int16_t)s_ball_y, 3, 1, true);

    // HUD String
    char hud[16];
    snprintf(hud, sizeof(hud), "PTS:%d", s_score);
    g_api->draw_string(4, 2, hud, 0);

    g_api->flush_display();
}

void tilt_game_on_button(uint8_t btn, QButtonEvent evt) {
    if (evt == QEVT_BTN_DOWN || evt == QEVT_BTN_SHORT_CLICK) {
        if (btn == QBTN_OK) {
            // Recenter ball and re-tare resting angle
            s_ball_x = 64.0f;
            s_ball_y = 32.0f;
            s_vel_x = 0.0f;
            s_vel_y = 0.0f;
            s_tare_calibrated = false;
        } else if (btn == QBTN_CANCEL) {
            if (g_api && g_api->exit_app) g_api->exit_app();
        }
    }
}

void tilt_game_teardown(void) {
    if (g_api) {
        if (g_api->set_led)   g_api->set_led(0, 0, 0);
        if (g_api->stop_tone) g_api->stop_tone();
    }
    g_api = NULL;
}

float tilt_game_get_ball_x(void) { return s_ball_x; }
float tilt_game_get_ball_y(void) { return s_ball_y; }
int   tilt_game_get_score(void)  { return s_score; }

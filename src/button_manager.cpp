#include "button_manager.h"
#include "hw_config.h"
#if QWATCH_M5STICKS3 && !defined(HOST_TEST)
#include <M5Unified.h>
#include "sound_manager.h"
#include "power_manager.h"
#endif

ButtonManager btnManager;

ButtonManager::ButtonManager()
    : pending_combo(COMBO_EVT_NONE),
      woken_from_sleep(false),
      cancel_first_tap_time(0),
      cancel_waiting_for_double_tap(false) {
    buttons[BTN_ID_UP].pin     = BTN_UP;
    buttons[BTN_ID_OK].pin     = BTN_OK;
    buttons[BTN_ID_DN].pin     = BTN_DN;
    buttons[BTN_ID_CANCEL].pin = BTN_CANCEL;

    for (int i = 0; i < BTN_COUNT; i++) {
        buttons[i].current_state      = HIGH;
        buttons[i].last_state         = HIGH;
        buttons[i].last_debounce_time = 0;
        buttons[i].pressed_time       = 0;
        buttons[i].long_press_handled = false;
        buttons[i].last_repeat_time   = 0;
        buttons[i].pending_event      = BTN_EVT_NONE;
        buttons[i].combo_handled      = false;
    }

    m5_btn_a = {0, 0, 0, 0, false, false, false, false};
    m5_btn_b = {0, 0, 0, 0, false, false, false, false};
}

void ButtonManager::playHoldTick(uint16_t freq, uint16_t dur_ms) {
#if QWATCH_M5STICKS3 && !defined(HOST_TEST)
    if (M5.Speaker.isEnabled() &&
        soundManager.isButtonSoundsEnabled() &&
        !soundManager.isPlaying() &&
        !powerManager.isEcoAudioMuteEnabled()) {
        soundManager.playTone(freq, dur_ms);
    }
#else
    (void)freq;
    (void)dur_ms;
#endif
}

void ButtonManager::absorbHeldButtons() {
#if QWATCH_M5STICKS3 && !defined(HOST_TEST) && !QWATCH_ENABLE_HAT_ROCKER
    if (digitalRead(M5_BTN_A_PIN) == LOW || M5.BtnA.isPressed()) {
        m5_btn_a.ignore_until_release = true;
        m5_btn_a.stage = 0;
        m5_btn_a.tap_hold_mode = false;
        m5_btn_a.tap_hold_long_fired = false;
        m5_btn_a.combo_consumed = false;
    }
    if (digitalRead(M5_BTN_B_PIN) == LOW || M5.BtnB.isPressed()) {
        m5_btn_b.ignore_until_release = true;
        m5_btn_b.stage = 0;
        m5_btn_b.tap_hold_mode = false;
        m5_btn_b.tap_hold_long_fired = false;
        m5_btn_b.combo_consumed = false;
    }
#endif
}

void ButtonManager::begin() {
#if defined(HOST_TEST)
    return;
#elif QWATCH_M5STICKS3
#if QWATCH_ENABLE_HAT_ROCKER
    pinMode(BTN_UP, INPUT_PULLUP);
    pinMode(BTN_OK, INPUT_PULLUP);
    pinMode(BTN_DN, INPUT_PULLUP);
    pinMode(BTN_CANCEL, INPUT_PULLUP);
#endif
    esp_sleep_wakeup_cause_t wakeup_reason = esp_sleep_get_wakeup_cause();
    if (wakeup_reason == ESP_SLEEP_WAKEUP_EXT0 || wakeup_reason == ESP_SLEEP_WAKEUP_EXT1 || wakeup_reason == ESP_SLEEP_WAKEUP_ULP) {
        woken_from_sleep = true;
#if QWATCH_ENABLE_HAT_ROCKER
        buttons[BTN_ID_CANCEL].current_state = LOW;
        buttons[BTN_ID_CANCEL].last_state = LOW;
        buttons[BTN_ID_CANCEL].pressed_time = millis() - LONG_PRESS_MS - 1;
        buttons[BTN_ID_CANCEL].long_press_handled = true;
#else
        absorbHeldButtons();
#endif
    }
#else
    pinMode(BTN_UP, INPUT_PULLUP);
    pinMode(BTN_OK, INPUT_PULLUP);
    pinMode(BTN_DN, INPUT_PULLUP);
    pinMode(BTN_CANCEL, INPUT_PULLUP);

    esp_sleep_wakeup_cause_t wakeup_reason = esp_sleep_get_wakeup_cause();
    if (wakeup_reason == ESP_SLEEP_WAKEUP_EXT0 || wakeup_reason == ESP_SLEEP_WAKEUP_EXT1 || wakeup_reason == ESP_SLEEP_WAKEUP_ULP) {
        woken_from_sleep = true;
        buttons[BTN_ID_CANCEL].current_state = LOW;
        buttons[BTN_ID_CANCEL].last_state = LOW;
        buttons[BTN_ID_CANCEL].pressed_time = millis() - LONG_PRESS_MS - 1;
        buttons[BTN_ID_CANCEL].long_press_handled = true;
    }
#endif
}

void ButtonManager::updateM5Button(bool is_pressed, bool was_pressed, bool was_released,
                                   uint32_t now, ButtonID short_id, ButtonID hold_id, M5BtnState& st) {
    if (st.ignore_until_release) {
        if (!is_pressed || was_released) {
            st.ignore_until_release = false;
        }
        buttons[short_id].current_state = HIGH;
        buttons[hold_id].current_state  = HIGH;
        return;
    }

    if (was_pressed) {
        st.down_ms = now;
        st.stage = 0;
        st.combo_consumed = false;
        st.tap_hold_mode = (st.last_tap_release_ms != 0 && (now - st.last_tap_release_ms <= M5_TAP_HOLD_WINDOW_MS));
        st.tap_hold_long_fired = false;
        st.last_repeat_ms = 0;
    }

    if (is_pressed && !st.combo_consumed) {
        uint32_t held = now - st.down_ms;
        if (st.tap_hold_mode) {
            if (!st.tap_hold_long_fired && held >= M5_OK_HOLD_MS) {
                st.tap_hold_long_fired = true;
                st.last_repeat_ms = now;
                if (buttons[short_id].pending_event == BTN_EVT_NONE) {
                    buttons[short_id].pending_event = BTN_EVT_LONG_PRESS;
                }
                playHoldTick(2200, 10);
            } else if (st.tap_hold_long_fired && (now - st.last_repeat_ms >= REPEAT_DELAY_MS)) {
                st.last_repeat_ms = now;
                if (buttons[short_id].pending_event == BTN_EVT_NONE) {
                    buttons[short_id].pending_event = BTN_EVT_REPEAT;
                }
            }
        } else {
            if (st.stage == 0 && held >= M5_OK_HOLD_MS) {
                st.stage = 1;
                playHoldTick(2200, 10);
            } else if (st.stage == 1 && held >= M5_LONG_HOLD_MS) {
                st.stage = 2;
                if (buttons[hold_id].pending_event == BTN_EVT_NONE) {
                    buttons[hold_id].pending_event = BTN_EVT_LONG_PRESS;
                }
                playHoldTick(2900, 14);
            }
        }
    }

    if (was_released) {
        if (!st.combo_consumed) {
            if (st.tap_hold_mode) {
                if (!st.tap_hold_long_fired) {
                    if (buttons[short_id].pending_event == BTN_EVT_NONE) {
                        buttons[short_id].pending_event = BTN_EVT_SHORT_PRESS;
                    }
                    st.last_tap_release_ms = now ? now : 1;
                } else {
                    st.last_tap_release_ms = 0;
                }
            } else {
                if (st.stage == 0) {
                    if (buttons[short_id].pending_event == BTN_EVT_NONE) {
                        buttons[short_id].pending_event = BTN_EVT_SHORT_PRESS;
                    }
                    st.last_tap_release_ms = now ? now : 1;
                } else if (st.stage == 1) {
                    if (buttons[hold_id].pending_event == BTN_EVT_NONE) {
                        buttons[hold_id].pending_event = BTN_EVT_SHORT_PRESS;
                    }
                    st.last_tap_release_ms = 0;
                } else {
                    // stage == 2 already emitted hold_id BTN_EVT_LONG_PRESS at 1100ms
                    st.last_tap_release_ms = 0;
                }
            }
        } else {
            st.last_tap_release_ms = 0;
        }
        st.stage = 0;
        st.tap_hold_mode = false;
        st.tap_hold_long_fired = false;
        st.combo_consumed = false;
    }

    bool active = is_pressed && !was_released && !st.combo_consumed;
    buttons[short_id].current_state = (active && (st.tap_hold_mode || st.stage == 0)) ? LOW : HIGH;
    buttons[hold_id].current_state  = (active && !st.tap_hold_mode && st.stage >= 1) ? LOW : HIGH;
}

void ButtonManager::updateHardwareButtons() {
#ifndef HOST_TEST
    for (int i = 0; i < BTN_COUNT; i++) {
        bool reading = digitalRead(buttons[i].pin);
        if (reading != buttons[i].last_state) {
            buttons[i].last_debounce_time = millis();
        }
        if ((millis() - buttons[i].last_debounce_time) > DEBOUNCE_DELAY_MS) {
            if (reading != buttons[i].current_state) {
                buttons[i].current_state = reading;
                if (buttons[i].current_state == LOW) {
                    buttons[i].pressed_time = millis();
                    buttons[i].long_press_handled = false;
                    buttons[i].combo_handled = false;
                    buttons[i].last_repeat_time = millis() + LONG_PRESS_MS;
                } else {
                    if (!buttons[i].long_press_handled && !buttons[i].combo_handled) {
                        uint32_t duration = millis() - buttons[i].pressed_time;
                        if (duration > DEBOUNCE_DELAY_MS && duration < LONG_PRESS_MS) {
                            if (i == BTN_ID_CANCEL) {
                                uint32_t now = millis();
                                if (cancel_waiting_for_double_tap && (now - cancel_first_tap_time <= DOUBLE_TAP_WINDOW_MS)) {
                                    buttons[BTN_ID_CANCEL].pending_event = BTN_EVT_DOUBLE_TAP;
                                    cancel_waiting_for_double_tap = false;
                                } else {
                                    cancel_first_tap_time = now;
                                    cancel_waiting_for_double_tap = true;
                                }
                            } else if (buttons[i].pending_event == BTN_EVT_NONE) {
                                buttons[i].pending_event = BTN_EVT_SHORT_PRESS;
                            }
                        }
                    }
                }
            } else if (buttons[i].current_state == LOW) {
                uint32_t duration = millis() - buttons[i].pressed_time;
                if (!buttons[i].long_press_handled && !buttons[i].combo_handled && duration >= LONG_PRESS_MS) {
                    if (buttons[i].pending_event == BTN_EVT_NONE) {
                        buttons[i].pending_event = BTN_EVT_LONG_PRESS;
                    }
                    buttons[i].long_press_handled = true;
                }
                if (buttons[i].long_press_handled && (millis() - buttons[i].last_repeat_time >= REPEAT_DELAY_MS)) {
                    if ((i == BTN_ID_UP || i == BTN_ID_DN) && buttons[i].pending_event == BTN_EVT_NONE) {
                        buttons[i].pending_event = BTN_EVT_REPEAT;
                        buttons[i].last_repeat_time = millis();
                    }
                }
            }
        }
        buttons[i].last_state = reading;
    }

    if (buttons[BTN_ID_CANCEL].current_state == LOW && !buttons[BTN_ID_CANCEL].combo_handled) {
        if (buttons[BTN_ID_UP].current_state == LOW && !buttons[BTN_ID_UP].combo_handled) {
            pending_combo = COMBO_EVT_CANCEL_UP;
            buttons[BTN_ID_CANCEL].combo_handled = true;
            buttons[BTN_ID_UP].combo_handled = true;
        } else if (buttons[BTN_ID_OK].current_state == LOW && !buttons[BTN_ID_OK].combo_handled) {
            pending_combo = COMBO_EVT_CANCEL_OK;
            buttons[BTN_ID_CANCEL].combo_handled = true;
            buttons[BTN_ID_OK].combo_handled = true;
        } else if (buttons[BTN_ID_DN].current_state == LOW && !buttons[BTN_ID_DN].combo_handled) {
            pending_combo = COMBO_EVT_CANCEL_DN;
            buttons[BTN_ID_CANCEL].combo_handled = true;
            buttons[BTN_ID_DN].combo_handled = true;
        }
    }

    if (cancel_waiting_for_double_tap && (millis() - cancel_first_tap_time > DOUBLE_TAP_WINDOW_MS)) {
        if (buttons[BTN_ID_CANCEL].pending_event == BTN_EVT_NONE) {
            buttons[BTN_ID_CANCEL].pending_event = BTN_EVT_SHORT_PRESS;
        }
        cancel_waiting_for_double_tap = false;
    }
#endif
}

void ButtonManager::processM5Inputs(bool a_pressed, bool a_was_pressed, bool a_was_released,
                                    bool b_pressed, bool b_was_pressed, bool b_was_released,
                                    uint32_t now_ms) {
    bool combo_triggered = (a_was_pressed && b_pressed && !m5_btn_a.ignore_until_release && !m5_btn_b.ignore_until_release) ||
                           (b_was_pressed && a_pressed && !m5_btn_a.ignore_until_release && !m5_btn_b.ignore_until_release);

    updateM5Button(a_pressed, a_was_pressed, a_was_released, now_ms, BTN_ID_UP, BTN_ID_OK, m5_btn_a);
    updateM5Button(b_pressed, b_was_pressed, b_was_released, now_ms, BTN_ID_DN, BTN_ID_CANCEL, m5_btn_b);

    if (combo_triggered) {
        pending_combo = COMBO_EVT_CANCEL_OK;
        m5_btn_a.combo_consumed = true;
        m5_btn_b.combo_consumed = true;
        m5_btn_a.tap_hold_mode = false;
        m5_btn_b.tap_hold_mode = false;
        buttons[BTN_ID_UP].current_state = HIGH;
        buttons[BTN_ID_OK].current_state = HIGH;
        buttons[BTN_ID_DN].current_state = HIGH;
        buttons[BTN_ID_CANCEL].current_state = HIGH;
    }
}

#ifdef HOST_TEST
void ButtonManager::processM5InputsForTest(bool a_pressed, bool a_was_pressed, bool a_was_released,
                                           bool b_pressed, bool b_was_pressed, bool b_was_released,
                                           uint32_t now_ms) {
    processM5Inputs(a_pressed, a_was_pressed, a_was_released,
                    b_pressed, b_was_pressed, b_was_released, now_ms);
}
#endif

void ButtonManager::loop() {
#ifdef HOST_TEST
    return;
#elif QWATCH_M5STICKS3
#if QWATCH_ENABLE_HAT_ROCKER
    // Top Hat2-Bus 3-way rocker (UP=1, OK=8, DN=2) + onboard M5.BtnB (GPIO 12) as CANCEL
    updateHardwareButtons();
#else
    // Onboard M5.BtnA (front, GPIO 11) & M5.BtnB (side, GPIO 12) zero-solder Option A routing:
    //   BtnA <450ms -> UP (SHORT), 450..1099ms -> OK (SHORT on release), >=1100ms -> OK (LONG_PRESS)
    //   BtnB <450ms -> DN (SHORT), 450..1099ms -> CANCEL (SHORT on release), >=1100ms -> CANCEL (LONG_PRESS)
    //   Tap-and-hold on BtnA/BtnB -> UP/DN LONG_PRESS (@450ms) + REPEAT (every 300ms)
    //   Holding BtnB + clicking BtnA (or simultaneous chord) -> COMBO_EVT_CANCEL_OK
    processM5Inputs(M5.BtnA.isPressed(), M5.BtnA.wasPressed(), M5.BtnA.wasReleased(),
                    M5.BtnB.isPressed(), M5.BtnB.wasPressed(), M5.BtnB.wasReleased(),
                    millis());
#endif
#else
    updateHardwareButtons();
#endif
}

ButtonEvent ButtonManager::getEvent(ButtonID id) {
    ButtonEvent evt = buttons[id].pending_event;
    buttons[id].pending_event = BTN_EVT_NONE;
    return evt;
}

ButtonEvent ButtonManager::peekEvent(ButtonID id) const {
    if (id < BTN_COUNT) {
        return buttons[id].pending_event;
    }
    return BTN_EVT_NONE;
}

bool ButtonManager::hasAnyEvent() const {
    if (pending_combo != COMBO_EVT_NONE) return true;
    for (int i = 0; i < BTN_COUNT; i++) {
        if (buttons[i].pending_event != BTN_EVT_NONE) return true;
    }
    return false;
}

void ButtonManager::flushEvents() {
    pending_combo = COMBO_EVT_NONE;
    for (int i = 0; i < BTN_COUNT; i++) {
        buttons[i].pending_event = BTN_EVT_NONE;
    }
}

ComboEvent ButtonManager::getComboEvent() {
    ComboEvent evt = pending_combo;
    pending_combo = COMBO_EVT_NONE;
    return evt;
}

void ButtonManager::injectEvent(ButtonID id, ButtonEvent evt) {
    if (id < BTN_COUNT) {
        buttons[id].pending_event = evt;
    }
}

bool ButtonManager::isPressed(ButtonID id) const {
    if (id < 0 || id >= BTN_COUNT) return false;
    return buttons[id].current_state == LOW;
}

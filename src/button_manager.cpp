#include "button_manager.h"
#include "hw_config.h"
#if QWATCH_M5STICKS3
#include <M5Unified.h>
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
}

void ButtonManager::begin() {
#if QWATCH_M5STICKS3
#if QWATCH_ENABLE_HAT_ROCKER
    pinMode(BTN_UP, INPUT_PULLUP);
    pinMode(BTN_OK, INPUT_PULLUP);
    pinMode(BTN_DN, INPUT_PULLUP);
#endif
    esp_sleep_wakeup_cause_t wakeup_reason = esp_sleep_get_wakeup_cause();
    if (wakeup_reason == ESP_SLEEP_WAKEUP_EXT0 || wakeup_reason == ESP_SLEEP_WAKEUP_EXT1 || wakeup_reason == ESP_SLEEP_WAKEUP_ULP) {
        woken_from_sleep = true;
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

void ButtonManager::loop() {
#if QWATCH_M5STICKS3
    // Onboard M5.BtnA (front) & M5.BtnB (side) zero-solder routing:
    //   BtnA short -> UP,  BtnA long (>= 550ms) -> OK (short)
    //   BtnB short -> DN,  BtnB long (>= 550ms) -> CANCEL (short)
    //   Holding BtnB + clicking BtnA -> COMBO_EVT_CANCEL_OK
    static bool btnA_long_fired = false;
    static bool btnB_long_fired = false;
    static uint32_t btnA_down_ms = 0;
    static uint32_t btnB_down_ms = 0;
    const uint32_t M5_LONG_MS = 550;

    bool raw_a = M5.BtnA.isPressed();
    bool raw_b = M5.BtnB.isPressed();

    if (M5.BtnA.wasPressed()) {
        btnA_down_ms = millis();
        btnA_long_fired = false;
        if (raw_b) {
            pending_combo = COMBO_EVT_CANCEL_OK;
            btnB_long_fired = true;
            btnA_long_fired = true;
        }
    }
    if (raw_a && !btnA_long_fired && (millis() - btnA_down_ms >= M5_LONG_MS)) {
        btnA_long_fired = true;
        if (buttons[BTN_ID_OK].pending_event == BTN_EVT_NONE) {
            buttons[BTN_ID_OK].pending_event = BTN_EVT_SHORT_PRESS;
        }
    }
    if (M5.BtnA.wasReleased()) {
        if (!btnA_long_fired && buttons[BTN_ID_UP].pending_event == BTN_EVT_NONE) {
            buttons[BTN_ID_UP].pending_event = BTN_EVT_SHORT_PRESS;
        }
        btnA_long_fired = false;
    }

    if (M5.BtnB.wasPressed()) {
        btnB_down_ms = millis();
        btnB_long_fired = false;
    }
    if (raw_b && !btnB_long_fired && (millis() - btnB_down_ms >= M5_LONG_MS)) {
        btnB_long_fired = true;
        if (buttons[BTN_ID_CANCEL].pending_event == BTN_EVT_NONE) {
            buttons[BTN_ID_CANCEL].pending_event = BTN_EVT_SHORT_PRESS;
        }
    }
    if (M5.BtnB.wasReleased()) {
        if (!btnB_long_fired && buttons[BTN_ID_DN].pending_event == BTN_EVT_NONE) {
            buttons[BTN_ID_DN].pending_event = BTN_EVT_SHORT_PRESS;
        }
        btnB_long_fired = false;
    }

    buttons[BTN_ID_UP].current_state     = raw_a ? LOW : HIGH;
    buttons[BTN_ID_DN].current_state     = raw_b ? LOW : HIGH;
    buttons[BTN_ID_OK].current_state     = (raw_a && btnA_long_fired) ? LOW : HIGH;
    buttons[BTN_ID_CANCEL].current_state = (raw_b && btnB_long_fired) ? LOW : HIGH;

#if QWATCH_ENABLE_HAT_ROCKER
    for (int i = 0; i < 3; i++) {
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
                    buttons[i].last_repeat_time = millis() + LONG_PRESS_MS;
                } else if (!buttons[i].long_press_handled) {
                    uint32_t duration = millis() - buttons[i].pressed_time;
                    if (duration > DEBOUNCE_DELAY_MS && duration < LONG_PRESS_MS) {
                        if (buttons[i].pending_event == BTN_EVT_NONE) {
                            buttons[i].pending_event = BTN_EVT_SHORT_PRESS;
                        }
                    }
                }
            } else if (buttons[i].current_state == LOW) {
                uint32_t duration = millis() - buttons[i].pressed_time;
                if (!buttons[i].long_press_handled && duration >= LONG_PRESS_MS) {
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
#endif
#else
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

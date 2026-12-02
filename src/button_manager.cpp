#include "button_manager.h"
#include "hw_config.h"
#include <M5Unified.h>

ButtonManager btnManager;

void ButtonManager::begin() {
    flushEvents();
    btnA_long_fired = false;
    btnB_long_fired = false;

#if QWATCH_ENABLE_HAT_ROCKER
    hat_pins[0] = { QWatchV2::PIN_BTN_UP,   HIGH, HIGH, 0, 0, false, BTN_ID_UP };
    hat_pins[1] = { QWatchV2::PIN_BTN_OK,   HIGH, HIGH, 0, 0, false, BTN_ID_OK };
    hat_pins[2] = { QWatchV2::PIN_BTN_DOWN, HIGH, HIGH, 0, 0, false, BTN_ID_DN };
    for (int i = 0; i < 3; i++) {
        pinMode(hat_pins[i].pin, INPUT_PULLUP);
    }
#endif
}

void ButtonManager::update() {
    // 1. Onboard M5StickS3 buttons (zero soldering; M5.update() called in main loop)
    if (M5.BtnA.pressedFor(LONG_PRESS_MS)) {
        if (!btnA_long_fired) {
            btnA_long_fired = true;
            pending[BTN_ID_OK] = BTN_EVT_SHORT_PRESS;
        }
    } else if (M5.BtnA.wasReleased()) {
        if (!btnA_long_fired) {
            pending[BTN_ID_UP] = BTN_EVT_SHORT_PRESS;
        }
        btnA_long_fired = false;
    }

    if (M5.BtnB.pressedFor(LONG_PRESS_MS)) {
        if (!btnB_long_fired) {
            btnB_long_fired = true;
            pending[BTN_ID_CANCEL] = BTN_EVT_SHORT_PRESS;
        }
    } else if (M5.BtnB.wasReleased()) {
        if (!btnB_long_fired) {
            pending[BTN_ID_DN] = BTN_EVT_SHORT_PRESS;
        }
        btnB_long_fired = false;
    }

#if QWATCH_ENABLE_HAT_ROCKER
    // 2. Optional Top Hat2-Bus 3-way rocker (GPIO 1, 8, 2)
    uint32_t now = millis();
    for (int i = 0; i < 3; i++) {
        HatPinState& h = hat_pins[i];
        bool raw = digitalRead(h.pin);
        if (raw != h.last_raw) {
            h.last_debounce_ms = now;
        }
        if ((now - h.last_debounce_ms) > DEBOUNCE_MS) {
            if (raw != h.stable_state) {
                h.stable_state = raw;
                if (h.stable_state == LOW) {
                    h.pressed_ms = now;
                    h.long_fired = false;
                } else {
                    if (!h.long_fired && (now - h.pressed_ms) < LONG_PRESS_MS) {
                        pending[h.id] = BTN_EVT_SHORT_PRESS;
                    }
                }
            } else if (h.stable_state == LOW && !h.long_fired && (now - h.pressed_ms) >= LONG_PRESS_MS) {
                h.long_fired = true;
                pending[h.id] = BTN_EVT_LONG_PRESS;
            }
        }
        h.last_raw = raw;
    }
#endif
}

ButtonEvent ButtonManager::getEvent(ButtonID id) {
    if (id >= BTN_COUNT) return BTN_EVT_NONE;
    ButtonEvent evt = pending[id];
    pending[id] = BTN_EVT_NONE;
    return evt;
}

bool ButtonManager::hasAnyEvent() const {
    for (int i = 0; i < BTN_COUNT; i++) {
        if (pending[i] != BTN_EVT_NONE) return true;
    }
    return false;
}

void ButtonManager::flushEvents() {
    for (int i = 0; i < BTN_COUNT; i++) {
        pending[i] = BTN_EVT_NONE;
    }
}

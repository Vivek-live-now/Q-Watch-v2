#pragma once

#include <stdint.h>

enum ButtonID {
    BTN_ID_UP = 0,
    BTN_ID_OK = 1,
    BTN_ID_DN = 2,
    BTN_ID_CANCEL = 3,
    BTN_COUNT = 4
};

enum ButtonEvent {
    BTN_EVT_NONE = 0,
    BTN_EVT_SHORT_PRESS,
    BTN_EVT_LONG_PRESS
};

/**
 * Unified button router for Q-Watch v2.
 *
 * Phase 1 (zero soldering): maps M5.BtnA (front) and M5.BtnB (side) to
 * logical UP/OK/DN/CANCEL events (leaving M5PM1-managed BtnPWR untouched):
 *   - BtnA short -> BTN_ID_UP (short)
 *   - BtnA long  -> BTN_ID_OK (short)
 *   - BtnB short -> BTN_ID_DN (short)
 *   - BtnB long  -> BTN_ID_CANCEL (short)
 *
 * When QWATCH_ENABLE_HAT_ROCKER == 1, Top Hat2-Bus pins (GPIO 1/8/2)
 * feed BTN_ID_UP / BTN_ID_OK / BTN_ID_DN directly.
 */
class ButtonManager {
public:
    void begin();
    void update();

    ButtonEvent getEvent(ButtonID id);
    bool hasAnyEvent() const;
    void flushEvents();

private:
    ButtonEvent pending[BTN_COUNT] = {
        BTN_EVT_NONE, BTN_EVT_NONE, BTN_EVT_NONE, BTN_EVT_NONE
    };

    bool btnA_long_fired = false;
    bool btnB_long_fired = false;

#if QWATCH_ENABLE_HAT_ROCKER
    struct HatPinState {
        int pin;
        bool last_raw;
        bool stable_state;
        uint32_t last_debounce_ms;
        uint32_t pressed_ms;
        bool long_fired;
        ButtonID id;
    };
    HatPinState hat_pins[3];
#endif

    static constexpr uint32_t LONG_PRESS_MS = 550;
    static constexpr uint32_t DEBOUNCE_MS   = 35;
};

extern ButtonManager btnManager;

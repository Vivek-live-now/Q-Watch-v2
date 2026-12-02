#ifndef BUTTON_MANAGER_H
#define BUTTON_MANAGER_H

#ifdef ARDUINO
#include <Arduino.h>
#else
#include <stdint.h>
#ifndef HIGH
#define HIGH 1
#endif
#ifndef LOW
#define LOW 0
#endif
#endif

enum ButtonID {
    BTN_ID_UP = 0,
    BTN_ID_OK = 1,
    BTN_ID_SEL = 1, // Alias for BTN_ID_OK
    BTN_ID_DN = 2,
    BTN_ID_CANCEL = 3,
    BTN_COUNT = 4
};

enum ButtonEvent {
    BTN_EVT_NONE = 0,
    BTN_EVT_SHORT_PRESS,
    BTN_EVT_LONG_PRESS,
    BTN_EVT_REPEAT,
    BTN_EVT_DOUBLE_TAP
};

enum ComboEvent {
    COMBO_EVT_NONE = 0,
    COMBO_EVT_CANCEL_UP,
    COMBO_EVT_CANCEL_OK,
    COMBO_EVT_CANCEL_DN
};

class ButtonManager {
public:
    ButtonManager();
    void begin();
    void loop();

    ButtonEvent getEvent(ButtonID id);
    ButtonEvent peekEvent(ButtonID id) const;
    bool hasAnyEvent() const;
    void flushEvents();
    ComboEvent getComboEvent();
    void injectEvent(ButtonID id, ButtonEvent evt);
    bool isWokenFromSleep() const { return woken_from_sleep; }
    bool isPressed(ButtonID id) const;
    void absorbHeldButtons();

#ifdef HOST_TEST
    void processM5InputsForTest(bool a_pressed, bool a_was_pressed, bool a_was_released,
                                bool b_pressed, bool b_was_pressed, bool b_was_released,
                                uint32_t now_ms);
#endif

private:
    struct ButtonState {
        uint8_t pin;
        bool current_state;
        bool last_state;
        uint32_t last_debounce_time;
        uint32_t pressed_time;
        bool long_press_handled;
        uint32_t last_repeat_time;
        ButtonEvent pending_event;
        bool combo_handled;
    };

    struct M5BtnState {
        uint32_t down_ms;
        uint32_t last_tap_release_ms;
        uint32_t last_repeat_ms;
        uint8_t stage; // 0: <450ms (UP/DN), 1: 450..1099ms (OK/CANCEL short), 2: >=1100ms (LONG_PRESS)
        bool tap_hold_mode;
        bool tap_hold_long_fired;
        bool combo_consumed;
        bool ignore_until_release;
    };

    void updateM5Button(bool is_pressed, bool was_pressed, bool was_released,
                        uint32_t now, ButtonID short_id, ButtonID hold_id, M5BtnState& st);
    void processM5Inputs(bool a_pressed, bool a_was_pressed, bool a_was_released,
                         bool b_pressed, bool b_was_pressed, bool b_was_released,
                         uint32_t now_ms);
    void updateHardwareButtons();
    void playHoldTick(uint16_t freq, uint16_t dur_ms);

    ButtonState buttons[BTN_COUNT];
    M5BtnState m5_btn_a;
    M5BtnState m5_btn_b;
    ComboEvent pending_combo;
    bool woken_from_sleep;

    // Double tap detection for CANCEL
    uint32_t cancel_first_tap_time;
    bool cancel_waiting_for_double_tap;

    static const uint32_t DEBOUNCE_DELAY_MS = 40;
    static const uint32_t LONG_PRESS_MS = 700;
    static const uint32_t REPEAT_DELAY_MS = 300; // Time between repeats when holding
    static const uint32_t DOUBLE_TAP_WINDOW_MS = 250;

    static const uint32_t M5_OK_HOLD_MS = 450;
    static const uint32_t M5_LONG_HOLD_MS = 1100;
    static const uint32_t M5_TAP_HOLD_WINDOW_MS = 350;
};

extern ButtonManager btnManager;

#endif

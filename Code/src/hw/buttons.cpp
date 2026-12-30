#include "buttons.h"

#include <Arduino.h>

#include "pins.h"

static bool isDown(int8_t pin) { return digitalRead(pin) == LOW; }

void buttons_begin() {
    for (int8_t pin : {pins::kBtnNext, pins::kBtnPrev, pins::kBtnMenu}) pinMode(pin, INPUT_PULLUP);
}

Btn buttons_poll() {
    static ButtonLogic logic;
    return logic.update(isDown(pins::kBtnNext), isDown(pins::kBtnPrev), isDown(pins::kBtnMenu),
                        millis());
}

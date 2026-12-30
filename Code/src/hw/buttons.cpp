#include "buttons.h"

#include <Arduino.h>

#include "pins.h"

static ButtonLogic logic;

static bool isDown(int8_t pin) { return digitalRead(pin) == LOW; }

void buttons_begin() {
    for (int8_t pin : {pins::kBtnNext, pins::kBtnPrev, pins::kBtnMenu}) pinMode(pin, INPUT_PULLUP);
    delay(1);  // time for the pull-ups to work
    logic.begin(isDown(pins::kBtnNext), isDown(pins::kBtnPrev), isDown(pins::kBtnMenu));
}

Btn buttons_poll() {
    return logic.update(isDown(pins::kBtnNext), isDown(pins::kBtnPrev), isDown(pins::kBtnMenu),
                        millis());
}

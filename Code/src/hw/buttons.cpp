#include "buttons.h"

#include <Arduino.h>

#include "pins.h"

static ButtonLogic logic;
static bool fromPc = false;

static bool isDown(int8_t pin) { return digitalRead(pin) == LOW; }

void buttons_begin() {
    for (int8_t pin : {pins::kBtnNext, pins::kBtnPrev, pins::kBtnMenu}) pinMode(pin, INPUT_PULLUP);
    delay(1);  // time for the pull-ups to work
    logic.begin(isDown(pins::kBtnNext), isDown(pins::kBtnPrev), isDown(pins::kBtnMenu));
}

static Btn readKey() {
    static KeyLogic keys;
    char typed[64];
    size_t len = 0;
    while (Serial.available() > 0) {
        const char c = char(Serial.read());
        if (len < sizeof typed) typed[len++] = c;
    }
    const Btn key = keys.update(typed, len, millis());
    if (key != Btn::None) fromPc = true;
    return key;
}

Btn buttons_poll() {
    const Btn key = readKey();
    if (key != Btn::None) return key;
    return logic.update(isDown(pins::kBtnNext), isDown(pins::kBtnPrev), isDown(pins::kBtnMenu),
                        millis());
}

bool buttons_from_pc() { return fromPc; }

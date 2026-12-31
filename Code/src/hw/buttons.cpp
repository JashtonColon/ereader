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
    while (Serial.available() > 0) {
        Btn key = Btn::None;
        switch (Serial.read()) {
            case 'n': case 'N': key = Btn::Next; break;
            case 'p': case 'P': key = Btn::Prev; break;
            case 'm': case 'M': key = Btn::Menu; break;
            case 'l': case 'L': key = Btn::MenuLong; break;
        }
        if (key != Btn::None) {
            fromPc = true;
            return key;
        }
    }
    return Btn::None;
}

Btn buttons_poll() {
    const Btn key = readKey();
    if (key != Btn::None) return key;
    return logic.update(isDown(pins::kBtnNext), isDown(pins::kBtnPrev), isDown(pins::kBtnMenu),
                        millis());
}

bool buttons_from_pc() { return fromPc; }

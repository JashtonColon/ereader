#include "frontlight.h"

#include <Arduino.h>

#include "light.h"
#include "pins.h"

// Too fast to hear or to see flicker.
static constexpr uint32_t kPwmHz = 25000;
static constexpr uint8_t kPwmBits = 10;  // the most that fits at this speed on the 40 MHz clock
static constexpr uint32_t kFullDuty = 1 << kPwmBits;

void light_begin() {
    // A pin starts with its light off.
    if (!ledcAttach(pins::kLightWarm, kPwmHz, kPwmBits) ||
        !ledcAttach(pins::kLightCool, kPwmHz, kPwmBits)) {
        Serial.println("front light: PWM setup failed");
    }
    light_off();
}

void light_set(uint8_t brightness, uint8_t warmth) {
    LightSettings s;
    s.brightness = brightness;
    s.warmth = warmth;
    const LightDuty duty = light_duty(s, kFullDuty);
    ledcWrite(pins::kLightWarm, duty.warm);
    ledcWrite(pins::kLightCool, duty.cool);
}

void light_off() { light_set(0, 0); }

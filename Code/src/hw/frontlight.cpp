#include "frontlight.h"

#include <Arduino.h>

#include "light.h"
#include "pins.h"

// Too fast to hear or to see flicker.
static constexpr uint32_t kPwmHz = 25000;
static constexpr uint8_t kPwmBits = 11;  // the most that fits at this speed
static constexpr uint32_t kFullDuty = (1 << kPwmBits) - 1;

static constexpr uint8_t kWarmChannel = 0, kCoolChannel = 1;

void light_begin() {
    ledcSetup(kWarmChannel, kPwmHz, kPwmBits);
    ledcSetup(kCoolChannel, kPwmHz, kPwmBits);
    light_off();
    ledcAttachPin(pins::kLightWarm, kWarmChannel);
    ledcAttachPin(pins::kLightCool, kCoolChannel);
}

void light_set(uint8_t brightness, uint8_t warmth) {
    LightSettings s;
    s.brightness = brightness;
    s.warmth = warmth;
    const LightDuty duty = light_duty(s, kFullDuty);
    ledcWrite(kWarmChannel, duty.warm);
    ledcWrite(kCoolChannel, duty.cool);
}

void light_off() { light_set(0, 0); }

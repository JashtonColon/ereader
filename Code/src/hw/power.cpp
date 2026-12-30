#include "power.h"

#include <Arduino.h>
#include <driver/gpio.h>
#include <driver/rtc_io.h>
#include <esp_sleep.h>

#include "pins.h"

static constexpr int kNoBatteryMv = 2500;  // the protection circuit cuts a real battery off by here
static constexpr int kSamples = 16;
static constexpr uint32_t kReleaseMs = 3000;

static constexpr int8_t kButtons[] = {pins::kBtnNext, pins::kBtnPrev, pins::kBtnMenu};

// In deep sleep a pin floats unless it's frozen. A floating pin could reset the display or select
// the SD card, which costs power, or turn the light on.
static constexpr struct {
    int8_t pin;
    uint8_t level;
} kFrozen[] = {
    {pins::kEpdCs, HIGH}, {pins::kEpdRst, HIGH},  {pins::kSdCs, HIGH},
    {pins::kLightWarm, LOW}, {pins::kLightCool, LOW},
};

void power_begin() {
    for (const auto& f : kFrozen) {
        // The level comes first, so that the pin doesn't jump when it's released.
        pinMode(f.pin, OUTPUT);
        digitalWrite(f.pin, f.level);
        gpio_hold_dis(gpio_num_t(f.pin));
    }
    for (int8_t pin : kButtons) rtc_gpio_deinit(gpio_num_t(pin));
}

int battery_mv() {
    // Without a battery the pin floats and could read as anything. The pull-down empties it, and the
    // first reading comes before it can drift. With a battery it's back up in microseconds.
    pinMode(pins::kBattery, INPUT_PULLDOWN);
    delay(1);
    if (2 * int(analogReadMilliVolts(pins::kBattery)) < kNoBatteryMv) return 0;

    int sum = 0;
    for (int i = 0; i < kSamples; i++) sum += int(analogReadMilliVolts(pins::kBattery));
    return 2 * sum / kSamples;
}

static bool isDown(int8_t pin) { return digitalRead(pin) == LOW; }

void power_sleep() {
    // A button that is down would wake the reader at once, so wait until it's let go.
    const uint32_t start = millis();
    while (millis() - start < kReleaseMs &&
           (isDown(kButtons[0]) || isDown(kButtons[1]) || isDown(kButtons[2]))) {
        delay(10);
    }
    delay(50);  // the contacts bounce

    uint64_t wakePins = 0;
    for (int8_t pin : kButtons) {
        // One that's still down is stuck. Without it, the other buttons can still wake the reader.
        if (isDown(pin)) {
            Serial.printf("button on GPIO %d is stuck, it won't wake the reader\n", pin);
            continue;
        }
        const gpio_num_t gpio = gpio_num_t(pin);
        rtc_gpio_init(gpio);
        rtc_gpio_set_direction(gpio, RTC_GPIO_MODE_INPUT_ONLY);
        rtc_gpio_pulldown_dis(gpio);
        rtc_gpio_pullup_en(gpio);
        wakePins |= 1ULL << pin;
    }
    // Keeps the pull-ups on.
    esp_sleep_pd_config(ESP_PD_DOMAIN_RTC_PERIPH, ESP_PD_OPTION_ON);
    if (wakePins != 0) esp_sleep_enable_ext1_wakeup(wakePins, ESP_EXT1_WAKEUP_ANY_LOW);

    for (const auto& f : kFrozen) {
        pinMode(f.pin, OUTPUT);
        digitalWrite(f.pin, f.level);
        gpio_hold_en(gpio_num_t(f.pin));
    }
    Serial.println("sleeping");
    Serial.flush();
    esp_deep_sleep_start();
}

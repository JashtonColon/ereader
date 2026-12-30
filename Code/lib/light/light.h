#pragma once
#include <cstdint>
#include <string>

constexpr uint8_t kLightMax = 10;  // both settings go from 0 to 10

struct LightSettings {
    uint8_t brightness = 0;  // 0 = off
    uint8_t warmth = 5;      // 0 = only the cool LEDs, 10 = only the warm ones
};

struct LightDuty {
    uint32_t warm, cool;
};

// How long each color is on, out of `full`. Brightness is squared, because the eye sees small
// changes better when it's dim. The two never add up to more than `full`, so warmth doesn't change
// the total, and the LEDs together never draw more than one color at full power.
LightDuty light_duty(LightSettings s, uint32_t full);

// One line, "<brightness> <warmth>\n".
std::string light_serialize(LightSettings s);

// Reads that line back. Returns false and leaves `out` alone if the text is anything else.
bool light_parse(const std::string& text, LightSettings& out);

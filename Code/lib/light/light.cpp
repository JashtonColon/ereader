#include "light.h"

#include <algorithm>
#include <cstdio>

LightDuty light_duty(LightSettings s, uint32_t full) {
    const uint32_t brightness = std::min(s.brightness, kLightMax);
    const uint32_t warmth = std::min(s.warmth, kLightMax);
    const uint32_t total = full * brightness * brightness / (kLightMax * kLightMax);
    const uint32_t warm = total * warmth / kLightMax;
    return {warm, total - warm};
}

std::string light_serialize(LightSettings s) {
    return std::to_string(s.brightness) + " " + std::to_string(s.warmth) + "\n";
}

bool light_parse(const std::string& text, LightSettings& out) {
    unsigned brightness, warmth;
    if (sscanf(text.c_str(), "%2u %2u", &brightness, &warmth) != 2) return false;
    if (brightness > kLightMax || warmth > kLightMax) return false;
    LightSettings s;
    s.brightness = uint8_t(brightness);
    s.warmth = uint8_t(warmth);
    // Catches a file that was cut short, such as "10 1" from "10 10\n".
    if (light_serialize(s) != text) return false;
    out = s;
    return true;
}

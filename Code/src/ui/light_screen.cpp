#include "light_screen.h"

#include <Arduino.h>

#include <string>
#include <vector>

#include "../hw/frontlight.h"
#include "../hw/storage.h"
#include "light.h"
#include "screen.h"

static constexpr const char* kPath = "/settings.txt";
enum Row : size_t { kBrightness, kWarmth, kRows };

static LightSettings settings;
static LightSettings saved;
static size_t cursor = kBrightness;
static bool saveFailed = false;

static void apply() { light_set(settings.brightness, settings.warmth); }

bool light_screen_save() {
    if (settings.brightness == saved.brightness && settings.warmth == saved.warmth) return true;
    if (!storage_write_atomic(kPath, light_serialize(settings))) {
        Serial.printf("can't write %s\n", kPath);
        return false;
    }
    saved = settings;
    return true;
}

static std::string rowText(size_t row) {
    if (row == kWarmth) return "Warmth: " + std::to_string(settings.warmth);
    if (settings.brightness == 0) return "Brightness: off";
    return "Brightness: " + std::to_string(settings.brightness);
}

static void draw() {
    screen_list("Front light", kRows, cursor, rowText,
                saveFailed ? "Can't save. Hold MENU to close anyway." : "hold MENU to save and close");
}

void light_screen_restore() {
    // A power cut in the middle of a save can leave the good copy in any of these.
    for (const char* suffix : {"", ".bak", ".tmp"}) {
        std::vector<uint8_t> data;
        if (storage_read((std::string(kPath) + suffix).c_str(), data) &&
            light_parse(std::string(data.begin(), data.end()), settings)) {
            break;
        }
    }
    saved = settings;
    apply();
}

void light_screen_open() {
    cursor = kBrightness;
    saveFailed = false;
    draw();
}

bool light_screen_button(Btn button) {
    if (button == Btn::MenuLong) {
        if (saveFailed || light_screen_save()) return false;
        saveFailed = true;
    } else if (button == Btn::Menu) {
        cursor = (cursor + 1) % kRows;
    } else {
        uint8_t& value = cursor == kBrightness ? settings.brightness : settings.warmth;
        if (value == (button == Btn::Next ? kLightMax : 0)) return true;
        value = uint8_t(button == Btn::Next ? value + 1 : value - 1);
        saveFailed = false;
        apply();  // before the screen, which is slow
    }
    draw();
    return true;
}

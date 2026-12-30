#include <Arduino.h>

#include "canvas.h"
#include "font.h"
#include "hw/pins.h"
#include "hw/ssd1677.h"
#include "test_font.h"

// Display check: shows "hello", then moves a square across the screen without a full flash.
// If the display doesn't answer, it becomes a wire tester instead: it prints what each display pin
// is connected to, and prints it again whenever that changes.

static uint8_t frame[Canvas::kBufferSize];
static Canvas canvas(frame);
static Ssd1677 display;
static Font font;

struct Wire {
    const char* name;
    int8_t pin;
};
static const Wire kWires[] = {
    {"BUSY", pins::kEpdBusy}, {"RES", pins::kEpdRst},  {"D/C", pins::kEpdDc},
    {"CS", pins::kEpdCs},     {"SDI", pins::kSpiMosi}, {"SCK", pins::kSpiSck},
};
static constexpr int kWireCount = sizeof kWires / sizeof kWires[0];

static bool testingWires = false;

// A pin that isn't connected to anything follows the chip's own weak pull-up or pull-down.
// Only ever reads the pin, so it's safe whatever the pin is connected to.
static const char* connectedTo(int8_t pin) {
    pinMode(pin, INPUT_PULLUP);
    delay(2);
    const bool up = digitalRead(pin);
    pinMode(pin, INPUT_PULLDOWN);
    delay(2);
    const bool down = digitalRead(pin);
    if (up && down) return "3.3V";
    if (!up && !down) return "GND";
    return "nothing";
}

// An idle display holds BUSY at GND.
static bool displayAnswers() {
    pinMode(pins::kEpdRst, OUTPUT);
    digitalWrite(pins::kEpdRst, LOW);
    delay(10);
    digitalWrite(pins::kEpdRst, HIGH);
    delay(200);
    const char* busy = connectedTo(pins::kEpdBusy);
    Serial.printf("BUSY is connected to: %s\n", busy);
    return strcmp(busy, "GND") == 0;
}

static void draw(int squareX) {
    canvas.clear();
    canvas.drawText(40, 60, "hello", 5, font);
    canvas.fillRect(squareX, 100, 60, 60, true);
}

void setup() {
    Serial.begin(115200);
    delay(500);  // time for the serial monitor to catch the first lines
    if (!font.load(test_16_fnt, test_16_fnt_len)) {
        Serial.println("the built-in font is broken");
        return;
    }
    if (!displayAnswers()) {
        Serial.println("The display doesn't answer. Wire tester on:");
        testingWires = true;
        return;
    }

    display.begin();
    draw(40);
    uint32_t start = millis();
    display.showFull(canvas.panelBuffer());
    Serial.printf("full refresh: %lu ms\n", (unsigned long)(millis() - start));
    delay(2000);

    for (int i = 1; i <= 5; i++) {
        draw(40 + i * 60);
        start = millis();
        display.showPartial(canvas.panelBuffer());
        Serial.printf("partial refresh %d: %lu ms\n", i, (unsigned long)(millis() - start));
    }
    display.sleep();
    Serial.println("done");
}

void loop() {
    delay(200);
    if (!testingWires) return;

    static const char* last[kWireCount] = {};
    bool changed = false;
    for (int i = 0; i < kWireCount; i++) {
        const char* now = connectedTo(kWires[i].pin);
        if (last[i] == nullptr || strcmp(now, last[i]) != 0) changed = true;
        last[i] = now;
    }
    if (!changed) return;
    for (int i = 0; i < kWireCount; i++) {
        Serial.printf("%s (%d): %s   ", kWires[i].name, kWires[i].pin, last[i]);
    }
    Serial.println();
}

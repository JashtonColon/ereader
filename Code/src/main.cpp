#include <Arduino.h>

#include "app.h"

void setup() {
    Serial.begin(115200);
    delay(500);  // time for the serial monitor to catch the first lines
    app_begin();
}

void loop() {
    delay(5);
    app_tick();
}

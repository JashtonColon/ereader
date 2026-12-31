#pragma once
#include <cstdint>

// The warm and cool LEDs of the front light. Each pin switches one color through a transistor; the
// circuit is in docs/2026-12-14-ereader-design.md.

// Sets up the pins, with the light off. Call once, before the others.
void light_begin();

// Both go from 0 to 10. Brightness 0 is off. Warmth 0 is only cool, 10 is only warm.
void light_set(uint8_t brightness, uint8_t warmth);

void light_off();

#pragma once

// The battery and deep sleep.

// Call first, before the other hardware starts. After deep sleep, it gives back the pins that
// power_sleep() froze.
void power_begin();

// The battery voltage, or 0 if no battery is wired to pins::kBattery, such as when the board runs
// from USB alone.
int battery_mv();

// Deep sleep until a button is pressed, which starts the program from the beginning. Only variables
// marked RTC_DATA_ATTR keep their value. Put the display to sleep and turn the light off first.
[[noreturn]] void power_sleep();

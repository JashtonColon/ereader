#pragma once
#include "../hw/buttons.h"

// The screen that sets the front light. NEXT and PREV change a setting, MENU switches between
// brightness and warmth, and holding MENU saves and closes.

// Turns the light on as it was last saved in /settings.txt. Needs the SD card.
void light_screen_restore();

void light_screen_open();

// Saves the settings without closing, for when the reader falls asleep. Returns false on failure.
bool light_screen_save();

// Returns false when the screen closes. The caller draws what comes next.
bool light_screen_button(Btn button);

#pragma once
#include "button_logic.h"

// Turns on the pull-ups. Call once, before buttons_poll(). A button that is already down does nothing
// until it's pressed again.
void buttons_begin();

// Call often. Gives each press once, or Btn::None. A press that starts and ends while the screen
// is refreshing is missed.
Btn buttons_poll();

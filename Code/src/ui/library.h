#pragma once
#include <string>

#include "../hw/buttons.h"

// The list of books in /books on the SD card.

// Reads the list from the card. Call once, before the others.
void library_begin();
void library_draw();

// Handles a button. Returns true if it opens the book in library_selected().
bool library_button(Btn button);

// The file name of the book under the cursor, such as "Moby Dick.epub".
const std::string& library_selected();

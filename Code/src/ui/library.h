#pragma once
#include <string>

#include "../hw/buttons.h"

// The list of books and manga in /books on the SD card.

// Reads the list from the card. Call once, before the others.
void library_begin();
void library_draw();

// Handles a button. Returns true if it opens the book in library_selected().
bool library_button(Btn button);

// Moves the cursor to a book. Returns false if it's no longer on the card.
bool library_select(const std::string& file);

// The file name of the book under the cursor, such as "Moby Dick.epub".
const std::string& library_selected();

// A file's name without its ending.
std::string library_title(const std::string& file);

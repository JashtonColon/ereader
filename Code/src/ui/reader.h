#pragma once
#include <string>

#include "../hw/buttons.h"

// The reading screen for one book in /books. When a function fails it puts a message in `err`, and
// the book is closed.

// Opens the book where the reader left off, and shows the page.
bool reader_open(const std::string& file, std::string& err);

// Handles NEXT and PREV. The place in the book is saved on every turn.
bool reader_button(Btn button, std::string& err);

void reader_close();

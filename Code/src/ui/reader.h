#pragma once
#include <string>

#include "../hw/buttons.h"
#include "book_reader.h"

// The reading screen for one book in /books. When a function fails it puts a message in `err`, and
// the book is closed.

// Opens the book where the reader left off, and shows the page.
bool reader_open(const std::string& file, std::string& err);

// Handles NEXT and PREV. The place in the book is saved on every turn.
bool reader_button(Btn button, std::string& err);

// What the menu does. All of these save the place and leave the drawing to reader_draw().
bool reader_go_to(size_t chapter, std::string& err);
bool reader_go_to_entry(size_t tocIndex, std::string& err);  // of the table of contents

// Changes to the next font size, and stays at the same text. If the fonts can't be loaded, the
// size stays the same and `warning` says why.
bool reader_next_font_size(std::string& warning, std::string& err);

void reader_draw();
const BookReader& reader_book();  // the open book, for its chapters and the place in it

// Tries again to save the place, if the last save failed. Only while a book is open.
void reader_retry_save();

void reader_close();

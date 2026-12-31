#pragma once
#include <string>

#include "../hw/buttons.h"

// The reading screen for a .manga file in /books, with its own menu. In panel view, NEXT shows the
// whole page and then each of its panels. Without it, NEXT goes to the next page. The menu can also
// switch to landscape, for holding the reader sideways with its top on the left.

enum class MangaResult : uint8_t {
    Stay,     // still reading, and the screen is up to date
    Light,    // the caller opens the light screen
    Library,  // the caller goes back to the library
    Failed,   // the manga is closed, with a message in `err`
};

bool manga_is(const std::string& file);  // by its name

// Opens it where the reader left off, and shows the page. On failure, returns false with a message
// in `err`.
bool manga_open(const std::string& file, std::string& err);
MangaResult manga_button(Btn button, std::string& err);
bool manga_draw(std::string& err);

// Tries again to save the place, if the last save failed. Only while a manga is open.
void manga_retry_save();
void manga_close();

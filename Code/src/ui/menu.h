#pragma once
#include <string>

#include "../hw/buttons.h"

// The menu over an open book: chapters, font size, go to %, and back to the library. NEXT and PREV
// move, MENU selects, and holding MENU goes back one step.

enum class MenuResult : uint8_t {
    Stay,     // the menu is still open
    Read,     // back to the page; the caller draws it
    Library,  // the caller closes the book
    Failed,   // the book is closed, with a message in `err`
};

void menu_open();
MenuResult menu_button(Btn button, std::string& err);

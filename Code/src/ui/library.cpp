#include "library.h"

#include <strings.h>

#include <algorithm>
#include <vector>

#include "../hw/storage.h"
#include "manga.h"
#include "screen.h"

static std::vector<std::string> books;
static size_t cursor = 0;

static bool isBook(const std::string& name) {
    // Macs add hidden "._Name.epub" files, which aren't books.
    if (name.empty() || name[0] == '.') return false;
    return manga_is(name) ||
           (name.size() > 5 && strcasecmp(name.c_str() + name.size() - 5, ".epub") == 0);
}

void library_begin() {
    books = storage_list("/books");
    books.erase(std::remove_if(books.begin(), books.end(),
                               [](const std::string& name) { return !isBook(name); }),
                books.end());
    std::sort(books.begin(), books.end(), [](const std::string& a, const std::string& b) {
        return strcasecmp(a.c_str(), b.c_str()) < 0;
    });
    cursor = 0;
}

void library_draw() {
    if (books.empty()) {
        screen_message("No books yet", "Copy .epub or .manga files to /books on the SD card, then press RST.");
        return;
    }
    screen_list(
        "Library", books.size(), cursor,
        [](size_t i) { return library_title(books[i]); },
        "book " + std::to_string(cursor + 1) + "/" + std::to_string(books.size()) +
            " \xC2\xB7 hold MENU for the light");
}

bool library_button(Btn button) {
    if (books.empty()) return false;
    if (button == Btn::Menu) return true;
    const size_t before = cursor;
    cursor = list_move(cursor, books.size(), button);
    if (cursor != before) library_draw();
    return false;
}

bool library_select(const std::string& file) {
    const auto it = std::find(books.begin(), books.end(), file);
    if (it == books.end()) return false;
    cursor = size_t(it - books.begin());
    return true;
}

const std::string& library_selected() { return books[cursor]; }

std::string library_title(const std::string& file) { return file.substr(0, file.rfind('.')); }

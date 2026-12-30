#include "library.h"

#include <strings.h>

#include <algorithm>
#include <vector>

#include "../hw/storage.h"
#include "screen.h"

static constexpr int kMarginX = 24;
static constexpr int kTextX = 40;  // leaves room for the cursor
static constexpr int kListTop = 88;
static constexpr int kRowHeight = 48;
static constexpr size_t kRows = (Canvas::H - 40 - kListTop) / kRowHeight;

static std::vector<std::string> books;
static size_t cursor = 0;

static bool isBook(const std::string& name) {
    // Macs add hidden "._Name.epub" files, which aren't books.
    return name.size() > 5 && name[0] != '.' && strcasecmp(name.c_str() + name.size() - 5, ".epub") == 0;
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
        screen_message("No books yet", "Copy .epub files to /books on the SD card, then press RST.");
        return;
    }
    const Font& regular = *readingFonts.f[size_t(Style::Regular)];
    const Font& bold = *readingFonts.f[size_t(Style::Bold)];
    canvas.clear();
    canvas.drawText(kMarginX, 48, "Library", 7, bold);
    canvas.fillRect(kMarginX, 64, Canvas::W - 2 * kMarginX, 2, true);

    const size_t first = cursor / kRows * kRows;
    for (size_t i = first; i < std::min(first + kRows, books.size()); i++) {
        const int top = kListTop + int(i - first) * kRowHeight;
        const Font& font = i == cursor ? bold : regular;
        if (i == cursor) canvas.fillRect(kMarginX, top, 6, kRowHeight - 12, true);
        const std::string name =
            fit_text(books[i].substr(0, books[i].size() - 5), font, Canvas::W - kMarginX - kTextX);
        canvas.drawText(kTextX, top + 27, name.data(), name.size(), font);
    }
    screen_footer("book " + std::to_string(cursor + 1) + "/" + std::to_string(books.size()));
    screen_show();
}

bool library_button(Btn button) {
    if (books.empty()) return false;
    if (button == Btn::Menu) return true;
    const size_t before = cursor;
    if (button == Btn::Next) cursor = (cursor + 1) % books.size();
    if (button == Btn::Prev) cursor = (cursor + books.size() - 1) % books.size();
    if (cursor != before) library_draw();
    return false;
}

const std::string& library_selected() { return books[cursor]; }

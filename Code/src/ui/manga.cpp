#include "manga.h"

#include <Arduino.h>
#include <strings.h>

#include <memory>
#include <vector>

#include "../hw/storage.h"
#include "manga_book.h"
#include "place.h"
#include "screen.h"

enum class Screen : uint8_t { Page, Menu, Percent };
enum Item : size_t { kPanels, kTurn, kGoTo, kLibrary, kItems };

static constexpr size_t kPercentRows = 11;  // 0% to 100% in steps of 10%

static std::unique_ptr<SdSource> source;
static MangaBook book;
static std::string placePath;
static bool placeSaved = true;  // false if the last save failed
static Screen screen = Screen::Page;
static size_t cursor = 0;

// How the last manga was read, which is how the next new one opens.
static constexpr const char* kModePath = "/manga.txt";

static uint8_t mode() { return uint8_t(book.panels() | book.landscape() << 1); }
static void setMode(uint8_t m) { book.setMode(m & 2, m & 1); }

static void savePlace() {
    // The same file as an EPUB's: the page is the chapter, the view is the block, and the font size
    // is the mode.
    placeSaved = place_save(placePath, {uint16_t(book.page()), {uint32_t(book.view()), 0}, mode()});
}

static size_t pageAtRow(size_t row) { return (book.pageCount() - 1) * row / (kPercentRows - 1); }

static void drawMenu() {
    static const char* const kHint = "hold MENU to go back";
    canvas.setLandscape(book.landscape());
    if (screen == Screen::Menu) {
        screen_list(
            "Menu", kItems, cursor,
            [](size_t i) -> std::string {
                switch (i) {
                    case kPanels: return book.panels() ? "Panel view: on" : "Panel view: off";
                    case kTurn: return book.landscape() ? "Screen: landscape" : "Screen: portrait";
                    case kGoTo: return "Go to %";
                    default: return "Library";
                }
            },
            kHint);
    } else {
        screen_list(
            "Go to %", kPercentRows, cursor,
            [](size_t i) {
                return std::to_string(i * 10) + "% \xC2\xB7 page " + std::to_string(pageAtRow(i) + 1);
            },
            kHint);
    }
    canvas.setLandscape(false);
}

bool manga_is(const std::string& file) {
    return file.size() > 6 && strcasecmp(file.c_str() + file.size() - 6, ".manga") == 0;
}

bool manga_draw(std::string& err) {
    screen = Screen::Page;
    std::vector<uint8_t> picture;
    if (!book.picture(picture, err)) {
        manga_close();
        return false;
    }
    std::string footer = "page " + std::to_string(book.page() + 1) + "/" + std::to_string(book.pageCount());
    // In portrait, view 0 is the whole page.
    const size_t whole = book.landscape() ? 0 : 1;
    if (book.view() >= whole) {
        footer += std::string(" \xC2\xB7 ") + (book.panels() ? "panel " : "part ") +
                  std::to_string(book.view() + 1 - whole) + "/" + std::to_string(book.viewCount() - whole);
    }
    if (!placeSaved) footer += " \xC2\xB7 can't save your place";
    screen_show_gray(picture.data(), book.landscape(), footer);
    return true;
}

bool manga_open(const std::string& file, std::string& err) {
    manga_close();
    const std::string path = "/books/" + file;
    placePath = path + ".pos";
    source.reset(new SdSource(storage_open(path.c_str())));
    if (!book.open(*source, err)) {
        manga_close();
        return false;
    }
    Progress saved;
    std::vector<uint8_t> last;
    if (place_load(placePath, saved)) {
        setMode(saved.fontSize);
        book.goTo(saved.chapter, saved.pos.block);
    } else if (storage_read(kModePath, last) && !last.empty()) {
        setMode(uint8_t(last[0] - '0'));
    } else {
        setMode(1);
    }
    placeSaved = true;
    return manga_draw(err);
}

static MangaResult backToPage(std::string& err) {
    savePlace();
    return manga_draw(err) ? MangaResult::Stay : MangaResult::Failed;
}

static MangaResult select(std::string& err) {
    if (screen == Screen::Percent) {
        book.goTo(pageAtRow(cursor));
        return backToPage(err);
    }
    switch (cursor) {
        case kPanels:
        case kTurn:
            setMode(uint8_t(mode() ^ (cursor == kPanels ? 1 : 2)));
            storage_write_atomic(kModePath, std::string(1, char('0' + mode())));
            return backToPage(err);
        case kGoTo:
            screen = Screen::Percent;
            cursor = 0;
            while (cursor + 1 < kPercentRows && pageAtRow(cursor + 1) <= book.page()) cursor++;
            drawMenu();
            return MangaResult::Stay;
        default:
            manga_close();
            return MangaResult::Library;
    }
}

MangaResult manga_button(Btn button, std::string& err) {
    if (screen != Screen::Page) {
        if (button == Btn::Menu) return select(err);
        if (button == Btn::MenuLong) {
            if (screen == Screen::Menu) return manga_draw(err) ? MangaResult::Stay : MangaResult::Failed;
            screen = Screen::Menu;
            cursor = kGoTo;
        } else {
            cursor = list_move(cursor, screen == Screen::Menu ? size_t(kItems) : kPercentRows, button);
        }
        drawMenu();
        return MangaResult::Stay;
    }
    switch (button) {
        case Btn::MenuLong:
            return MangaResult::Light;
        case Btn::Menu:
            screen = Screen::Menu;
            cursor = 0;
            drawMenu();
            return MangaResult::Stay;
        case Btn::Next:
        case Btn::Prev:
            if (!(button == Btn::Next ? book.next() : book.prev())) return MangaResult::Stay;
            return backToPage(err);
        default:
            return MangaResult::Stay;
    }
}

void manga_retry_save() {
    if (!placeSaved) savePlace();
}

void manga_close() {
    book.close();
    source.reset();
    screen = Screen::Page;
}

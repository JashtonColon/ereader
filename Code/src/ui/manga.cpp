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
enum Item : size_t { kPanels, kGoTo, kLibrary, kItems };

static constexpr size_t kPercentRows = 11;  // 0% to 100% in steps of 10%

static std::unique_ptr<SdSource> source;
static MangaBook book;
static std::string placePath;
static bool panels = true;
static bool placeSaved = true;  // false if the last save failed
static Screen screen = Screen::Page;
static size_t cursor = 0;

static void savePlace() {
    // The same file as an EPUB's: the page is the chapter, the view is the block, and the font size
    // says if panel view is on.
    placeSaved = place_save(placePath, {uint16_t(book.page()), {uint32_t(book.view()), 0}, uint8_t(panels)});
}

static size_t pageAtRow(size_t row) { return (book.pageCount() - 1) * row / (kPercentRows - 1); }

static void drawMenu() {
    static const char* const kHint = "hold MENU to go back";
    if (screen == Screen::Menu) {
        screen_list(
            "Menu", kItems, cursor,
            [](size_t i) -> std::string {
                switch (i) {
                    case kPanels: return panels ? "Panel view: on" : "Panel view: off";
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
    canvas.setPanelBuffer(picture.data());
    std::string footer = "page " + std::to_string(book.page() + 1) + "/" + std::to_string(book.pageCount());
    if (book.view() > 0) {
        footer += " \xC2\xB7 panel " + std::to_string(book.view()) + "/" + std::to_string(book.viewCount() - 1);
    }
    if (!placeSaved) footer += " \xC2\xB7 can't save your place";
    screen_footer(footer);
    // Gray areas leave more ghosting than text, so clear it on every new page.
    if (book.view() == 0) {
        screen_show_full();
    } else {
        screen_show();
    }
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
    panels = true;
    if (place_load(placePath, saved)) {
        panels = saved.fontSize != 0;
        book.goTo(saved.chapter, panels ? saved.pos.block : 0);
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
            panels = !panels;
            if (!panels) book.goTo(book.page());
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
            if (!(button == Btn::Next ? book.next(panels) : book.prev(panels))) return MangaResult::Stay;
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

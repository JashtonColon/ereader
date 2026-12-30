#include "menu.h"

#include "reader.h"
#include "screen.h"

enum class Screen : uint8_t { Main, Chapters, Percent };
enum Item : size_t { kChapters, kFontSize, kGoTo, kLibrary, kItems };

static constexpr size_t kPercentRows = 11;  // 0% to 100% in steps of 10%
static constexpr const char* kHint = "hold MENU to go back";

static Screen screen = Screen::Main;
static size_t cursor = 0;

static size_t rowCount() {
    switch (screen) {
        case Screen::Chapters: return reader_book().book().toc.size();
        case Screen::Percent: return kPercentRows;
        case Screen::Main: break;
    }
    return kItems;
}

static size_t chapterAtRow(size_t row) {
    return chapter_at_percent(int(row) * 10, reader_book().book().spine.size());
}

static std::string mainRow(size_t i) {
    static const char* const kSizes[kFontSizes] = {"small", "medium", "large"};
    switch (i) {
        case kChapters: return "Chapters";
        case kFontSize: return std::string("Font size: ") + kSizes[screen_font_size()];
        case kGoTo: return "Go to %";
        default: return "Library";
    }
}

static void draw(const std::string& footer = kHint) {
    switch (screen) {
        case Screen::Main:
            screen_list("Menu", rowCount(), cursor, mainRow, footer);
            break;
        case Screen::Chapters:
            screen_list(
                "Chapters", rowCount(), cursor,
                [](size_t i) { return reader_book().book().toc[i].title; }, footer);
            break;
        case Screen::Percent:
            screen_list(
                "Go to %", rowCount(), cursor,
                [](size_t i) {
                    return std::to_string(i * 10) + "% \xC2\xB7 chapter " +
                           std::to_string(chapterAtRow(i) + 1);
                },
                footer);
            break;
    }
}

static void show(Screen s, size_t row) {
    screen = s;
    cursor = row;
    draw();
}

// The last step that isn't past the chapter being read.
static size_t currentPercentRow() {
    size_t row = 0;
    while (row + 1 < kPercentRows && chapterAtRow(row + 1) <= reader_book().chapterIndex()) row++;
    return row;
}

static MenuResult goTo(size_t chapter, std::string& err) {
    return reader_go_to(chapter, err) ? MenuResult::Read : MenuResult::Failed;
}

static MenuResult select(std::string& err) {
    if (screen == Screen::Chapters) return goTo(reader_book().book().toc[cursor].spineIndex, err);
    if (screen == Screen::Percent) return goTo(chapterAtRow(cursor), err);
    switch (cursor) {
        case kChapters:
            show(Screen::Chapters, reader_book().tocIndex());
            break;
        case kFontSize: {
            std::string warning;
            if (!reader_next_font_size(warning, err)) return MenuResult::Failed;
            draw(warning.empty() ? kHint : warning);
            break;
        }
        case kGoTo:
            show(Screen::Percent, currentPercentRow());
            break;
        default:
            return MenuResult::Library;
    }
    return MenuResult::Stay;
}

void menu_open() { show(Screen::Main, 0); }

MenuResult menu_button(Btn button, std::string& err) {
    if (button == Btn::Menu) return select(err);
    if (button == Btn::MenuLong) {
        if (screen == Screen::Main) return MenuResult::Read;
        show(Screen::Main, screen == Screen::Chapters ? kChapters : kGoTo);
        return MenuResult::Stay;
    }
    const size_t before = cursor;
    cursor = list_move(cursor, rowCount(), button);
    if (cursor != before) draw();
    return MenuResult::Stay;
}

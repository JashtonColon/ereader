#include <unity.h>
#include <cstdint>
#include <fstream>
#include <iterator>
#include <string>
#include <vector>
#include "book_reader.h"

using Turn = BookReader::Turn;

static std::vector<uint8_t> fontData, bigFontData;
static Font font;
static const FontSet fs{{&font, &font, &font, &font}};
static LayoutParams params;

static std::vector<uint8_t> file;
static MemSource source(nullptr, 0);
static BookReader reader;
static std::string err;

static std::vector<uint8_t> read_file(const std::string& path) {
    std::ifstream in(path, std::ios::binary);
    return std::vector<uint8_t>(std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>());
}

static bool open(const char* name, const Progress* saved = nullptr) {
    reader.close();
    file = read_file(std::string("test/fixtures/") + name + ".epub");
    source = MemSource(file.data(), file.size());
    return reader.open(source, fs, params, saved, err);
}

static bool page_has(const char* text) {
    std::string all;
    for (const PlacedText& t : reader.page().items) all += t.text + " ";
    return all.find(text) != std::string::npos;
}

void setUp() {
    params = LayoutParams();
    params.height = 110;  // a few lines per page, so that short chapters have several pages
    err.clear();
}
void tearDown() {}

void test_turns_through_book_and_back() {
    TEST_ASSERT_TRUE(open("nonav"));
    std::vector<Progress> seen;
    Turn t;
    do {
        seen.push_back({uint16_t(reader.chapterIndex()), reader.page().start, 1});
    } while ((t = reader.next(err)) == Turn::Moved);
    TEST_ASSERT_EQUAL(int(Turn::NoMore), int(t));
    TEST_ASSERT_EQUAL(reader.book().spine.size() - 1, reader.chapterIndex());
    TEST_ASSERT_TRUE(seen.size() > reader.book().spine.size());

    for (size_t i = seen.size() - 1; i > 0; i--) {
        TEST_ASSERT_EQUAL(int(Turn::Moved), int(reader.prev(err)));
        TEST_ASSERT_EQUAL(seen[i - 1].chapter, reader.chapterIndex());
        TEST_ASSERT_EQUAL(seen[i - 1].pos.block, reader.page().start.block);
        TEST_ASSERT_EQUAL(seen[i - 1].pos.byte, reader.page().start.byte);
    }
    TEST_ASSERT_EQUAL(int(Turn::NoMore), int(reader.prev(err)));

    // Reopening at any of those places gives the same page.
    for (const Progress& p : seen) {
        TEST_ASSERT_TRUE(open("nonav", &p));
        TEST_ASSERT_EQUAL(p.chapter, reader.chapterIndex());
        TEST_ASSERT_EQUAL(p.pos.block, reader.page().start.block);
        TEST_ASSERT_EQUAL(p.pos.byte, reader.page().start.byte);
    }
}

void test_prev_goes_to_last_page_of_chapter() {
    TEST_ASSERT_TRUE(open("nonav"));
    while (reader.chapterIndex() == 0) TEST_ASSERT_EQUAL(int(Turn::Moved), int(reader.next(err)));
    TEST_ASSERT_EQUAL(0, reader.pageIndex());
    TEST_ASSERT_EQUAL(int(Turn::Moved), int(reader.prev(err)));
    TEST_ASSERT_EQUAL(0, reader.chapterIndex());
    TEST_ASSERT_EQUAL(reader.pageCount() - 1, reader.pageIndex());
}

void test_saved_place_that_no_longer_fits() {
    const Progress badChapter{99, {0, 0}, 1};
    TEST_ASSERT_TRUE(open("mini", &badChapter));
    TEST_ASSERT_EQUAL(0, reader.chapterIndex());
    TEST_ASSERT_EQUAL(0, reader.pageIndex());

    const Progress badPos{1, {5000, 7}, 1};
    TEST_ASSERT_TRUE(open("mini", &badPos));
    TEST_ASSERT_EQUAL(1, reader.chapterIndex());
    TEST_ASSERT_EQUAL(reader.pageCount() - 1, reader.pageIndex());
}

void test_missing_chapter_fails_with_message() {
    TEST_ASSERT_TRUE(open("broken"));
    Turn t;
    while ((t = reader.next(err)) == Turn::Moved) {}
    TEST_ASSERT_EQUAL(int(Turn::Failed), int(t));
    TEST_ASSERT_TRUE(err.size() > 0);
}

void test_not_an_epub() {
    source = MemSource(reinterpret_cast<const uint8_t*>("hello"), 5);
    TEST_ASSERT_FALSE(reader.open(source, fs, params, nullptr, err));
    TEST_ASSERT_TRUE(err.size() > 0);
}

void test_blank_chapters_are_skipped() {
    params = LayoutParams();  // one page per chapter: blank, "One", blank, "Two", blank
    TEST_ASSERT_TRUE(open("blanks"));
    TEST_ASSERT_EQUAL(1, reader.chapterIndex());
    TEST_ASSERT_TRUE(page_has("One"));
    TEST_ASSERT_EQUAL(int(Turn::Moved), int(reader.next(err)));
    TEST_ASSERT_EQUAL(3, reader.chapterIndex());
    TEST_ASSERT_TRUE(page_has("Two"));
    TEST_ASSERT_EQUAL(int(Turn::Moved), int(reader.next(err)));  // the last one is shown
    TEST_ASSERT_EQUAL(4, reader.chapterIndex());
    TEST_ASSERT_EQUAL(int(Turn::NoMore), int(reader.next(err)));
    TEST_ASSERT_EQUAL(int(Turn::Moved), int(reader.prev(err)));
    TEST_ASSERT_EQUAL(3, reader.chapterIndex());
    TEST_ASSERT_EQUAL(int(Turn::Moved), int(reader.prev(err)));
    TEST_ASSERT_EQUAL(1, reader.chapterIndex());
}

void test_go_to_chapter() {
    TEST_ASSERT_TRUE(open("nonav"));
    TEST_ASSERT_TRUE(reader.goTo(2, err));
    TEST_ASSERT_EQUAL(2, reader.chapterIndex());
    TEST_ASSERT_EQUAL(0, reader.pageIndex());
    TEST_ASSERT_TRUE(page_has("Counting"));
    TEST_ASSERT_TRUE(reader.goTo(0, err));
    TEST_ASSERT_TRUE(page_has("Chapter One"));

    // The cover has no text, so the first chapter opens.
    TEST_ASSERT_TRUE(open("blanks"));
    TEST_ASSERT_TRUE(reader.goTo(0, err));
    TEST_ASSERT_EQUAL(1, reader.chapterIndex());

    TEST_ASSERT_TRUE(open("broken"));
    TEST_ASSERT_FALSE(reader.goTo(1, err));
    TEST_ASSERT_TRUE(err.size() > 0);
}

// True if the text at `pos` is on the page.
static bool page_covers(Pos pos) {
    const Pos start = reader.page().start;
    if (pos.block != start.block || pos.byte < start.byte) return false;
    if (reader.pageIndex() + 1 == reader.pageCount()) return true;
    TEST_ASSERT_EQUAL(int(Turn::Moved), int(reader.next(err)));
    const bool covers = pos.byte < reader.page().start.byte;
    TEST_ASSERT_EQUAL(int(Turn::Moved), int(reader.prev(err)));
    TEST_ASSERT_EQUAL(start.byte, reader.page().start.byte);
    return covers;
}

void test_font_size_change_keeps_place() {
    TEST_ASSERT_TRUE(open("nonav"));
    TEST_ASSERT_TRUE(reader.goTo(2, err));
    for (int i = 0; i < 40; i++) TEST_ASSERT_EQUAL(int(Turn::Moved), int(reader.next(err)));
    const Pos place = reader.pos();
    const size_t page = reader.pageIndex(), count = reader.pageCount();

    // Round and round through the sizes, the place doesn't drift.
    const std::vector<uint8_t> small = fontData;
    for (int round = 0; round < 5; round++) {
        for (const std::vector<uint8_t>& data : {bigFontData, small}) {
            fontData = data;
            TEST_ASSERT_TRUE(font.load(fontData.data(), fontData.size()));
            TEST_ASSERT_TRUE(reader.relayout(err));
            TEST_ASSERT_EQUAL(2, reader.chapterIndex());
            TEST_ASSERT_EQUAL(place.block, reader.pos().block);
            TEST_ASSERT_EQUAL(place.byte, reader.pos().byte);
        }
        TEST_ASSERT_EQUAL(page, reader.pageIndex());
        TEST_ASSERT_EQUAL(count, reader.pageCount());
    }

    // With the big font the same text is on the page, also after closing and opening the book.
    fontData = bigFontData;
    TEST_ASSERT_TRUE(font.load(fontData.data(), fontData.size()));
    TEST_ASSERT_TRUE(reader.relayout(err));
    const size_t bigPage = reader.pageIndex();
    TEST_ASSERT_TRUE(reader.pageCount() > count);
    const Progress saved{2, reader.pos(), 2};
    TEST_ASSERT_TRUE(page_covers(place));
    TEST_ASSERT_TRUE(open("nonav", &saved));
    TEST_ASSERT_EQUAL(bigPage, reader.pageIndex());
    TEST_ASSERT_EQUAL(place.byte, reader.pos().byte);

    fontData = small;
    TEST_ASSERT_TRUE(font.load(fontData.data(), fontData.size()));
}

void test_toc_index() {
    TEST_ASSERT_TRUE(open("mini"));
    TEST_ASSERT_EQUAL(0, reader.tocIndex());
    TEST_ASSERT_TRUE(reader.goTo(1, err));
    TEST_ASSERT_EQUAL(1, reader.tocIndex());
}

void test_go_to_entry_inside_a_chapter() {
    TEST_ASSERT_TRUE(open("packed"));
    TEST_ASSERT_EQUAL(0, reader.tocIndex());
    const char* const titles[] = {"Part One", "First", "Second", "Third", "The End"};
    for (size_t i : {3, 1, 4, 2, 0}) {
        TEST_ASSERT_TRUE(reader.goToEntry(i, err));
        TEST_ASSERT_EQUAL(i == 4 ? 1 : 0, reader.chapterIndex());
        TEST_ASSERT_TRUE(page_has(titles[i]));
        TEST_ASSERT_EQUAL(i, reader.tocIndex());

        // It's still on the page after closing and opening the book.
        const Progress saved{uint16_t(reader.chapterIndex()), reader.pos(), 1};
        TEST_ASSERT_TRUE(open("packed", &saved));
        TEST_ASSERT_TRUE(page_has(titles[i]));
        TEST_ASSERT_EQUAL(i, reader.tocIndex());
    }

    // The entry to highlight follows the reader, and never goes back while they read on.
    TEST_ASSERT_TRUE(reader.goTo(0, err));
    size_t last = 0;
    do {
        TEST_ASSERT_TRUE(reader.tocIndex() >= last);
        last = reader.tocIndex();
    } while (reader.next(err) == Turn::Moved);
    TEST_ASSERT_EQUAL(4, last);
}

void test_entry_in_a_chapter_without_text() {
    TEST_ASSERT_TRUE(open("blanks"));
    TEST_ASSERT_TRUE(reader.goToEntry(2, err));  // the third chapter is a picture
    TEST_ASSERT_EQUAL(3, reader.chapterIndex());
    TEST_ASSERT_EQUAL(0, reader.pageIndex());
}

void test_chapter_at_percent() {
    TEST_ASSERT_EQUAL(0, chapter_at_percent(0, 20));
    TEST_ASSERT_EQUAL(9, chapter_at_percent(50, 20));
    TEST_ASSERT_EQUAL(19, chapter_at_percent(100, 20));
    TEST_ASSERT_EQUAL(0, chapter_at_percent(100, 1));
    TEST_ASSERT_EQUAL(0, chapter_at_percent(100, 0));
}

// The 16 pixel font with every character and line 1.5 times as big, but the same drawings.
static std::vector<uint8_t> enlarge(std::vector<uint8_t> d) {
    d[5] = uint8_t(d[5] * 3 / 2);
    const size_t count = size_t(d[8] | (d[9] << 8));
    for (size_t i = 0; i < count; i++) {
        uint8_t& advance = d[10 + i * 14 + 12];
        advance = uint8_t(advance * 3 / 2);
    }
    return d;
}

int main() {
    fontData = read_file("test/fixtures/test-16.fnt");
    if (fontData.size() < 10) return 1;
    bigFontData = enlarge(fontData);
    if (!font.load(fontData.data(), fontData.size())) return 1;
    UNITY_BEGIN();
    RUN_TEST(test_turns_through_book_and_back);
    RUN_TEST(test_prev_goes_to_last_page_of_chapter);
    RUN_TEST(test_saved_place_that_no_longer_fits);
    RUN_TEST(test_missing_chapter_fails_with_message);
    RUN_TEST(test_not_an_epub);
    RUN_TEST(test_blank_chapters_are_skipped);
    RUN_TEST(test_go_to_chapter);
    RUN_TEST(test_font_size_change_keeps_place);
    RUN_TEST(test_toc_index);
    RUN_TEST(test_go_to_entry_inside_a_chapter);
    RUN_TEST(test_entry_in_a_chapter_without_text);
    RUN_TEST(test_chapter_at_percent);
    return UNITY_END();
}

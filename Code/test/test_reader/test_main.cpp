#include <unity.h>
#include <cstdint>
#include <fstream>
#include <iterator>
#include <string>
#include <vector>
#include "book_reader.h"

using Turn = BookReader::Turn;

static std::vector<uint8_t> fontData;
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

int main() {
    fontData = read_file("test/fixtures/test-16.fnt");
    if (!font.load(fontData.data(), fontData.size())) return 1;
    UNITY_BEGIN();
    RUN_TEST(test_turns_through_book_and_back);
    RUN_TEST(test_prev_goes_to_last_page_of_chapter);
    RUN_TEST(test_saved_place_that_no_longer_fits);
    RUN_TEST(test_missing_chapter_fails_with_message);
    RUN_TEST(test_not_an_epub);
    RUN_TEST(test_blank_chapters_are_skipped);
    return UNITY_END();
}

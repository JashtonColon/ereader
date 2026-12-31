#include <unity.h>
#include <cstdint>
#include <fstream>
#include <iterator>
#include <string>
#include <vector>
#include "manga_book.h"

// Made by tools/make_test_manga.py: 3 pages. In portrait they have 3, 1 and 2 views, in
// landscape 2, 1 and 1, and as strips 2, 2 and 3. Every byte of a view is page * 16 + view, plus 64 in
// landscape or 128 for a strip.
static std::vector<uint8_t> file;
static MemSource source(nullptr, 0);
static MangaBook book;
static std::string err;

static bool open(const std::string& path = "test/fixtures/mini.manga") {
    std::ifstream in(path, std::ios::binary);
    file.assign(std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>());
    source = MemSource(file.data(), file.size());
    return book.open(source, err);
}

static void expect_at(size_t page, size_t view) {
    TEST_ASSERT_EQUAL(page, book.page());
    TEST_ASSERT_EQUAL(view, book.view());
}

void setUp() {
    err.clear();
    book.setMode(false, true);
}
void tearDown() {}

static void walk(const std::vector<std::vector<size_t>>& places) {
    book.goTo(0);
    for (size_t i = 0; i < places.size(); i++) {
        expect_at(places[i][0], places[i][1]);
        TEST_ASSERT_EQUAL(i + 1 < places.size(), book.next());
    }
    for (size_t i = places.size(); i-- > 0;) {
        expect_at(places[i][0], places[i][1]);
        TEST_ASSERT_EQUAL(i > 0, book.prev());
    }
}

void test_forward_and_back_in_every_mode() {
    TEST_ASSERT_TRUE(open());
    TEST_ASSERT_EQUAL(3, book.pageCount());
    walk({{0, 0}, {0, 1}, {0, 2}, {1, 0}, {2, 0}, {2, 1}});
    book.setMode(false, false);
    walk({{0, 0}, {1, 0}, {2, 0}});
    book.setMode(true, true);
    walk({{0, 0}, {0, 1}, {1, 0}, {2, 0}});
    book.setMode(true, false);
    walk({{0, 0}, {0, 1}, {1, 0}, {1, 1}, {2, 0}, {2, 1}, {2, 2}});
}

void test_changing_mode_keeps_the_page() {
    TEST_ASSERT_TRUE(open());
    book.goTo(2, 1);
    book.setMode(false, true);  // no change
    expect_at(2, 1);
    book.setMode(true, true);
    expect_at(2, 0);
}

void test_go_to_stays_in_the_book() {
    TEST_ASSERT_TRUE(open());
    book.goTo(0, 2);
    expect_at(0, 2);
    book.goTo(99, 99);
    expect_at(2, 1);
}

void test_picture() {
    TEST_ASSERT_TRUE(open());
    book.goTo(2, 1);
    std::vector<uint8_t> out;
    TEST_ASSERT_TRUE(book.picture(out, err));
    TEST_ASSERT_EQUAL(MangaBook::kPictureSize, out.size());
    TEST_ASSERT_EQUAL(0x21, out.front());
    TEST_ASSERT_EQUAL(0x21, out.back());
    book.setMode(true, false);
    book.goTo(2, 1);
    TEST_ASSERT_TRUE(book.picture(out, err));
    TEST_ASSERT_EQUAL(0x80 + 0x21, out.front());
}

void test_missing_picture_fails_with_message() {
    TEST_ASSERT_TRUE(open("test/fixtures/hole.manga"));
    std::vector<uint8_t> out;
    TEST_ASSERT_FALSE(book.picture(out, err));
    TEST_ASSERT_FALSE(err.empty());
}

void test_other_files_are_refused() {
    for (const char* name : {"test/fixtures/mini.epub", "test/fixtures/test-16.fnt", "test/fixtures/none"}) {
        err.clear();
        TEST_ASSERT_FALSE(open(name));
        TEST_ASSERT_FALSE(err.empty());
    }
}

int main() {
    UNITY_BEGIN();
    RUN_TEST(test_forward_and_back_in_every_mode);
    RUN_TEST(test_changing_mode_keeps_the_page);
    RUN_TEST(test_go_to_stays_in_the_book);
    RUN_TEST(test_picture);
    RUN_TEST(test_missing_picture_fails_with_message);
    RUN_TEST(test_other_files_are_refused);
    return UNITY_END();
}

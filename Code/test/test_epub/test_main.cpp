#include <unity.h>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <iterator>
#include <string>
#include <utility>
#include <vector>
#include "epub.h"
#include "zip.h"

// The fixtures are made by: python tools/make_test_epubs.py

static std::vector<uint8_t> file;
static MemSource source(nullptr, 0);
static ZipReader zip;

void setUp() {}
void tearDown() {}

static bool open_bytes(std::vector<uint8_t> bytes, Book& b, std::string& err) {
    file = std::move(bytes);
    source = MemSource(file.data(), file.size());
    return zip.open(&source) && epub_open(zip, b, err);
}

static std::vector<uint8_t> fixture(const char* name) {
    std::ifstream in(std::string("test/fixtures/") + name + ".epub", std::ios::binary);
    return std::vector<uint8_t>(std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>());
}

static bool open(const char* name, Book& b) {
    std::string err;
    return open_bytes(fixture(name), b, err);
}

static std::vector<uint8_t> chapter(const char* name, size_t idx) {
    Book b;
    std::string err;
    std::vector<uint8_t> out;
    if (open(name, b)) epub_read_chapter(zip, b, idx, out, err);
    out.push_back(0);  // so that it can be used as a C string
    return out;
}

// Builds an uncompressed zip, for books that are too odd or too small to need a fixture.
using Files = std::vector<std::pair<std::string, std::string>>;

static std::vector<uint8_t> make_zip(const Files& files) {
    std::string body, dir;
    const auto num = [](size_t v, int bytes) {
        std::string s;
        for (int i = 0; i < bytes; i++) s += char(v >> (8 * i));
        return s;
    };
    const auto zeros = [](size_t n) { return std::string(n, '\0'); };
    for (const auto& f : files) {
        const std::string sizes = num(f.second.size(), 4) + num(f.second.size(), 4) + num(f.first.size(), 2);
        dir += "PK\x01\x02" + zeros(16) + sizes + zeros(12) + num(body.size(), 4) + f.first;
        body += "PK\x03\x04" + zeros(14) + sizes + zeros(2) + f.first + f.second;
    }
    const std::string all = body + dir + "PK\x05\x06" + zeros(4) + num(files.size(), 2) +
                            num(files.size(), 2) + num(dir.size(), 4) + num(body.size(), 4) + zeros(2);
    return std::vector<uint8_t>(all.begin(), all.end());
}

static const char* const kContainer =
    "<container><rootfiles><rootfile full-path='book/x.opf'/></rootfiles></container>";

// A two-chapter book whose manifest also has `extraItems`.
static Files book_with(const std::string& extraItems) {
    return {{"META-INF/container.xml", kContainer},
            {"book/x.opf",
             "<package><metadata><dc:title>T</dc:title></metadata><manifest>"
             "<item id='a' href='a.xhtml'/><item id='b' href='b.xhtml'/>" + extraItems +
             "</manifest><spine><itemref idref='a'/><itemref idref='b'/></spine></package>"},
            {"book/a.xhtml", "<p>A</p>"},
            {"book/b.xhtml", "<p>B</p>"}};
}

void test_mini_opens_with_toc() {
    Book b;
    TEST_ASSERT_TRUE(open("mini", b));
    TEST_ASSERT_EQUAL(2, b.spine.size());
    TEST_ASSERT_EQUAL(2, b.toc.size());
    TEST_ASSERT_EQUAL_STRING("Chapter One", b.toc[0].title.c_str());
    TEST_ASSERT_EQUAL(1, b.toc[1].spineIndex);
    TEST_ASSERT_EQUAL_STRING("Mini Book", b.title.c_str());
}

void test_chapter_extracts_inflated() {
    auto ch = chapter("mini", 1);
    TEST_ASSERT_NOT_NULL(strstr((char*)ch.data(), "Second chapter text"));
    TEST_ASSERT_NOT_NULL(strstr((char*)ch.data(), "</html>"));
}

void test_long_chapter_extracts_whole() {  // its compressed data is read in several chunks
    const std::string ch((char*)chapter("nonav", 2).data());
    size_t pos = 0;
    for (int i = 1; i <= 5000; i++) {
        pos = ch.find(" " + std::to_string(i) + ",", pos);
        TEST_ASSERT_TRUE(pos != std::string::npos);
    }
    TEST_ASSERT_TRUE(ch.find("</html>", pos) != std::string::npos);
}

void test_no_nav_falls_back() {
    Book b;
    TEST_ASSERT_TRUE(open("nonav", b));
    TEST_ASSERT_EQUAL(b.spine.size(), b.toc.size());
    TEST_ASSERT_EQUAL_STRING("Chapter 1", b.toc[0].title.c_str());
}

void test_subdir_and_percent_paths() {
    Book b;
    TEST_ASSERT_TRUE(open("subdir", b));
    TEST_ASSERT_EQUAL_STRING("a/text/ch 1.xhtml", b.spine[0].c_str());
    TEST_ASSERT_NOT_NULL(strstr((char*)chapter("subdir", 0).data(), "First chapter text"));
}

void test_missing_spine_item_errors() {
    Book b;
    std::vector<uint8_t> out;
    std::string err;
    TEST_ASSERT_TRUE(open("broken", b));
    TEST_ASSERT_TRUE(epub_read_chapter(zip, b, 0, out, err));
    TEST_ASSERT_FALSE(epub_read_chapter(zip, b, 1, out, err));
    TEST_ASSERT_TRUE(err.size() > 0);
}

void test_oversize_and_bad_method() {
    Book b;
    TEST_ASSERT_TRUE(open("stored64", b));
    for (const char* name : {"OEBPS/big.xhtml", "OEBPS/method9.xhtml"}) {
        const ZipEntry* e = zip.find(name);
        TEST_ASSERT_NOT_NULL(e);
        std::vector<uint8_t> out;
        std::string err;
        TEST_ASSERT_FALSE(zip.extract(*e, out, err));
        TEST_ASSERT_TRUE(err.size() > 0);
        TEST_ASSERT_EQUAL(0, out.size());
    }
}

void test_not_a_zip() {
    ZipReader z;
    MemSource m((const uint8_t*)"hello", 5);
    TEST_ASSERT_FALSE(z.open(&m));
}

void test_truncated_zip_does_not_open() {
    const std::vector<uint8_t> whole = fixture("mini");
    for (size_t len = 0; len < whole.size(); len++) {
        std::vector<uint8_t> cut(whole.begin(), whole.begin() + len);
        MemSource m(cut.data(), cut.size());
        ZipReader z;
        TEST_ASSERT_FALSE(z.open(&m));
    }
}

void test_damaged_bytes_do_not_crash() {
    const std::vector<uint8_t> whole = fixture("mini");
    for (size_t i = 0; i < whole.size(); i++) {
        for (uint8_t flip : {0x01, 0x80, 0xFF}) {
            std::vector<uint8_t> bad = whole;
            bad[i] ^= flip;
            Book b;
            std::string err;
            if (!open_bytes(bad, b, err)) continue;
            std::vector<uint8_t> out;
            for (size_t c = 0; c < b.spine.size(); c++) epub_read_chapter(zip, b, c, out, err);
        }
    }
}

void test_epub3_nav_only() {
    Files f = book_with("<item id='n' href='toc/nav.xhtml' properties='scripted nav'/>");
    f.push_back({"book/toc/nav.xhtml",
                 "<nav epub:type='landmarks'><a href='../a.xhtml'>Cover</a></nav>"
                 "<nav epub:type='toc'><!-- <a href='../a.xhtml'>No</a> --><ol>"
                 "<li><a href='../a.xhtml'>One &amp; <em>only</em></a></li>"
                 "<li><a href='../b.xhtml#x'>\n Two </a></li>"
                 "<li><a href='../gone.xhtml'>Gone</a></li></ol></nav>"});
    Book b;
    std::string err;
    TEST_ASSERT_TRUE(open_bytes(make_zip(f), b, err));
    TEST_ASSERT_EQUAL(2, b.toc.size());
    TEST_ASSERT_EQUAL_STRING("One & only", b.toc[0].title.c_str());
    TEST_ASSERT_EQUAL_STRING("Two", b.toc[1].title.c_str());
    TEST_ASSERT_EQUAL(1, b.toc[1].spineIndex);
}

void test_toc_entries_inside_a_chapter() {
    Book b;
    TEST_ASSERT_TRUE(open("packed", b));
    TEST_ASSERT_EQUAL(5, b.toc.size());
    TEST_ASSERT_EQUAL_STRING("", b.toc[0].anchor.c_str());
    TEST_ASSERT_EQUAL_STRING("c1", b.toc[1].anchor.c_str());
    TEST_ASSERT_EQUAL_STRING("c 3", b.toc[3].anchor.c_str());
    TEST_ASSERT_EQUAL(0, b.toc[3].spineIndex);
    TEST_ASSERT_EQUAL(1, b.toc[4].spineIndex);

    TEST_ASSERT_TRUE(open("mini", b));  // the same in an EPUB 2 table of contents
    TEST_ASSERT_EQUAL_STRING("start", b.toc[1].anchor.c_str());
}

void test_missing_toc_file_falls_back() {
    Book b;
    std::string err;
    TEST_ASSERT_TRUE(open_bytes(
        make_zip(book_with("<item id='n' href='toc.ncx' media-type='application/x-dtbncx+xml'/>")), b, err));
    TEST_ASSERT_EQUAL(2, b.toc.size());
    TEST_ASSERT_EQUAL_STRING("Chapter 2", b.toc[1].title.c_str());
}

void test_zip_that_is_not_a_book_errors() {
    Book b;
    std::string err;
    TEST_ASSERT_FALSE(open_bytes(make_zip({{"photo.txt", "hi"}}), b, err));
    TEST_ASSERT_TRUE(err.size() > 0);
    err.clear();
    TEST_ASSERT_FALSE(open_bytes(
        make_zip({{"META-INF/container.xml", kContainer}, {"book/x.opf", "<package/>"}}), b, err));
    TEST_ASSERT_TRUE(err.size() > 0);
}

int main() {
    UNITY_BEGIN();
    if (fixture("mini").empty()) {
        printf("Can't load test/fixtures/mini.epub. Run the tests from the Code folder.\n");
        return 1;
    }
    RUN_TEST(test_mini_opens_with_toc);
    RUN_TEST(test_chapter_extracts_inflated);
    RUN_TEST(test_long_chapter_extracts_whole);
    RUN_TEST(test_no_nav_falls_back);
    RUN_TEST(test_subdir_and_percent_paths);
    RUN_TEST(test_missing_spine_item_errors);
    RUN_TEST(test_oversize_and_bad_method);
    RUN_TEST(test_not_a_zip);
    RUN_TEST(test_truncated_zip_does_not_open);
    RUN_TEST(test_damaged_bytes_do_not_crash);
    RUN_TEST(test_epub3_nav_only);
    RUN_TEST(test_toc_entries_inside_a_chapter);
    RUN_TEST(test_missing_toc_file_falls_back);
    RUN_TEST(test_zip_that_is_not_a_book_errors);
    return UNITY_END();
}

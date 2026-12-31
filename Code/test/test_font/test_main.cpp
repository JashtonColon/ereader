#include <unity.h>
#include <cstdint>
#include <cstdio>
#include <fstream>
#include <iterator>
#include <vector>
#include "font.h"

// Made with: python tools/fontgen.py tools/fonts/Literata-Regular.ttf 16 test/fixtures/test-16.fnt
static const char* const kFixture = "test/fixtures/test-16.fnt";

static std::vector<uint8_t> fnt;
static Font font;

void setUp() {}
void tearDown() {}

void test_load_rejects_bad_magic() {
    Font f;
    TEST_ASSERT_FALSE(f.load((const uint8_t*)"XXXX", 4));
    std::vector<uint8_t> bad = fnt;  // full length, so only the magic is wrong
    bad[0] = 'X';
    TEST_ASSERT_FALSE(f.load(bad.data(), bad.size()));
}

void test_load_rejects_truncated() {
    // Every shorter length, each in its own exact-size buffer.
    for (size_t len = 0; len < fnt.size(); len++) {
        std::vector<uint8_t> cut(fnt.begin(), fnt.begin() + len);
        Font f;
        TEST_ASSERT_FALSE(f.load(cut.data(), cut.size()));
    }
}

void test_ascii_glyph_has_advance() {
    TEST_ASSERT_TRUE(font.glyph('A')->advance > 0);
    TEST_ASSERT_TRUE(font.glyph('A')->w > 0);
    TEST_ASSERT_TRUE(font.glyph('A') != font.glyph('?'));
}

void test_missing_glyph_falls_back() {
    TEST_ASSERT_EQUAL_PTR(font.glyph('?'), font.glyph(0x1F600));  // emoji
}

void test_accented_letters_and_symbols() {
    for (uint32_t cp : {0x101, 0x1CE, 0x1D0, 0x1D4, 0x151, 0x15E, 0x41B, 0x3BB, 0x1EBF, 0x2022, 0x20AC}) {
        TEST_ASSERT_TRUE(font.glyph(cp) != font.glyph('?'));
        TEST_ASSERT_TRUE(font.glyph(cp)->w > 0);
    }
}

void test_invisible_characters_take_no_space() {
    TEST_ASSERT_EQUAL(font.textWidth("ab", 2), font.textWidth("a\xE2\x80\x8B" "b", 5));  // U+200B
    TEST_ASSERT_EQUAL(16, font.textWidth("\xE2\x80\x83", 3));  // but an em space does
}

void test_text_width_counts_missing() {
    TEST_ASSERT_TRUE(font.textWidth("?", 1) > 0);
    TEST_ASSERT_EQUAL(font.textWidth("?", 1), font.textWidth("\xE4\xB8\xAD", 3));  // CJK
}

void test_utf8_bad_byte_advances() {
    const char* s = "\xFF" "a";
    const char* p = s;
    TEST_ASSERT_EQUAL_HEX32(0xFFFD, utf8_next(p, s + 2));
    TEST_ASSERT_EQUAL_PTR(s + 1, p);
    TEST_ASSERT_EQUAL_HEX32('a', utf8_next(p, s + 2));
}

int main() {
    std::ifstream in(kFixture, std::ios::binary);
    fnt.assign(std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>());

    UNITY_BEGIN();
    if (!font.load(fnt.data(), fnt.size())) {
        printf("Can't load %s. Run the tests from the Code folder.\n", kFixture);
        return 1;
    }
    RUN_TEST(test_load_rejects_bad_magic);
    RUN_TEST(test_load_rejects_truncated);
    RUN_TEST(test_ascii_glyph_has_advance);
    RUN_TEST(test_missing_glyph_falls_back);
    RUN_TEST(test_accented_letters_and_symbols);
    RUN_TEST(test_invisible_characters_take_no_space);
    RUN_TEST(test_text_width_counts_missing);
    RUN_TEST(test_utf8_bad_byte_advances);
    return UNITY_END();
}

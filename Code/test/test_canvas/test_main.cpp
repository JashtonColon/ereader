#include <unity.h>
#include <climits>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <iterator>
#include <vector>
#include "canvas.h"

static const char* const kFixture = "test/fixtures/test-16.fnt";

static constexpr size_t kGuard = 256;
static constexpr uint8_t kCanary = 0xA5;
static uint8_t memory[kGuard + Canvas::kBufferSize + kGuard];
static uint8_t* const buf = memory + kGuard;
static Canvas c(buf);

static std::vector<uint8_t> fnt;
static Font font;

static void guard_fill() {
    memset(memory, kCanary, sizeof memory);
    c.clear();
}

static bool guards_intact() {
    for (size_t i = 0; i < kGuard; i++) {
        if (memory[i] != kCanary || buf[Canvas::kBufferSize + i] != kCanary) return false;
    }
    return true;
}

static int ink_count_in(int x, int y, int w, int h) {
    int n = 0;
    for (int py = y; py < y + h; py++) {
        for (int px = x; px < x + w; px++) n += c.getPixel(px, py);
    }
    return n;
}

static int ink_count() { return ink_count_in(0, 0, Canvas::W, Canvas::H); }

void setUp() { guard_fill(); }
void tearDown() { TEST_ASSERT_TRUE(guards_intact()); }

void test_clear_is_white() {
    memset(buf, 0, Canvas::kBufferSize);
    c.clear();
    for (size_t i = 0; i < Canvas::kBufferSize; i++) TEST_ASSERT_EQUAL_HEX8(0xFF, buf[i]);
}

void test_set_get_corners() {
    c.setPixel(0, 0, true);
    c.setPixel(479, 799, true);
    TEST_ASSERT_TRUE(c.getPixel(0, 0));
    TEST_ASSERT_TRUE(c.getPixel(479, 799));
    TEST_ASSERT_FALSE(c.getPixel(1, 0));
    c.setPixel(0, 0, false);
    TEST_ASSERT_FALSE(c.getPixel(0, 0));
    TEST_ASSERT_EQUAL(1, ink_count());
}

void test_buffer_matches_panel_layout() {
    c.setPixel(0, 0, true);      // panel (0, 479): start of the last row
    c.setPixel(479, 799, true);  // panel (799, 0): end of the first row
    TEST_ASSERT_EQUAL_HEX8(0x7F, buf[479 * 100]);
    TEST_ASSERT_EQUAL_HEX8(0xFE, buf[99]);
}

void test_offscreen_is_clipped() {
    c.setPixel(-1, 0, true);
    c.setPixel(480, 0, true);
    c.setPixel(0, -1, true);
    c.setPixel(0, 800, true);
    TEST_ASSERT_EQUAL(0, ink_count());
    c.drawText(470, 10, "WWWW", 4, font);
    c.drawText(-5, 3, "WWWW", 4, font);
    c.drawText(470, 805, "WWWW", 4, font);
    TEST_ASSERT_TRUE(guards_intact());
}

void test_fill_rect() {
    c.fillRect(10, 20, 30, 40, true);
    TEST_ASSERT_EQUAL(30 * 40, ink_count());
    TEST_ASSERT_EQUAL(30 * 40, ink_count_in(10, 20, 30, 40));
    c.fillRect(10, 20, 30, 39, false);
    TEST_ASSERT_EQUAL(30, ink_count());
}

void test_fill_rect_is_clipped() {
    c.fillRect(-5, -5, 10, 10, true);
    TEST_ASSERT_EQUAL(5 * 5, ink_count());
    c.fillRect(100, 100, 0, 10, true);
    c.fillRect(100, 100, 10, -10, true);
    TEST_ASSERT_EQUAL(5 * 5, ink_count());
    c.fillRect(470, 790, INT_MAX, INT_MAX, true);
    TEST_ASSERT_EQUAL(5 * 5 + 10 * 10, ink_count());
}

void test_draw_text_puts_ink() {
    c.drawText(10, 30, "A", 1, font);
    TEST_ASSERT_TRUE(ink_count_in(10, 0, 40, 40) > 0);
}

// Every pixel of a glyph lands where the font says, so text can't come out mirrored or shifted.
void test_draw_text_matches_glyph() {
    const Glyph& g = *font.glyph('R');
    c.drawText(100, 200, "R", 1, font);
    int ink = 0;
    for (int row = 0; row < g.h; row++) {
        for (int col = 0; col < g.w; col++) {
            const bool want = g.bits[row * ((g.w + 7) / 8) + col / 8] & (0x80 >> (col % 8));
            TEST_ASSERT_EQUAL(want, c.getPixel(100 + g.xoff + col, 200 + g.yoff + row));
            ink += want;
        }
    }
    TEST_ASSERT_EQUAL(ink, ink_count());
}

void test_draw_text_advances() {
    const std::vector<uint8_t> blank(buf, buf + Canvas::kBufferSize);
    c.drawText(50, 100, "a\xC3\xA9z", 4, font);
    const std::vector<uint8_t> together(buf, buf + Canvas::kBufferSize);
    c.clear();
    c.drawText(50, 100, "a", 1, font);
    c.drawText(50 + font.textWidth("a", 1), 100, "\xC3\xA9", 2, font);
    c.drawText(50 + font.textWidth("a\xC3\xA9", 3), 100, "z", 1, font);
    TEST_ASSERT_TRUE(blank != together);
    TEST_ASSERT_EQUAL_MEMORY(together.data(), buf, Canvas::kBufferSize);
}

// "e" and a separate accent (U+0301) takes the same space as "e", with the accent above it.
void test_accent_goes_on_the_letter_before() {
    const Glyph& e = *font.glyph('e');
    c.drawText(100, 200, "e", 1, font);
    const int plain = ink_count();
    c.drawText(100, 200, "e\xCC\x81", 3, font);
    const int accent = ink_count() - plain;
    TEST_ASSERT_TRUE(accent > 0);
    TEST_ASSERT_EQUAL(accent, ink_count_in(100 + e.xoff, 180, e.w, 20 + e.yoff));
    TEST_ASSERT_EQUAL(font.textWidth("e", 1), font.textWidth("e\xCC\x81", 3));
}

void test_unloaded_font_draws_nothing() {
    Font none;
    c.drawText(10, 30, "A", 1, none);
    TEST_ASSERT_EQUAL(0, ink_count());
}

void test_draw_page() {
    const FontSet fonts{{&font, &font, &font, &font}};
    Page page{};
    page.items.push_back({24, 50, Style{}, "Hello"});
    page.items.push_back({24, 80, Style{}, "there"});
    c.drawPage(page, fonts);
    const std::vector<uint8_t> drawn(buf, buf + Canvas::kBufferSize);
    c.clear();
    c.drawText(24, 50, "Hello", 5, font);
    c.drawText(24, 80, "there", 5, font);
    TEST_ASSERT_EQUAL_MEMORY(drawn.data(), buf, Canvas::kBufferSize);
    TEST_ASSERT_TRUE(ink_count() > 0);
}

void test_landscape() {
    guard_fill();
    Canvas wide(buf, true);
    TEST_ASSERT_EQUAL(800, wide.width());
    TEST_ASSERT_EQUAL(480, wide.height());
    wide.setPixel(0, 0, true);
    wide.setPixel(799, 479, true);
    TEST_ASSERT_EQUAL_HEX8(0x7F, buf[0]);
    TEST_ASSERT_EQUAL_HEX8(0xFE, buf[Canvas::kBufferSize - 1]);
    // The portrait top is on the left.
    TEST_ASSERT_TRUE(c.getPixel(479, 0));
    TEST_ASSERT_TRUE(c.getPixel(0, 799));
    wide.fillRect(-5, -5, 2000, 2000, true);
    wide.setPixel(800, 0, true);
    wide.setPixel(0, 480, true);
    TEST_ASSERT_TRUE(guards_intact());
    TEST_ASSERT_EQUAL(480 * 800, ink_count_in(0, 0, 480, 800));
}

int main() {
    std::ifstream in(kFixture, std::ios::binary);
    fnt.assign(std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>());

    UNITY_BEGIN();
    if (!font.load(fnt.data(), fnt.size())) {
        printf("Can't load %s. Run the tests from the Code folder.\n", kFixture);
        return 1;
    }
    RUN_TEST(test_clear_is_white);
    RUN_TEST(test_set_get_corners);
    RUN_TEST(test_buffer_matches_panel_layout);
    RUN_TEST(test_offscreen_is_clipped);
    RUN_TEST(test_fill_rect);
    RUN_TEST(test_fill_rect_is_clipped);
    RUN_TEST(test_draw_text_puts_ink);
    RUN_TEST(test_draw_text_matches_glyph);
    RUN_TEST(test_draw_text_advances);
    RUN_TEST(test_accent_goes_on_the_letter_before);
    RUN_TEST(test_unloaded_font_draws_nothing);
    RUN_TEST(test_draw_page);
    RUN_TEST(test_landscape);
    return UNITY_END();
}

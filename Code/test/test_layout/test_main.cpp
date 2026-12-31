#include <unity.h>
#include <cstdint>
#include <cstdio>
#include <fstream>
#include <iterator>
#include <string>
#include <vector>
#include "layout.h"

static const char* const kFixture = "test/fixtures/test-16.fnt";

static std::vector<uint8_t> fnt;
static Font font;
static FontSet fs;
static const LayoutParams P;

void setUp() {}
void tearDown() {}

static Block para(const std::string& text) { return {BlockKind::Paragraph, {{text, Style::Regular}}}; }
static Block heading(const std::string& text) { return {BlockKind::Heading, {{text, Style::Regular}}}; }
static std::vector<Block> blocks(const std::string& text) { return {para(text)}; }

// About `chars` characters of text, in paragraphs of 60 words.
static std::vector<Block> lorem(size_t chars) {
    static const char* const kWords[] = {"lorem", "ipsum", "dolor", "sit", "amet,", "consectetur",
                                         "adipiscing", "elit", "sed", "do", "eiusmod", "tempor."};
    std::vector<Block> out;
    std::string text;
    size_t total = 0;
    for (size_t i = 0; total < chars; i++) {
        if (!text.empty()) text += ' ';
        const std::string word = kWords[i * 7 % 12];
        text += word;
        total += word.size() + 1;
        if (i % 60 == 59) {
            out.push_back(para(text));
            text.clear();
        }
    }
    if (!text.empty()) out.push_back(para(text));
    return out;
}

static std::vector<PlacedText> all_items(const std::vector<Page>& pages) {
    std::vector<PlacedText> out;
    for (const auto& p : pages) out.insert(out.end(), p.items.begin(), p.items.end());
    return out;
}

static int width(const PlacedText& it) {
    return fs.f[size_t(it.style)]->textWidth(it.text.data(), it.text.size());
}

static bool before(Pos a, Pos b) { return a.block != b.block ? a.block < b.block : a.byte < b.byte; }

static int line_height() { return font.lineHeight() * P.lineSpacingPct / 100; }

static std::string without_spaces(const std::string& s) {
    std::string out;
    for (char c : s)
        if (c != ' ') out += c;
    return out;
}

// --- From the plan ---

void test_short_text_one_page() {
    auto pg = paginate(blocks("Hello world"), fs, P);
    TEST_ASSERT_EQUAL(1, pg.size());
    TEST_ASSERT_EQUAL(1, pg[0].items.size());
    TEST_ASSERT_EQUAL_STRING("Hello world", pg[0].items[0].text.c_str());
}

void test_lines_fit_width() {
    for (auto& it : all_items(paginate(lorem(2000), fs, P)))
        TEST_ASSERT_TRUE(it.x + width(it) <= P.width - P.marginX);
}

void test_many_paragraphs_paginate() {
    auto pg = paginate(lorem(20000), fs, P);
    TEST_ASSERT_TRUE(pg.size() > 3);
    for (auto& p : pg)
        for (auto& it : p.items) TEST_ASSERT_TRUE(it.baseline <= P.height - P.marginBottom);
}

void test_overlong_word_is_broken() {
    auto pg = paginate(blocks(std::string(500, 'W')), fs, P);
    TEST_ASSERT_TRUE(pg.size() >= 1);
    std::string text;
    for (auto& it : all_items(pg)) {
        TEST_ASSERT_TRUE(it.x + width(it) <= P.width - P.marginX);
        text += it.text;
    }
    TEST_ASSERT_EQUAL(500, text.size());
}

void test_unknown_chars_take_space() {
    auto pg = paginate(blocks("\xF0\x9F\x98\x80\xF0\x9F\x98\x80"), fs, P);
    TEST_ASSERT_EQUAL(1, pg[0].items.size());
    TEST_ASSERT_TRUE(width(pg[0].items[0]) > 0);
}

void test_page_start_positions_increase() {
    auto pg = paginate(lorem(20000), fs, P);
    for (size_t i = 1; i < pg.size(); i++) TEST_ASSERT_TRUE(before(pg[i - 1].start, pg[i].start));
}

void test_page_for_pos_roundtrip() {
    auto pg = paginate(lorem(20000), fs, P);
    for (size_t i = 0; i < pg.size(); i++) TEST_ASSERT_EQUAL(i, page_for_pos(pg, pg[i].start));
    // One byte before a page starts is still the previous page.
    for (size_t i = 1; i < pg.size(); i++) {
        Pos pos = pg[i].start;
        if (pos.byte == 0) continue;
        pos.byte--;
        TEST_ASSERT_EQUAL(i - 1, page_for_pos(pg, pos));
    }
    TEST_ASSERT_EQUAL(pg.size() - 1, page_for_pos(pg, {999999, 0}));
}

void test_empty_input_one_blank_page() {
    auto pg = paginate({}, fs, P);
    TEST_ASSERT_EQUAL(1, pg.size());
    TEST_ASSERT_EQUAL(0, pg[0].items.size());
    TEST_ASSERT_EQUAL(0, page_for_pos(pg, {0, 0}));
}

// --- Extra ---

void test_no_text_is_lost() {
    auto in = lorem(20000);
    std::string want, got;
    for (auto& b : in) want += b.runs[0].text;
    for (auto& it : all_items(paginate(in, fs, P))) got += it.text;
    TEST_ASSERT_TRUE(without_spaces(want) == without_spaces(got));
}

void test_only_first_line_is_indented() {
    auto items = all_items(paginate(lorem(200), fs, P));  // one paragraph
    TEST_ASSERT_TRUE(items.size() > 1);
    TEST_ASSERT_EQUAL(P.marginX + P.paraIndent, items[0].x);
    for (size_t i = 1; i < items.size(); i++) TEST_ASSERT_EQUAL(P.marginX, items[i].x);
}

void test_heading_is_bold_with_blank_lines() {
    auto items = all_items(paginate({para("One"), heading("Two"), para("Three")}, fs, P));
    TEST_ASSERT_EQUAL(3, items.size());
    TEST_ASSERT_TRUE(items[1].style == Style::Bold);
    TEST_ASSERT_EQUAL(P.marginX, items[1].x);
    TEST_ASSERT_EQUAL(2 * line_height(), items[1].baseline - items[0].baseline);
    TEST_ASSERT_EQUAL(2 * line_height(), items[2].baseline - items[1].baseline);
}

void test_heading_at_page_top_has_no_gap() {
    auto items = all_items(paginate({heading("Title")}, fs, P));
    TEST_ASSERT_EQUAL(P.marginTop + font.ascent(), items[0].baseline);
}

// `lines` short paragraphs, then `rest`.
static std::vector<Page> after_lines(int lines, std::vector<Block> rest) {
    std::vector<Block> in(size_t(lines), para("x"));
    in.insert(in.end(), rest.begin(), rest.end());
    return paginate(in, fs, P);
}

static std::string first_text(const Page& p) { return p.items.empty() ? "" : p.items[0].text; }

void test_heading_stays_with_its_text() {
    const int perPage = int(paginate(std::vector<Block>(500, para("x")), fs, P)[0].items.size());
    // The heading, its text and the blank lines around the heading take 4 lines.
    auto pg = after_lines(perPage - 4, {heading("Title"), para("text")});
    TEST_ASSERT_EQUAL(1, pg.size());
    for (int lines = perPage - 3; lines <= perPage; lines++) {
        pg = after_lines(lines, {heading("Title"), para("text")});
        TEST_ASSERT_EQUAL(2, pg.size());
        TEST_ASSERT_EQUAL_STRING("Title", first_text(pg[1]).c_str());
        TEST_ASSERT_EQUAL(P.marginTop + font.ascent(), pg[1].items[0].baseline);
        TEST_ASSERT_EQUAL(lines, pg[1].start.block);
        TEST_ASSERT_EQUAL(0, pg[1].start.byte);
    }

    // Two headings in a row stay together too.
    pg = after_lines(perPage - 4, {heading("Part"), heading("Title"), para("text")});
    TEST_ASSERT_EQUAL_STRING("Part", first_text(pg[1]).c_str());

    // With no text after it, only the heading has to fit.
    TEST_ASSERT_EQUAL(1, after_lines(perPage - 2, {heading("Title")}).size());
}

void test_heading_longer_than_a_page() {
    std::string words;
    for (int i = 0; i < 3000; i++) words += "word ";
    auto pg = after_lines(3, {heading(words), para("text")});
    TEST_ASSERT_TRUE(pg.size() > 2);
    TEST_ASSERT_TRUE(pg[0].items.size() > 4);  // it starts right away, since no page can hold it
    TEST_ASSERT_TRUE(paginate(std::vector<Block>(200, heading("Title")), fs, P).size() > 2);
}

void test_line_break_starts_new_line() {
    auto items = all_items(paginate(blocks("one\ntwo"), fs, P));
    TEST_ASSERT_EQUAL(2, items.size());
    TEST_ASSERT_EQUAL_STRING("one", items[0].text.c_str());
    TEST_ASSERT_EQUAL_STRING("two", items[1].text.c_str());
    TEST_ASSERT_EQUAL(line_height(), items[1].baseline - items[0].baseline);
}

void test_style_change_keeps_word_together() {
    // "un" + italic "believable" is one word, so it must wrap as one.
    std::string filler;
    while (font.textWidth(filler.data(), filler.size()) < P.width - 2 * P.marginX - P.paraIndent - 40)
        filler += "a ";
    std::vector<Block> in = {{BlockKind::Paragraph,
                              {{filler + "un", Style::Regular}, {"believable", Style::Italic}}}};
    auto items = all_items(paginate(in, fs, P));
    TEST_ASSERT_EQUAL(3, items.size());
    TEST_ASSERT_EQUAL_STRING("un", items[1].text.c_str());
    TEST_ASSERT_EQUAL_STRING("believable", items[2].text.c_str());
    TEST_ASSERT_TRUE(items[2].style == Style::Italic);
    TEST_ASSERT_EQUAL(items[1].baseline, items[2].baseline);
    TEST_ASSERT_EQUAL(items[1].x + width(items[1]), items[2].x);
}

void test_tiny_screen_still_finishes() {
    LayoutParams tiny;
    tiny.width = 10;
    tiny.height = 10;
    auto pg = paginate(blocks("ab c"), fs, tiny);
    TEST_ASSERT_EQUAL(3, pg.size());  // one character per page
}

int main() {
    std::ifstream in(kFixture, std::ios::binary);
    fnt.assign(std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>());

    UNITY_BEGIN();
    if (!font.load(fnt.data(), fnt.size())) {
        printf("Can't load %s. Run the tests from the Code folder.\n", kFixture);
        return 1;
    }
    for (auto& f : fs.f) f = &font;
    RUN_TEST(test_short_text_one_page);
    RUN_TEST(test_lines_fit_width);
    RUN_TEST(test_many_paragraphs_paginate);
    RUN_TEST(test_overlong_word_is_broken);
    RUN_TEST(test_unknown_chars_take_space);
    RUN_TEST(test_page_start_positions_increase);
    RUN_TEST(test_page_for_pos_roundtrip);
    RUN_TEST(test_empty_input_one_blank_page);
    RUN_TEST(test_no_text_is_lost);
    RUN_TEST(test_only_first_line_is_indented);
    RUN_TEST(test_heading_is_bold_with_blank_lines);
    RUN_TEST(test_heading_at_page_top_has_no_gap);
    RUN_TEST(test_heading_stays_with_its_text);
    RUN_TEST(test_heading_longer_than_a_page);
    RUN_TEST(test_line_break_starts_new_line);
    RUN_TEST(test_style_change_keeps_word_together);
    RUN_TEST(test_tiny_screen_still_finishes);
    return UNITY_END();
}

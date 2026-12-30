#pragma once
#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>
#include "font.h"
#include "xhtml.h"

// One font per Style, all loaded. The fonts must outlive the call that uses them.
struct FontSet {
    const Font* f[4];  // indexed by Style
};

struct LayoutParams {
    int16_t width = 480, height = 800;
    int16_t marginX = 24, marginTop = 24, marginBottom = 40;
    int16_t paraIndent = 24;
    uint8_t lineSpacingPct = 120;
};

// A place in a chapter. It doesn't depend on the font or margins, so it still points at the same
// text after the font size changes.
struct Pos {
    uint32_t block;
    uint32_t byte;  // offset into that block's run texts joined together
};

// A piece of one line in one style. Draw it with the pen starting at (x, baseline).
struct PlacedText {
    int16_t x, baseline;
    Style style;
    std::string text;
};

struct Page {
    Pos start;
    std::vector<PlacedText> items;
};

// Splits a chapter into pages. Always returns at least one page, which is blank if there is no text.
std::vector<Page> paginate(const std::vector<Block>& blocks, const FontSet& fonts, const LayoutParams& p);

// Index of the page that contains pos: 0 if pos is before the first page, the last page if it's
// past the end.
size_t page_for_pos(const std::vector<Page>& pages, Pos pos);

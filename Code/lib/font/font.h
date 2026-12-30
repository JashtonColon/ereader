#pragma once
#include <cstddef>
#include <cstdint>
#include <vector>

// One character's bitmap: 1 bit per pixel, leftmost pixel in the high bit, rows padded to a byte,
// 1 = ink. Its top-left corner goes at (pen x + xoff, baseline + yoff), with y pointing down.
struct Glyph {
    uint8_t w, h;
    int8_t xoff, yoff;
    uint8_t advance;
    const uint8_t* bits;
};

// A bitmap font made by tools/fontgen.py, which also documents the file format.
class Font {
public:
    // Returns false if the data isn't a valid font. The font points into `data` instead of
    // copying it, so `data` must stay in memory for as long as the font is used.
    bool load(const uint8_t* data, size_t len);

    // A character the font doesn't have gives the '?' glyph. Never null after a successful load.
    const Glyph* glyph(uint32_t cp) const;

    uint8_t lineHeight() const { return lineHeight_; }
    uint8_t ascent() const { return ascent_; }
    int textWidth(const char* utf8, size_t len) const;

private:
    std::vector<uint32_t> codepoints_;  // sorted; codepoints_[i] belongs to glyphs_[i]
    std::vector<Glyph> glyphs_;
    size_t fallback_ = 0;  // index of '?'
    uint8_t lineHeight_ = 0;
    uint8_t ascent_ = 0;
};

// Reads one character and moves p past it. A bad byte gives U+FFFD and moves p by one.
// p must be before end.
uint32_t utf8_next(const char*& p, const char* end);

#include "font.h"

#include <algorithm>
#include <cstring>
#include <utility>

namespace {

constexpr size_t kHeaderSize = 10;
constexpr size_t kGlyphSize = 14;

// Byte by byte, because the data may not be aligned.
uint16_t read_u16(const uint8_t* p) { return uint16_t(p[0] | (p[1] << 8)); }
uint32_t read_u32(const uint8_t* p) {
    return uint32_t(p[0]) | (uint32_t(p[1]) << 8) | (uint32_t(p[2]) << 16) | (uint32_t(p[3]) << 24);
}

}  // namespace

bool Font::load(const uint8_t* data, size_t len) {
    *this = Font();
    if (!data || len < kHeaderSize || memcmp(data, "EFNT", 4) != 0 || data[4] != 1) return false;

    const size_t count = read_u16(data + 8);
    if (count > (len - kHeaderSize) / kGlyphSize) return false;
    const uint8_t* const table = data + kHeaderSize;
    const uint8_t* const blob = table + count * kGlyphSize;
    const size_t blobSize = len - kHeaderSize - count * kGlyphSize;

    Font f;
    f.lineHeight_ = data[5];
    f.ascent_ = data[6];
    if (f.lineHeight_ == 0) return false;
    f.codepoints_.reserve(count);
    f.glyphs_.reserve(count);
    for (size_t i = 0; i < count; i++) {
        const uint8_t* e = table + i * kGlyphSize;
        const uint32_t cp = read_u32(e);
        const uint32_t offset = read_u32(e + 4);
        Glyph g{e[8], e[9], int8_t(e[10]), int8_t(e[11]), e[12], nullptr};
        const size_t size = size_t((g.w + 7) / 8) * g.h;
        if (offset > blobSize || size > blobSize - offset) return false;
        if (i > 0 && cp <= f.codepoints_.back()) return false;  // glyph() needs them sorted
        g.bits = blob + offset;
        f.codepoints_.push_back(cp);
        f.glyphs_.push_back(g);
    }

    const auto q = std::lower_bound(f.codepoints_.begin(), f.codepoints_.end(), uint32_t('?'));
    if (q == f.codepoints_.end() || *q != '?') return false;
    f.fallback_ = size_t(q - f.codepoints_.begin());
    if (f.glyphs_[f.fallback_].advance == 0) return false;  // missing characters must take up space

    *this = std::move(f);
    return true;
}

const Glyph* Font::glyph(uint32_t cp) const {
    if (glyphs_.empty()) return nullptr;
    const auto it = std::lower_bound(codepoints_.begin(), codepoints_.end(), cp);
    const bool found = it != codepoints_.end() && *it == cp;
    return &glyphs_[found ? size_t(it - codepoints_.begin()) : fallback_];
}

int Font::textWidth(const char* utf8, size_t len) const {
    if (glyphs_.empty()) return 0;
    int width = 0;
    const char* const end = utf8 + len;
    for (const char* p = utf8; p < end;) width += glyph(utf8_next(p, end))->advance;
    return width;
}

uint32_t utf8_next(const char*& p, const char* end) {
    constexpr uint32_t kBad = 0xFFFD;
    const uint8_t lead = uint8_t(*p++);
    if (lead < 0x80) return lead;

    int extra;
    uint32_t cp, smallest;
    if ((lead & 0xE0) == 0xC0) {
        extra = 1, cp = lead & 0x1F, smallest = 0x80;
    } else if ((lead & 0xF0) == 0xE0) {
        extra = 2, cp = lead & 0x0F, smallest = 0x800;
    } else if ((lead & 0xF8) == 0xF0) {
        extra = 3, cp = lead & 0x07, smallest = 0x10000;
    } else {
        return kBad;
    }
    if (end - p < extra) return kBad;
    for (int i = 0; i < extra; i++) {
        const uint8_t b = uint8_t(p[i]);
        if ((b & 0xC0) != 0x80) return kBad;
        cp = (cp << 6) | (b & 0x3F);
    }
    // Longer than needed, past the end of Unicode, or half of a UTF-16 pair.
    if (cp < smallest || cp > 0x10FFFF || (cp >= 0xD800 && cp <= 0xDFFF)) return kBad;
    p += extra;
    return cp;
}

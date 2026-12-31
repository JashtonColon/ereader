#include "canvas.h"

#include <algorithm>
#include <cstring>

namespace {

constexpr size_t kStride = Canvas::H / 8;  // bytes in one panel row

bool on_screen(int x, int y) { return x >= 0 && x < Canvas::W && y >= 0 && y < Canvas::H; }

// Portrait (x, y) is panel (y, 479 - x). If the picture is upside down on the real panel, use
// panel (799 - y, x) instead, here and in bit_mask().
size_t byte_index(int x, int y) { return size_t(Canvas::W - 1 - x) * kStride + size_t(y) / 8; }
uint8_t bit_mask(int y) { return uint8_t(0x80 >> (y % 8)); }

}  // namespace

void Canvas::clear() { memset(buf_, 0xFF, kBufferSize); }

void Canvas::setPanelBuffer(const uint8_t* picture) { memcpy(buf_, picture, kBufferSize); }

void Canvas::setPixel(int x, int y, bool ink) {
    if (!on_screen(x, y)) return;
    uint8_t& b = buf_[byte_index(x, y)];
    if (ink) {
        b &= uint8_t(~bit_mask(y));
    } else {
        b |= bit_mask(y);
    }
}

bool Canvas::getPixel(int x, int y) const {
    return on_screen(x, y) && !(buf_[byte_index(x, y)] & bit_mask(y));
}

void Canvas::fillRect(int x, int y, int w, int h, bool ink) {
    if (w <= 0 || h <= 0) return;
    // 64-bit, so that a huge rectangle can't overflow.
    const int right = int(std::min<int64_t>(W, int64_t(x) + w));
    const int bottom = int(std::min<int64_t>(H, int64_t(y) + h));
    for (int py = std::max(y, 0); py < bottom; py++) {
        for (int px = std::max(x, 0); px < right; px++) setPixel(px, py, ink);
    }
}

void Canvas::drawText(int x, int baseline, const char* utf8, size_t len, const Font& f) {
    const char* const end = utf8 + len;
    int letterCenter = x;  // of the last letter
    for (const char* p = utf8; p < end;) {
        const uint32_t cp = utf8_next(p, end);
        const Glyph* g = f.glyph(cp);
        if (!g) return;  // the font isn't loaded
        // An accent that is a character of its own takes no space and goes on the letter before it.
        const bool isAccent = cp >= 0x300 && cp <= 0x36F && g->advance == 0;
        const int left = isAccent && p - utf8 > 2 ? letterCenter - g->w / 2 : x + g->xoff;
        if (!isAccent) letterCenter = left + g->w / 2;
        const int stride = (g->w + 7) / 8;
        for (int row = 0; row < g->h; row++) {
            for (int col = 0; col < g->w; col++) {
                if (g->bits[row * stride + col / 8] & (0x80 >> (col % 8))) {
                    setPixel(left + col, baseline + g->yoff + row, true);
                }
            }
        }
        x += g->advance;
    }
}

void Canvas::drawPage(const Page& p, const FontSet& fs) {
    for (const PlacedText& t : p.items) {
        drawText(t.x, t.baseline, t.text.data(), t.text.size(), *fs.f[size_t(t.style)]);
    }
}

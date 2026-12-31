#pragma once
#include <cstddef>
#include <cstdint>
#include "font.h"
#include "layout.h"

// Draws black and white in portrait, or in landscape with the portrait top on the left. (0, 0) is
// the top-left corner. The buffer is in the
// panel's own landscape layout, so it can be sent to the display as it is: 800x480, 1 bit per
// pixel, leftmost pixel in the high bit, 1 = white.
class Canvas {
public:
    static constexpr int W = 480, H = 800;  // in portrait
    static constexpr size_t kBufferSize = size_t(W) * H / 8;

    // The buffer must hold kBufferSize bytes and outlive the canvas. Call clear() before drawing.
    explicit Canvas(uint8_t* buf48000, bool landscape = false) : buf_(buf48000), landscape_(landscape) {}

    void setLandscape(bool landscape) { landscape_ = landscape; }
    int width() const { return landscape_ ? H : W; }
    int height() const { return landscape_ ? W : H; }

    void clear();  // all white

    // Anything outside the screen is skipped, and reads as white.
    void setPixel(int x, int y, bool ink);
    bool getPixel(int x, int y) const;
    void fillRect(int x, int y, int w, int h, bool ink);

    // Draws one line of text with the pen starting at (x, baseline).
    void drawText(int x, int baseline, const char* utf8, size_t len, const Font& f);
    void drawPage(const Page& p, const FontSet& fs);

    const uint8_t* panelBuffer() const { return buf_; }

private:
    bool onScreen(int x, int y) const { return x >= 0 && x < width() && y >= 0 && y < height(); }
    size_t byteIndex(int x, int y) const;
    uint8_t bitMask(int x, int y) const;

    uint8_t* buf_;
    bool landscape_;
};

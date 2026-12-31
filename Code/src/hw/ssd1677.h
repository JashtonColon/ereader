#pragma once
#include <cstddef>
#include <cstdint>

// Driver for the 4.26" 800x480 e-paper panel (GDEQ0426T82, SSD1677 controller). The pins are in
// pins.h.
//
// Buffers are 48000 bytes: 800x480, 1 bit per pixel, leftmost pixel in the high bit, 1 = white.
// Canvas::panelBuffer() gives one. Both show functions return once the picture is on the screen.
//
// If the display stops answering, the driver logs an error to Serial instead of hanging, and the
// next show starts it again from scratch.
class Ssd1677 {
public:
    void begin();

    // Flashes the whole screen, which clears ghosting.
    void showFull(const uint8_t* buf);

    // Changes only the pixels that differ from the last picture, without a flash. The first show
    // after begin() or sleep() is a full one anyway, because there is no last picture to compare to.
    void showPartial(const uint8_t* buf);

    // Shows black, white and two grays, with a flash. Two buffers give each pixel its shade: 1 and 1
    // is white, 0 and 1 light gray, 1 and 0 dark gray, 0 and 0 black. The next show is a full one.
    void showGray(const uint8_t* first, const uint8_t* second);

    // Lowest power. The picture stays on the screen, and the next show wakes the display.
    void sleep();

private:
    bool wake();
    bool waitIdle(const char* what);
    bool refresh(uint8_t mode, const char* what);
    void command(uint8_t cmd, const uint8_t* data = nullptr, size_t len = 0);
    void writeRam(uint8_t cmd, const uint8_t* buf, bool invert = false);

    bool ready_ = false;       // awake and set up
    bool hasPicture_ = false;  // the controller's "previous" memory matches the screen
};

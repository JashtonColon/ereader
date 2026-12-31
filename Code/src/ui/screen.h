#pragma once
#include <cstdint>
#include <functional>
#include <string>

#include "../hw/buttons.h"
#include "canvas.h"
#include "font.h"
#include "layout.h"

// What every screen draws with. To show something: canvas.clear(), draw, screen_show(). It stays in
// portrait, except while the manga menu draws.
extern Canvas canvas;

constexpr uint8_t kFontSizes = 3;  // 0, 1, 2 are the 20, 24 and 28 pixel fonts
constexpr uint8_t kDefaultFontSize = 1;

// The reading fonts from the SD card, indexed by Style. They change with the font size, and pages
// laid out before that must be laid out again.
extern const FontSet readingFonts;

// Built into the firmware, so it works without an SD card.
extern Font smallFont;

void screen_begin();

// Loads readingFonts in one of the kFontSizes. On failure, returns false with a message in `err`,
// and the fonts stay as they were.
bool screen_load_fonts(uint8_t size, std::string& err);
uint8_t screen_font_size();

// Puts the canvas on the display. Every 10th time is a full refresh, which clears the ghosting.
void screen_show();

// Shows a picture in four shades, with the footer on it. `picture` is the two buffers of
// Ssd1677::showGray(), one after the other. It takes longer than screen_show().
void screen_show_gray(uint8_t* picture, bool landscape, const std::string& footer);

// Fills the screen with a title and a message, in smallFont.
void screen_message(const std::string& title, const std::string& text);

// The same, but with a full refresh, and then switches the display to its lowest power. The message
// stays on the screen.
void screen_sleep(const std::string& title, const std::string& text);

// One small centered line at the bottom of the canvas, below the page's text. The battery level is
// added at the end.
void screen_footer(const std::string& text);

// Shows a list with a title and a footer, turned to the part with the cursor. `row` gives a row's
// text.
void screen_list(const std::string& title, size_t count, size_t cursor,
                 const std::function<std::string(size_t)>& row, const std::string& footer);

// Where the cursor of such a list goes with NEXT or PREV. It wraps around at the ends.
size_t list_move(size_t cursor, size_t count, Btn button);

// `text`, cut off with "..." if it's wider than `width`.
std::string fit_text(const std::string& text, const Font& font, int width);

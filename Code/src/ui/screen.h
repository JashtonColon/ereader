#pragma once
#include <string>

#include "canvas.h"
#include "font.h"
#include "layout.h"

// What every screen draws with. To show something: canvas.clear(), draw, screen_show().
extern Canvas canvas;

// The reading fonts from the SD card, indexed by Style.
extern const FontSet readingFonts;

// Built into the firmware, so it works without an SD card.
extern Font smallFont;

void screen_begin();

// Loads readingFonts. On failure, returns false with a message in `err`.
bool screen_load_fonts(std::string& err);

// Puts the canvas on the display. Every 10th time is a full refresh, which clears the ghosting.
void screen_show();

// Fills the screen with a title and a message, in smallFont.
void screen_message(const std::string& title, const std::string& text);

// One small centered line at the bottom of the canvas, below the page's text.
void screen_footer(const std::string& text);

// `text`, cut off with "..." if it's wider than `width`.
std::string fit_text(const std::string& text, const Font& font, int width);

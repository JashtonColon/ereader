#include "screen.h"

#include <Arduino.h>

#include <vector>

#include "../hw/ssd1677.h"
#include "../hw/storage.h"
#include "../test_font.h"

static constexpr int kShowsPerFullRefresh = 10;
static constexpr int kFooterBaseline = Canvas::H - 14;

static uint8_t frame[Canvas::kBufferSize];
static Ssd1677 display;
static std::vector<uint8_t> fontData[4];
static Font fonts[4];

Canvas canvas(frame);
const FontSet readingFonts{{&fonts[0], &fonts[1], &fonts[2], &fonts[3]}};
Font smallFont;

void screen_begin() {
    smallFont.load(test_16_fnt, test_16_fnt_len);
    display.begin();
}

bool screen_load_fonts(std::string& err) {
    static const char* const kStyles[] = {"regular", "italic", "bold", "bolditalic"};
    for (int i = 0; i < 4; i++) {
        const std::string path = std::string("/fonts/24-") + kStyles[i] + ".fnt";
        if (!storage_read(path.c_str(), fontData[i])) {
            err = "Can't read " + path + " on the SD card.";
            return false;
        }
        if (!fonts[i].load(fontData[i].data(), fontData[i].size())) {
            err = path + " is damaged. Copy it to the SD card again.";
            return false;
        }
    }
    return true;
}

void screen_show() {
    static int shows = 0;
    const uint32_t start = millis();
    const bool full = shows++ % kShowsPerFullRefresh == 0;
    if (full) {
        display.showFull(canvas.panelBuffer());
    } else {
        display.showPartial(canvas.panelBuffer());
    }
    Serial.printf("screen: %lu ms%s\n", (unsigned long)(millis() - start), full ? " (full refresh)" : "");
}

void screen_message(const std::string& title, const std::string& text) {
    Serial.printf("%s: %s\n", title.c_str(), text.c_str());
    const FontSet set{{&smallFont, &smallFont, &smallFont, &smallFont}};
    LayoutParams params;
    params.paraIndent = 0;
    canvas.clear();
    canvas.drawPage(paginate({{BlockKind::Heading, {{title, Style::Regular}}},
                              {BlockKind::Paragraph, {{text, Style::Regular}}}},
                             set, params)[0],
                    set);
    screen_show();
}

void screen_footer(const std::string& text) {
    const int x = (Canvas::W - smallFont.textWidth(text.data(), text.size())) / 2;
    canvas.drawText(x, kFooterBaseline, text.data(), text.size(), smallFont);
}

std::string fit_text(const std::string& text, const Font& font, int width) {
    if (font.textWidth(text.data(), text.size()) <= width) return text;
    width -= font.textWidth("...", 3);
    const char* const end = text.data() + text.size();
    const char* cut = text.data();
    for (const char* p = cut; p < end; cut = p) {
        width -= font.glyph(utf8_next(p, end))->advance;
        if (width < 0) break;
    }
    return std::string(text.data(), cut) + "...";
}

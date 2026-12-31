#include "screen.h"

#include <Arduino.h>

#include <algorithm>
#include <utility>
#include <vector>

#include "../hw/power.h"
#include "../hw/ssd1677.h"
#include "../hw/storage.h"
#include "../test_font.h"
#include "battery.h"

static constexpr int kShowsPerFullRefresh = 10;
static constexpr int kFooterHeight = 14;  // from its baseline to the bottom

// Lists.
static constexpr int kMarginX = 24;
static constexpr int kTextX = 40;  // leaves room for the cursor
static constexpr int kListTop = 88;
static constexpr int kRowHeight = 48;

static uint8_t frame[Canvas::kBufferSize];
static Ssd1677 display;
static std::vector<uint8_t> fontData[4];
static Font fonts[4];
static uint8_t fontSize = kDefaultFontSize;

Canvas canvas(frame);
const FontSet readingFonts{{&fonts[0], &fonts[1], &fonts[2], &fonts[3]}};
Font smallFont;

void screen_begin() {
    smallFont.load(test_16_fnt, test_16_fnt_len);
    display.begin();
}

bool screen_load_fonts(uint8_t size, std::string& err) {
    if (size == fontSize && !fontData[0].empty()) return true;
    static const char* const kSizes[kFontSizes] = {"20", "24", "28"};
    static const char* const kStyles[] = {"regular", "italic", "bold", "bolditalic"};
    std::vector<uint8_t> newData[4];
    Font newFonts[4];
    for (int i = 0; i < 4; i++) {
        const std::string path = std::string("/fonts/") + kSizes[size] + "-" + kStyles[i] + ".fnt";
        if (!storage_read(path.c_str(), newData[i])) {
            err = "Can't read " + path + " on the SD card.";
            return false;
        }
        if (!newFonts[i].load(newData[i].data(), newData[i].size())) {
            err = path + " is damaged. Copy it to the SD card again.";
            return false;
        }
    }
    for (int i = 0; i < 4; i++) {
        fontData[i] = std::move(newData[i]);  // keeps its address, which the font points into
        fonts[i] = std::move(newFonts[i]);
    }
    fontSize = size;
    return true;
}

uint8_t screen_font_size() { return fontSize; }

static void show(bool forceFull) {
    static int shows = 0;
    if (forceFull) shows = 0;
    const uint32_t start = millis();
    const bool full = shows++ % kShowsPerFullRefresh == 0;
    if (full) {
        display.showFull(canvas.panelBuffer());
    } else {
        display.showPartial(canvas.panelBuffer());
    }
    Serial.printf("screen: %lu ms%s\n", (unsigned long)(millis() - start), full ? " (full refresh)" : "");
}

void screen_show() { show(false); }

static void drawMessage(const std::string& title, const std::string& text) {
    Serial.printf("%s: %s\n", title.c_str(), text.c_str());
    const FontSet set{{&smallFont, &smallFont, &smallFont, &smallFont}};
    LayoutParams params;
    params.paraIndent = 0;
    canvas.clear();
    canvas.drawPage(paginate({{BlockKind::Heading, {{title, Style::Regular}}},
                              {BlockKind::Paragraph, {{text, Style::Regular}}}},
                             set, params)[0],
                    set);
}

void screen_message(const std::string& title, const std::string& text) {
    drawMessage(title, text);
    screen_show();
}

void screen_sleep(const std::string& title, const std::string& text) {
    drawMessage(title, text);
    show(true);
    display.sleep();
}

static void drawFooter(Canvas& c, const std::string& message) {
    std::string text = message;
    const int mv = battery_mv();
    if (mv > 0) text += " \xC2\xB7 " + std::to_string(battery_pct(mv)) + "%";
    const int x = (c.width() - smallFont.textWidth(text.data(), text.size())) / 2;
    c.drawText(x, c.height() - kFooterHeight, text.data(), text.size(), smallFont);
}

void screen_footer(const std::string& text) { drawFooter(canvas, text); }

void screen_show_gray(uint8_t* picture, bool landscape, const std::string& footer) {
    uint8_t* const second = picture + Canvas::kBufferSize;
    for (uint8_t* buf : {picture, second}) {
        Canvas c(buf, landscape);
        drawFooter(c, footer);
    }
    const uint32_t start = millis();
    display.showGray(picture, second);
    Serial.printf("screen: %lu ms (gray)\n", (unsigned long)(millis() - start));
}

void screen_list(const std::string& title, size_t count, size_t cursor,
                 const std::function<std::string(size_t)>& row, const std::string& footer) {
    const Font& regular = *readingFonts.f[size_t(Style::Regular)];
    const Font& bold = *readingFonts.f[size_t(Style::Bold)];
    canvas.clear();
    const std::string heading = fit_text(title, bold, canvas.width() - 2 * kMarginX);
    canvas.drawText(kMarginX, 48, heading.data(), heading.size(), bold);
    canvas.fillRect(kMarginX, 64, canvas.width() - 2 * kMarginX, 2, true);

    const size_t rows = size_t(canvas.height() - 40 - kListTop) / kRowHeight;
    const size_t first = cursor / rows * rows;
    for (size_t i = first; i < std::min(first + rows, count); i++) {
        const int top = kListTop + int(i - first) * kRowHeight;
        const Font& font = i == cursor ? bold : regular;
        if (i == cursor) canvas.fillRect(kMarginX, top, 6, kRowHeight - 12, true);
        const std::string text = fit_text(row(i), font, canvas.width() - kMarginX - kTextX);
        canvas.drawText(kTextX, top + 27, text.data(), text.size(), font);
    }
    screen_footer(footer);
    screen_show();
}

size_t list_move(size_t cursor, size_t count, Btn button) {
    if (button == Btn::Next) return (cursor + 1) % count;
    if (button == Btn::Prev) return (cursor + count - 1) % count;
    return cursor;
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

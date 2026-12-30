#include <Arduino.h>
#include <esp_heap_caps.h>

#include <algorithm>
#include <new>
#include <string>
#include <vector>

#include "canvas.h"
#include "font.h"
#include "hw/buttons.h"
#include "hw/ssd1677.h"
#include "hw/storage.h"
#include "layout.h"
#include "test_font.h"

// Shows /test.txt from the SD card, one paragraph per line of the file. NEXT and PREV turn pages.

static constexpr int kTurnsPerFullRefresh = 10;  // a full refresh clears the ghosting

static uint8_t frame[Canvas::kBufferSize];
static Canvas canvas(frame);
static Ssd1677 display;

static std::vector<uint8_t> fontData[4];
static Font fonts[4];  // indexed by Style
static const FontSet fontSet{{&fonts[0], &fonts[1], &fonts[2], &fonts[3]}};

static std::vector<Page> pages;  // empty if something went wrong
static size_t page = 0;
static int turns = 0;

// Uses the built-in font, because the ones on the card may be the problem.
static void showError(const std::string& message) {
    Serial.println(message.c_str());
    Font font;
    if (!font.load(test_16_fnt, test_16_fnt_len)) return;
    const FontSet set{{&font, &font, &font, &font}};
    canvas.clear();
    canvas.drawPage(paginate({{BlockKind::Paragraph, {{message, Style::Regular}}}}, set, {})[0], set);
    display.showFull(canvas.panelBuffer());
}

static bool loadFonts(std::string& err) {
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

static std::vector<Block> textToBlocks(const std::vector<uint8_t>& text) {
    std::vector<Block> blocks;
    auto from = text.begin();
    static const uint8_t kBom[] = {0xEF, 0xBB, 0xBF};  // Windows puts this at the start of some files
    if (text.size() >= 3 && std::equal(kBom, kBom + 3, from)) from += 3;
    while (from != text.end()) {
        const auto lineEnd = std::find(from, text.end(), '\n');
        auto to = lineEnd;
        if (to != from && to[-1] == '\r') --to;
        if (to != from) blocks.push_back({BlockKind::Paragraph, {{std::string(from, to), Style::Regular}}});
        from = lineEnd == text.end() ? lineEnd : lineEnd + 1;
    }
    return blocks;
}

static bool openText(std::string& err) {
    try {
        std::vector<uint8_t> text;
        if (!storage_read("/test.txt", text)) {
            err = "Can't read /test.txt on the SD card.";
            return false;
        }
        const std::vector<Block> blocks = textToBlocks(text);
        std::vector<uint8_t>().swap(text);  // pages need the memory
        pages = paginate(blocks, fontSet, {});
        return true;
    } catch (const std::bad_alloc&) {
        err = "/test.txt is too big to open.";
        return false;
    }
}

static void showPage(bool full) {
    const uint32_t start = millis();
    canvas.clear();
    canvas.drawPage(pages[page], fontSet);
    if (full) {
        display.showFull(canvas.panelBuffer());
    } else {
        display.showPartial(canvas.panelBuffer());
    }
    Serial.printf("page %u of %u: %lu ms%s\n", unsigned(page + 1), unsigned(pages.size()),
                  (unsigned long)(millis() - start), full ? " (full refresh)" : "");
}

void setup() {
    Serial.begin(115200);
    delay(500);  // time for the serial monitor to catch the first lines
    buttons_begin();
    display.begin();

    if (!storage_begin()) {
        showError("Can't read the SD card. Check that it's in, that it's FAT32, and the wiring. "
                  "Then press RST.");
        return;
    }
    std::string err;
    if (!loadFonts(err)) {
        showError(err);
        return;
    }

    // A book is thousands of small strings. Without this they fill the chip's own memory, which the
    // rest of the program needs, before they go to the 8 MB PSRAM.
    heap_caps_malloc_extmem_enable(16);
    const uint32_t start = millis();
    if (!openText(err)) {
        showError(err);
        return;
    }
    Serial.printf("opened in %lu ms, %u KB of PSRAM left\n", (unsigned long)(millis() - start),
                  unsigned(ESP.getFreePsram() / 1024));
    showPage(true);
}

void loop() {
    delay(5);
    const Btn button = buttons_poll();
    if (button == Btn::None) return;
    static const char* const kNames[] = {"", "NEXT", "PREV", "MENU", "MENU (long)"};
    Serial.println(kNames[size_t(button)]);

    if (button == Btn::Next && page + 1 < pages.size()) {
        page++;
    } else if (button == Btn::Prev && page > 0) {
        page--;
    } else {
        return;
    }
    turns++;
    showPage(turns % kTurnsPerFullRefresh == 0);
}

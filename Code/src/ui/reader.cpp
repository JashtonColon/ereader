#include "reader.h"

#include <Arduino.h>

#include <memory>

#include "../hw/storage.h"
#include "book_reader.h"
#include "progress.h"
#include "screen.h"

static std::unique_ptr<SdSource> source;
static BookReader reader;
static std::string progressPath;
static bool placeSaved = true;  // false if the last save failed

static bool loadProgress(Progress& out) {
    // A power cut in the middle of a save can leave the good copy in any of these.
    for (const char* suffix : {"", ".bak", ".tmp"}) {
        std::vector<uint8_t> data;
        if (storage_read((progressPath + suffix).c_str(), data) &&
            progress_parse(std::string(data.begin(), data.end()), out)) {
            return true;
        }
    }
    return false;
}

static void saveProgress() {
    const Progress p{uint16_t(reader.chapterIndex()), reader.pos(), screen_font_size()};
    placeSaved = storage_write_atomic(progressPath.c_str(), progress_serialize(p));
    if (!placeSaved) Serial.printf("can't write %s\n", progressPath.c_str());
}

void reader_draw() {
    canvas.clear();
    canvas.drawPage(reader.page(), readingFonts);
    std::string footer = "chapter " + std::to_string(reader.chapterIndex() + 1) + "/" +
                         std::to_string(reader.book().spine.size()) + " \xC2\xB7 page " +
                         std::to_string(reader.pageIndex() + 1) + "/" + std::to_string(reader.pageCount());
    if (!placeSaved) footer += " \xC2\xB7 can't save your place";
    screen_footer(footer);
    screen_show();
}

bool reader_open(const std::string& file, std::string& err) {
    reader_close();
    const uint32_t start = millis();
    const std::string path = "/books/" + file;
    progressPath = path + ".pos";
    source.reset(new SdSource(storage_open(path.c_str())));
    Progress saved;
    const bool hasSaved = loadProgress(saved);
    // A book can still be read if its font size can't be loaded.
    std::string warning;
    const uint8_t size = hasSaved && saved.fontSize < kFontSizes ? saved.fontSize : kDefaultFontSize;
    if (!screen_load_fonts(size, warning)) Serial.println(warning.c_str());
    if (!reader.open(*source, readingFonts, LayoutParams(), hasSaved ? &saved : nullptr, err)) {
        reader_close();
        return false;
    }
    Serial.printf("opened %s in %lu ms, %u KB of PSRAM left\n", file.c_str(),
                  (unsigned long)(millis() - start), unsigned(ESP.getFreePsram() / 1024));
    placeSaved = true;
    reader_draw();
    return true;
}

bool reader_button(Btn button, std::string& err) {
    if (button != Btn::Next && button != Btn::Prev) return true;
    const uint32_t start = millis();
    const size_t chapter = reader.chapterIndex();
    switch (button == Btn::Next ? reader.next(err) : reader.prev(err)) {
        case BookReader::Turn::Failed: reader_close(); return false;
        case BookReader::Turn::NoMore: return true;
        case BookReader::Turn::Moved: break;
    }
    if (reader.chapterIndex() != chapter) {
        Serial.printf("chapter %u opened in %lu ms\n", unsigned(reader.chapterIndex() + 1),
                      (unsigned long)(millis() - start));
    }
    // Save first, so that the page on the screen is never ahead of the one on the card.
    saveProgress();
    reader_draw();
    return true;
}

static bool afterJump(bool ok) {
    if (ok) {
        saveProgress();
    } else {
        reader_close();
    }
    return ok;
}

bool reader_go_to(size_t chapter, std::string& err) { return afterJump(reader.goTo(chapter, err)); }

bool reader_go_to_entry(size_t tocIndex, std::string& err) {
    return afterJump(reader.goToEntry(tocIndex, err));
}

bool reader_next_font_size(std::string& warning, std::string& err) {
    if (!screen_load_fonts(uint8_t((screen_font_size() + 1) % kFontSizes), warning)) return true;
    const uint32_t start = millis();
    if (!reader.relayout(err)) {
        reader_close();
        return false;
    }
    Serial.printf("font size changed in %lu ms\n", (unsigned long)(millis() - start));
    saveProgress();
    if (!placeSaved) warning = "Can't save the font size.";
    return true;
}

const BookReader& reader_book() { return reader; }

void reader_retry_save() {
    if (!placeSaved) saveProgress();
}

void reader_close() {
    reader.close();
    source.reset();
}

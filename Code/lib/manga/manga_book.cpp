#include "manga_book.h"

#include <algorithm>
#include <new>

static constexpr char kHeader[] = "manga3\n";
static constexpr size_t kHeaderSize = sizeof kHeader - 1;
static constexpr unsigned kMaxViews = 1000;

// After the header, three numbers per line.
bool MangaBook::parseIndex(const std::vector<uint8_t>& data, std::vector<Views>& views) {
    if (data.size() < kHeaderSize || !std::equal(kHeader, kHeader + kHeaderSize, data.begin())) return false;
    unsigned n[3] = {0, 0, 0};
    size_t at = 0;
    for (size_t i = kHeaderSize; i < data.size(); i++) {
        const uint8_t c = data[i];
        if (c >= '0' && c <= '9') {
            n[at] = n[at] * 10 + (c - '0');
            if (n[at] > kMaxViews) return false;
        } else if (n[at] > 0 && c == ' ' && at < 2) {
            at++;
        } else if (n[at] > 0 && c == '\n' && at == 2) {
            views.push_back({uint16_t(n[0]), uint16_t(n[1]), uint16_t(n[2])});
            n[0] = n[1] = n[2] = 0;
            at = 0;
        } else {
            return false;
        }
    }
    return at == 0 && n[0] == 0 && !views.empty();
}

bool MangaBook::open(ByteSource& src, std::string& err) {
    close();
    try {
        std::vector<uint8_t> index;
        const ZipEntry* e = zip_.open(&src) ? zip_.find("index.txt") : nullptr;
        if (e && zip_.extract(*e, index, err) && parseIndex(index, views_)) return true;
        err = "This file is damaged or made by an old version of tools/manga.py. Make it again.";
    } catch (const std::bad_alloc&) {
        err = "Not enough memory to open this manga.";
    }
    close();
    return false;
}

void MangaBook::close() {
    zip_ = ZipReader();
    views_.clear();
    page_ = view_ = 0;
}

void MangaBook::setMode(bool landscape, bool panels) {
    if (landscape == landscape_ && panels == panels_) return;
    landscape_ = landscape;
    panels_ = panels;
    view_ = 0;
}

size_t MangaBook::viewCount() const {
    const Views& v = views_[page_];
    if (landscape_) return panels_ ? v.landscape : v.strips;
    return panels_ ? v.portrait : 1;
}

bool MangaBook::next() {
    if (view_ + 1 < viewCount()) {
        view_++;
        return true;
    }
    if (page_ + 1 >= pageCount()) return false;
    page_++;
    view_ = 0;
    return true;
}

bool MangaBook::prev() {
    if (view_ > 0) {
        view_--;
        return true;
    }
    if (page_ == 0) return false;
    page_--;
    view_ = viewCount() - 1;
    return true;
}

void MangaBook::goTo(size_t page, size_t view) {
    page_ = std::min(page, pageCount() - 1);
    view_ = std::min(view, viewCount() - 1);
}

bool MangaBook::picture(std::vector<uint8_t>& out, std::string& err) {
    const char* const kind = !landscape_ ? "p" : panels_ ? "l" : "s";
    const ZipEntry* e = zip_.find(std::to_string(page_) + "/" + kind + std::to_string(view_));
    if (!e || e->size != kPictureSize) {
        err = "Page " + std::to_string(page_ + 1) + " is damaged. Copy the file again.";
        return false;
    }
    return zip_.extract(*e, out, err);
}

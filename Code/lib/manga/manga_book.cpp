#include "manga_book.h"

#include <algorithm>
#include <new>

static constexpr char kHeader[] = "manga2\n";
static constexpr size_t kHeaderSize = sizeof kHeader - 1;
static constexpr unsigned kMaxViews = 1000;

// The numbers after the header, one per line.
static bool parseIndex(const std::vector<uint8_t>& data, std::vector<uint16_t>& views) {
    if (data.size() < kHeaderSize || !std::equal(kHeader, kHeader + kHeaderSize, data.begin())) return false;
    unsigned n = 0;
    for (size_t i = kHeaderSize; i < data.size(); i++) {
        const uint8_t c = data[i];
        if (c >= '0' && c <= '9') {
            n = n * 10 + (c - '0');
            if (n > kMaxViews) return false;
        } else if (c == '\n' && n > 0) {
            views.push_back(uint16_t(n));
            n = 0;
        } else {
            return false;
        }
    }
    return n == 0 && !views.empty();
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

bool MangaBook::next(bool panels) {
    if (panels && view_ + 1 < viewCount()) {
        view_++;
        return true;
    }
    if (page_ + 1 >= pageCount()) return false;
    page_++;
    view_ = 0;
    return true;
}

bool MangaBook::prev(bool panels) {
    if (panels && view_ > 0) {
        view_--;
        return true;
    }
    if (page_ == 0) return false;
    page_--;
    view_ = panels ? viewCount() - 1 : 0;
    return true;
}

void MangaBook::goTo(size_t page, size_t view) {
    page_ = std::min(page, pageCount() - 1);
    view_ = std::min(view, viewCount() - 1);
}

bool MangaBook::picture(std::vector<uint8_t>& out, std::string& err) {
    const ZipEntry* e = zip_.find(std::to_string(page_) + "/" + std::to_string(view_));
    if (!e || e->size != kPictureSize) {
        err = "Page " + std::to_string(page_ + 1) + " is damaged. Copy the file again.";
        return false;
    }
    return zip_.extract(*e, out, err);
}

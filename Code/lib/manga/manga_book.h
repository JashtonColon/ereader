#pragma once
#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

#include "zip.h"

// An open .manga file, which tools/manga.py makes, and the place in it. Every page has one or more
// views: view 0 is the whole page, and the others are its panels in reading order. The pictures are
// already in the display's own layout, so nothing has to be worked out here.
//
// When a function fails it puts a message for the reader in `err`.
class MangaBook {
public:
    static constexpr size_t kPictureSize = 48000;  // one full screen, see canvas.h

    // Starts at the first page. `src` must stay around until close().
    bool open(ByteSource& src, std::string& err);
    void close();

    // Goes one view forward or back, or one page if `panels` is false. Returns false at the end.
    bool next(bool panels);
    bool prev(bool panels);

    // A page or view that doesn't exist becomes the nearest one that does.
    void goTo(size_t page, size_t view = 0);

    // Unpacks the current view into `out`, which is kPictureSize bytes after that.
    bool picture(std::vector<uint8_t>& out, std::string& err);

    size_t page() const { return page_; }
    size_t view() const { return view_; }
    size_t pageCount() const { return views_.size(); }
    size_t viewCount() const { return views_[page_]; }  // of this page, only while a book is open

private:
    ZipReader zip_;
    std::vector<uint16_t> views_;  // how many each page has
    size_t page_ = 0, view_ = 0;
};

#pragma once
#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

#include "zip.h"

// An open .manga file, which tools/manga.py makes, and the place in it. A page is shown as one or
// more views. Which ones depends on how the reader is held, and on whether they want panels:
//   portrait, panels      the whole page, then its panels in reading order
//   portrait, no panels   the whole page
//   landscape, panels     its panels
//   landscape, no panels  the page as wide as the screen, in strips from top to bottom
// The pictures are already in the display's own layout, so nothing has to be worked out here.
//
// When a function fails it puts a message for the reader in `err`.
class MangaBook {
public:
    static constexpr size_t kPictureSize = 2 * 48000;  // for screen_show_gray()

    // Starts at the first page, in the mode of the last setMode(). `src` must stay around until close().
    bool open(ByteSource& src, std::string& err);
    void close();

    // A change goes back to the first view of the page.
    void setMode(bool landscape, bool panels);
    bool landscape() const { return landscape_; }
    bool panels() const { return panels_; }

    // Goes one view forward or back, into the next or previous page if needed. Returns false at the
    // end.
    bool next();
    bool prev();

    // A page or view that doesn't exist becomes the nearest one that does.
    void goTo(size_t page, size_t view = 0);

    // Unpacks the current view into `out`, which is kPictureSize bytes after that.
    bool picture(std::vector<uint8_t>& out, std::string& err);

    size_t page() const { return page_; }
    size_t view() const { return view_; }
    size_t pageCount() const { return views_.size(); }
    size_t viewCount() const;  // of this page, only while a book is open

private:
    ZipReader zip_;
    struct Views { uint16_t portrait, landscape, strips; };  // how many a page has
    static bool parseIndex(const std::vector<uint8_t>& data, std::vector<Views>& views);

    std::vector<Views> views_;
    bool landscape_ = false, panels_ = true;
    size_t page_ = 0, view_ = 0;
};

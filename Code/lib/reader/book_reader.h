#pragma once
#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

#include "epub.h"
#include "layout.h"
#include "progress.h"
#include "zip.h"

// An open book and the page the reader is on. It keeps one chapter in memory at a time.
//
// When a function fails it puts a message for the reader in `err`, and the book is closed.
class BookReader {
public:
    enum class Turn : uint8_t { Moved, NoMore, Failed };

    // Goes to `saved`, or to the first page with text if `saved` is null or no longer fits the
    // book. `src` and the fonts must stay around until close().
    bool open(ByteSource& src, const FontSet& fonts, const LayoutParams& params, const Progress* saved,
              std::string& err);
    void close();

    // Turn one page, into the next or previous chapter if needed. Chapters without text, such as
    // a cover picture, are skipped unless they are the first or last. NoMore means there is
    // nothing further that way.
    Turn next(std::string& err);
    Turn prev(std::string& err);

    // Only while a book is open.
    const Page& page() const { return pages_[page_]; }
    size_t pageIndex() const { return page_; }
    size_t pageCount() const { return pages_.size(); }
    size_t chapterIndex() const { return chapter_; }
    const Book& book() const { return book_; }

private:
    bool load(size_t chapter, std::string& err);
    bool loadSkippingBlank(size_t chapter, int step, std::string& err);

    ZipReader zip_;
    Book book_;
    FontSet fonts_{};
    LayoutParams params_;
    size_t chapter_ = 0;
    std::vector<Page> pages_;  // of this chapter; empty when no book is open
    size_t page_ = 0;
};

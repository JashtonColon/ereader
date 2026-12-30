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

    // Jumps to the first page of a chapter, or of the next one with text if it has none.
    bool goTo(size_t chapter, std::string& err);

    // Jumps to an entry of the table of contents, which can be in the middle of a chapter.
    bool goToEntry(size_t tocIndex, std::string& err);

    // Splits the chapter into pages again, after the fonts have changed. The page that opens has
    // the text at pos() on it.
    bool relayout(std::string& err);

    // The table of contents entry to highlight: the last one that starts at or before pos().
    size_t tocIndex() const;

    // Only while a book is open.
    const Page& page() const { return pages_[page_]; }
    // The place to save. After goToEntry() or relayout() it can be in the middle of the page: it stays
    // where it was, so that trying out font sizes doesn't move the reader back a bit each time.
    Pos pos() const { return pos_; }
    size_t pageIndex() const { return page_; }
    size_t pageCount() const { return pages_.size(); }
    size_t chapterIndex() const { return chapter_; }
    const Book& book() const { return book_; }

private:
    bool load(size_t chapter, std::string& err);
    void turnTo(size_t page);
    bool loadSkippingBlank(size_t chapter, int step, std::string& err);

    ZipReader zip_;
    Book book_;
    FontSet fonts_{};
    LayoutParams params_;
    size_t chapter_ = 0;
    std::vector<Pos> entries_;  // where each table of contents entry starts, if it's in this chapter
    std::vector<Page> pages_;  // of this chapter; empty when no book is open
    size_t page_ = 0;
    Pos pos_{0, 0};
};

// The chapter that is `percent` of the way through a book, counted in chapters: the first at 0,
// the last at 100.
size_t chapter_at_percent(int percent, size_t chapterCount);

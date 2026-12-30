#include "book_reader.h"

#include <new>

#include "xhtml.h"

bool BookReader::open(ByteSource& src, const FontSet& fonts, const LayoutParams& params,
                      const Progress* saved, std::string& err) {
    close();
    fonts_ = fonts;
    params_ = params;
    bool ok = false;
    try {
        if (zip_.open(&src)) {
            ok = epub_open(zip_, book_, err);
        } else {
            err = "This file is damaged or isn't an EPUB.";
        }
    } catch (const std::bad_alloc&) {
        err = "Not enough memory to open this book.";
    }
    if (!ok) {
        close();
        return false;
    }

    if (saved && saved->chapter < book_.spine.size()) {
        if (!load(saved->chapter, err)) return false;
        page_ = page_for_pos(pages_, saved->pos);
        return true;
    }
    return loadSkippingBlank(0, 1, err);
}

void BookReader::close() {
    zip_ = ZipReader();
    book_ = Book();
    std::vector<Page>().swap(pages_);
    chapter_ = page_ = 0;
}

BookReader::Turn BookReader::next(std::string& err) {
    if (page_ + 1 < pages_.size()) {
        page_++;
        return Turn::Moved;
    }
    if (chapter_ + 1 >= book_.spine.size()) return Turn::NoMore;
    return loadSkippingBlank(chapter_ + 1, 1, err) ? Turn::Moved : Turn::Failed;
}

BookReader::Turn BookReader::prev(std::string& err) {
    if (page_ > 0) {
        page_--;
        return Turn::Moved;
    }
    if (chapter_ == 0) return Turn::NoMore;
    if (!loadSkippingBlank(chapter_ - 1, -1, err)) return Turn::Failed;
    page_ = pages_.size() - 1;
    return Turn::Moved;
}

// Opens a chapter at its first page.
bool BookReader::load(size_t chapter, std::string& err) {
    std::vector<Page>().swap(pages_);  // a big chapter needs the memory
    try {
        std::vector<uint8_t> xhtml;
        if (epub_read_chapter(zip_, book_, chapter, xhtml, err)) {
            const std::vector<Block> blocks =
                xhtml_to_blocks(reinterpret_cast<const char*>(xhtml.data()), xhtml.size());
            std::vector<uint8_t>().swap(xhtml);
            pages_ = paginate(blocks, fonts_, params_);
            chapter_ = chapter;
            page_ = 0;
            return true;
        }
    } catch (const std::bad_alloc&) {
        err = "Chapter " + std::to_string(chapter + 1) + " is too big to open.";
    }
    close();
    return false;
}

bool BookReader::loadSkippingBlank(size_t chapter, int step, std::string& err) {
    for (;; chapter += size_t(step)) {
        if (!load(chapter, err)) return false;
        const bool blank = pages_.size() == 1 && pages_[0].items.empty();
        const bool isLast = step > 0 ? chapter + 1 >= book_.spine.size() : chapter == 0;
        if (!blank || isLast) return true;
    }
}

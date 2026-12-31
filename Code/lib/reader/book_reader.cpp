#include "book_reader.h"

#include <new>

#include "xhtml.h"

static bool before(Pos a, Pos b) { return a.block != b.block ? a.block < b.block : a.byte < b.byte; }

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
        pos_ = saved->pos;
        page_ = page_for_pos(pages_, pos_);
        return true;
    }
    return loadSkippingBlank(0, 1, err);
}

void BookReader::close() {
    zip_ = ZipReader();
    book_ = Book();
    std::vector<Page>().swap(pages_);
    entries_.clear();
    chapter_ = page_ = 0;
    pos_ = {0, 0};
}

BookReader::Turn BookReader::next(std::string& err) {
    if (page_ + 1 < pages_.size()) {
        turnTo(page_ + 1);
        return Turn::Moved;
    }
    if (chapter_ + 1 >= book_.spine.size()) return Turn::NoMore;
    return loadSkippingBlank(chapter_ + 1, 1, err) ? Turn::Moved : Turn::Failed;
}

BookReader::Turn BookReader::prev(std::string& err) {
    if (page_ > 0) {
        turnTo(page_ - 1);
        return Turn::Moved;
    }
    if (chapter_ == 0) return Turn::NoMore;
    if (!loadSkippingBlank(chapter_ - 1, -1, err)) return Turn::Failed;
    turnTo(pages_.size() - 1);
    return Turn::Moved;
}

bool BookReader::goTo(size_t chapter, std::string& err) { return loadSkippingBlank(chapter, 1, err); }

bool BookReader::goToEntry(size_t tocIndex, std::string& err) {
    const size_t chapter = book_.toc[tocIndex].spineIndex;
    if (!goTo(chapter, err)) return false;
    // A chapter without text was skipped, and then the entry isn't in the one that opened.
    if (chapter_ == chapter) {
        pos_ = entries_[tocIndex];
        page_ = page_for_pos(pages_, pos_);
    }
    return true;
}

bool BookReader::relayout(std::string& err) {
    const Pos keep = pos_;
    if (!load(chapter_, err)) return false;
    pos_ = keep;
    page_ = page_for_pos(pages_, keep);
    return true;
}

size_t BookReader::tocIndex() const {
    size_t best = 0;
    bool found = false;
    for (size_t i = 0; i < book_.toc.size(); i++) {
        const size_t chapter = book_.toc[i].spineIndex;
        if (chapter > chapter_ || (chapter == chapter_ && before(pos_, entries_[i]))) continue;
        if (found) {
            const size_t bestChapter = book_.toc[best].spineIndex;
            if (chapter < bestChapter) continue;
            if (chapter == bestChapter && chapter == chapter_ && before(entries_[i], entries_[best])) continue;
        }
        best = i;
        found = true;
    }
    return best;
}

void BookReader::turnTo(size_t page) {
    page_ = page;
    pos_ = pages_[page].start;
}

// Opens a chapter at its first page.
bool BookReader::load(size_t chapter, std::string& err) {
    std::vector<Page>().swap(pages_);  // a big chapter needs the memory
    try {
        std::vector<uint8_t> xhtml;
        if (epub_read_chapter(zip_, book_, chapter, xhtml, err)) {
            std::vector<Anchor> anchors(book_.toc.size());
            for (size_t i = 0; i < anchors.size(); i++) {
                if (book_.toc[i].spineIndex == chapter) anchors[i].id = book_.toc[i].anchor;
            }
            const std::vector<Block> blocks =
                xhtml_to_blocks(reinterpret_cast<const char*>(xhtml.data()), xhtml.size(), &anchors);
            std::vector<uint8_t>().swap(xhtml);
            entries_.clear();
            for (const Anchor& a : anchors) entries_.push_back({a.block, a.byte});
            pages_ = paginate(blocks, fonts_, params_);
            chapter_ = chapter;
            turnTo(0);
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

size_t chapter_at_percent(int percent, size_t chapterCount) {
    return chapterCount == 0 ? 0 : (chapterCount - 1) * size_t(percent) / 100;
}

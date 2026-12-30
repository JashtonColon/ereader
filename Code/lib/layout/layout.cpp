#include "layout.h"

#include <algorithm>
#include <utility>

namespace {

// A spot in a block's text.
struct Cursor {
    size_t run = 0;
    size_t offset = 0;  // into that run's text
    uint32_t byte = 0;  // into the whole block, as in Pos
};

struct Line {
    Cursor end;   // where the visible text stops
    Cursor next;  // where the next line starts, after the space or line break
};

class Paginator {
public:
    Paginator(const std::vector<Block>& blocks, const FontSet& fonts, const LayoutParams& params)
        : blocks_(blocks), fonts_(fonts), p_(params) {
        int height = 0;
        for (const Font* f : fonts.f) {
            ascent_ = std::max(ascent_, int(f->ascent()));
            height = std::max(height, int(f->lineHeight()));
        }
        lineHeight_ = std::max(1, height * p_.lineSpacingPct / 100);
        lastTop_ = p_.height - p_.marginBottom - height;
    }

    std::vector<Page> run() {
        for (size_t i = 0; i < blocks_.size(); i++) add_block(uint32_t(i));
        if (pages_.empty()) pages_.push_back({{0, 0}, {}});
        return std::move(pages_);
    }

private:
    const std::vector<Block>& blocks_;
    const FontSet& fonts_;
    const LayoutParams& p_;
    int ascent_ = 0;
    int lineHeight_ = 0;  // from one line's top to the next
    int lastTop_ = 0;     // the lowest a line's top can be and still fit on the page

    std::vector<Page> pages_;
    int top_ = 0;  // top of the next line on the last page
    bool afterHeading_ = false;

    void add_block(uint32_t index) {
        const Block& b = blocks_[index];
        Cursor c;
        if (at_end(b, c)) return;

        const bool isHeading = b.kind == BlockKind::Heading;
        if (isHeading && !pages_.empty() && !heading_fits(index)) top_ = lastTop_ + 1;  // starts a new page
        if (isHeading || afterHeading_) top_ += lineHeight_;  // no effect if a new page starts next
        afterHeading_ = isHeading;

        int indent = isHeading ? 0 : p_.paraIndent;
        while (!at_end(b, c)) {
            const Line line = break_line(b, c, p_.width - 2 * p_.marginX - indent);
            if (pages_.empty() || top_ > lastTop_) {
                pages_.push_back({{index, c.byte}, {}});
                top_ = p_.marginTop;
            }
            place(b, c, line.end, p_.marginX + indent);
            top_ += lineHeight_;
            c = line.next;
            indent = 0;
        }
    }

    // False if the heading would be cut off from the text under it, and a new page would help.
    // Counts any more headings right below it, and the first line of text after them.
    bool heading_fits(uint32_t index) const {
        const int onNewPage = p_.marginTop - (top_ + lineHeight_);  // it has no gap above it there
        int top = top_;  // of the next line
        bool fits = true;
        for (size_t i = index; i < blocks_.size(); i++) {
            const Block& b = blocks_[i];
            const bool isHeading = b.kind == BlockKind::Heading;
            Cursor c;
            if (at_end(b, c)) continue;
            top += lineHeight_;
            while (!at_end(b, c)) {
                if (top > lastTop_) fits = false;
                if (top + onNewPage > lastTop_) return true;  // too long for any page, so just start here
                if (!isHeading) return fits;
                c = break_line(b, c, p_.width - 2 * p_.marginX).next;
                top += lineHeight_;
            }
        }
        return fits;
    }

    // Moves c past any finished runs. True if there is no text left.
    static bool at_end(const Block& b, Cursor& c) {
        while (c.run < b.runs.size() && c.offset >= b.runs[c.run].text.size()) {
            c.run++;
            c.offset = 0;
        }
        return c.run >= b.runs.size();
    }

    // Reads one character and moves c past it. c must not be at the end.
    static uint32_t next_char(const Block& b, Cursor& c) {
        const std::string& text = b.runs[c.run].text;
        const char* const from = text.data() + c.offset;
        const char* p = from;
        const uint32_t cp = utf8_next(p, text.data() + text.size());
        c.offset += size_t(p - from);
        c.byte += uint32_t(p - from);
        return cp;
    }

    static Style style_of(const Block& b, size_t run) {
        const Style s = b.runs[run].style;
        return b.kind == BlockKind::Heading ? Style(uint8_t(s) | uint8_t(Style::Bold)) : s;
    }

    // Finds how much text fits in `width`, starting at `start`. Always uses at least one character.
    Line break_line(const Block& b, const Cursor& start, int width) const {
        Line lastBreak;  // the last place this line could wrap
        bool canBreak = false, hasText = false, inSpace = false;
        int x = 0;
        Cursor c = start;
        while (!at_end(b, c)) {
            const Cursor here = c;
            const Font& font = *fonts_.f[size_t(style_of(b, c.run))];
            const uint32_t cp = next_char(b, c);
            if (cp == '\n') return {here, c};
            x += font.glyph(cp)->advance;
            if (cp == ' ') {  // may hang past the edge, since it can't be seen
                if (hasText && !inSpace) lastBreak.end = here;
                inSpace = true;
                continue;
            }
            if (inSpace && hasText) {
                lastBreak.next = here;
                canBreak = true;
            }
            inSpace = false;
            if (x > width) {
                if (canBreak) return lastBreak;
                if (here.byte > start.byte) return {here, here};  // a word wider than the line
            }
            hasText = true;
        }
        return {c, c};
    }

    void place(const Block& b, Cursor from, const Cursor& to, int x) {
        std::vector<PlacedText>& items = pages_.back().items;
        const size_t firstOnLine = items.size();
        for (; from.run <= to.run && from.run < b.runs.size(); from.run++, from.offset = 0) {
            const std::string& text = b.runs[from.run].text;
            const size_t end = from.run == to.run ? to.offset : text.size();
            if (from.offset >= end) continue;
            const Style style = style_of(b, from.run);
            const char* const s = text.data() + from.offset;
            const size_t len = end - from.offset;
            if (items.size() > firstOnLine && items.back().style == style)
                items.back().text.append(s, len);
            else
                items.push_back({int16_t(x), int16_t(top_ + ascent_), style, std::string(s, len)});
            x += fonts_.f[size_t(style)]->textWidth(s, len);
        }
    }
};

}  // namespace

std::vector<Page> paginate(const std::vector<Block>& blocks, const FontSet& fonts, const LayoutParams& p) {
    return Paginator(blocks, fonts, p).run();
}

size_t page_for_pos(const std::vector<Page>& pages, Pos pos) {
    // The first page that starts after pos; the one before it contains pos.
    const auto it = std::upper_bound(pages.begin(), pages.end(), pos, [](Pos a, const Page& page) {
        return a.block != page.start.block ? a.block < page.start.block : a.byte < page.start.byte;
    });
    return it == pages.begin() ? 0 : size_t(it - pages.begin()) - 1;
}

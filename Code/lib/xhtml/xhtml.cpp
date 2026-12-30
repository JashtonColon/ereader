#include "xhtml.h"

#include <cstring>
#include <utility>

namespace {

bool is_space(char c) { return c == ' ' || c == '\t' || c == '\n' || c == '\r' || c == '\f'; }
bool is_alpha(char c) { return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z'); }
bool is_digit(char c) { return c >= '0' && c <= '9'; }
char lower(char c) { return (c >= 'A' && c <= 'Z') ? char(c + 32) : c; }

bool is_heading(const std::string& t) {
    return t.size() == 2 && t[0] == 'h' && t[1] >= '1' && t[1] <= '6';
}

// Tags that start a new block of text. Any other unknown tag is ignored, but its text is kept.
bool is_block_tag(const std::string& t) {
    static const char* const kTags[] = {
        "p", "div", "body", "section", "article", "aside", "header", "footer", "main", "nav",
        "blockquote", "ul", "ol", "li", "dl", "dt", "dd", "table", "tr", "td", "th", "caption",
        "figure", "figcaption", "pre", "hr", "address"};
    for (const char* k : kTags)
        if (t == k) return true;
    return is_heading(t);
}

void append_utf8(std::string& out, uint32_t cp) {
    if (cp == 0 || cp > 0x10FFFF || (cp >= 0xD800 && cp <= 0xDFFF)) cp = 0xFFFD;
    if (cp < 0x80) {
        out += char(cp);
    } else if (cp < 0x800) {
        out += char(0xC0 | (cp >> 6));
        out += char(0x80 | (cp & 0x3F));
    } else if (cp < 0x10000) {
        out += char(0xE0 | (cp >> 12));
        out += char(0x80 | ((cp >> 6) & 0x3F));
        out += char(0x80 | (cp & 0x3F));
    } else {
        out += char(0xF0 | (cp >> 18));
        out += char(0x80 | ((cp >> 12) & 0x3F));
        out += char(0x80 | ((cp >> 6) & 0x3F));
        out += char(0x80 | (cp & 0x3F));
    }
}

// Returns the code point for a named entity, or 0 if the name is unknown.
uint32_t named_entity(const std::string& name) {
    // Latin-1 names, in code point order starting at U+00A0.
    static const char* const kLatin1[] = {
        "nbsp", "iexcl", "cent", "pound", "curren", "yen", "brvbar", "sect",
        "uml", "copy", "ordf", "laquo", "not", "shy", "reg", "macr",
        "deg", "plusmn", "sup2", "sup3", "acute", "micro", "para", "middot",
        "cedil", "sup1", "ordm", "raquo", "frac14", "frac12", "frac34", "iquest",
        "Agrave", "Aacute", "Acirc", "Atilde", "Auml", "Aring", "AElig", "Ccedil",
        "Egrave", "Eacute", "Ecirc", "Euml", "Igrave", "Iacute", "Icirc", "Iuml",
        "ETH", "Ntilde", "Ograve", "Oacute", "Ocirc", "Otilde", "Ouml", "times",
        "Oslash", "Ugrave", "Uacute", "Ucirc", "Uuml", "Yacute", "THORN", "szlig",
        "agrave", "aacute", "acirc", "atilde", "auml", "aring", "aelig", "ccedil",
        "egrave", "eacute", "ecirc", "euml", "igrave", "iacute", "icirc", "iuml",
        "eth", "ntilde", "ograve", "oacute", "ocirc", "otilde", "ouml", "divide",
        "oslash", "ugrave", "uacute", "ucirc", "uuml", "yacute", "thorn", "yuml"};
    static_assert(sizeof(kLatin1) / sizeof(kLatin1[0]) == 96, "must cover U+00A0..U+00FF");
    static const struct { const char* name; uint32_t cp; } kOther[] = {
        {"amp", '&'}, {"lt", '<'}, {"gt", '>'}, {"quot", '"'}, {"apos", '\''},
        {"lsquo", 0x2018}, {"rsquo", 0x2019}, {"sbquo", 0x201A},
        {"ldquo", 0x201C}, {"rdquo", 0x201D}, {"bdquo", 0x201E},
        {"lsaquo", 0x2039}, {"rsaquo", 0x203A},
        {"ndash", 0x2013}, {"mdash", 0x2014}, {"hellip", 0x2026}, {"bull", 0x2022},
        {"dagger", 0x2020}, {"Dagger", 0x2021}, {"prime", 0x2032}, {"Prime", 0x2033},
        {"ensp", 0x2002}, {"emsp", 0x2003}, {"thinsp", 0x2009},
        {"zwnj", 0x200C}, {"zwj", 0x200D}, {"trade", 0x2122}, {"euro", 0x20AC},
        {"OElig", 0x0152}, {"oelig", 0x0153}, {"Scaron", 0x0160}, {"scaron", 0x0161},
        {"Yuml", 0x0178}, {"minus", 0x2212}};
    for (const auto& e : kOther)
        if (name == e.name) return e.cp;
    for (size_t i = 0; i < 96; i++)
        if (name == kLatin1[i]) return uint32_t(0xA0 + i);
    return 0;
}

class Scanner {
public:
    Scanner(const char* data, size_t len, std::vector<Anchor>* anchors)
        : p_(data), end_(data + len), anchors_(anchors) {}

    std::vector<Block> run() {
        if (starts_with("\xEF\xBB\xBF")) p_ += 3;  // UTF-8 byte order mark
        while (p_ < end_) {
            if (*p_ == '<') markup();
            else if (*p_ == '&') entity();
            else text_char(*p_++);
        }
        end_block();
        place_anchors();
        return std::move(blocks_);
    }

private:
    const char* p_;
    const char* end_;
    std::vector<Block> blocks_;
    std::vector<Run> runs_;  // the block being built
    bool heading_ = false;
    std::vector<Anchor>* anchors_;  // null if nobody asked
    std::vector<size_t> waiting_;   // indexes of the anchors whose text hasn't come yet
    int italic_ = 0, bold_ = 0;              // nesting depth of em/i and strong/b
    int saved_italic_ = 0, saved_bold_ = 0;  // depths when the current p/heading opened

    // --- Output ---

    std::string& current_text() {
        Style s = Style((italic_ ? 1 : 0) | (bold_ ? 2 : 0));
        if (runs_.empty() || runs_.back().style != s) runs_.push_back({std::string(), s});
        return runs_.back().text;
    }

    void text_char(char c) {
        if (!is_space(c)) {
            place_anchors();
            current_text() += c;
            return;
        }
        // Collapse whitespace, and drop it at the start of a block or line.
        if (runs_.empty()) return;
        char last = runs_.back().text.back();
        if (last != ' ' && last != '\n') current_text() += ' ';
    }

    void trim_trailing_space() {
        if (runs_.empty() || runs_.back().text.back() != ' ') return;
        runs_.back().text.pop_back();
        if (runs_.back().text.empty()) runs_.pop_back();
    }

    void line_break() {
        trim_trailing_space();
        current_text() += '\n';
    }

    void end_block() {
        trim_trailing_space();
        if (!runs_.empty())
            blocks_.push_back({heading_ ? BlockKind::Heading : BlockKind::Paragraph, std::move(runs_)});
        runs_.clear();
    }

    // The next text to be added is what the waiting anchors point to.
    void place_anchors() {
        if (waiting_.empty()) return;
        size_t byte = 0;
        for (const Run& r : runs_) byte += r.text.size();
        for (size_t i : waiting_) {
            (*anchors_)[i].block = uint32_t(blocks_.size());
            (*anchors_)[i].byte = uint32_t(byte);
        }
        waiting_.clear();
    }

    void find_anchor(const std::string& id) {
        if (id.empty()) return;
        for (size_t i = 0; i < anchors_->size(); i++) {
            Anchor& a = (*anchors_)[i];
            if (a.found || a.id != id) continue;
            a.found = true;
            waiting_.push_back(i);
        }
    }

    // --- Input ---

    bool starts_with(const char* s) const {
        size_t n = strlen(s);
        return size_t(end_ - p_) >= n && memcmp(p_, s, n) == 0;
    }

    // Moves just past the next `s`, or to the end of the input if there is none.
    void skip_past(const char* s) {
        while (p_ < end_ && !starts_with(s)) p_++;
        if (p_ < end_) p_ += strlen(s);
    }

    void markup() {
        if (starts_with("<!--")) {
            p_ += 4;
            skip_past("-->");
        } else if (starts_with("<![CDATA[")) {
            p_ += 9;
            while (p_ < end_ && !starts_with("]]>")) text_char(*p_++);
            if (p_ < end_) p_ += 3;
        } else if (starts_with("<?")) {
            skip_past("?>");
        } else if (starts_with("<!")) {
            doctype();
        } else {
            tag();
        }
    }

    void doctype() {
        int depth = 0;  // inside [ ... ], which can hold declarations with their own '>'
        while (p_ < end_) {
            char c = *p_++;
            if (c == '[') depth++;
            else if (c == ']') depth--;
            else if (c == '>' && depth <= 0) return;
        }
    }

    void tag() {
        const char* q = p_ + 1;
        bool closing = q < end_ && *q == '/';
        if (closing) q++;
        if (q >= end_ || !is_alpha(*q)) {  // a stray '<', not a tag
            text_char(*p_++);
            return;
        }
        std::string name;
        while (q < end_ && !is_space(*q) && *q != '/' && *q != '>' && *q != '<') name += lower(*q++);

        const char* const attrs = q;

        // Find the closing '>', ignoring any inside quotes. XML forbids '<' inside a tag, so
        // reaching one means the tag is broken: end it at the first '>' seen, or at that '<'.
        const char* first_gt = nullptr;
        char quote = 0;
        for (; q < end_ && *q != '<'; q++) {
            if (*q == '>') {
                if (!quote) break;
                if (!first_gt) first_gt = q;
            } else if (quote) {
                if (*q == quote) quote = 0;
            } else if (*q == '"' || *q == '\'') {
                quote = *q;
            }
        }
        if ((q == end_ || *q == '<') && first_gt) q = first_gt;
        bool self_closing = q[-1] == '/';
        p_ = (q < end_ && *q == '>') ? q + 1 : q;

        if (closing) {
            close_tag(name);
        } else {
            open_tag(name, self_closing);
            if (anchors_) read_ids(name, attrs, q);
            if (self_closing && name != "br") close_tag(name);
        }
    }

    // Looks for id="..." in a tag's attributes, and for the older <a name="...">.
    void read_ids(const std::string& tag, const char* q, const char* end) {
        while (q < end) {
            while (q < end && (is_space(*q) || *q == '/')) q++;
            std::string name;
            while (q < end && !is_space(*q) && *q != '=') name += lower(*q++);
            while (q < end && is_space(*q)) q++;
            if (q >= end || *q != '=') {
                if (name.empty() && q < end) q++;
                continue;
            }
            q++;
            while (q < end && is_space(*q)) q++;
            if (q >= end) return;
            const char quote = *q;
            if (quote != '"' && quote != '\'') continue;
            const char* const value = ++q;
            while (q < end && *q != quote) q++;
            if (name == "id" || (tag == "a" && name == "name")) find_anchor(std::string(value, q));
            if (q < end) q++;
        }
    }

    void open_tag(const std::string& name, bool self_closing) {
        if (name == "br") {
            line_break();
        } else if (name == "em" || name == "i") {
            italic_++;
        } else if (name == "strong" || name == "b") {
            bold_++;
        } else if (name == "head" || name == "script" || name == "style") {
            if (!self_closing) skip_contents(name);
        } else if (is_block_tag(name)) {
            end_block();
            if (name == "p" || is_heading(name)) {
                heading_ = name != "p";
                saved_italic_ = italic_;
                saved_bold_ = bold_;
            }
        }
    }

    void close_tag(const std::string& name) {
        if (name == "em" || name == "i") {
            if (italic_) italic_--;
        } else if (name == "strong" || name == "b") {
            if (bold_) bold_--;
        } else if (is_block_tag(name)) {
            end_block();
            if (name == "p" || is_heading(name)) {
                heading_ = false;
                // An unclosed <em> or <b> must not style the rest of the chapter.
                italic_ = saved_italic_;
                bold_ = saved_bold_;
            }
        }
    }

    // Skips to the matching close tag. A missing </head> ends at <body>.
    void skip_contents(const std::string& name) {
        for (; p_ < end_; p_++) {
            if (*p_ != '<') continue;
            if (matches_tag("</", name) || (name == "head" && matches_tag("<", "body"))) return;
        }
    }

    bool matches_tag(const char* prefix, const std::string& name) const {
        if (!starts_with(prefix)) return false;
        const char* q = p_ + strlen(prefix);
        if (size_t(end_ - q) < name.size()) return false;
        for (char c : name)
            if (lower(*q++) != c) return false;
        return q == end_ || is_space(*q) || *q == '>' || *q == '/';
    }

    void entity() {
        const char* q = p_ + 1;
        uint32_t cp = 0;
        bool valid = false;
        if (q < end_ && *q == '#') {
            q++;
            bool hex = q < end_ && lower(*q) == 'x';
            if (hex) q++;
            for (; q < end_; q++) {
                char c = lower(*q);
                uint32_t digit;
                if (is_digit(c)) digit = uint32_t(c - '0');
                else if (hex && c >= 'a' && c <= 'f') digit = uint32_t(c - 'a' + 10);
                else break;
                valid = true;
                if (cp <= 0x10FFFF) cp = cp * (hex ? 16 : 10) + digit;  // stop growing once invalid
            }
        } else {
            std::string name;
            while (q < end_ && name.size() < 10 && (is_alpha(*q) || is_digit(*q))) name += *q++;
            cp = named_entity(name);
            valid = cp != 0;
        }
        if (!valid || q >= end_ || *q != ';') {  // unknown or broken: keep it as typed
            text_char(*p_++);
            return;
        }
        p_ = q + 1;
        if (cp < 0x80 && is_space(char(cp))) {
            text_char(' ');
        } else {
            place_anchors();
            append_utf8(current_text(), cp);
        }
    }
};

}  // namespace

std::vector<Block> xhtml_to_blocks(const char* data, size_t len, std::vector<Anchor>* anchors) {
    return Scanner(data, len, anchors).run();
}

#include "epub.h"

#include <algorithm>
#include <cstring>
#include <map>
#include <utility>

#include "xhtml.h"

namespace {

bool is_space(char c) { return c == ' ' || c == '\t' || c == '\n' || c == '\r'; }

// "dc:title" -> "title". Books are free to pick their own prefixes.
std::string local_name(const std::string& s) {
    const size_t colon = s.rfind(':');
    return colon == std::string::npos ? s : s.substr(colon + 1);
}

// Turns raw markup into one line of plain text: entities decoded, inner tags dropped.
std::string plain_text(const std::string& raw) {
    std::string text;
    for (const Block& b : xhtml_to_blocks(raw.data(), raw.size())) {
        if (!text.empty()) text += ' ';
        for (const Run& r : b.runs) text += r.text;
    }
    std::replace(text.begin(), text.end(), '\n', ' ');
    const size_t first = text.find_first_not_of(' ');
    if (first == std::string::npos) return "";
    return text.substr(first, text.find_last_not_of(' ') - first + 1);
}

struct Tag {
    std::string name;   // without its prefix
    std::string attrs;  // everything after the name
    bool closing = false;
    size_t begin = 0;  // position of '<'
    size_t end = 0;    // position after '>'

    // Attribute names are matched without their prefix. Empty if it isn't there.
    std::string attr(const char* wanted) const {
        size_t i = 0;
        const size_t n = attrs.size();
        while (i < n) {
            while (i < n && (is_space(attrs[i]) || attrs[i] == '/')) i++;
            const size_t nameStart = i;
            while (i < n && !is_space(attrs[i]) && attrs[i] != '=') i++;
            const std::string name = attrs.substr(nameStart, i - nameStart);
            while (i < n && is_space(attrs[i])) i++;
            if (i >= n || attrs[i] != '=') continue;
            i++;
            while (i < n && is_space(attrs[i])) i++;
            if (i >= n || (attrs[i] != '"' && attrs[i] != '\'')) continue;
            const size_t close = attrs.find(attrs[i], i + 1);
            if (close == std::string::npos) return "";
            if (local_name(name) == wanted) return plain_text(attrs.substr(i + 1, close - i - 1));
            i = close + 1;
        }
        return "";
    }
};

// Steps through the tags of a small XML file. Forgiving: it never checks nesting.
class XmlScanner {
public:
    explicit XmlScanner(const std::string& xml) : xml_(xml) {}

    bool next(Tag& t) {
        while ((pos_ = xml_.find('<', pos_)) != std::string::npos) {
            if (xml_.compare(pos_, 4, "<!--") == 0) {
                if (!skip_past("-->", 4)) return false;
            } else if (xml_.compare(pos_, 9, "<![CDATA[") == 0) {
                if (!skip_past("]]>", 9)) return false;
            } else if (pos_ + 1 < xml_.size() && (xml_[pos_ + 1] == '!' || xml_[pos_ + 1] == '?')) {
                if (!skip_past(">", 2)) return false;
            } else {
                return read_tag(t);
            }
        }
        return false;
    }

    // The plain text from the end of `open` to its closing tag, which is consumed.
    std::string text_until_close(const Tag& open) {
        if (is_empty(open)) return "";
        Tag t;
        while (next(t)) {
            if (t.closing && t.name == open.name) {
                return plain_text(xml_.substr(open.end, t.begin - open.end));
            }
        }
        return "";
    }

private:
    static bool is_empty(const Tag& t) { return !t.attrs.empty() && t.attrs.back() == '/'; }

    bool skip_past(const char* s, size_t from) {
        const size_t at = xml_.find(s, pos_ + from);
        if (at == std::string::npos) {
            pos_ = xml_.size();
            return false;
        }
        pos_ = at + strlen(s);
        return true;
    }

    bool read_tag(Tag& t) {
        t.begin = pos_;
        size_t i = pos_ + 1;
        t.closing = i < xml_.size() && xml_[i] == '/';
        if (t.closing) i++;
        const size_t nameStart = i;
        while (i < xml_.size() && !is_space(xml_[i]) && xml_[i] != '>' && xml_[i] != '/') i++;
        t.name = local_name(xml_.substr(nameStart, i - nameStart));
        const size_t attrsStart = i;
        char quote = 0;  // a '>' inside quotes doesn't end the tag
        for (; i < xml_.size() && (quote || xml_[i] != '>'); i++) {
            if (quote) {
                if (xml_[i] == quote) quote = 0;
            } else if (xml_[i] == '"' || xml_[i] == '\'') {
                quote = xml_[i];
            }
        }
        if (i >= xml_.size()) {
            pos_ = xml_.size();
            return false;
        }
        t.attrs = xml_.substr(attrsStart, i - attrsStart);
        t.end = pos_ = i + 1;
        return true;
    }

    const std::string& xml_;
    size_t pos_ = 0;
};

int hex_digit(char c) {
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    if (c >= 'A' && c <= 'F') return c - 'A' + 10;
    return -1;
}

std::string percent_decode(const std::string& s) {
    std::string out;
    for (size_t i = 0; i < s.size(); i++) {
        if (s[i] == '%' && i + 2 < s.size() && hex_digit(s[i + 1]) >= 0 && hex_digit(s[i + 2]) >= 0) {
            out += char(hex_digit(s[i + 1]) * 16 + hex_digit(s[i + 2]));
            i += 2;
        } else {
            out += s[i];
        }
    }
    return out;
}

// Works out "." and "..". A ".." that would leave the zip is dropped.
std::string normalize(const std::string& path) {
    std::vector<std::string> parts;
    size_t start = 0;
    while (start <= path.size()) {
        const size_t slash = std::min(path.find('/', start), path.size());
        const std::string part = path.substr(start, slash - start);
        if (part == "..") {
            if (!parts.empty()) parts.pop_back();
        } else if (!part.empty() && part != ".") {
            parts.push_back(part);
        }
        start = slash + 1;
    }
    std::string out;
    for (const std::string& p : parts) {
        if (!out.empty()) out += '/';
        out += p;
    }
    return out;
}

// The zip path of a link found in the file `from`.
std::string resolve(const ZipReader& zip, const std::string& from, std::string href) {
    href = href.substr(0, href.find('#'));
    if (href.empty()) return from;
    const std::string dir = href[0] == '/' ? "" : from.substr(0, from.rfind('/') + 1);
    const std::string decoded = normalize(dir + percent_decode(href));
    if (!zip.find(decoded)) {
        // Some badly made books have a literal "%20" in the zip's own file names.
        const std::string literal = normalize(dir + href);
        if (zip.find(literal)) return literal;
    }
    return decoded;
}

bool read_text(ZipReader& zip, const std::string& path, std::string& out, std::string& err) {
    const ZipEntry* e = zip.find(path);
    if (!e) {
        err = path + ": missing from the book";
        return false;
    }
    std::vector<uint8_t> data;
    if (!zip.extract(*e, data, err)) return false;
    out.assign(data.begin(), data.end());
    return true;
}

bool has_word(const std::string& list, const char* word) {
    return (" " + list + " ").find(" " + std::string(word) + " ") != std::string::npos;
}

void add_toc_entry(const ZipReader& zip, const std::string& tocPath, const std::string& href,
                   const std::string& title, Book& book) {
    if (href.empty() || title.empty()) return;
    const auto it = std::find(book.spine.begin(), book.spine.end(), resolve(zip, tocPath, href));
    if (it == book.spine.end()) return;
    const size_t hash = href.find('#');
    const std::string anchor = hash == std::string::npos ? "" : percent_decode(href.substr(hash + 1));
    book.toc.push_back({title, size_t(it - book.spine.begin()), anchor});
}

// EPUB 2: <navPoint><navLabel><text>Title</text></navLabel><content src="..."/></navPoint>
void read_ncx(const ZipReader& zip, const std::string& path, const std::string& xml, Book& book) {
    XmlScanner scan(xml);
    Tag t;
    bool inPoint = false;
    std::string title;
    while (scan.next(t)) {
        if (t.closing) continue;
        if (t.name == "navPoint") {
            inPoint = true;
            title.clear();
        } else if (t.name == "pageList" || t.name == "navList") {
            inPoint = false;
        } else if (inPoint && t.name == "text") {
            title = scan.text_until_close(t);
        } else if (inPoint && t.name == "content") {
            add_toc_entry(zip, path, t.attr("src"), title, book);
        }
    }
}

// EPUB 3: <nav epub:type="toc"> ... <a href="...">Title</a> ... </nav>
void read_nav(const ZipReader& zip, const std::string& path, const std::string& xml, Book& book) {
    XmlScanner scan(xml);
    Tag t;
    bool inToc = false;
    while (scan.next(t)) {
        if (t.name == "nav") {
            inToc = !t.closing && has_word(t.attr("type"), "toc");
        } else if (inToc && !t.closing && t.name == "a") {
            const std::string href = t.attr("href");
            add_toc_entry(zip, path, href, scan.text_until_close(t), book);
        }
    }
}

}  // namespace

bool epub_open(ZipReader& zip, Book& out, std::string& err) {
    out = Book();
    std::string xml;
    if (!read_text(zip, "META-INF/container.xml", xml, err)) return false;

    std::string opfPath;
    Tag t;
    for (XmlScanner scan(xml); opfPath.empty() && scan.next(t);) {
        if (!t.closing && t.name == "rootfile") opfPath = normalize(t.attr("full-path"));
    }
    if (opfPath.empty()) {
        err = "META-INF/container.xml: doesn't say where the book is";
        return false;
    }
    if (!read_text(zip, opfPath, xml, err)) return false;

    Book book;
    std::map<std::string, std::string> hrefs;  // manifest id -> href
    std::string ncxId, ncxHref, navHref;
    XmlScanner scan(xml);
    while (scan.next(t)) {
        if (t.closing) continue;
        if (t.name == "title" && book.title.empty()) {
            book.title = scan.text_until_close(t);
        } else if (t.name == "item") {
            const std::string href = t.attr("href");
            hrefs[t.attr("id")] = href;
            if (t.attr("media-type") == "application/x-dtbncx+xml") ncxHref = href;
            if (has_word(t.attr("properties"), "nav")) navHref = href;
        } else if (t.name == "spine") {
            ncxId = t.attr("toc");
        } else if (t.name == "itemref") {
            const auto it = hrefs.find(t.attr("idref"));
            if (it != hrefs.end() && !it->second.empty()) {
                book.spine.push_back(resolve(zip, opfPath, it->second));
            }
        }
    }
    if (book.spine.empty()) {
        err = opfPath + ": the book has no chapters";
        return false;
    }

    // A missing or damaged table of contents isn't worth refusing the book for.
    std::string ignored;
    const auto ncx = hrefs.find(ncxId);
    if (ncx != hrefs.end()) ncxHref = ncx->second;
    if (!ncxHref.empty()) {
        const std::string path = resolve(zip, opfPath, ncxHref);
        if (read_text(zip, path, xml, ignored)) read_ncx(zip, path, xml, book);
    }
    if (book.toc.empty() && !navHref.empty()) {
        const std::string path = resolve(zip, opfPath, navHref);
        if (read_text(zip, path, xml, ignored)) read_nav(zip, path, xml, book);
    }
    if (book.toc.empty()) {
        for (size_t i = 0; i < book.spine.size(); i++) {
            book.toc.push_back({"Chapter " + std::to_string(i + 1), i, ""});
        }
    }

    out = std::move(book);
    return true;
}

bool epub_read_chapter(ZipReader& zip, const Book& b, size_t idx, std::vector<uint8_t>& out,
                       std::string& err) {
    out.clear();
    if (idx >= b.spine.size()) {
        err = "The book has no chapter " + std::to_string(idx + 1);
        return false;
    }
    const ZipEntry* e = zip.find(b.spine[idx]);
    if (!e) {
        err = b.spine[idx] + ": missing from the book";
        return false;
    }
    return zip.extract(*e, out, err);
}

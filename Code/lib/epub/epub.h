#pragma once
#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

#include "zip.h"

struct TocEntry {
    std::string title;
    size_t spineIndex;
    std::string anchor;  // the id of the element it points to in that chapter; empty for the start
};

struct Book {
    std::string title;               // empty if the book doesn't give one
    std::vector<std::string> spine;  // the chapters' paths in the zip, in reading order
    std::vector<TocEntry> toc;       // never empty after a successful open
};

// Reads the book's title, chapter list and table of contents. A chapter that's missing from the
// zip only fails when it's read. On failure, returns false with a message in `err`.
bool epub_open(ZipReader& zip, Book& out, std::string& err);

// Gives the XHTML of chapter `idx` of the spine.
bool epub_read_chapter(ZipReader& zip, const Book& b, size_t idx, std::vector<uint8_t>& out,
                       std::string& err);

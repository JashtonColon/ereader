#pragma once
#include <cstdint>
#include <string>
#include "layout.h"

// Where the reader is in a book, and the font size they picked.
struct Progress {
    uint16_t chapter;
    Pos pos;
    uint8_t fontSize;
};

// One line: "v1 <chapter> <block> <byte> <fontSize> <crc32hex>\n". The checksum covers everything
// before it.
std::string progress_serialize(const Progress& p);

// Reads that line back. Returns false and leaves `out` alone if the text isn't exactly what
// progress_serialize() writes, such as a file cut short by a power loss.
bool progress_parse(const std::string& s, Progress& out);

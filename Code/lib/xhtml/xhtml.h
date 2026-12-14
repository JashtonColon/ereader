#pragma once
#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

enum class Style : uint8_t { Regular = 0, Italic = 1, Bold = 2, BoldItalic = 3 };

struct Run {
    std::string text;
    Style style;
};

enum class BlockKind : uint8_t { Paragraph, Heading };

struct Block {
    BlockKind kind;
    std::vector<Run> runs;
};

// Turns one chapter's XHTML into paragraphs/headings made of styled text runs.
std::vector<Block> xhtml_to_blocks(const char* data, size_t len);

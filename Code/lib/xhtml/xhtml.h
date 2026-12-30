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

// Where the first text at or after the element with this id ends up. If there is no text after it,
// `block` is the number of blocks.
struct Anchor {
    std::string id;
    bool found = false;
    uint32_t block = 0;
    uint32_t byte = 0;  // offset into that block's run texts joined together
};

// Turns one chapter's XHTML into paragraphs/headings made of styled text runs. If `anchors` is
// given, also looks for the ids in it and fills in the rest.
std::vector<Block> xhtml_to_blocks(const char* data, size_t len, std::vector<Anchor>* anchors = nullptr);

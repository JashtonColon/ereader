#include "progress.h"

#include <cinttypes>
#include <cstdio>
#include "miniz.h"

std::string progress_serialize(const Progress& p) {
    char buf[64];  // the longest possible line is 44 characters
    int n = snprintf(buf, sizeof buf, "v1 %u %" PRIu32 " %" PRIu32 " %u ", unsigned(p.chapter),
                     p.pos.block, p.pos.byte, unsigned(p.fontSize));
    auto crc = uint32_t(mz_crc32(MZ_CRC32_INIT, reinterpret_cast<const uint8_t*>(buf), size_t(n)));
    snprintf(buf + n, sizeof buf - size_t(n), "%08" PRIx32 "\n", crc);
    return buf;
}

bool progress_parse(const std::string& s, Progress& out) {
    // The width limits keep damaged numbers from overflowing.
    unsigned chapter, fontSize;
    unsigned long long block, byte;
    if (sscanf(s.c_str(), "v1 %5u %10llu %10llu %3u", &chapter, &block, &byte, &fontSize) != 4)
        return false;

    // Writing the values back must give the same text. That checks the checksum, the number
    // ranges and the spacing all at once.
    Progress p{uint16_t(chapter), {uint32_t(block), uint32_t(byte)}, uint8_t(fontSize)};
    if (progress_serialize(p) != s) return false;
    out = p;
    return true;
}

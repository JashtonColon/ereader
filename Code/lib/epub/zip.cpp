#include "zip.h"

#include <algorithm>
#include <cstring>
#include <memory>
#include <new>
#include <utility>

#include "miniz.h"

namespace {

constexpr size_t kMaxFileSize = 4 * 1024 * 1024;
constexpr size_t kMaxDirectorySize = 1024 * 1024;
constexpr size_t kChunkSize = 4096;

constexpr size_t kEndSize = 22;
constexpr size_t kMaxCommentSize = 0xFFFF;
constexpr size_t kCentralSize = 46;
constexpr size_t kLocalSize = 30;

constexpr uint16_t kStored = 0;
constexpr uint16_t kDeflated = 8;

uint16_t read_u16(const uint8_t* p) { return uint16_t(p[0] | (p[1] << 8)); }
uint32_t read_u32(const uint8_t* p) {
    return uint32_t(p[0]) | (uint32_t(p[1]) << 8) | (uint32_t(p[2]) << 16) | (uint32_t(p[3]) << 24);
}

bool read_all(ByteSource& src, size_t off, uint8_t* buf, size_t n) {
    return src.read(off, buf, n) == n;
}

bool try_resize(std::vector<uint8_t>& v, size_t n) {
    try {
        v.resize(n);
        return true;
    } catch (const std::bad_alloc&) {
        return false;
    }
}

// Reads the compressed data a chunk at a time, so that a big chapter only needs memory for its
// unpacked text. The decompressor is about 10 KB, too big for the ESP32's stack.
bool inflate(ByteSource& src, size_t off, size_t compSize, std::vector<uint8_t>& out) {
    std::unique_ptr<tinfl_decompressor> d(new (std::nothrow) tinfl_decompressor);
    std::vector<uint8_t> in;
    if (!d || !try_resize(in, kChunkSize)) return false;
    tinfl_init(d.get());

    size_t written = 0;
    while (compSize > 0) {
        const size_t n = std::min(compSize, kChunkSize);
        if (!read_all(src, off, in.data(), n)) return false;
        off += n;
        compSize -= n;

        size_t used = n;
        size_t produced = out.size() - written;
        const int flags = TINFL_FLAG_USING_NON_WRAPPING_OUTPUT_BUF |
                          (compSize > 0 ? TINFL_FLAG_HAS_MORE_INPUT : 0);
        const tinfl_status status = tinfl_decompress(d.get(), in.data(), &used, out.data(),
                                                     out.data() + written, &produced, flags);
        written += produced;
        if (status == TINFL_STATUS_DONE) return written == out.size();
        if (status != TINFL_STATUS_NEEDS_MORE_INPUT) return false;
    }
    return false;
}

}  // namespace

size_t MemSource::read(size_t off, uint8_t* buf, size_t n) {
    if (off >= len_) return 0;
    n = std::min(n, len_ - off);
    memcpy(buf, data_ + off, n);
    return n;
}

bool ZipReader::open(ByteSource* src) {
    src_ = nullptr;
    entries_.clear();
    if (!src || src->size() < kEndSize) return false;
    const size_t fileSize = src->size();

    // The end record is the last thing in the file, but a comment of any length can follow it.
    std::vector<uint8_t> buf;
    const size_t tailSize = std::min(fileSize, kEndSize + kMaxCommentSize);
    const size_t tailStart = fileSize - tailSize;
    if (!try_resize(buf, tailSize) || !read_all(*src, tailStart, buf.data(), tailSize)) return false;
    size_t end = tailSize - kEndSize;
    while (memcmp(&buf[end], "PK\x05\x06", 4) != 0) {
        if (end == 0) return false;
        end--;
    }
    const size_t count = read_u16(&buf[end + 10]);
    const size_t dirSize = read_u32(&buf[end + 12]);
    const size_t dirOffset = read_u32(&buf[end + 16]);
    if (dirSize > kMaxDirectorySize || dirOffset > fileSize || dirSize > fileSize - dirOffset) return false;

    if (!try_resize(buf, dirSize) || !read_all(*src, dirOffset, buf.data(), dirSize)) return false;
    std::vector<ZipEntry> entries;
    size_t pos = 0;
    for (size_t i = 0; i < count; i++) {
        if (dirSize - pos < kCentralSize || memcmp(&buf[pos], "PK\x01\x02", 4) != 0) return false;
        const uint8_t* h = &buf[pos];
        const size_t nameLen = read_u16(h + 28);
        const size_t total = kCentralSize + nameLen + read_u16(h + 30) + read_u16(h + 32);
        if (total > dirSize - pos) return false;
        ZipEntry e;
        e.name.assign(reinterpret_cast<const char*>(h + kCentralSize), nameLen);
        e.method = read_u16(h + 10);
        e.compSize = read_u32(h + 20);
        e.size = read_u32(h + 24);
        e.localOffset = read_u32(h + 42);
        entries.push_back(std::move(e));
        pos += total;
    }

    src_ = src;
    entries_ = std::move(entries);
    return true;
}

const ZipEntry* ZipReader::find(const std::string& name) const {
    for (const ZipEntry& e : entries_) {
        if (e.name == name) return &e;
    }
    return nullptr;
}

bool ZipReader::extract(const ZipEntry& e, std::vector<uint8_t>& out, std::string& err) {
    out.clear();
    const auto fail = [&](const char* why) {
        out.clear();
        err = e.name + ": " + why;
        return false;
    };
    if (!src_) return fail("no zip file is open");
    if (e.method != kStored && e.method != kDeflated) return fail("unsupported compression");
    if (e.size > kMaxFileSize) return fail("too big to open (over 4 MB)");

    // The local header repeats the name, and its extra field can differ from the directory's.
    uint8_t h[kLocalSize];
    if (!read_all(*src_, e.localOffset, h, kLocalSize) || memcmp(h, "PK\x03\x04", 4) != 0) {
        return fail("damaged file");
    }
    if (h[6] & 1) return fail("encrypted");
    const size_t start = size_t(e.localOffset) + kLocalSize + read_u16(h + 26) + read_u16(h + 28);

    if (e.size == 0) return true;
    if (!try_resize(out, e.size)) return fail("not enough memory");
    const bool ok = e.method == kStored
                        ? e.compSize == e.size && read_all(*src_, start, out.data(), e.size)
                        : inflate(*src_, start, e.compSize, out);
    return ok || fail("damaged file");
}

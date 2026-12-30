#pragma once
#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

// Where the zip's bytes come from: memory in tests, a file on the SD card on the device.
struct ByteSource {
    virtual ~ByteSource() = default;
    virtual size_t size() = 0;
    // Returns how many bytes were read. Fewer than n means the end of the data or a read error.
    virtual size_t read(size_t off, uint8_t* buf, size_t n) = 0;
};

// Points into `data` instead of copying it.
struct MemSource : ByteSource {
    MemSource(const uint8_t* data, size_t len) : data_(data), len_(len) {}
    size_t size() override { return len_; }
    size_t read(size_t off, uint8_t* buf, size_t n) override;

private:
    const uint8_t* data_;
    size_t len_;
};

struct ZipEntry {
    std::string name;
    uint32_t localOffset, compSize, size;
    uint16_t method;
};

class ZipReader {
public:
    // Returns false if the data isn't a zip. `src` must outlive the reader.
    bool open(ByteSource* src);

    // Null if there is no such file. Valid until the next open().
    const ZipEntry* find(const std::string& name) const;

    // Unpacks a stored or deflated file of up to 4 MB. On failure, returns false with a message
    // for the reader's screen in `err`, and leaves `out` empty.
    bool extract(const ZipEntry& e, std::vector<uint8_t>& out, std::string& err);

private:
    ByteSource* src_ = nullptr;
    std::vector<ZipEntry> entries_;
};

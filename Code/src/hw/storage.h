#pragma once
#include <FS.h>

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

#include "zip.h"

// The SD card, which must be FAT32. Paths start with "/". Every function returns false on failure.

// Call it again to retry, for example after a card was put in.
bool storage_begin();

// Reads a whole file. `out` is empty on failure.
bool storage_read(const char* path, std::vector<uint8_t>& out);

// Replaces a file so that a power cut can't lose both the old and the new version. If `path` is
// missing or damaged afterwards, the last good version is in `path` + ".bak".
bool storage_write_atomic(const char* path, const std::string& data);

// Lets ZipReader read a book straight from the card.
struct SdSource : ByteSource {
    explicit SdSource(File f) : file_(f) {}
    size_t size() override { return file_.size(); }
    size_t read(size_t off, uint8_t* buf, size_t n) override;

private:
    File file_;
};

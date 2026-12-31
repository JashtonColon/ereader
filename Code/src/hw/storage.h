#pragma once
#include <FS.h>

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

#include "zip.h"

// The SD card, which must be FAT32. If there is none, it's the ESP32's built-in memory instead, which
// `pio run -e esp32s3 -t uploadfs` fills with the data folder. Paths start with "/". The functions that return bool give
// false on failure.

// Call it again to retry, for example after a card was put in. False if there are no files in either
// place.
bool storage_begin();

// Reads a whole file. `out` is empty on failure.
bool storage_read(const char* path, std::vector<uint8_t>& out);

// Replaces a file so that a power cut can't lose both the old and the new version. If `path` is
// missing or damaged afterwards, the last good version is in `path` + ".bak".
bool storage_write_atomic(const char* path, const std::string& data);

// The names of the files in a folder, without the path. Empty if there is no such folder.
std::vector<std::string> storage_list(const char* dir);

// Opens a file for SdSource. If that fails, the source is empty.
File storage_open(const char* path);

// Lets ZipReader read a book straight from its file.
struct SdSource : ByteSource {
    explicit SdSource(File f) : file_(f) {}
    size_t size() override { return file_ ? file_.size() : 0; }
    size_t read(size_t off, uint8_t* buf, size_t n) override;

private:
    File file_;
};

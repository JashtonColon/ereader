#include "storage.h"

#include <Arduino.h>
#include <SD.h>
#include <SPI.h>

#include "pins.h"

// Slow enough for breadboard wires.
static constexpr uint32_t kSpiHz = 4000000;

bool storage_begin() {
    // The display shares the bus, so it must not be listening while the card starts up.
    pinMode(pins::kEpdCs, OUTPUT);
    digitalWrite(pins::kEpdCs, HIGH);
    SPI.begin(pins::kSpiSck, pins::kSpiMiso, pins::kSpiMosi);
    return SD.begin(pins::kSdCs, SPI, kSpiHz);
}

bool storage_read(const char* path, std::vector<uint8_t>& out) {
    out.clear();
    File f = SD.open(path);
    if (!f || f.isDirectory()) return false;
    out.resize(f.size());
    if (f.read(out.data(), out.size()) == out.size()) return true;
    out.clear();
    return false;
}

static bool writeFile(const char* path, const std::string& data) {
    File f = SD.open(path, FILE_WRITE);
    if (!f) return false;
    const size_t written = f.write(reinterpret_cast<const uint8_t*>(data.data()), data.size());
    f.flush();
    f.close();
    if (written != data.size()) return false;

    // A full card can fail as late as the flush, which doesn't report it.
    File check = SD.open(path);
    return check && check.size() == data.size();
}

bool storage_write_atomic(const char* path, const std::string& data) {
    const std::string tmp = std::string(path) + ".tmp";
    const std::string bak = std::string(path) + ".bak";
    if (!writeFile(tmp.c_str(), data)) return false;

    // If `path` is missing, an earlier save was cut off here and .bak is the only good version, so
    // it has to stay until the new one is in place.
    if (SD.exists(path)) {
        if (SD.exists(bak.c_str()) && !SD.remove(bak.c_str())) return false;
        if (!SD.rename(path, bak.c_str())) return false;
    }
    return SD.rename(tmp.c_str(), path);
}

std::vector<std::string> storage_list(const char* dir) {
    std::vector<std::string> names;
    File d = SD.open(dir);
    if (!d || !d.isDirectory()) return names;
    while (File f = d.openNextFile()) {
        if (!f.isDirectory()) names.push_back(f.name());
    }
    return names;
}

File storage_open(const char* path) { return SD.open(path); }

size_t SdSource::read(size_t off, uint8_t* buf, size_t n) {
    return file_.seek(off) ? file_.read(buf, n) : 0;
}

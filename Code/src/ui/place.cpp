#include "place.h"

#include <Arduino.h>

#include <vector>

#include "../hw/storage.h"

bool place_load(const std::string& path, Progress& out) {
    // A power cut in the middle of a save can leave the good copy in any of these.
    for (const char* suffix : {"", ".bak", ".tmp"}) {
        std::vector<uint8_t> data;
        if (storage_read((path + suffix).c_str(), data) &&
            progress_parse(std::string(data.begin(), data.end()), out)) {
            return true;
        }
    }
    return false;
}

bool place_save(const std::string& path, const Progress& p) {
    const bool ok = storage_write_atomic(path.c_str(), progress_serialize(p));
    if (!ok) Serial.printf("can't write %s\n", path.c_str());
    return ok;
}

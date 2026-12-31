#pragma once
#include <string>

#include "progress.h"

// The saved place in a book, in a small file next to it.

bool place_load(const std::string& path, Progress& out);

// Returns false on failure.
bool place_save(const std::string& path, const Progress& p);

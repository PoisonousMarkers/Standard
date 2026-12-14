#pragma once
// Asset paths. Assets live in an "assets" folder next to the executable
// (the build copies them there). Paths use forward slashes.
#include "core/Types.h"
#include <optional>
#include <string>
#include <vector>

namespace sd::assets {

// Absolute path for a path relative to the assets folder, e.g. "levels/cave.txt".
std::string path(const std::string& relative);

// Folder that holds the executable (with a trailing separator).
std::string baseDir();

std::optional<std::string> readText(const std::string& relative);
std::optional<std::vector<u8>> readBytes(const std::string& relative);

// Read a file by absolute path (or relative to the working directory).
std::optional<std::vector<u8>> readFileBytes(const std::string& fullPath);

} // namespace sd::assets

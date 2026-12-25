#pragma once
// The sound files may not be published as loose files, so a public copy of the repository comes without them. The tests
// that listen to them are left out there, and only there: with a single recording in the folder all of them run.
#include <doctest/doctest.h>
#include <algorithm>
#include <filesystem>
#include <string>

inline doctest::skip needsRecordings() {
    std::error_code none;
    const std::filesystem::directory_iterator folder(std::string(WL_DATA_DIR) + "/../audio", none);
    return doctest::skip(none || std::none_of(begin(folder), end(folder), [](const auto& e) { return e.path().extension() == ".ogg"; }));
}

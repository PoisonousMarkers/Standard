#pragma once
// A folder for the files of this run of the tests alone: several runs go on at the same time, each with a test of its own.
// It is there from the first use on and goes with the program.
#include <filesystem>
#include <random>
#include <string>

inline const std::filesystem::path& ownTemp() {
    static const struct Folder {
        std::filesystem::path path;
        Folder() {
            std::random_device chance;
            path = std::filesystem::temp_directory_path() / ("wrackline-tests-" + std::to_string(chance()) + "-" + std::to_string(chance()));
            std::filesystem::create_directories(path);
        }
        ~Folder() {
            std::error_code ignored;
            std::filesystem::remove_all(path, ignored);
        }
    } own;
    return own.path;
}

#pragma once
// Finds the glTF models under a folder and reads what a list needs to show (clips, skin)
// from the file's JSON alone, so a folder of hundreds of models lists at once.
#include <string>
#include <vector>

namespace viewer {

struct ModelFile {
    std::string path;               // relative to the scanned folder, with forward slashes
    std::string name;               // file name without its extension
    std::string folder;             // its folder relative to the scanned one ("" = the top)
    std::vector<std::string> clips; // names of its animation clips
    bool skinned = false;           // clips only play on a model with a skeleton
    bool readable = true;           // false: not a valid glTF file
    unsigned long long bytes = 0;

    bool animated() const { return skinned && !clips.empty(); }
};

// Every .glb / .gltf below `folder`, sorted by folder and then name. Hidden folders are skipped.
std::vector<ModelFile> scanModels(const std::string& folder);

// Folders with models to offer: every games/<name>/assets, plus the editor's and the
// sandbox's assets, under `repo`.
struct Project {
    std::string name;
    std::string folder; // absolute
    bool game = false;  // from games/, rather than an example
};
std::vector<Project> findProjects(const std::string& repo);

} // namespace viewer

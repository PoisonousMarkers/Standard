#include "ModelFiles.h"
#include <nlohmann/json.hpp>
#include <algorithm>
#include <cctype>
#include <cstdint>
#include <cstring>
#include <filesystem>
#include <fstream>

namespace fs = std::filesystem;

namespace viewer {

namespace {

std::string utf8(const fs::path& p) {
    const auto s = p.generic_u8string();
    return std::string(s.begin(), s.end());
}
fs::path fromUtf8(const std::string& s) { return fs::path(std::u8string(s.begin(), s.end())); }

std::string lower(std::string s) {
    for (char& c : s) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return s;
}

// The JSON of a .gltf, or of a .glb's first chunk (the meshes and textures are not read).
std::string readJson(const fs::path& file, unsigned long long size) {
    std::ifstream in(file, std::ios::binary);
    char header[20];
    if (!in.read(header, sizeof(header))) return {};
    if (std::memcmp(header, "glTF", 4) != 0) {
        in.seekg(0);
        return std::string(std::istreambuf_iterator<char>(in), {});
    }
    uint32_t length = 0;
    std::memcpy(&length, header + 12, sizeof(length)); // little-endian, like every machine the engine runs on
    if (std::memcmp(header + 16, "JSON", 4) != 0 || length > size - sizeof(header)) return {};
    std::string json(length, '\0');
    if (!in.read(json.data(), length)) return {};
    return json;
}

void readInfo(const fs::path& file, ModelFile& model) {
    const nlohmann::json j = nlohmann::json::parse(readJson(file, model.bytes), nullptr, false);
    model.readable = j.is_object() && j.contains("asset");
    if (!model.readable) return;
    model.skinned = j.contains("skins") && j["skins"].is_array() && !j["skins"].empty();
    if (!j.contains("animations") || !j["animations"].is_array()) return;
    for (const auto& a : j["animations"]) {
        const bool named = a.is_object() && a.contains("name") && a["name"].is_string();
        model.clips.push_back(named ? a["name"].get<std::string>() : std::string("(unnamed)"));
    }
}

} // namespace

std::vector<ModelFile> scanModels(const std::string& folder) {
    std::vector<ModelFile> models;
    const fs::path root = fromUtf8(folder);
    std::error_code ec;
    fs::recursive_directory_iterator it(root, fs::directory_options::skip_permission_denied, ec), end;
    for (; !ec && it != end; it.increment(ec)) {
        const fs::path& p = it->path();
        std::error_code entry;
        if (it->is_directory(entry)) {
            if (utf8(p.filename()).starts_with(".")) it.disable_recursion_pending(); // .git, .thumbs, .trash
            continue;
        }
        const std::string ext = lower(utf8(p.extension()));
        if (ext != ".glb" && ext != ".gltf") continue;
        ModelFile m;
        const fs::path rel = p.lexically_relative(root);
        m.path = utf8(rel);
        m.name = utf8(p.stem());
        m.folder = utf8(rel.parent_path());
        const auto size = it->file_size(entry);
        m.bytes = entry ? 0 : size;
        readInfo(p, m);
        models.push_back(std::move(m));
    }
    std::sort(models.begin(), models.end(), [](const ModelFile& a, const ModelFile& b) {
        if (a.folder != b.folder) return lower(a.folder) < lower(b.folder);
        return lower(a.name) < lower(b.name);
    });
    return models;
}

std::vector<Project> findProjects(const std::string& repo) {
    std::vector<Project> projects;
    const fs::path root = fromUtf8(repo);
    std::error_code ec;
    for (fs::directory_iterator it(root / "games", ec), end; !ec && it != end; it.increment(ec)) {
        std::error_code entry;
        if (!fs::is_directory(it->path() / "assets", entry)) continue;
        // hollow_orchard -> Hollow Orchard
        std::string name = utf8(it->path().filename());
        bool start = true;
        for (char& c : name) {
            if (c == '_' || c == '-') c = ' ';
            if (start) c = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
            start = c == ' ';
        }
        projects.push_back({name, utf8(it->path() / "assets"), true});
    }
    std::sort(projects.begin(), projects.end(), [](const Project& a, const Project& b) { return a.name < b.name; });
    for (const auto& [name, dir] : {std::pair{"Sandbox demos", "sandbox"}, std::pair{"Editor example", "editor"}}) {
        std::error_code entry;
        if (fs::is_directory(root / dir / "assets", entry)) projects.push_back({name, utf8(root / dir / "assets"), false});
    }
    return projects;
}

} // namespace viewer

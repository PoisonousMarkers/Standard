#include "assets/Assets.h"
#include "core/Log.h"
#include <SDL3/SDL.h>

namespace sd::assets {

std::string baseDir() {
    const char* base = SDL_GetBasePath();
    return base ? std::string(base) : std::string("./");
}

namespace {
std::string& rootOverride() {
    static std::string dir;
    return dir;
}
} // namespace

void setRoot(const std::string& absoluteDir) {
    std::string dir = absoluteDir;
    if (!dir.empty() && dir.back() != '/' && dir.back() != '\\') dir += '/';
    rootOverride() = dir;
}

std::string root() { return rootOverride().empty() ? baseDir() + "assets/" : rootOverride(); }

std::string path(const std::string& relative) { return root() + relative; }

std::optional<std::vector<u8>> readFileBytes(const std::string& fullPath) {
    size_t size = 0;
    void* data = SDL_LoadFile(fullPath.c_str(), &size);
    if (!data) {
        SD_WARN("Could not read '{}': {}", fullPath, SDL_GetError());
        return std::nullopt;
    }
    std::vector<u8> bytes(static_cast<const u8*>(data), static_cast<const u8*>(data) + size);
    SDL_free(data);
    return bytes;
}

std::optional<std::vector<u8>> readBytes(const std::string& relative) { return readFileBytes(path(relative)); }

std::optional<std::string> readText(const std::string& relative) {
    auto bytes = readBytes(relative);
    if (!bytes) return std::nullopt;
    return std::string(bytes->begin(), bytes->end());
}

} // namespace sd::assets

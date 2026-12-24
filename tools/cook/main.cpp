// Makes the pictures of a game's models ready for the graphics card: sd_cook <assets folder>. What and why is in
// render/CookedImage.h. It reads the models just as the game does and compresses every picture the game would ask for,
// each once, on all processors. A second run has nothing to do and takes about a second.
#include "assets/Assets.h"
#include "core/Jobs.h"
#include "core/Log.h"
#include "render/CookedImage.h"
#include "render/Model.h"
#include "render/Texture.h"
#include <atomic>
#include <chrono>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <mutex>
#include <set>

using namespace sd;
namespace fs = std::filesystem;

namespace {

struct Kitchen {
    fs::path folder;
    std::mutex mutex;
    std::set<std::string> wanted;
    std::atomic<int> made{0}, failed{0}, plain{0};

    // Returns something that is no picture, but says that there is one: the models are not used.
    std::optional<CookedImage> cook(const u8* encoded, size_t size, bool srgb) {
        const std::string name = cooked::nameOf(encoded, size, srgb);
        {
            std::lock_guard lock(mutex);
            if (!wanted.insert(name).second) return CookedImage{};
        }
        const fs::path file = folder / name;
        std::error_code none;
        if (fs::exists(file, none)) return CookedImage{};
        const auto image = Image::decode(encoded, size);
        if (!image) {
            ++failed;
            return CookedImage{};
        }
        if (!cooked::possible(image->width, image->height)) {
            ++plain;
            return CookedImage{};
        }
        const std::vector<u8> bytes = cooked::toFile(cooked::make(*image, srgb));
        // Under another name first: a build that is stopped leaves no half pictures.
        const fs::path part = file.string() + ".part";
        std::ofstream out(part, std::ios::binary);
        out.write(reinterpret_cast<const char*>(bytes.data()), static_cast<std::streamsize>(bytes.size()));
        out.close();
        if (out) fs::rename(part, file, none);
        if (!out || none) ++failed;
        else ++made;
        return CookedImage{};
    }
};

} // namespace

int main(int argc, char** argv) {
    if (argc != 2 || !fs::is_directory(argv[1])) {
        std::fprintf(stderr, "sd_cook <assets folder>: compresses the pictures of the models in it, into <assets folder>_cooked\n");
        return 2;
    }
    const auto start = std::chrono::steady_clock::now();
    const fs::path assetsFolder = fs::absolute(argv[1]).lexically_normal();
    assets::setRoot(assetsFolder.generic_string() + "/");
    Kitchen kitchen;
    kitchen.folder = cooked::folder();
    std::error_code error;
    fs::create_directories(kitchen.folder, error);
    if (error) {
        std::fprintf(stderr, "sd_cook: can't make %s: %s\n", kitchen.folder.string().c_str(), error.message().c_str());
        return 1;
    }
    cooked::setMaker([&](const u8* encoded, size_t size, bool srgb) { return kitchen.cook(encoded, size, srgb); });

    JobSystem jobs(static_cast<int>(std::max(std::thread::hardware_concurrency(), 2u)) - 1);
    std::mutex sharedMutex;
    std::set<std::pair<std::string, bool>> shared; // pictures in files of their own, each once
    for (const auto& f : fs::recursive_directory_iterator(assetsFolder)) {
        const std::string end = f.path().extension().string();
        if (!f.is_regular_file() || (end != ".glb" && end != ".gltf")) continue;
        jobs.submit([&, file = f.path().string()] {
            const auto model = gltf::parseFile(file, gltf::Images::Shared);
            if (!model) {
                ++kitchen.failed;
                return;
            }
            const auto own = [&](int image, bool srgb) {
                if (image < 0 || static_cast<size_t>(image) >= model->imageFiles.size() || model->imageFiles[static_cast<size_t>(image)].empty()) return;
                const std::string& picture = model->imageFiles[static_cast<size_t>(image)];
                std::lock_guard lock(sharedMutex);
                if (!shared.insert({picture, srgb}).second) return;
                jobs.submit([&, picture, srgb] {
                    if (const auto bytes = assets::readFileBytes(picture)) kitchen.cook(bytes->data(), bytes->size(), srgb);
                    else ++kitchen.failed;
                });
            };
            for (const ModelData::Part& p : model->parts) {
                own(p.albedoImage, true), own(p.emissiveImage, true);
                own(p.normalImage, false), own(p.metallicRoughnessImage, false), own(p.occlusionImage, false);
            }
        });
    }
    jobs.waitIdle();

    int gone = 0;
    for (const auto& f : fs::directory_iterator(kitchen.folder))
        if (!kitchen.wanted.contains(f.path().filename().string())) gone += fs::remove(f.path(), error);
    const double seconds = std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count();
    std::printf("sd_cook: %d pictures compressed, %d there already, %d of odd sizes left as they are, %d old ones removed, %.1f s\n", kitchen.made.load(),
                static_cast<int>(kitchen.wanted.size()) - kitchen.made - kitchen.plain - kitchen.failed, kitchen.plain.load(), gone, seconds);
    if (kitchen.failed > 0) std::fprintf(stderr, "sd_cook: %d failed; the game decodes the originals\n", kitchen.failed.load());
    return 0; // never a reason to stop a build
}

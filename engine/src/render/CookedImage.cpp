#include "render/CookedImage.h"
#include "assets/Assets.h"
#include "core/Log.h"
#include "core/Profile.h"
#include "render/Color.h"
#include "render/Texture.h"
#include <SDL3/SDL_filesystem.h>
#include <algorithm>
#include <array>
#include <atomic>
#include <bc7enc.h>
#include <cstdio>
#include <cstring>
#include <mutex>

namespace sd {

namespace {
constexpr u32 kMagic = 0x58544453; // "SDTX"
constexpr u32 kVersion = 2;        // goes up when make() makes something else: part of the names, too
constexpr u32 kPartitions = 16;    // of 64: a third faster, and 0.1 dB is all that is lost

struct Header {
    u32 magic, version, width, height, levels, srgb;
};

// Between the numbers of a colour picture and light, by table.
struct Curve {
    std::array<float, 256> light{};
    std::array<u8, 65536> number{};
    Curve() {
        for (size_t i = 0; i < light.size(); ++i) light[i] = color::toLinear(static_cast<float>(i) / 255.0f);
        size_t n = 0; // the next number begins half way, as numbers go
        for (size_t i = 0; i < number.size(); ++i) {
            const float l = static_cast<float>(i) / 65535.0f;
            while (n < 255 && l >= color::toLinear((static_cast<float>(n) + 0.5f) / 255.0f)) ++n;
            number[i] = static_cast<u8>(n);
        }
    }
};

// Half the size, as the card would do it: four pixels into one, colours as light.
Image half(const Image& in, bool srgb) {
    static const Curve curve;
    const auto& light = curve.light;
    Image out;
    out.width = std::max(in.width / 2, 1u), out.height = std::max(in.height / 2, 1u);
    out.pixels.resize(static_cast<size_t>(out.width) * out.height * 4);
    for (u32 y = 0; y < out.height; ++y)
        for (u32 x = 0; x < out.width; ++x) {
            const u32 x0 = std::min(x * 2, in.width - 1), x1 = std::min(x * 2 + 1, in.width - 1), y0 = std::min(y * 2, in.height - 1), y1 = std::min(y * 2 + 1, in.height - 1);
            const u8* p[4] = {&in.pixels[(static_cast<size_t>(y0) * in.width + x0) * 4], &in.pixels[(static_cast<size_t>(y0) * in.width + x1) * 4],
                              &in.pixels[(static_cast<size_t>(y1) * in.width + x0) * 4], &in.pixels[(static_cast<size_t>(y1) * in.width + x1) * 4]};
            u8* q = &out.pixels[(static_cast<size_t>(y) * out.width + x) * 4];
            for (int c = 0; c < 4; ++c) {
                if (srgb && c < 3) q[c] = curve.number[static_cast<size_t>(65535.0f * std::min(0.25f * (light[p[0][c]] + light[p[1][c]] + light[p[2][c]] + light[p[3][c]]), 1.0f) + 0.5f)];
                else q[c] = static_cast<u8>((p[0][c] + p[1][c] + p[2][c] + p[3][c] + 2) / 4);
            }
        }
    return out;
}

std::atomic<bool> g_usable{false};
cooked::Maker g_maker; // set before any thread asks
} // namespace

u32 CookedImage::levelsFor(u32 width, u32 height) {
    u32 levels = 1;
    for (u32 m = std::max(width, height); m > 1; m >>= 1) ++levels;
    return levels;
}

size_t CookedImage::levelBytes(u32 width, u32 height, u32 level) {
    const size_t w = std::max(width >> level, 1u), h = std::max(height >> level, 1u);
    return (w + 3) / 4 * ((h + 3) / 4) * 16;
}

namespace cooked {

bool possible(u32 width, u32 height) { return width >= 4 && height >= 4 && width % 4 == 0 && height % 4 == 0; }

CookedImage make(const Image& image, bool srgb) {
    CookedImage out;
    if (!possible(image.width, image.height) || image.pixels.size() < static_cast<size_t>(image.width) * image.height * 4) return out;
    static std::once_flag once;
    std::call_once(once, bc7enc_compress_block_init);
    bc7enc_compress_block_params how;
    bc7enc_compress_block_params_init(&how);
    // Every channel counts the same, in colours too. Weighed for the eye, grey concrete got blocks with a breath of green
    // and pink, which dark halls bring out. Level 1 takes the time that saves, and halves what is left of it.
    bc7enc_compress_block_params_init_linear_weights(&how);
    how.m_uber_level = 1;
    how.m_max_partitions = kPartitions;

    out.width = image.width, out.height = image.height, out.srgb = srgb;
    out.levels = CookedImage::levelsFor(image.width, image.height);
    size_t total = 0;
    for (u32 l = 0; l < out.levels; ++l) total += CookedImage::levelBytes(out.width, out.height, l);
    out.blocks.resize(total);
    u8* to = out.blocks.data();
    Image smaller;
    const Image* now = &image;
    for (u32 l = 0; l < out.levels; ++l) {
        const u32 across = (now->width + 3) / 4, down = (now->height + 3) / 4;
        for (u32 by = 0; by < down; ++by)
            for (u32 bx = 0; bx < across; ++bx) {
                u8 block[64];
                for (u32 y = 0; y < 4; ++y)
                    for (u32 x = 0; x < 4; ++x)
                        std::memcpy(block + (y * 4 + x) * 4, &now->pixels[(static_cast<size_t>(std::min(by * 4 + y, now->height - 1)) * now->width + std::min(bx * 4 + x, now->width - 1)) * 4], 4);
                bc7enc_compress_block(to + (static_cast<size_t>(by) * across + bx) * 16, block, &how);
            }
        to += CookedImage::levelBytes(out.width, out.height, l);
        if (l + 1 < out.levels) smaller = half(*now, srgb), now = &smaller;
    }
    return out;
}

std::string nameOf(const u8* encoded, size_t size, bool srgb) {
    // Two of 64 bits, eight bytes at a time: this runs over everything a game loads.
    u64 a = 0x9E3779B97F4A7C15ull ^ size, b = 0xC2B2AE3D27D4EB4Full + size;
    const auto eat = [&](u64 v) {
        a = (a ^ v) * 0xFF51AFD7ED558CCDull;
        a ^= a >> 32;
        b = (b + v) * 0xC4CEB9FE1A85EC53ull;
        b ^= b >> 29;
    };
    size_t i = 0;
    for (; i + 8 <= size; i += 8) {
        u64 v;
        std::memcpy(&v, encoded + i, 8);
        eat(v);
    }
    if (i < size) {
        u64 v = 0;
        std::memcpy(&v, encoded + i, size - i);
        eat(v);
    }
    char name[64];
    std::snprintf(name, sizeof(name), "%016llx%016llx.%s%u.sdt", static_cast<unsigned long long>(a), static_cast<unsigned long long>(b), srgb ? "c" : "n", kVersion);
    return name;
}

std::vector<u8> toFile(const CookedImage& image) {
    const Header h{kMagic, kVersion, image.width, image.height, image.levels, image.srgb ? 1u : 0u};
    std::vector<u8> out(sizeof(h) + image.blocks.size());
    std::memcpy(out.data(), &h, sizeof(h));
    std::memcpy(out.data() + sizeof(h), image.blocks.data(), image.blocks.size());
    return out;
}

std::optional<CookedImage> fromFile(const std::vector<u8>& bytes) {
    Header h;
    if (bytes.size() < sizeof(h)) return std::nullopt;
    std::memcpy(&h, bytes.data(), sizeof(h));
    if (h.magic != kMagic || h.version != kVersion || !possible(h.width, h.height) || h.width > 16384 || h.height > 16384 || h.levels != CookedImage::levelsFor(h.width, h.height)) return std::nullopt;
    size_t total = 0;
    for (u32 l = 0; l < h.levels; ++l) total += CookedImage::levelBytes(h.width, h.height, l);
    if (bytes.size() != sizeof(h) + total) return std::nullopt;
    CookedImage out{h.width, h.height, h.levels, h.srgb != 0, {}};
    out.blocks.assign(bytes.begin() + sizeof(h), bytes.end());
    return out;
}

std::string folder() {
    std::string root = assets::root();
    while (!root.empty() && (root.back() == '/' || root.back() == '\\')) root.pop_back();
    return root + "_cooked/";
}

std::optional<CookedImage> find(const u8* encoded, size_t size, bool srgb) {
    if (size == 0) return std::nullopt;
    if (g_maker) return g_maker(encoded, size, srgb);
    if (!usable()) return std::nullopt;
    SD_PROFILE_SCOPE("Cooked picture");
    const std::string file = folder() + nameOf(encoded, size, srgb);
    if (!SDL_GetPathInfo(file.c_str(), nullptr)) return std::nullopt;
    const auto bytes = assets::readFileBytes(file);
    auto image = bytes ? fromFile(*bytes) : std::nullopt;
    if (!image) SD_WARN("The cooked picture '{}' is damaged; the original is used", file);
    return image;
}

void setMaker(Maker maker) { g_maker = std::move(maker); }
void setUsable(bool usable) { g_usable = usable; }
bool usable() { return g_usable; }

} // namespace cooked

} // namespace sd

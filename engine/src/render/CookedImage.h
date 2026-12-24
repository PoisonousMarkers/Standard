#pragma once
// Pictures made ready for the graphics card ahead of time: BC7 blocks with all the mips. A quarter of the memory of
// plain RGBA8, there and here, and nothing to decode when a game loads: the file is read and copied to the card.
//
// tools/cook makes them out of the pictures of a game's models (sd_cook_textures() in cmake/Assets.cmake runs it with
// the build). They lie beside the assets folder, "<assets folder>_cooked", each under a name made from the bytes of
// the original, so an edited picture just stops being found and is decoded as if nothing had been cooked. So does
// everything when the folder is not there or the card knows no BC7.
#include "core/Types.h"
#include <functional>
#include <optional>
#include <string>
#include <vector>

namespace sd {

struct Image;

struct CookedImage {
    u32 width = 0, height = 0, levels = 0;
    bool srgb = true;       // what it was made for: a colour picture's mips are averaged as light, not as numbers
    std::vector<u8> blocks; // every level, the largest first, 16 bytes for 4 x 4 pixels

    static u32 levelsFor(u32 width, u32 height);
    static size_t levelBytes(u32 width, u32 height, u32 level);
};

namespace cooked {
// Whether a picture can be cooked at all: both sides whole blocks.
bool possible(u32 width, u32 height);
// Compresses it. Slow, seconds for a large one: for tools. Any thread.
CookedImage make(const Image& image, bool srgb);

// The name of the cooked file for the bytes of a PNG or JPG.
std::string nameOf(const u8* encoded, size_t size, bool srgb);
std::vector<u8> toFile(const CookedImage& image);
std::optional<CookedImage> fromFile(const std::vector<u8>& bytes); // nullopt unless it is whole
std::string folder(); // beside the assets, with a trailing separator

// Looks for the cooked file of a picture; any thread. nullopt when there is none or it is switched off.
std::optional<CookedImage> find(const u8* encoded, size_t size, bool srgb);
// For tools/cook: when there is one, find() only calls it, from any thread, and returns what it returns.
using Maker = std::function<std::optional<CookedImage>(const u8* encoded, size_t size, bool srgb)>;
void setMaker(Maker maker);
// The Renderer says at the start whether the card can read them. Off until then: tests and tools see plain pictures.
void setUsable(bool usable);
bool usable();
} // namespace cooked

} // namespace sd

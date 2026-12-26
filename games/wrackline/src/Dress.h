#pragma once
// What the player's figure is drawn with instead of what the suit's own files have (Looks.h chooses it).
#include <Standard.h>
#include <array>
#include <optional>
#include <string>

namespace wl {
using namespace sd;

inline constexpr size_t kLookParts = 3, kLookColours = 3;

enum class Trim { None, Caisson, Tern, Sounder, Shale, Bobbin };

struct Dress {
    std::array<Trim, kLookParts> trim{};
    std::array<std::string, kLookParts> parts;               // helmet, arms, legs: files of models/looks; empty: the suit's own
    std::array<std::optional<vec3>, kLookColours> colours{}; // plates, cloth, marks: linear; none: as the files are painted
    bool dyed() const { return colours[0] || colours[1] || colours[2]; }
    bool operator==(const Dress&) const = default;
};

} // namespace wl

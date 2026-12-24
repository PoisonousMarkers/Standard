#pragma once
// The volume that clouds are cut out of (shaders/clouds.hlsli): a small texture that repeats without a seam.
#include "core/Types.h"
#include <vector>

namespace sd {

// RGBA8, `size` texels a side, followed by its smaller mips down to 1. r: big round lumps, g: billows,
// b: fine billows, a: unused. Every channel has its middle near a half.
std::vector<u8> cloudNoise(u32 size);

} // namespace sd

#pragma once
// What the engine has asked the graphics card for: textures, vertex / index / storage buffers and render targets, in
// bytes. The driver rounds up and SDL keeps some transfer buffers, so the card holds somewhat more.
#include "core/Types.h"
#include <atomic>

namespace sd {

struct GpuMemory {
    std::atomic<u64> textures{0};
    std::atomic<u64> buffers{0};
    std::atomic<u64> targets{0};

    static GpuMemory& get() {
        static GpuMemory all;
        return all;
    }
};

} // namespace sd

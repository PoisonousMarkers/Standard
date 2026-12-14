#pragma once
// One line segment for Renderer::drawLines (debug drawing: physics shapes, paths,
// AI queries...). Kept apart from Renderer.h so systems can build line lists
// without pulling in the renderer.
#include "math/Math.h"

namespace sd {

struct DebugLine {
    vec3 a{0.0f};
    vec3 b{0.0f};
    vec4 color{1.0f}; // sRGB, alpha blends
};

} // namespace sd

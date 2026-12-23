#include "Graphics.h"

namespace wl {

void applyGraphics(const GraphicsSettings&, Renderer& renderer) { renderer.settings().motionBlur = false; }

} // namespace wl

#pragma once
// The page of the graphics settings, for any panel: the main menu's, the yard's pause page and a raid's. Every
// change shows at once. Mouse, arrow keys with Enter, and a gamepad.
#include "Graphics.h"
#include <functional>

namespace wl {

void syncFullscreenRows(UiNode& root, bool enabled);

struct GraphicsActions {
    std::function<GraphicsSettings()> now;
    std::function<void(const GraphicsSettings&)> set; // use it and keep it
    std::function<GraphicsSupport()> support;         // asked when the page opens; the rows for what is not there are left out
};

// Fills `parent` (whatever was in it goes) with what is set now. Gives back the row to begin with.
UiNode& graphicsPage(UiNode& parent, const GraphicsActions& actions);

} // namespace wl

#pragma once
// What the player chooses on the settings page (OrchardMenu.cpp): levels, the mouse, the
// screen. Kept in settings.json beside the save, so a new game keeps them.
#include <string>

namespace ho {

struct PlayerSettings {
    // Levels, 0..1 as heard (squared for the mixer).
    float everything = 1.0f;
    float music = 1.0f;
    float nature = 1.0f;  // wind, birds and bees
    float effects = 1.0f; // tools, steps, pages and buttons
    float mouseSpeed = 1.0f; // times the game's own
    bool flipMouse = false;  // up looks down
    float viewAngle = 75.0f; // degrees, top to bottom
    bool fullScreen = false;
    bool vsync = true;
    int quality = 2;       // sd::Quality: low, medium, high, ultra
    int interfaceSize = 1; // small, normal, large, largest

    /// How much bigger the interface is drawn.
    float interfaceScale() const;

    std::string toJson() const;
    /// Anything missing or unreadable keeps its default; numbers are brought into range.
    static PlayerSettings fromJson(const std::string& text);

    bool operator==(const PlayerSettings&) const = default;
};

} // namespace ho

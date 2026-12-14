#pragma once
// Editor preferences: per-user settings that are not part of a scene (theme, UI
// scale, recent scenes...). Saved as JSON next to editor_layout.ini.
#include <string>
#include <vector>

namespace sd::editor {

enum class ThemeKind { Dark = 0, Light = 1 };

struct EditorPrefs {
    // Interface
    float uiScale = 1.0f;                            // on top of the display's DPI scale
    ThemeKind theme = ThemeKind::Dark;
    float accent[3] = {0.26f, 0.53f, 0.96f};         // selection / active colour
    bool playModeTint = true;                        // tint the editor chrome while playing
    float playTint[3] = {0.85f, 0.45f, 0.18f};

    // Editor
    float autosaveMinutes = 5.0f;                    // 0 = off; writes <scene>.autosave.json
    float flySpeed = 8.0f;                           // viewport camera default, m/s

    // Asset browser
    float assetTileSize = 84.0f;                     // thumbnail size in the grid (before UI scale)
    bool assetListView = false;                      // details list instead of the grid

    // Recent scenes, most recent first (absolute paths).
    std::vector<std::string> recentScenes;

    // Bumped when the dock layout's window ids change: an older layout is reset.
    int layoutVersion = 0;

    static constexpr size_t kMaxRecent = 10;
    static constexpr int kCurrentLayoutVersion = 2;

    void addRecent(const std::string& path);
    bool save(const std::string& path) const;
    bool load(const std::string& path); // false if missing or unreadable (values stay as they were)
    bool operator==(const EditorPrefs&) const = default;
};

} // namespace sd::editor

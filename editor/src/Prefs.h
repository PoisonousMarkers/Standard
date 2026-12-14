#pragma once
// Editor preferences: per-user settings that are not part of a scene (theme, UI
// scale, recent scenes...). Saved as JSON next to editor_layout.ini.
#include <array>
#include <map>
#include <string>
#include <vector>

namespace sd::editor {

enum class ThemeKind { Dark = 0, Light = 1 };

// A saved viewport camera (Ctrl+1..9 in the viewport stores one, 1..9 recalls it).
struct CameraBookmark {
    bool set = false;
    float position[3] = {0.0f, 0.0f, 0.0f};
    float yaw = 0.0f, pitch = 0.0f; // radians
    bool orthographic = false;
    float orthoSize = 10.0f;
    int viewAxis = 0;               // ViewAxis
    bool operator==(const CameraBookmark&) const = default;
};
using CameraBookmarks = std::array<CameraBookmark, 9>;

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

    // Console
    bool consoleClearOnPlay = false;                 // clear the console when Play starts
    bool consoleCollapse = false;                    // one row per distinct message

    // Scripts: command that opens a file in a text editor; {file} and {line} are
    // replaced ("code -g {file}:{line}", "subl {file}:{line}"). "" = the system's default app.
    std::string externalEditor;

    // Viewport
    bool physicsDebug = false;                       // physics shapes and joints as wireframes (editor view only)

    // Audio Mixer: fader moves are also written to the project's bus volumes (project.json).
    bool mixerSaveToProject = false;

    // Recent scenes, most recent first (absolute paths).
    std::vector<std::string> recentScenes;

    // Scene tabs open when the editor last ran (absolute paths, in tab order; unsaved
    // scenes are left out) and which one was active. Reopened at start.
    std::vector<std::string> openScenes;
    int activeScene = 0;

    // Viewport camera bookmarks per scene (absolute scene path; "" = unsaved scene).
    std::map<std::string, CameraBookmarks> bookmarks;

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

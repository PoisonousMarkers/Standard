#pragma once
// Editor commands: named actions with a label, icon and shortcut. The menu bar,
// keyboard shortcuts and the command palette (Ctrl+Shift+P) all run them by id,
// so a game or tool can add its own:
//
//   ed.commands().add({.id = "mygame.bake", .label = "Bake Lighting", .category = "Tools",
//                      .icon = ICON_FA_LIGHTBULB, .run = [](Editor& ed) { ... }});
//   ed.runCommand("mygame.bake");
#include <imgui.h> // ImGuiKeyChord
#include <functional>
#include <string>
#include <vector>

namespace sd::editor {

class Editor;

struct Command {
    std::string id{};           // "file.save"
    std::string label{};        // "Save Scene"
    std::string category{};     // "File", shown in the palette
    const char* icon = "";    // ICON_FA_* (UTF-8), or ""
    std::string shortcut{};     // shown in menus / palette, e.g. "Ctrl+S"
    ImGuiKeyChord chord = 0;  // dispatched by the editor's shortcut handler (0 = none)
    ImGuiKeyChord chord2 = 0; // an alternative chord
    bool repeat = false;      // fire again while the key is held
    bool whileGameHasKeys = false; // also fires while a playing game has the keyboard
    bool inPalette = true;
    std::function<void(Editor&)> run{};
    std::function<bool(Editor&)> enabled{}; // empty = always
    std::function<bool(Editor&)> checked{}; // empty = not a toggle
};

class CommandRegistry {
public:
    // Adds a command; a command with the same id is replaced.
    void add(Command command);
    const Command* find(const std::string& id) const;
    const std::vector<Command>& all() const { return m_commands; }
    bool isEnabled(Editor& ed, const Command& c) const { return !c.enabled || c.enabled(ed); }
    // Runs the command if it exists and is enabled.
    bool run(Editor& ed, const std::string& id) const;

private:
    std::vector<Command> m_commands;
};

// Subsequence match with bonuses for word starts and runs ("svs" matches
// "Save Scene As"). Returns -1 for no match; higher is better. `positions` gets
// the matched byte offsets of `text` when given.
int fuzzyScore(const std::string& pattern, const std::string& text, std::vector<int>* positions = nullptr);

} // namespace sd::editor

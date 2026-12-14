#pragma once
// Named input actions: "jump" -> Space, gamepad A; "fire" -> left mouse, Right Ctrl.
// Game code asks about actions instead of keys, so the bindings can live in the
// project file (project.json, see app/ProjectSettings.h) and be changed without code:
//
//   InputMap& map = app().inputMap();          // loaded from the project's project.json
//   if (map.pressed("jump", app().input())) ...
//   if (map.down("fire", app().input())) ...
//
//   map.bind("jump", InputBinding::key(SDL_SCANCODE_SPACE));
//   map.bind("jump", InputBinding::gamepad(SDL_GAMEPAD_BUTTON_SOUTH));
//
// Bindings are saved as short strings: "key:Space", "mouse:Left", "pad:a" (SDL's names
// for scancodes and gamepad buttons).
#include "core/Types.h"
#include "input/Input.h"
#include <nlohmann/json_fwd.hpp>
#include <string>
#include <vector>

namespace sd {

struct InputBinding {
    enum class Kind : u8 { Key, Mouse, Gamepad };
    Kind kind = Kind::Key;
    int code = 0; // SDL_Scancode, MouseButton or SDL_GamepadButton

    static InputBinding key(Key k) { return {Kind::Key, static_cast<int>(k)}; }
    static InputBinding mouse(MouseButton b) { return {Kind::Mouse, static_cast<int>(b)}; }
    static InputBinding gamepad(int button) { return {Kind::Gamepad, button}; }

    // "key:Space", "mouse:Left", "pad:a". Parse returns false (out untouched) on an unknown name.
    std::string toString() const;
    static bool parse(const std::string& text, InputBinding& out);
    // For menus: "Space", "Left Mouse", "Gamepad a".
    std::string displayName() const;

    bool down(const Input& in) const;
    bool pressed(const Input& in) const;
    bool released(const Input& in) const;
    bool operator==(const InputBinding&) const = default;
};

struct InputAction {
    std::string name;
    std::vector<InputBinding> bindings;
    bool operator==(const InputAction&) const = default;
};

class InputMap {
public:
    // Adds the action if needed and the binding to it (once).
    void bind(const std::string& action, InputBinding binding);
    void unbind(const std::string& action, InputBinding binding);
    // Adds an empty action (no-op if it exists). Returns it.
    InputAction& add(const std::string& action);
    bool remove(const std::string& action);
    void clear() { m_actions.clear(); }
    const InputAction* find(const std::string& action) const;
    InputAction* find(const std::string& action);
    const std::vector<InputAction>& actions() const { return m_actions; }
    std::vector<InputAction>& actions() { return m_actions; }

    // Any binding held / went down this frame / went up this frame. Unknown actions are false.
    bool down(const std::string& action, const Input& in) const;
    bool pressed(const std::string& action, const Input& in) const;
    bool released(const std::string& action, const Input& in) const;
    // Spelled like other engines, for readability in game code.
    bool isActionDown(const std::string& action, const Input& in) const { return down(action, in); }
    bool isActionPressed(const std::string& action, const Input& in) const { return pressed(action, in); }

    // {"jump": ["key:Space", "pad:a"], ...} in the order the actions were added.
    // fromJson replaces the map; unknown binding names are skipped and reported in `errors`.
    void toJson(nlohmann::ordered_json& out) const;
    void fromJson(const nlohmann::ordered_json& in, std::vector<std::string>* errors = nullptr);
    bool operator==(const InputMap&) const = default;

private:
    std::vector<InputAction> m_actions;
};

} // namespace sd

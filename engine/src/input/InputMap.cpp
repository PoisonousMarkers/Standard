#include "input/InputMap.h"
#include <SDL3/SDL_gamepad.h>
#include <SDL3/SDL_keyboard.h>
#include <algorithm>
#include <string>
#include <utility>
#include <nlohmann/json.hpp>

namespace sd {

namespace {
constexpr const char* kMouseNames[] = {"Left", "Middle", "Right", "X1", "X2"};

bool startsWith(const std::string& s, const char* prefix, std::string& rest) {
    const size_t n = std::char_traits<char>::length(prefix);
    if (s.compare(0, n, prefix) != 0) return false;
    rest = s.substr(n);
    return true;
}
} // namespace

std::string InputBinding::toString() const {
    switch (kind) {
    case Kind::Key: {
        const char* name = SDL_GetScancodeName(static_cast<SDL_Scancode>(code));
        return std::string("key:") + (name && *name ? name : std::to_string(code));
    }
    case Kind::Mouse: return std::string("mouse:") + (code >= 0 && code < 5 ? kMouseNames[code] : std::to_string(code));
    case Kind::Gamepad: {
        const char* name = SDL_GetGamepadStringForButton(static_cast<SDL_GamepadButton>(code));
        return std::string("pad:") + (name ? name : std::to_string(code));
    }
    }
    return {};
}

bool InputBinding::parse(const std::string& text, InputBinding& out) {
    std::string rest;
    if (startsWith(text, "key:", rest)) {
        SDL_Scancode sc = SDL_GetScancodeFromName(rest.c_str());
        if (sc == SDL_SCANCODE_UNKNOWN) return false;
        out = key(sc);
        return true;
    }
    if (startsWith(text, "mouse:", rest)) {
        for (int i = 0; i < 5; ++i)
            if (rest == kMouseNames[i]) {
                out = mouse(static_cast<MouseButton>(i));
                return true;
            }
        return false;
    }
    if (startsWith(text, "pad:", rest)) {
        SDL_GamepadButton b = SDL_GetGamepadButtonFromString(rest.c_str());
        if (b == SDL_GAMEPAD_BUTTON_INVALID) return false;
        out = gamepad(static_cast<int>(b));
        return true;
    }
    return false;
}

std::string InputBinding::displayName() const {
    const std::string s = toString();
    const size_t colon = s.find(':');
    const std::string name = colon == std::string::npos ? s : s.substr(colon + 1);
    switch (kind) {
    case Kind::Key: return name;
    case Kind::Mouse: return name + " Mouse";
    case Kind::Gamepad: {
        static const std::pair<const char*, const char*> kPretty[] = {
            {"a", "A"}, {"b", "B"}, {"x", "X"}, {"y", "Y"}, {"back", "Back"}, {"guide", "Guide"}, {"start", "Start"},
            {"leftstick", "Left Stick"}, {"rightstick", "Right Stick"}, {"leftshoulder", "LB"}, {"rightshoulder", "RB"},
            {"dpup", "D-pad Up"}, {"dpdown", "D-pad Down"}, {"dpleft", "D-pad Left"}, {"dpright", "D-pad Right"}};
        for (const auto& [raw, pretty] : kPretty)
            if (name == raw) return std::string("Gamepad ") + pretty;
        return "Gamepad " + name;
    }
    }
    return name;
}

bool InputBinding::down(const Input& in) const {
    switch (kind) {
    case Kind::Key: return in.held(static_cast<Key>(code));
    case Kind::Mouse: return code >= 0 && code < 5 && in.held(static_cast<MouseButton>(code));
    case Kind::Gamepad: return in.gamepadHeld(code);
    }
    return false;
}

bool InputBinding::pressed(const Input& in) const {
    switch (kind) {
    case Kind::Key: return in.pressed(static_cast<Key>(code));
    case Kind::Mouse: return code >= 0 && code < 5 && in.pressed(static_cast<MouseButton>(code));
    case Kind::Gamepad: return in.gamepadPressed(code);
    }
    return false;
}

bool InputBinding::released(const Input& in) const {
    switch (kind) {
    case Kind::Key: return in.released(static_cast<Key>(code));
    case Kind::Mouse: return code >= 0 && code < 5 && in.released(static_cast<MouseButton>(code));
    case Kind::Gamepad: return in.gamepadReleased(code);
    }
    return false;
}

InputAction& InputMap::add(const std::string& action) {
    if (InputAction* a = find(action)) return *a;
    m_actions.push_back({action, {}});
    return m_actions.back();
}

void InputMap::bind(const std::string& action, InputBinding binding) {
    InputAction& a = add(action);
    if (std::find(a.bindings.begin(), a.bindings.end(), binding) == a.bindings.end()) a.bindings.push_back(binding);
}

void InputMap::unbind(const std::string& action, InputBinding binding) {
    if (InputAction* a = find(action)) a->bindings.erase(std::remove(a->bindings.begin(), a->bindings.end(), binding), a->bindings.end());
}

bool InputMap::remove(const std::string& action) {
    auto it = std::find_if(m_actions.begin(), m_actions.end(), [&](const InputAction& a) { return a.name == action; });
    if (it == m_actions.end()) return false;
    m_actions.erase(it);
    return true;
}

const InputAction* InputMap::find(const std::string& action) const {
    for (const InputAction& a : m_actions)
        if (a.name == action) return &a;
    return nullptr;
}

InputAction* InputMap::find(const std::string& action) {
    for (InputAction& a : m_actions)
        if (a.name == action) return &a;
    return nullptr;
}

bool InputMap::down(const std::string& action, const Input& in) const {
    const InputAction* a = find(action);
    return a && std::any_of(a->bindings.begin(), a->bindings.end(), [&](const InputBinding& b) { return b.down(in); });
}

bool InputMap::pressed(const std::string& action, const Input& in) const {
    // Pressed when the first binding goes down: a second key going down while another is held isn't a new press.
    const InputAction* a = find(action);
    if (!a) return false;
    bool any = false, heldBefore = false;
    for (const InputBinding& b : a->bindings) {
        if (b.pressed(in)) any = true;
        else if (b.down(in) || b.released(in)) heldBefore = true; // it was down last frame
    }
    return any && !heldBefore;
}

bool InputMap::released(const std::string& action, const Input& in) const {
    const InputAction* a = find(action);
    if (!a) return false;
    bool any = false;
    for (const InputBinding& b : a->bindings) {
        if (b.down(in)) return false; // still held through another binding
        if (b.released(in)) any = true;
    }
    return any;
}

void InputMap::toJson(nlohmann::ordered_json& out) const {
    out = nlohmann::ordered_json::object();
    for (const InputAction& a : m_actions) {
        nlohmann::ordered_json list = nlohmann::ordered_json::array();
        for (const InputBinding& b : a.bindings) list.push_back(b.toString());
        out[a.name] = std::move(list);
    }
}

void InputMap::fromJson(const nlohmann::ordered_json& in, std::vector<std::string>* errors) {
    m_actions.clear();
    if (!in.is_object()) {
        if (errors && !in.is_null()) errors->push_back("input: expected an object of actions");
        return;
    }
    for (auto it = in.begin(); it != in.end(); ++it) {
        InputAction& a = add(it.key());
        if (!it.value().is_array()) continue;
        for (const auto& item : it.value()) {
            InputBinding b;
            if (item.is_string() && InputBinding::parse(item.get<std::string>(), b)) {
                if (std::find(a.bindings.begin(), a.bindings.end(), b) == a.bindings.end()) a.bindings.push_back(b);
            } else if (errors) {
                errors->push_back("input: action '" + it.key() + "': unknown binding " + item.dump());
            }
        }
    }
}

} // namespace sd

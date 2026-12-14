// Scripted mouse and keyboard input for automated UI tests and captures
// (EditorOptions::inputScript, the editor app's --ui-input option).
//
//   "10:move:600,300; 12:down; 14:move:900,520; 30:up; 31:keydown:ctrl; 32:click:120,250; 33:keyup:ctrl"
//
// Each step is frame:command[:arguments], run at the start of that frame:
//   move:x,y         move the mouse (window pixels)
//   down / up        press / release a mouse button (optional argument: left, right, middle)
//   click:x,y        move, press and release the left button
//   keydown:name / keyup:name / key:name    ctrl, shift, alt, or an SDL key name ("F2", "Delete", "G")
//   text:abc         type text into the focused field
// The steps become ordinary SDL events, so they take the same path as real input.
#include "Editor.h"
#include <SDL3/SDL.h>
#include <cstdlib>
#include <deque>

namespace sd::editor {

namespace {

vec2 g_mouse{0.0f};

void pushMotion(SDL_Window* window, vec2 to) {
    SDL_Event ev{};
    ev.type = SDL_EVENT_MOUSE_MOTION;
    ev.motion.windowID = SDL_GetWindowID(window);
    ev.motion.x = to.x;
    ev.motion.y = to.y;
    ev.motion.xrel = to.x - g_mouse.x;
    ev.motion.yrel = to.y - g_mouse.y;
    g_mouse = to;
    SDL_WarpMouseInWindow(window, to.x, to.y); // keep the real pointer in step
    SDL_PushEvent(&ev);
}

void pushButton(SDL_Window* window, Uint8 button, bool down) {
    SDL_Event ev{};
    ev.type = down ? SDL_EVENT_MOUSE_BUTTON_DOWN : SDL_EVENT_MOUSE_BUTTON_UP;
    ev.button.windowID = SDL_GetWindowID(window);
    ev.button.button = button;
    ev.button.down = down;
    ev.button.clicks = 1;
    ev.button.x = g_mouse.x;
    ev.button.y = g_mouse.y;
    SDL_PushEvent(&ev);
}

void pushKey(SDL_Window* window, const std::string& name, bool down) {
    static SDL_Keymod mods = SDL_KMOD_NONE;
    SDL_Scancode code = SDL_SCANCODE_UNKNOWN;
    SDL_Keymod mod = SDL_KMOD_NONE;
    if (name == "ctrl") code = SDL_SCANCODE_LCTRL, mod = SDL_KMOD_LCTRL;
    else if (name == "shift") code = SDL_SCANCODE_LSHIFT, mod = SDL_KMOD_LSHIFT;
    else if (name == "alt") code = SDL_SCANCODE_LALT, mod = SDL_KMOD_LALT;
    else code = SDL_GetScancodeFromName(name.c_str());
    if (code == SDL_SCANCODE_UNKNOWN) {
        SD_WARN("ui-input: unknown key '{}'", name);
        return;
    }
    mods = static_cast<SDL_Keymod>(down ? (mods | mod) : (mods & ~mod));
    SDL_Event ev{};
    ev.type = down ? SDL_EVENT_KEY_DOWN : SDL_EVENT_KEY_UP;
    ev.key.windowID = SDL_GetWindowID(window);
    ev.key.scancode = code;
    ev.key.key = SDL_GetKeyFromScancode(code, SDL_KMOD_NONE, false);
    ev.key.mod = mods;
    ev.key.down = down;
    SDL_PushEvent(&ev);
}

Uint8 buttonNamed(const std::string& name) {
    return name == "right" ? SDL_BUTTON_RIGHT : name == "middle" ? SDL_BUTTON_MIDDLE : SDL_BUTTON_LEFT;
}

vec2 parsePoint(const std::string& text) {
    size_t comma = text.find(',');
    if (comma == std::string::npos) return g_mouse;
    return {static_cast<float>(std::atof(text.substr(0, comma).c_str())), static_cast<float>(std::atof(text.substr(comma + 1).c_str()))};
}

} // namespace

void runInputScript(const std::string& script, u64 frame, SDL_Window* window) {
    size_t start = 0;
    while (start < script.size()) {
        size_t end = script.find(';', start);
        if (end == std::string::npos) end = script.size();
        std::string step = script.substr(start, end - start);
        start = end + 1;
        while (!step.empty() && step.front() == ' ') step.erase(0, 1);
        size_t c1 = step.find(':');
        if (c1 == std::string::npos) continue;
        if (static_cast<u64>(std::atoll(step.substr(0, c1).c_str())) != frame) continue;
        size_t c2 = step.find(':', c1 + 1);
        std::string cmd = step.substr(c1 + 1, c2 == std::string::npos ? std::string::npos : c2 - c1 - 1);
        std::string arg = c2 == std::string::npos ? std::string() : step.substr(c2 + 1);
        while (!arg.empty() && arg.back() == ' ') arg.pop_back();
        while (!cmd.empty() && cmd.back() == ' ') cmd.pop_back();
        if (cmd == "move") pushMotion(window, parsePoint(arg));
        else if (cmd == "down") pushButton(window, buttonNamed(arg), true);
        else if (cmd == "up") pushButton(window, buttonNamed(arg), false);
        else if (cmd == "click") {
            pushMotion(window, parsePoint(arg));
            pushButton(window, SDL_BUTTON_LEFT, true);
            pushButton(window, SDL_BUTTON_LEFT, false);
        } else if (cmd == "keydown") pushKey(window, arg, true);
        else if (cmd == "keyup") pushKey(window, arg, false);
        else if (cmd == "key") {
            pushKey(window, arg, true);
            pushKey(window, arg, false);
        } else if (cmd == "text") {
            static std::deque<std::string> typed; // SDL keeps the pointer until the event is handled
            typed.push_back(arg);
            SDL_Event ev{};
            ev.type = SDL_EVENT_TEXT_INPUT;
            ev.text.windowID = SDL_GetWindowID(window);
            ev.text.text = typed.back().c_str();
            SDL_PushEvent(&ev);
        } else SD_WARN("ui-input: unknown command '{}'", cmd);
    }
}

} // namespace sd::editor

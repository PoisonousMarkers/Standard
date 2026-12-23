#pragma once
// The small sounds of every page: moving, pressing, going back, what can't be done, and things being put
// somewhere. A scene asks for them once with useUiSounds. After that every button clicks by itself, and the
// focus, the mouse and the back key are watched. Without it, or without the recordings, all of this is silent.
#include "Items.h"
#include "SoundBank.h"

namespace sd {
class Input;
class Scene;
class UiContext;
}

namespace wl {

// `volume` is the game's own setting: it is read again every frame, so it has to stay where it is as long as the
// scene does. Asking twice for the same scene is fine, and so is asking after some of its buttons were made.
void useUiSounds(Scene& scene, const float& volume);
void useUiSounds(UiContext& ui, const Input& input, const float& volume, const std::string& folder);

// By the name in sounds.json: "ui_move", "ui_click", "ui_back", "ui_deny", "coins". The same one again within a
// moment is left out, so it does no harm when a button has clicked already.
void uiCue(const std::string& name);
SoundRef uiSound(const std::string& name); // for the style of a button that wants another click

// Something went from one place to another: metal or soft by its kind, or a part that went onto a gun.
// An empty `item` is a handful of different things.
void uiMoved(const LootData& data, const std::string& item, bool fitted = false);
const char* moveSound(ItemKind kind);

SoundBank* uiBank(); // the catalogue these come from, or null

} // namespace wl

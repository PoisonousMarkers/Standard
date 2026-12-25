#include "UiSounds.h"
#include <Standard.h>
#include <algorithm>

namespace wl {

namespace {

constexpr float kStick = 0.5f; // as the UI sees it: from here on the left stick is an arrow key

struct Cues {
    SoundBank bank;
    UiContext* ui = nullptr;
    const float* volume = nullptr;
    bool played = false; // since the watcher looked last

    float level(const std::string& name) const {
        const SoundSpec* s = bank.find(name);
        return s && volume ? s->volume * std::max(*volume, 0.0f) : 0.0f;
    }
};
// The scene's own node keeps them, so they go when it goes. This is the scene that asked last.
std::weak_ptr<Cues> g_cues;

float restFor(const std::string& name) { // s until the same sound may come again
    if (name == "ui_deny") return 0.30f; // a key that is held against a limit
    if (name == "ui_move") return 0.05f;
    return 0.03f; // as the click of a button in the engine
}

// Finds out what the player did by looking at the UI right after it had its turn.
struct Watcher : UiNode {
    std::shared_ptr<Cues> cues = std::make_shared<Cues>();
    const Input* input = nullptr;
    u32 focus = 0, hover = 0; // handles
    bool backWas = false;
    float volume = -1.0f;

    const char* typeName() const override { return "ui_sounds"; }
    void draw(UiContext&, UiDrawList&, const UiPaint&) override {}

    bool steering() const {
        const vec2 s = input->leftStick();
        if (std::max(std::abs(s.x), std::abs(s.y)) > kStick) return true;
        for (const Key k : {SDL_SCANCODE_LEFT, SDL_SCANCODE_RIGHT, SDL_SCANCODE_UP, SDL_SCANCODE_DOWN, SDL_SCANCODE_TAB})
            if (input->held(k)) return true;
        for (const GamepadButton b : {SDL_GAMEPAD_BUTTON_DPAD_LEFT, SDL_GAMEPAD_BUTTON_DPAD_RIGHT, SDL_GAMEPAD_BUTTON_DPAD_UP, SDL_GAMEPAD_BUTTON_DPAD_DOWN})
            if (input->held(b)) return true;
        return false;
    }
    void level(UiNode& n, float v) {
        if (n.style.clickSound) n.style.soundVolume = v;
        for (const auto& c : n.children()) level(*c, v);
    }
    void update(UiContext& ctx, float) override {
        if (*cues->volume != volume) {
            volume = *cues->volume;
            UiTheme t = ctx.theme();
            const float v = cues->level("ui_click");
            for (UiStyle* s : {&t.button, &t.slider, &t.toggle, &t.dropdown}) s->soundVolume = v;
            ctx.setTheme(t, false);
            level(ctx.root(), v);
        }
        const UiNode *f = ctx.focused(), *h = ctx.hovered();
        const u32 focusNow = f ? f->handle() : 0, hoverNow = h ? h->handle() : 0;
        // Pages put the focus somewhere when they open or change, and lists slide under a mouse that rests:
        // only what the player moved is heard.
        const bool stepped = f && focusNow != focus && ctx.focusVisible() && steering();
        const bool entered = h && hoverNow != hover && input->mouseDelta() != vec2(0.0f) && (h->focusable() || dynamic_cast<const UiButton*>(h));
        focus = focusNow;
        hover = hoverNow;
        // The UI takes the press when a page had a use for it. Otherwise it belongs to the game.
        const bool esc = input->held(SDL_SCANCODE_ESCAPE), b = input->held(SDL_GAMEPAD_BUTTON_EAST), now = esc || b;
        const bool back = now && !backWas && !input->pressed(SDL_SCANCODE_ESCAPE) && !input->pressed(SDL_GAMEPAD_BUTTON_EAST);
        backWas = now;
        if (std::exchange(cues->played, false)) return; // it had a sound of its own
        if (back) uiCue("ui_back");
        else if (stepped || entered) uiCue("ui_move");
        cues->played = false;
    }
};

void clicks(UiNode& n, const SoundRef& sound) { // buttons that were there before
    if (dynamic_cast<UiButton*>(&n) && !n.style.clickSound) n.style.clickSound = sound;
    for (const auto& c : n.children()) clicks(*c, sound);
}

} // namespace

void useUiSounds(UiContext& ui, const Input& input, const float& volume, const std::string& folder) {
    for (const auto& c : ui.root().children())
        if (auto* w = dynamic_cast<Watcher*>(c.get())) {
            w->input = &input;
            w->cues->volume = &volume;
            g_cues = w->cues;
            return;
        }
    Watcher& w = ui.root().add<Watcher>();
    w.layout.absolute = true;
    w.setSize(px(0.0f), px(0.0f));
    w.input = &input;
    w.cues->ui = &ui;
    w.cues->volume = &volume;
    g_cues = w.cues;
    if (std::string error; !w.cues->bank.load(folder, &error)) SD_WARN("No sounds for the pages: {}", error);
    w.cues->bank.prepare({"ui_move", "ui_click", "ui_back", "ui_deny", "item_metal", "item_soft", "item_drop", "pack_open", "pack_close", "gun_mod_fit"});

    const SoundRef click = uiSound("ui_click");
    UiTheme t = ui.theme();
    for (UiStyle* s : {&t.button, &t.slider, &t.toggle, &t.dropdown}) s->clickSound = click;
    ui.setTheme(t, false);
    clicks(ui.root(), click);
}

void useUiSounds(Scene& scene, const float& volume) {
    if (!scene.ui().audio()) return; // no application around it, as in the tests
    useUiSounds(scene.ui(), scene.app().input(), volume, assets::path("audio"));
}

SoundBank* uiBank() {
    const std::shared_ptr<Cues> c = g_cues.lock();
    return c ? &c->bank : nullptr;
}

SoundRef uiSound(const std::string& name) {
    SoundBank* bank = uiBank();
    return bank ? bank->first(name) : nullptr;
}

void uiCue(const std::string& name) {
    const std::shared_ptr<Cues> c = g_cues.lock();
    if (!c || !c->ui->audio()) return;
    const SoundGroup& g = c->bank.group(name);
    const float volume = c->level(name);
    if (g.empty() || volume <= 0.0f) return;
    c->played = true;
    PlayParams p;
    p.volume = volume;
    p.bus = Bus::Voice; // where the UI of the engine plays its own
    p.cooldown = restFor(name);
    if (g.variants.size() > 1) p.pitchVariation = 0.03f;
    c->ui->audio()->play(g, p);
}

const char* moveSound(ItemKind kind) {
    switch (kind) {
    case ItemKind::Goods:
    case ItemKind::Plan:
    case ItemKind::Page:
    case ItemKind::Aid:
    case ItemKind::Pack:
    case ItemKind::Wear: return "item_soft";
    default: return "item_metal";
    }
}

void uiMoved(const LootData& data, const std::string& item, bool fitted) {
    const ItemDef* d = data.find(item);
    uiCue(!d ? "item_soft" : fitted && d->kind == ItemKind::Mod ? "gun_mod_fit" : moveSound(d->kind));
}

} // namespace wl

#include "PackScene.h"
#include <SDL3/SDL_video.h>
#include <cstdio>

namespace wl {

namespace {
constexpr float kPadHold = 0.25f; // s: longer than a tap for reloading
} // namespace

void PackScene::buildPack(Loot& loot) {
    m_loot = &loot;
    m_screen.build(*this, loot, [this] { closePack(); });
    m_screen.setLeft([this] { return m_hadFocus && (SDL_GetWindowFlags(app().window().handle()) & SDL_WINDOW_INPUT_FOCUS) == 0; });
    m_lootHud.build(*this);
}

// --- Devices --------------------------------------------------------------------------------

void PackScene::read() {
    const u64 frame = app().timing().frameIndex;
    if (m_readFrame == frame) return;
    m_readFrame = frame;
    Input& in = app().input();
    const bool open = m_screen.visible();
    if (open) in.consumePress(SDL_SCANCODE_Q); // the shoulder
    const float yaw = m_sim->yaw(), pitch = m_sim->pitch();
    gather();
    if (menuOpen() || m_bench.visible()) {
        m_use = m_useHeld = false;
        return;
    }
    if (open) m_sim->setLook(yaw, pitch); // the mouse and the right stick belong to the pack

    // E, or X held on the pad: a tap of X still reloads, except at a case.
    const bool x = in.held(SDL_GAMEPAD_BUTTON_WEST);
    if (m_padWait && !x) {
        if (!in.pressed(SDL_SCANCODE_R)) m_input.reloadPressed = false;
        m_padWait = false;
    }
    m_padHold = x && !open && !m_padWait ? m_padHold + static_cast<float>(app().timing().frameSeconds) : 0.0f;
    // A case takes only a tap, as long as there is something in it to look for.
    const Loot::Target& ahead = m_loot->target();
    const Loot::Case* box = ahead.type == Loot::Target::Type::Case ? &m_loot->cases()[static_cast<size_t>(ahead.index)] : nullptr;
    const bool tap = box && (box->sealed || !box->holds.empty());
    if (m_padHold > 0.0f && (tap || (m_padHold >= kPadHold && ahead.type != Loot::Target::Type::None))) m_padUsed = true;
    if (m_padUsed && !x) {
        if (in.released(SDL_GAMEPAD_BUTTON_WEST) && !in.pressed(SDL_SCANCODE_R)) m_input.reloadPressed = false;
        m_padUsed = false;
    }
    m_useHeld = in.held(SDL_SCANCODE_E) || m_padUsed || std::exchange(m_stagedUse, false);
    m_use |= (m_useHeld && !m_useWas) || in.pressedSinceLastStep(SDL_SCANCODE_E);
    m_useWas = m_useHeld;
    if (open) m_use = false;

    // The UI takes the press of Tab for its focus, so the change is found here.
    const bool pack = in.held(SDL_SCANCODE_TAB) || in.held(SDL_GAMEPAD_BUTTON_BACK);
    if (pack && !m_packWas) {
        if (open) closePack();
        else if (m_sim->alive()) openPack(-1);
    }
    m_packWas = pack;
}

void PackScene::busyHands() {
    const bool open = m_screen.visible();
    if (!open && m_loot->opening() < 0) return;
    m_input.aim = m_input.fireHeld = m_input.firePressed = m_input.reloadPressed = m_input.healPressed = false;
    m_input.sprint = m_input.rollPressed = false;
    m_input.selectWeapon = -1;
    m_input.cycleWeapon = 0;
    m_input.walkOnly = true;
    if (!open) return;
    // The left stick, A and B work the pack; you can still walk with W A S D.
    const Input& in = app().input();
    m_input.jumpHeld = m_input.jumpPressed = m_input.crouchPressed = false;
    m_input.crouchHeld = in.held(SDL_SCANCODE_LCTRL) || in.held(SDL_SCANCODE_C);
    m_input.move = vec2(in.axis(SDL_SCANCODE_A, SDL_SCANCODE_D), in.axis(SDL_SCANCODE_S, SDL_SCANCODE_W));
    if (glm::length(m_input.move) > 1.0f) m_input.move = glm::normalize(m_input.move);
}

void PackScene::openPack(int caseIndex) {
    m_screen.open(caseIndex);
    m_sprintOn = m_aimOn = false;
    app().window().setRelativeMouse(false);
}

void PackScene::closePack() {
    m_screen.close();
    if (menuOpen()) return;
    app().window().setRelativeMouse(!m_options.selftest && m_options.shot < 0);
    // What was pressed in the pack stays there, as with the menus.
    Input& in = app().input();
    in.consumeStepEdges();
    m_crouchWas = in.held(SDL_SCANCODE_LCTRL) || in.held(SDL_SCANCODE_C) || in.held(SDL_GAMEPAD_BUTTON_EAST);
    m_useWas = true; // let go of it first
    m_padWait = in.held(SDL_GAMEPAD_BUTTON_WEST);
    m_padHold = 0.0f;
    m_sprintOn = m_aimOn = false;
    m_input = {};
    m_fireReady = false;
}

void PackScene::lootEvents() {
    // Sounds the game already has, until these have their own.
    for (const LootEvent& e : m_loot->events) {
        switch (e.type) {
        case LootEvent::Type::PickedUp: m_shown.push_back({Fx::PickUp, e.at}); break;
        case LootEvent::Type::Dropped: m_shown.push_back({.type = Fx::Land, .position = e.at, .strength = 0.2f}); break;
        case LootEvent::Type::CaseStarted: m_shown.push_back({Fx::ReloadStart, e.at}); break;
        case LootEvent::Type::CaseOpened: m_shown.push_back({Fx::ReloadDone, e.at}); [[fallthrough]];
        case LootEvent::Type::CaseLooked: openPack(e.index); break;
        case LootEvent::Type::ItemFound: m_shown.push_back({Fx::ShellIn, e.at}); break;
        case LootEvent::Type::CaseStopped:
        case LootEvent::Type::NoRoom: break;
        }
    }
    m_loot->events.clear();
}

void PackScene::updatePack(float dt) {
    if (m_screen.visible()) m_screen.update(app().input(), {m_sim->motor().carried(), m_sim->motor().loadFactor()}, dt);
    // The pack shows a refusal itself; otherwise it goes where the game's own notices go.
    if (!m_loot->notice.empty() && !m_screen.visible()) m_notice = m_loot->notice;
    m_loot->notice.clear();
}

void PackScene::lootHud(bool other) {
    LootHudState s;
    s.visible = !menuOpen() && !m_bench.visible() && !m_screen.visible() && m_sim->alive();
    s.kg = m_loot->carried();
    s.mostKg = m_loot->pack.carries;
    s.progress = m_loot->openProgress();
    const bool pad = app().input().lastDevice() == InputDevice::Gamepad;
    const Loot::Target t = other ? Loot::Target{} : m_loot->target();
    if (t.type == Loot::Target::Type::Item) {
        const Stack& stack = m_loot->ground()[static_cast<size_t>(t.index)].stack;
        const ItemDef* d = m_loot->data().find(stack.item);
        char kg[24];
        std::snprintf(kg, sizeof(kg), "   %.1f kg", static_cast<double>(m_loot->data().kg(stack.item) * static_cast<float>(stack.count)));
        s.prompt = std::string(pad ? "Hold X   " : "E   ") + (d ? d->name : stack.item) + (stack.count > 1 ? " x" + std::to_string(stack.count) : "") + kg;
    } else if (t.type == Loot::Target::Type::Case) {
        const Loot::Case& c = m_loot->cases()[static_cast<size_t>(t.index)];
        const bool wreck = !c.machine.empty();
        if (m_loot->opening() >= 0) s.prompt = wreck ? "Getting into the wreck" : "Opening the supply case";
        else if (c.sealed) s.prompt = std::string(pad ? "X" : "E") + "   " + (wreck ? "Search the " + c.name : "Open the supply case");
        else s.prompt = std::string(!pad ? "E   " : c.holds.empty() ? "Hold X   " : "X   ") + c.name + (c.holds.empty() ? ", empty" : "");
    }
    m_lootHud.update(s);
}

} // namespace wl

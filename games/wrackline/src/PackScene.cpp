#include "PackScene.h"
#include <SDL3/SDL_video.h>
#include <cctype>
#include <cstdio>

namespace wl {

namespace {
} // namespace

void PackScene::buildPack(Loot& loot) {
    m_loot = &loot;
    m_screen.build(*this, loot, [this] { closePack(); });
    m_screen.setLeft([this] { return m_hadFocus && (SDL_GetWindowFlags(app().window().handle()) & SDL_WINDOW_INPUT_FOCUS) == 0; });
    m_lootHud.build(*this);
    PackCues::prepare(m_soundscape.bank());
}

// --- Devices --------------------------------------------------------------------------------

void PackScene::read() {
    const u64 frame = app().timing().frameIndex;
    if (m_readFrame == frame) return;
    m_readFrame = frame;
    Input& in = app().input();
    const bool open = covered();
    if (open) in.consumePress(SDL_SCANCODE_Q); // the shoulder
    const float yaw = m_sim->yaw(), pitch = m_sim->pitch();
    gather();
    if (menuOpen() || m_partsPage.visible()) {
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
    const bool ahead = m_loot->target().type != Loot::Target::Type::None || m_options.gadgets; // or a way out, a crate, a cable
    if (m_padUse.step(x && !open && !m_padWait, tapOpens(), ahead, static_cast<float>(app().timing().frameSeconds))) m_padUsed = true;
    if (m_padUsed && !x) {
        if (in.released(SDL_GAMEPAD_BUTTON_WEST) && !in.pressed(SDL_SCANCODE_R)) m_input.reloadPressed = false;
        m_padUsed = false;
    }
    m_useHeld = in.held(SDL_SCANCODE_E) || m_padUsed || std::exchange(m_stagedUse, false);
    m_use |= (m_useHeld && !m_useWas) || in.pressedSinceLastStep(SDL_SCANCODE_E);
    m_useWas = m_useHeld;
    if (open) m_use = false;

    // The UI takes the press of Tab for its focus, so the change is found here.
    bool view = in.held(SDL_GAMEPAD_BUTTON_BACK);
    const float held = std::exchange(m_viewHeld, view ? m_viewHeld + static_cast<float>(app().timing().frameSeconds) : 0.0f);
    if (viewHolds()) view = !view && held > 0.0f && held < kViewHold; // as it comes up
    const bool pack = in.held(SDL_SCANCODE_TAB) || view;
    if (pack && !m_packWas) {
        if (m_screen.visible()) closePack();
        else if (m_sim->alive()) {
            uncover();
            openPack(-1);
        }
    }
    m_packWas = pack;
}

bool PackScene::tapOpens() const {
    const Loot::Target t = m_loot->target();
    if (t.type != Loot::Target::Type::Case) return false;
    const Loot::Case& c = m_loot->cases()[static_cast<size_t>(t.index)];
    return c.sealed || m_loot->searching(c);
}

void PackScene::busyHands() {
    m_cues.before(*m_loot);
    const bool open = covered();
    if (!open && m_loot->opening() < 0) return;
    m_input.aim = m_input.fireHeld = m_input.firePressed = m_input.reloadPressed = m_input.healPressed = m_input.stimPressed = false;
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

void PackScene::openParts() {
    if (!m_screen.hasParts()) return YardScene::openParts();
    if (!m_sim->alive()) return;
    m_screen.openParts(m_sim->guns().current());
    m_sprintOn = m_aimOn = false;
    app().window().setRelativeMouse(false);
}

void PackScene::closePack() {
    m_screen.close();
    handsBack();
}

void PackScene::handsBack() {
    if (menuOpen()) return;
    app().window().setRelativeMouse(!m_options.selftest && m_options.shot < 0);
    // What was pressed in the pack stays there, as with the menus.
    Input& in = app().input();
    in.consumeStepEdges();
    m_crouchWas = in.held(SDL_SCANCODE_LCTRL) || in.held(SDL_SCANCODE_C) || in.held(SDL_GAMEPAD_BUTTON_EAST);
    m_useWas = true; // let go of it first
    m_padWait = in.held(SDL_GAMEPAD_BUTTON_WEST);
    m_padUse = {};
    m_sprintOn = m_aimOn = false;
    m_input = {};
    m_fireReady = false;
}

void PackScene::lootEvents() {
    m_cues.tell(app().audio(), m_soundscape.bank(), *m_loot, m_soundscape.volume(), m_screen.visible());
    for (const LootEvent& e : m_loot->events)
        if (e.type == LootEvent::Type::CaseOpened || e.type == LootEvent::Type::CaseLooked) openPack(e.index);
    m_loot->events.clear();
}

void PackScene::updatePack(float dt) {
    m_cues.update(app().audio(), m_soundscape.bank(), *m_loot, camera.position, m_soundscape.volume(), !menuOpen());
    if (m_screen.visible()) m_screen.update(app().input(), {m_sim->motor().carried(), m_sim->motor().loadFactor()}, dt);
    // The pack shows a refusal itself; otherwise it goes where the game's own notices go.
    if (!m_loot->notice.empty() && !m_screen.visible()) m_notice = m_loot->notice;
    m_loot->notice.clear();
}

void PackScene::promptNeed(LootHudState& s, const std::string& item) const {
    const UseLine use = useFor(item, kPromptLine);
    s.need = use.text;
    s.goal = use.goal;
}

void PackScene::lootHud(bool other) {
    LootHudState s;
    s.visible = !menuOpen() && !m_partsPage.visible() && !covered() && m_sim->alive();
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
        promptNeed(s, stack.item);
    } else if (t.type == Loot::Target::Type::Case) {
        const Loot::Case& c = m_loot->cases()[static_cast<size_t>(t.index)];
        const bool wreck = !c.machine.empty();
        std::string thing = c.name; // "Crew locker", within a sentence
        if (!thing.empty()) thing[0] = static_cast<char>(std::tolower(static_cast<unsigned char>(thing[0])));
        if (m_loot->opening() >= 0) s.prompt = wreck ? std::string("Getting into the wreck") : "Opening the " + thing;
        else s.prompt = std::string(!pad ? "E" : tapOpens() ? "X" : "Hold X") + "   " + (!c.sealed ? c.name + (c.holds.empty() ? ", empty" : "") : wreck ? "Search the " + c.name : "Open the " + thing);
    }
    m_lootHud.update(s);
}

} // namespace wl

// The parts of Sim that belong to gun mods: fitting them, and what the sight does to the view.
#include "GunArt.h"
#include "Sim.h"
#include <algorithm>

namespace wl {

namespace {
constexpr float kReach = 1.3f;       // metres from the bench's edge
constexpr float kStill = 0.3f;       // m/s that still counts as standing
constexpr float kViewEases = 120.0f; // degrees a second, only when guns are swapped while aiming
} // namespace

bool Sim::atBench() const {
    if (m_field) return false;
    const vec3 d = glm::abs(m_motor->feet() - kBench) - vec3(1.1f, 0.0f, 0.35f);
    return glm::length(vec2(std::max(d.x, 0.0f), std::max(d.z, 0.0f))) < kReach && d.y < 1.0f;
}

void Sim::setGunMods(GunModCatalog catalog) {
    std::array<bool, kWeaponCount> had{};
    for (int g = 0; g < kWeaponCount; ++g) had[static_cast<size_t>(g)] = m_loadout.fitted(g, GunSlot::Magazine) != nullptr;
    m_loadout.setCatalog(std::move(catalog));
    for (int g = 0; g < kWeaponCount; ++g)
        if (had[static_cast<size_t>(g)] && !m_loadout.fitted(g, GunSlot::Magazine)) m_returned[static_cast<size_t>(g)] += m_guns->unload(g);
    if (m_change.active() && !m_loadout.fits(m_change.gun(), m_change.slot(), m_change.id())) m_change.stop();
}

void Sim::putOn(int gun, GunSlot slot, const std::string& id) {
    const GunModCatalog& c = m_loadout.catalog();
    std::string why;
    if (takePart && !takePart(gun, slot, id, &why)) {
        notice = why;
        return;
    }
    if (!m_loadout.fit(gun, slot, id)) return; // the file changed meanwhile
    const GunMod* mod = c.find(id);
    notice = std::string(weaponName(gun)) + ": " + (mod ? mod->name : std::string("standard ") + slotName(slot)) + " fitted";
    if (slot != GunSlot::Magazine) return;
    const int rounds = m_guns->unload(gun);
    m_returned[static_cast<size_t>(gun)] += rounds;
    if (rounds > 0) notice += ", " + std::to_string(rounds) + (rounds == 1 ? " round" : " rounds") + " back in your pack";
}

void Sim::setMods(int gun, const std::vector<std::string>& ids) {
    for (size_t i = 0; i < kSlotCount; ++i) {
        const auto slot = static_cast<GunSlot>(i);
        if (!m_loadout.catalog().has(gun, slot)) continue;
        std::string id;
        for (const std::string& m : ids)
            if (const GunMod* mod = m_loadout.catalog().find(m); mod && mod->gun == gun && mod->slot == slot) id = m;
        const GunMod* now = m_loadout.fitted(gun, slot);
        if ((now ? now->id : std::string()) != id) m_loadout.fit(gun, slot, id);
    }
}

bool Sim::startWith(const std::string& id) {
    const GunMod* mod = m_loadout.catalog().find(id);
    if (!mod || !m_loadout.fit(mod->gun, mod->slot, id)) return false;
    m_guns->refill();
    return true;
}

Sim::FitAnswer Sim::fitPart(int gun, GunSlot slot, const std::string& id, std::string* why) {
    const auto refuse = [&](const char* reason) {
        if (why) *why = reason;
        return FitAnswer::Refused;
    };
    if (!m_loadout.fits(gun, slot, id)) return refuse("That part doesn't fit there");
    const GunMod* now = m_loadout.fitted(gun, slot);
    if ((now ? now->id : std::string()) == id) return refuse("That part is on the gun already");
    if (!alive()) return refuse("Not while you are down");
    if (atBench()) {
        m_change.stop();
        putOn(gun, slot, id);
        return FitAnswer::Done;
    }
    if (!m_loadout.catalog().inTheField(slot)) return refuse("Barrels and stocks need the gun bench");
    if (bandaging()) return refuse("Finish the bandage first");
    if (stimming()) return refuse("Finish the stim first");
    if (m_motor->state() != MoveState::Ground || m_motor->horizontalSpeed() > kStill) return refuse("Stand still to change a part");
    if (!m_guns->has(gun)) return refuse("Take that gun out of your pack first");
    m_change.start(gun, slot, id);
    return FitAnswer::Started;
}

void Sim::stepPartChange(PlayerInput& in, float dt) {
    if (const bool near = atBench(); near != m_nearBench) {
        m_nearBench = near;
        if (near && !m_loadout.catalog().mods.empty()) notice = "Gun bench: press G to change parts";
    }
    m_sinceChange += dt;
    if (!m_change.active()) return;
    m_sinceChange = 0.0f; // the gun is ready a moment after the hands are free
    const bool other = in.healPressed || in.stimPressed || in.firePressed || in.reloadPressed || in.jumpPressed || in.rollPressed || in.selectWeapon >= 0 || in.cycleWeapon != 0;
    const bool still = glm::length(in.move) < 0.1f && m_motor->state() == MoveState::Ground && m_motor->horizontalSpeed() <= kStill;
    if (other || !still || tending() || !alive()) {
        m_change.stop(); // nothing has come off yet, so the gun is as it was
        if (alive()) notice = "Stopped: the old part is still on";
        return;
    }
    in.aim = in.fireHeld = in.sprint = false;
    if (m_guns->current() != m_change.gun() || m_guns->swapping()) { // into the hands with it first
        if (m_guns->next() != m_change.gun()) in.selectWeapon = m_change.gun();
        return;
    }
    const PartSwap before = partSwap(partProgress());
    const bool finished = m_change.step(dt, m_loadout.catalog().fieldTime);
    const PartSwap now = partSwap(partProgress());
    const vec3 hands = gun(1.0f).grip;
    if (before.out <= 0.0f && now.out > 0.0f) emit(Fx::MagazineOut, hands, {0, 1, 0}, m_change.gun());
    if (now.fresh && before.out > 0.0f && now.out <= 0.0f) emit(Fx::ReloadDone, hands, {0, 1, 0}, m_change.gun());
    if (!finished) return;
    const PartChange done = m_change;
    m_change.stop();
    putOn(done.gun(), done.slot(), done.id());
}

// --- The view through the sight ----------------------------------------------------------------

void Sim::stepAimedView(float dt) {
    const float adds = m_loadout.numbers(m_guns->current()).aimedView - m_t.camera.aimFov;
    m_viewBefore = m_view;
    // A gun comes into the hands before the aim of the last one is all the way down: no jump then.
    if (m_guns->aimBlend() <= 0.0f) m_view = adds;
    else m_view += math::clamp(adds - m_view, -kViewEases * dt, kViewEases * dt);
}

CameraTuning Sim::cameraTuning(float alpha) const {
    CameraTuning t = m_t.camera;
    t.aimFov += math::lerp(m_viewBefore, m_view, alpha) * (1.0f - lineBlend(alpha) / kLineUp); // the line gun has no sight of its gun's
    return t;
}

float Sim::aimedTurn() const {
    const float standard = m_t.camera.aimFov, now = cameraTuning(1.0f).aimFov;
    if (now == standard) return 1.0f;
    const float share = std::tan(math::radians(now) * 0.5f) / std::tan(math::radians(standard) * 0.5f);
    return math::lerp(1.0f, share, m_guns->aimBlend());
}

vec3 Sim::eyeAt(float alpha) const {
    const quat turn = glm::angleAxis(m_yaw, math::kUp) * glm::angleAxis(m_pitch, math::kRight);
    return gun(alpha).grip + turn * m_loadout.eye(m_guns->current());
}

} // namespace wl

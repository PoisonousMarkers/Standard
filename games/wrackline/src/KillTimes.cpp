#include "KillTimes.h"
#include "Guns.h"
#include <algorithm>
#include <cmath>

namespace wl {

namespace {

constexpr float kStep = 1.0f / 60.0f;
constexpr int kSpot = 0, kAround = 1; // parts of the bodies below

Body bodyOf(const KillTarget& t) {
    Body b;
    b.core = b.maxCore = t.core;
    b.add("spot", t.weak ? PartKind::Weak : t.plate > 0.0f ? PartKind::Plate : PartKind::Core, t.plate);
    b.add("around", PartKind::Core);
    return b;
}

// The gun alone, with these numbers, in the hands and ready.
struct Shooter {
    Tuning tuning;
    GunRack rack;
    PlayerInput in;

    Shooter(const Tuning& t, int gun, const GunNumbers& n) : tuning(with(t, gun, n)), rack(tuning) {
        GunRack::Carried only;
        only.guns[static_cast<size_t>(gun)] = true;
        only.supply(gun) = 1'000'000; // as good as endless
        rack.carry(only);
        rack.refill();
        in.selectWeapon = gun;
        rack.step(in, Stance{}, kStep);
        in.selectWeapon = -1;
        while (rack.swapping()) rack.step(in, Stance{}, kStep);
    }
    Shooter(const Shooter&) = delete;
    Shooter& operator=(const Shooter&) = delete;
    static Tuning with(Tuning t, int gun, const GunNumbers& n) {
        t.weapons[static_cast<size_t>(gun)] = n.weapon;
        return t;
    }
};

KillTime aimedAt(const Tuning& t, int gun, const GunNumbers& n, const KillTarget& target, float metres, float wait) {
    Shooter s(t, gun, n);
    Body body = bodyOf(target);
    const WeaponTuning& w = s.rack.weapon();
    const float damage = damageAt(w, metres);
    KillTime k;
    s.in.aim = true;
    for (int step = 0; static_cast<float>(step) * kStep < kKillTimeCap; ++step) {
        const bool steady = s.rack.aimBlend() >= 1.0f && s.rack.spread(Stance{}) <= w.aimSpread + wait;
        s.in.fireHeld = s.in.firePressed = steady;
        const GunEvents ev = s.rack.step(s.in, Stance{}, kStep);
        if (!ev.fired) continue;
        ++k.shots;
        const float spot = hitChance(target.radius, ev.spread, metres), all = std::max(hitChance(target.around, ev.spread, metres), spot);
        for (int p = 0; p < w.pellets; ++p) {
            body.hit(kSpot, damage * spot, w.plateDamage, t.shooting);
            if (target.around > 0.0f && all > spot) body.hit(kAround, damage * (all - spot), w.plateDamage, t.shooting);
        }
        if (!body.dead()) continue;
        k.killed = true;
        k.seconds = static_cast<float>(step + 1) * kStep + metres / std::max(w.bulletSpeed, 1.0f);
        return k;
    }
    k.seconds = kKillTimeCap;
    return k;
}

} // namespace

float hitChance(float radius, float degrees, float metres) { // spreadDirection() is even along the radius
    const float reach = std::tan(math::radians(degrees)) * metres;
    return reach <= radius ? 1.0f : radius / reach;
}

std::vector<KillTarget> killTargets(const RobotTuning& r) {
    return {
        {"Drover, front", r.droverCore, r.nosePlate, false, 0.24f, 0.29f},     // nose plate 0.56 x 0.33 m; turret above it
        {"Drover, radiator", r.droverCore, 0.0f, true, 0.14f, 0.29f},          // 0.38 x 0.165 m, louvres open
        {"Lark", r.larkCore, 0.0f, false, 0.16f, 0.0f},                        // body 0.34 x 0.17 m from ahead, 0.66 x 0.17 m from the side; fans not counted
        {"Picker", r.pickerCore, 0.0f, false, 0.20f, 0.0f},                    // from ahead; emitters and wheels not counted
        {"Bulwark, front", r.bulwarkCore, r.bulwarkFront, false, 0.31f, 0.59f}, // two tiles, 0.86 x 0.36 m; bare hull and turret round them
        {"Bulwark, radiator", r.bulwarkCore, 0.0f, true, 0.31f, 0.50f},        // the rear one, 0.79 x 0.38 m, louvres open
    };
}

KillTime tableKill(const Tuning& t, int gun, const GunNumbers& n, const KillTarget& target) {
    Shooter s(t, gun, n);
    Body body = bodyOf(target);
    const WeaponTuning& w = s.rack.weapon();
    const float damage = damageAt(w, 5.0f);
    KillTime k;
    s.in.fireHeld = true;
    int first = -1;
    for (int step = 0; static_cast<float>(step) * kStep < kKillTimeCap; ++step) {
        s.in.firePressed = !w.automatic;
        if (!s.rack.step(s.in, Stance{}, kStep).fired) continue;
        if (first < 0) first = step;
        ++k.shots;
        for (int p = 0; p < w.pellets; ++p) body.hit(kSpot, damage, w.plateDamage, t.shooting);
        if (!body.dead()) continue;
        k.killed = true;
        k.seconds = static_cast<float>(step - first) * kStep;
        return k;
    }
    k.seconds = kKillTimeCap;
    return k;
}

KillTime aimedKill(const Tuning& t, int gun, const GunNumbers& n, const KillTarget& target, float metres) {
    KillTime best;
    for (const float wait : {1000.0f, 1.0f, 0.5f, 0.25f, 0.1f, 0.001f}) { // degrees over the steadiest it gets
        const KillTime k = aimedAt(t, gun, n, target, metres, wait);
        if (wait == 1000.0f || (k.killed && (!best.killed || k.seconds < best.seconds))) best = k;
    }
    return best;
}

std::string GunBuild::name() const {
    std::string out;
    for (const GunMod* m : mods) out += (out.empty() ? "" : " + ") + m->title();
    return out.empty() ? "Standard" : out;
}

std::vector<GunBuild> gunBuilds(const Tuning& t, const GunModCatalog& catalog, int gun) {
    const size_t g = static_cast<size_t>(gun);
    std::vector<GunBuild> out(1);
    for (const GunSlot slot : catalog.slots[g]) {
        const size_t before = out.size();
        for (const GunMod& m : catalog.mods) {
            if (!m.isFor(gun) || m.slot != slot) continue;
            for (size_t i = 0; i < before; ++i) {
                GunBuild b = out[i];
                b.mods.push_back(&m);
                out.push_back(std::move(b));
            }
        }
    }
    const GunNumbers standard{t.weapons[g], t.camera.aimFov, catalog.weight[g]};
    for (GunBuild& b : out) b.numbers = applyMods(catalog, standard, b.mods);
    return out;
}

bool dominates(const GunNumbers& a, const GunNumbers& b) {
    if (a.aimedView != b.aimedView) return false;
    bool better = false;
    for (const SheetChange& c : compare(b, a)) {
        if (c.verdict < 0) return false;
        better = better || c.verdict > 0;
    }
    return better;
}

} // namespace wl

#include "Guns.h"
#include <algorithm>
#include <utility>

namespace wl {

namespace {
constexpr float kRemembersReload = 0.8f; // seconds: a roll or a change of guns, and a little
}

void GunRack::refill() {
    m_guns = {};
    for (const int g : order()) // with rounds for only one of two, the first gets them
        if (g >= 0) m_guns[static_cast<size_t>(g)] = {most(g)};
    m_reloading = false;
    m_wantsReload = 0.0f;
    m_bloom = 0.0f;
    m_cooldown = 0;
}

bool GunRack::carry(const Carried& c) {
    const Carried before = m_carried.value_or(Carried{});
    const int was = before.twin(), is = c.twin();
    bool other = false;
    if (is != was) {
        // Which of the two you had already, or had and still have: that one goes on with its rounds.
        if (was >= 0 && c.keys[static_cast<size_t>(m_front)] != was && c.keys[static_cast<size_t>(1 - m_front)] == was) {
            other = m_current == was;
            turn();
        }
        if (is >= 0) m_front = before.keys[1] == is ? 1 : 0;
        if (is >= 0 && is != std::exchange(m_twins, is)) m_guns[static_cast<size_t>(kOtherGun)] = {};
    }
    m_carried = c;
    if (m_fitted) m_fitted->setTwin(is);
    if (is < 0 && m_next == kOtherGun) m_next = m_current;
    if (other) { // it comes up from the back, as in the second half of a change
        m_next = m_current;
        m_swap = 0.5f * std::max(weapon().swapTime, 0.01f);
        m_aim = 0.0f;
        m_burst = 0;
    }
    for (int& n : m_carried->rounds) n = std::max(n, 0);
    // Rounds that are gone from the pack can't be in a gun either. The one in the hands keeps its own the longest.
    const auto fit = [&](int g) {
        if (Gun& gun = m_guns[static_cast<size_t>(g)]; has(g)) gun.ammo = std::min(gun.ammo, std::max(free(g), 0));
    };
    for (int g = 0; g < static_cast<int>(kGunNumbers); ++g)
        if (g != m_current) fit(g);
    fit(m_current);
    return other;
}

void GunRack::turn() {
    const int k = twin();
    if (k < 0) return;
    if (m_current == k) stopReload();
    std::swap(m_guns[static_cast<size_t>(k)], m_guns[static_cast<size_t>(kOtherGun)]);
    if (m_fitted) m_fitted->turn();
    m_front = 1 - m_front;
    if (m_next == kOtherGun) m_next = k;
    if (m_current != k) return;
    m_bloom = 0.0f;
    m_cooldown = 0;
}

int GunRack::keyOf(int w) const {
    if (!m_carried || !has(w)) return -1;
    if (twin() >= 0 && kind(w) == twin()) return w == kOtherGun ? 1 - m_front : m_front;
    for (int k = 0; k < 2; ++k)
        if (m_carried->keys[static_cast<size_t>(k)] == w) return k;
    return -1;
}

int GunRack::free(int w) const {
    if (kind(w) < 0) return 0;
    int n = m_carried->supply(kind(w));
    for (int g = 0; g < static_cast<int>(kGunNumbers); ++g)
        if (g != w && has(g) && share(g) == share(w)) n -= ammo(g);
    return std::max(n, 0);
}

std::array<int, kGunNumbers> GunRack::order() const {
    std::array<int, kGunNumbers> out;
    out.fill(-1);
    size_t n = 0;
    const auto add = [&](int g) {
        if (has(g) && std::find(out.begin(), out.end(), g) == out.end()) out[n++] = g;
    };
    if (m_carried)
        for (const int key : {0, 1})
            if (m_carried->keys[static_cast<size_t>(key)] >= 0) add(onKey(key));
    for (int g = 0; g < kWeaponCount; ++g) add(g);
    return out;
}

int GunRack::onKey(int key) const {
    if (key < 0 || key >= kWeaponCount) return -1;
    if (m_carried && (m_carried->keys[0] >= 0 || m_carried->keys[1] >= 0)) {
        const int g = static_cast<size_t>(key) < m_carried->keys.size() ? m_carried->keys[static_cast<size_t>(key)] : -1;
        return !has(g) ? -1 : g == twin() && key != m_front ? kOtherGun : g;
    }
    return order()[static_cast<size_t>(key)];
}

void GunRack::take(int w) {
    m_reloading = false;
    if (w == kOtherGun && twin() >= 0) m_current = twin(), turn(), w = m_current;
    m_current = m_next = w;
    m_swap = m_aim = m_bloom = 0.0f;
    m_cooldown = 0;
}

int GunRack::unload(int w) {
    if (w == m_current) m_reloading = false;
    Gun& g = m_guns[static_cast<size_t>(w)];
    const int rounds = g.ammo;
    g = {};
    return rounds;
}

float GunRack::reloadTime() const {
    const WeaponTuning& w = weapon();
    const Gun& g = m_guns[static_cast<size_t>(m_current)];
    if (w.shellByShell) return w.reload;
    return g.ammo == 0 ? w.reloadEmpty : w.reload;
}

float GunRack::reloadProgress() const {
    if (!m_reloading) return 1.0f;
    return math::saturate(m_guns[static_cast<size_t>(m_current)].reloadDone / std::max(m_reloadLength, 0.01f));
}

float GunRack::beat(float ahead) const {
    const float done = m_guns[static_cast<size_t>(m_current)].reloadDone + ahead;
    // Taken up again it goes on from the empty gun, however much of the time is left.
    if (m_reloadLeft > 0.0f) return math::lerp(kMagazineOut, 1.0f, math::saturate(1.0f - (m_reloadLength - done) / m_reloadLeft));
    return math::saturate(done / std::max(m_reloadLength, 0.01f));
}

ReloadView GunRack::reloadView(float ahead) const {
    ReloadView v;
    v.fresh = m_t->reload.fresh;
    for (size_t g = 0; g < m_guns.size(); ++g) {
        v.out[g] = m_guns[g].magazineOut;
        v.open[g] = m_guns[g].dry && staysOpen(kind(static_cast<int>(g)));
    }
    v.active = m_reloading;
    if (!m_reloading) return v;
    v.at = beat(ahead);
    v.length = m_reloadLeft > 0.0f ? m_reloadLeft / (1.0f - kMagazineOut) : m_reloadLength;
    v.dry = m_dry;
    v.resumed = m_reloadLeft > 0.0f;
    v.shells = weapon().shellByShell;
    v.loaded = m_shells;
    return v;
}

float GunRack::swapProgress() const {
    return m_swap > 0.0f ? math::saturate(1.0f - m_swap / std::max(weapon(m_next).swapTime, 0.01f)) : 1.0f; // a stock can change it halfway
}

float GunRack::kick(float ahead) const {
    const float t = (m_sinceShot + ahead) / std::max(m_t->shooting.kickTime, 0.01f);
    return t >= 1.0f ? 0.0f : (1.0f - t) * (1.0f - t);
}

void GunRack::stopReload() {
    if (!m_reloading) return;
    m_reloading = false;
    Gun& g = gun();
    // With the old magazine out the reload picks up from there; before that it starts over.
    if (!g.magazineOut) g.reloadDone = 0.0f;
    else g.reloadDone = m_reloadLength * kMagazineOut;
}

float GunRack::spread(const Stance& s) const {
    const WeaponTuning& w = weapon();
    const ShootingTuning& t = m_t->shooting;
    const float moving = math::saturate(s.speed / std::max(s.jogSpeed, 0.1f));
    float hip = w.hipSpread + m_bloom + t.moveSpreadHip * moving;
    float aim = std::min(w.aimSpread + m_bloom, std::max(w.aimSpreadMax, w.aimSpread)) + t.moveSpreadAim * moving;
    float out = math::lerp(hip, aim, m_aim);
    if (s.airborne) out += t.airSpread;
    if (s.crouched) out *= t.crouchSpread;
    return out;
}

GunEvents GunRack::step(const PlayerInput& in, const Stance& stance, float dt) {
    GunEvents ev;
    ev.weapon = m_current;
    m_sinceShot += dt;
    if (m_cooldown > 0) --m_cooldown;

    // --- Swapping ---
    int wanted = in.selectWeapon;
    if (wanted < 0 && in.cycleWeapon != 0) {
        const auto guns = order();
        const int n = static_cast<int>(std::find(guns.begin(), guns.end(), -1) - guns.begin());
        const auto at = std::find(guns.begin(), guns.begin() + n, m_swap > 0.0f ? m_next : m_current) - guns.begin();
        if (n > 0) wanted = guns[static_cast<size_t>((static_cast<int>(at) + (in.cycleWeapon > 0 ? 1 : n - 1)) % n)];
    }
    if (!has(wanted)) wanted = -1;
    if (wanted < 0 && !has(m_swap > 0.0f ? m_next : m_current)) wanted = order()[0]; // put away or left behind: another one
    if (wanted >= 0 && wanted != (m_swap > 0.0f ? m_next : m_current)) {
        stopReload();
        m_next = wanted;
        m_swap = std::max(weapon(wanted).swapTime, 0.01f);
        m_burst = 0;
        ev.swapStarted = true;
    }
    if (m_swap > 0.0f) {
        m_swap -= dt;
        // The new gun is in the hands from halfway.
        if (m_current != m_next && m_swap <= 0.5f * weapon(m_next).swapTime) {
            if (m_next == kOtherGun) m_current = twin(), turn();
            m_current = m_next;
            m_bloom = 0.0f;
            m_cooldown = 0;
        }
        if (m_swap <= 0.0f) {
            m_swap = 0.0f;
            ev.swapDone = true;
        }
    }
    const WeaponTuning& w = weapon();
    Gun& g = gun();
    const int full = most(m_current);
    g.ammo = std::min(g.ammo, full);

    // --- Aiming ---
    const bool canAim = in.aim && m_swap <= 0.0f && !stance.gunLowered;
    const float aimRate = dt / std::max(w.aimTime, 0.02f);
    m_aim = canAim ? std::min(m_aim + aimRate, 1.0f) : std::max(m_aim - aimRate, 0.0f);

    if (stance.gunLowered) stopReload();

    // --- Firing ---
    m_fireBuffer = in.firePressed ? 0.12f : std::max(m_fireBuffer - dt, 0.0f); // a press just before the gun is ready counts
    const bool trigger = w.automatic ? (in.fireHeld || in.firePressed) : m_fireBuffer > 0.0f;
    if (!in.fireHeld && m_cooldown == 0) m_burst = 0;
    const bool ready = m_swap <= 0.0f && !stance.gunLowered && stance.sinceSprint >= m_t->shooting.sprintToFire - 1.0e-4f && m_cooldown == 0;
    if (trigger && ready) {
        if (g.ammo > 0 && !g.magazineOut && (!m_reloading || w.shellByShell)) {
            stopReload();
            --g.ammo;
            if (m_carried) --m_carried->supply(m_current);
            g.dry = g.ammo == 0;
            m_cooldown = std::max(w.stepsBetweenShots, 1);
            m_fireBuffer = 0.0f;
            ev.fired = true;
            ev.weapon = m_current;
            ev.burstShot = m_burst++;
            ev.spread = spread(stance);
            m_sinceShot = 0.0f;
        } else if (!m_reloading) {
            if (in.firePressed) ev.dryClick = g.ammo == 0;
        }
    }

    // --- Reloading ---
    const bool fresh = m_t->reload.fresh;
    if (in.reloadPressed) m_wantsReload = kRemembersReload; // a press during a roll, a change of guns or on the very step of a shot counts too
    else m_wantsReload = ev.fired ? 0.0f : std::max(m_wantsReload - dt, 0.0f);
    const bool wantsReload = in.reloadPressed || (fresh && m_wantsReload > 0.0f) || g.ammo == 0 || g.magazineOut;
    if (!m_reloading && !ev.fired && wantsReload && (g.ammo < full || (g.magazineOut && full > 0)) && m_swap <= 0.0f && !stance.gunLowered) {
        m_reloading = true;
        m_reloadLength = reloadTime();
        if (g.magazineOut && m_t->reload.keepsTime) m_reloadLength = std::max(g.reloadDone / kMagazineOut, 0.01f);
        m_reloadLeft = g.magazineOut ? std::max(m_reloadLength - g.reloadDone, 0.01f) : 0.0f;
        m_shells = 0;
        m_dry = g.dry;
        m_seated = false;
        ev.reloadStarted = true;
    }
    if (m_reloading) {
        m_wantsReload = 0.0f;
        const float was = beat();
        g.reloadDone += dt;
        if (fresh && !w.shellByShell) {
            const ReloadBeats& b = reloadBeats(m_current, m_dry);
            const auto now = [&](float at) { return at >= 0.0f && was < at && beat() >= at; };
            ev.magazineFree = now(b.pull);
            ev.magazineIn = now(b.in);
            ev.boltBack = now(b.back);
            ev.boltHome = now(b.home);
            if (ev.magazineIn && m_t->reload.seatedCounts) g.ammo = full, g.magazineOut = g.dry = false, m_seated = true;
        }
        if (w.shellByShell) {
            if (g.reloadDone >= m_reloadLength) {
                g.reloadDone = 0.0f;
                g.ammo = std::min(g.ammo + 1, full);
                g.dry = false;
                ++m_shells;
                ev.shellIn = true;
                if (g.ammo >= full) {
                    m_reloading = false;
                    ev.reloadDone = true;
                }
            }
        } else {
            if (!g.magazineOut && !m_seated && g.reloadDone >= m_reloadLength * kMagazineOut) {
                g.magazineOut = true;
                g.ammo = 0;
                ev.magazineOut = true;
            }
            if (g.reloadDone >= m_reloadLength) {
                g = {full};
                m_reloading = false;
                ev.reloadDone = true;
            }
        }
    }

    // --- Spread ---
    if (ev.fired) m_bloom = std::min(m_bloom + w.spreadPerShot, std::max(w.aimSpreadMax - w.aimSpread, 0.0f));
    else if (m_cooldown == 0) m_bloom = std::max(m_bloom - m_t->shooting.spreadSettle * dt, 0.0f); // settles between bursts
    return ev;
}

void Recoil::shot(const WeaponTuning& w, int burstShot, float random01) {
    // The first four shots of an automatic always climb the same way, so a burst can be learned.
    static constexpr float kPattern[] = {0.25f, -0.35f, 0.55f, 0.8f};
    const float side = w.automatic && burstShot < 4 ? kPattern[std::max(burstShot, 0)] : random01 * 2.0f - 1.0f;
    const vec2 kick(-side * w.recoilSide, w.recoilUp);
    m_pending += kick;
    m_return += kick;
    m_since = 0.0f;
    m_quiet = static_cast<float>(w.stepsBetweenShots) / 60.0f + 0.03f;
}

vec2 Recoil::update(const ShootingTuning& t, float lookPitch, bool triggerHeld, float dt) {
    m_since += dt;
    // Up over about three frames: sharp, but not a jump cut.
    const vec2 now = m_pending * (1.0f - std::exp(-55.0f * dt));
    m_pending -= now;
    vec2 out = now;
    if (lookPitch < 0.0f) m_return.y = std::max(m_return.y + lookPitch / std::max(t.recoilReturn, 0.01f), 0.0f);
    const bool resting = m_since > m_quiet || (!triggerHeld && m_since > 0.06f);
    if (resting) {
        const vec2 back = m_return * (1.0f - std::exp(-3.0f * dt / std::max(t.recoilReturnTime, 0.02f))); // 95% within the time
        m_return -= back;
        out -= back * t.recoilReturn;
    }
    return out;
}

float damageAt(const WeaponTuning& w, float metres) {
    const float span = std::max(w.falloffEnd - w.falloffStart, 0.01f);
    return w.damage * math::lerp(1.0f, w.falloffDamage, math::saturate((metres - w.falloffStart) / span));
}

vec3 spreadDirection(const vec3& forward, float degrees, float a, float b) {
    const vec3 f = glm::normalize(forward);
    const vec3 side = glm::normalize(std::abs(f.y) < 0.99f ? glm::cross(f, math::kUp) : glm::cross(f, math::kRight));
    const vec3 up = glm::cross(side, f);
    const float r = std::tan(math::radians(degrees)) * a, angle = b * math::kTau;
    return glm::normalize(f + (side * std::cos(angle) + up * std::sin(angle)) * r);
}

int Body::add(std::string name, PartKind kind, float health) {
    parts.push_back({std::move(name), kind, health, health, false});
    return static_cast<int>(parts.size()) - 1;
}

int Body::find(std::string_view name) const {
    for (size_t i = 0; i < parts.size(); ++i)
        if (parts[i].name == name) return static_cast<int>(i);
    return -1;
}

HitResult Body::hit(int index, float damage, float plateShare, const ShootingTuning& t) {
    HitResult r;
    if (dead() || index < 0 || index >= static_cast<int>(parts.size())) return r;
    BodyPart& p = parts[static_cast<size_t>(index)];
    r.kind = p.broken ? PartKind::Core : p.kind;
    float toCore = damage;
    if (r.kind == PartKind::Plate) {
        r.partDamage = damage * plateShare;
        p.health -= r.partDamage;
        toCore = 0.0f;
        if (p.health <= 1.0e-3f) p.broken = r.plateBroke = true;
    } else if (r.kind == PartKind::Weak) {
        toCore = damage * t.weakPoint;
    } else if (r.kind == PartKind::Part) {
        r.partDamage = damage;
        p.health -= damage;
        toCore = damage * t.partToCore;
        if (p.health <= 1.0e-3f) p.broken = r.partBroke = true;
    }
    r.damage = std::min(toCore, core);
    core -= toCore;
    if (core <= 1.0e-3f) {
        core = 0.0f;
        r.killed = true;
    }
    return r;
}

} // namespace wl

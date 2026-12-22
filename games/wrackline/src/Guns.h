#pragma once
// The guns in the player's hands (ammunition, rhythm, reloads, swapping, spread, recoil) and
// what a bullet does to a body made of plates, weak points and parts. No rendering, no world.
#include "PlayerMotor.h"
#include "Reload.h"

namespace wl {

// How the body affects the aim this step.
struct Stance {
    float speed = 0.0f;       // m/s along the ground
    float jogSpeed = 4.4f;
    bool airborne = false, crouched = false;
    bool gunLowered = false;  // swimming, on a high climb, rolling, bandaging
    float sinceSprint = 10.0f; // seconds since the hands were last busy: sprinting, rolling, bandaging
};

struct GunEvents {
    bool fired = false, dryClick = false;
    bool reloadStarted = false, magazineOut = false, shellIn = false, reloadDone = false;
    bool magazineFree = false, magazineIn = false, boltBack = false, boltHome = false; // the new reload only
    bool swapStarted = false, swapDone = false;
    int weapon = 0;
    int burstShot = 0; // 0 for the first shot of a burst
    float spread = 0.0f; // degrees, for this shot: what it was before the shot widened it
};

class GunRack {
public:
    explicit GunRack(const Tuning& t) : m_t(&t) { refill(); }
    void refill();

    GunEvents step(const PlayerInput& in, const Stance& stance, float dt);

    int current() const { return m_current; }
    int next() const { return m_next; }
    const WeaponTuning& weapon() const { return m_t->weapons[static_cast<size_t>(m_current)]; }
    int ammo(int w) const { return m_guns[static_cast<size_t>(w)].ammo; }
    int ammo() const { return ammo(m_current); }
    float aimBlend() const { return m_aim; }
    bool aiming() const { return m_aim > 0.5f; }
    bool reloading() const { return m_reloading; }
    float reloadProgress() const; // 0..1, 1 when not reloading
    ReloadView reloadView(float ahead = 0.0f) const; // for drawing it, `ahead` seconds after the last step
    bool swapping() const { return m_swap > 0.0f; }
    float swapProgress() const;   // 0..1, 1 when not swapping
    float sinceShot() const { return m_sinceShot; } // seconds
    float kick(float ahead = 0.0f) const; // 0..1, how far back the gun is, `ahead` seconds after the last step
    // Largest angle a bullet can leave the aim by, in degrees.
    float spread(const Stance& stance) const;

private:
    struct Gun {
        int ammo = 0;
        bool magazineOut = false;
        bool dry = false; // shot empty: nothing in the chamber either
        float reloadDone = 0.0f; // seconds of the reload already done, kept when it is interrupted
    };
    Gun& gun() { return m_guns[static_cast<size_t>(m_current)]; }
    float reloadTime() const;
    float beat(float ahead = 0.0f) const; // how far the reload is on its beats, 0..1
    void stopReload();

    const Tuning* m_t;
    std::array<Gun, kWeaponCount> m_guns{};
    int m_current = kHalyard, m_next = kHalyard;
    float m_aim = 0.0f, m_bloom = 0.0f, m_swap = 0.0f, m_sinceShot = 10.0f, m_fireBuffer = 0.0f;
    int m_cooldown = 0, m_burst = 0;
    bool m_reloading = false, m_shellFromEmpty = false;
    float m_reloadLength = 1.0f, m_reloadLeft = 0.0f; // m_reloadLeft: taken up again, what is still to do; else 0
    float m_wantsReload = 0.0f; // seconds a press of the key is still remembered
    int m_shells = 0;           // put in since this reload started
    bool m_dry = false, m_seated = false; // it started with the gun shot empty; the new magazine's rounds are in already
};

// Recoil turns the real aim. Feed it each shot; every frame it returns how far to turn.
class Recoil {
public:
    void shot(const WeaponTuning& w, int burstShot, float random01);
    // lookPitch: how far the player turned up (+) or down (-) this frame, degrees. Pulling
    // down against the climb is taken off what comes back by itself.
    // Returns degrees of (yaw, pitch) to add.
    vec2 update(const ShootingTuning& t, float lookPitch, bool triggerHeld, float dt);
    void clear() { *this = {}; }

private:
    vec2 m_pending{0.0f};  // still to be applied
    vec2 m_return{0.0f};   // still to come back
    float m_since = 10.0f, m_quiet = 0.2f;
};

// Damage of one bullet or pellet after flying `metres`.
float damageAt(const WeaponTuning& w, float metres);
// A random direction within `degrees` of `forward`, denser toward the middle.
vec3 spreadDirection(const vec3& forward, float degrees, float random01a, float random01b);

// --- Bodies -----------------------------------------------------------------------

enum class PartKind { Core, Plate, Weak, Part };

struct BodyPart {
    std::string name;
    PartKind kind = PartKind::Core;
    float health = 0.0f, maxHealth = 0.0f; // Plate and Part
    bool broken = false;
};

struct HitResult {
    PartKind kind = PartKind::Core;
    float damage = 0.0f;     // what the core lost
    float partDamage = 0.0f; // what the plate or part lost
    bool plateBroke = false, partBroke = false, killed = false;
};

struct Body {
    float core = 100.0f, maxCore = 100.0f;
    std::vector<BodyPart> parts;
    bool dead() const { return core <= 0.0f; }
    int add(std::string name, PartKind kind, float health = 0.0f);
    int find(std::string_view name) const; // -1: has none
    // A plate takes the whole hit, including the one that breaks it. A weak point multiplies.
    // A part loses health and passes a share on to the core. Anything broken counts as bare.
    HitResult hit(int part, float damage, float plateShare, const ShootingTuning& t);
};

} // namespace wl

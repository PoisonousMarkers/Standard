#pragma once
// A reload as it is seen and heard: when each thing happens, and what the gun, the hand and the magazine
// do about it. GunRack takes its sounds from the same beats PlayerModel takes its picture from, so the
// two can't drift apart. How long a reload takes and when it counts is not in here: that is GunRack's.
#include "GunKinds.h"

namespace wl {

// From here on the old magazine is out of the gun: a share of the reload's time.
inline constexpr float kMagazineOut = 0.4f;

// When things happen, in shares of the reload's time. Below zero: not with this gun.
struct ReloadBeats {
    float grip = 0.2f;    // the hand has the magazine
    float pull = 0.3f;    // it starts to move
    float stow = 0.56f;   // the old one is in the pouch
    float draw = 0.60f;   // the new one leaves it
    float up = 0.74f;     // it is under the gun
    float in = 0.80f;     // it clicks home
    float front = 0.94f;  // the hand is back at the front
    float reach = -1.0f, back = -1.0f; // the hand has the bolt; it is pulled back
    float slap = -1.0f;   // the hand is over the bolt again
    float home = -1.0f;   // the bolt or the slide runs forward
};
// `dry`: the gun was shot empty, so there is nothing in the chamber either.
const ReloadBeats& reloadBeats(int weapon, bool dry);
// Its bolt or slide stays back after the last shot.
inline bool staysOpen(int weapon) { return gunLike(weapon) != kHalyard; }

// What the reload is doing right now, for drawing it.
struct ReloadView {
    bool fresh = false;       // drawn the new way (ReloadTuning in Tuning.h)
    bool active = false;
    float at = 1.0f;          // 0..1 on the beats, or through the shell being put in
    float length = 2.2f;      // seconds
    bool dry = false;
    bool resumed = false;     // the old magazine was out already
    bool shells = false;      // one at a time
    int loaded = 0;           // shells put in so far
    std::array<bool, kWeaponCount> out{}, open{}; // each gun: without its magazine; with its action back
};

// The gun and the free hand at one moment.
struct ReloadPose {
    float work = 0.0f;                   // 1: the gun is held for working on, not for shooting
    vec3 shift{0.0f}, turn{0.0f};        // of the gun: metres; pitch, yaw and roll in radians, for the right shoulder
    float look = 0.0f, dig = 0.0f;       // the head looks at the gun; the shoulders follow the hand to the pouch
    float glance = 0.0f;                 // the head looks at the pouch
    enum Place { Front, Bolt, Magazine, Pouch, Port };
    Place from = Front, to = Front;      // the hand is on its way
    float way = 0.0f;                    // 0..1 between them
    float lift = 0.0f;                   // metres the hand is above the bolt
    float pulled = 0.0f, rock = 0.0f;    // the magazine: metres out of the gun, radians tipped
    float carried = 0.0f;                // 0 under the gun .. 1 in the pouch
    float inPouch = 0.0f;                // 1: out of sight
    float action = 0.0f;                 // 0 shut .. 1 back
};
// `carried`: the body carries the gun while it is worked on (the fluid way to move), at workplace(). Then
// `shift` and `turn` are only what the hands do to it there, and no moment of it is quite still.
ReloadPose reloadPose(const ReloadView& v, int weapon, bool carried = false);
// Seen from the middle of the shoulders, for the right one: where the gun's shoulder end is, then yaw, pitch and roll.
struct Workplace {
    vec3 at, turn;
};
const Workplace& workplace(int weapon);

} // namespace wl

#include "ReloadBody.h"
#include <span>

namespace wl {

namespace {

struct Key {
    float when;
    const ReloadBody* pose;
};

// What a gun is held like at each step. A gun is worked on high in front of the shoulder, its left side and
// its magazine turned to the eyes, and the body turns with it, so that the player sees it past the back.
struct Steps {
    ReloadBody look, grip, pull, pouch, meet, seat, end; // first look; hand on the magazine; out; new one; under the gun; home; back up
    ReloadBody reach, back, slap;                        // the bolt
};

const std::array<Steps, 3>& steps() {
    static const std::array<Steps, 3> all{{
        // As a rifle.
        {.look = {{0.22f, 0.00f, -0.20f}, {0.04f, 0.22f, -0.18f}, {-0.02f, -0.01f, -0.010f}, {0.02f, 0.22f, -0.02f}, {0.20f, -0.20f, 0.02f}, {0.25f, -1.0f, 0.10f}, {0.35f, -1.0f, 0.20f}, {0.10f, 0.05f, 0.10f}},
         .grip = {{0.25f, -0.01f, -0.25f}, {0.14f, 0.32f, -0.44f}, {-0.045f, -0.02f, -0.018f}, {0.05f, 0.42f, -0.05f}, {0.30f, -0.32f, 0.06f}, {0.30f, -1.0f, 0.05f}, {0.30f, -1.0f, 0.10f}, {0.14f, 0.02f, 0.22f}},
         .pull = {{0.26f, 0.01f, -0.23f}, {0.22f, 0.36f, -0.30f}, {-0.030f, -0.03f, -0.010f}, {0.02f, 0.36f, 0.02f}, {0.30f, -0.30f, 0.04f}, {0.32f, -1.0f, 0.08f}, {0.55f, -1.0f, 0.25f}, {0.16f, 0.06f, 0.02f}},
         .pouch = {{0.27f, -0.04f, -0.20f}, {0.02f, 0.26f, -0.12f}, {0.050f, -0.01f, -0.030f}, {0.13f, 0.02f, 0.13f}, {0.42f, 0.38f, 0.08f}, {0.36f, -1.0f, 0.15f}, {0.22f, -0.75f, 0.90f}, {0.10f, -0.10f, -0.10f}},
         .meet = {{0.24f, 0.01f, -0.27f}, {0.18f, 0.36f, -0.56f}, {-0.025f, 0.00f, -0.020f}, {0.09f, 0.44f, -0.05f}, {0.36f, -0.28f, 0.10f}, {0.28f, -1.0f, 0.05f}, {0.25f, -1.0f, 0.05f}, {0.14f, 0.00f, 0.26f}},
         .seat = {{0.25f, 0.04f, -0.24f}, {0.18f, 0.37f, -0.40f}, {-0.040f, -0.02f, -0.008f}, {0.01f, 0.40f, -0.06f}, {0.24f, -0.32f, 0.04f}, {0.30f, -1.0f, 0.08f}, {0.25f, -1.0f, 0.05f}, {0.18f, 0.08f, 0.22f}},
         .end = {{0.20f, -0.01f, -0.14f}, {0.05f, 0.12f, -0.10f}, {-0.010f, 0.01f, -0.006f}, {0.06f, 0.14f, 0.00f}, {0.06f, -0.04f, -0.02f}, {0.15f, -1.0f, 0.12f}, {0.35f, -1.0f, 0.20f}, {0.10f, 0.04f, 0.14f}},
         .reach = {{0.22f, -0.04f, -0.27f}, {0.21f, 0.17f, 0.10f}, {-0.035f, -0.02f, -0.014f}, {0.07f, 0.46f, -0.04f}, {0.30f, -0.24f, 0.08f}, {0.35f, -1.0f, 0.05f}, {0.80f, -0.6f, 0.05f}, {0.12f, 0.12f, 0.24f}},
         .back = {{0.24f, -0.01f, -0.22f}, {0.15f, 0.27f, 0.06f}, {-0.010f, -0.04f, -0.008f}, {0.00f, 0.34f, 0.03f}, {0.26f, -0.24f, 0.04f}, {0.35f, -1.0f, 0.10f}, {0.95f, -0.5f, 0.30f}, {0.16f, 0.10f, 0.00f}},
         .slap = {{0.22f, -0.03f, -0.25f}, {0.19f, 0.20f, 0.08f}, {-0.030f, 0.00f, -0.016f}, {0.08f, 0.40f, -0.03f}, {0.26f, -0.24f, 0.08f}, {0.32f, -1.0f, 0.05f}, {0.85f, -0.4f, 0.10f}, {0.12f, 0.20f, 0.20f}}},
        // As a shotgun: a drum, wide and heavy, rocked out of a gun that is held lower.
        {.look = {{0.23f, -0.02f, -0.16f}, {0.08f, 0.19f, -0.15f}, {-0.02f, -0.01f, -0.014f}, {0.03f, 0.22f, -0.02f}, {0.22f, -0.20f, 0.02f}, {0.25f, -1.0f, 0.15f}, {0.35f, -1.0f, 0.20f}, {0.08f, 0.02f, 0.10f}},
         .grip = {{0.26f, -0.03f, -0.19f}, {0.20f, 0.31f, -0.40f}, {-0.050f, -0.02f, -0.024f}, {0.07f, 0.44f, -0.06f}, {0.34f, -0.32f, 0.06f}, {0.32f, -1.0f, 0.10f}, {0.30f, -1.0f, 0.10f}, {0.12f, 0.00f, 0.24f}},
         .pull = {{0.28f, 0.01f, -0.15f}, {0.26f, 0.37f, -0.24f}, {-0.020f, -0.04f, -0.012f}, {-0.02f, 0.34f, 0.04f}, {0.34f, -0.30f, 0.04f}, {0.36f, -1.0f, 0.15f}, {0.60f, -1.0f, 0.25f}, {0.16f, 0.06f, 0.00f}},
         .pouch = {{0.28f, -0.06f, -0.13f}, {0.06f, 0.27f, -0.10f}, {0.060f, -0.01f, -0.040f}, {0.16f, 0.00f, 0.15f}, {0.44f, 0.38f, 0.08f}, {0.38f, -1.0f, 0.20f}, {0.26f, -0.75f, 0.90f}, {0.08f, -0.12f, -0.12f}},
         .meet = {{0.25f, 0.00f, -0.21f}, {0.24f, 0.36f, -0.52f}, {-0.020f, 0.00f, -0.028f}, {0.12f, 0.46f, -0.05f}, {0.38f, -0.28f, 0.10f}, {0.30f, -1.0f, 0.10f}, {0.28f, -1.0f, 0.05f}, {0.12f, 0.00f, 0.28f}},
         .seat = {{0.26f, 0.03f, -0.17f}, {0.24f, 0.38f, -0.36f}, {-0.050f, -0.03f, -0.010f}, {0.00f, 0.38f, -0.08f}, {0.26f, -0.32f, 0.04f}, {0.32f, -1.0f, 0.12f}, {0.28f, -1.0f, 0.05f}, {0.18f, 0.10f, 0.22f}},
         .end = {{0.20f, -0.01f, -0.10f}, {0.07f, 0.12f, -0.10f}, {-0.012f, 0.01f, -0.008f}, {0.06f, 0.14f, 0.00f}, {0.06f, -0.04f, -0.02f}, {0.15f, -1.0f, 0.12f}, {0.35f, -1.0f, 0.20f}, {0.10f, 0.04f, 0.14f}}},
        // As a pistol: up before the face, quick and small.
        {.look = {{0.17f, 0.02f, -0.18f}, {0.10f, 0.20f, -0.12f}, {-0.015f, 0.00f, -0.006f}, {0.02f, 0.14f, -0.01f}, {0.14f, -0.11f, 0.00f}, {0.35f, -1.0f, 0.15f}, {0.35f, -1.0f, 0.20f}, {0.06f, 0.04f, 0.08f}},
         .grip = {{0.17f, 0.04f, -0.20f}, {0.20f, 0.36f, -0.34f}, {-0.025f, -0.01f, -0.010f}, {0.04f, 0.26f, -0.03f}, {0.22f, -0.18f, 0.04f}, {0.40f, -1.0f, 0.10f}, {0.35f, -1.0f, 0.15f}, {0.08f, 0.02f, 0.14f}},
         .pull = {{0.18f, 0.06f, -0.20f}, {0.22f, 0.42f, -0.22f}, {-0.020f, -0.01f, -0.006f}, {0.02f, 0.24f, 0.01f}, {0.22f, -0.17f, 0.03f}, {0.42f, -1.0f, 0.10f}, {0.50f, -1.0f, 0.30f}, {0.10f, 0.02f, 0.02f}},
         .pouch = {{0.19f, 0.03f, -0.18f}, {0.12f, 0.30f, -0.14f}, {0.030f, 0.00f, -0.018f}, {0.08f, 0.04f, 0.08f}, {0.26f, 0.22f, 0.05f}, {0.45f, -1.0f, 0.15f}, {0.15f, -0.80f, 0.95f}, {0.08f, -0.08f, -0.08f}},
         .meet = {{0.16f, 0.05f, -0.22f}, {0.22f, 0.38f, -0.42f}, {-0.015f, 0.00f, -0.012f}, {0.06f, 0.28f, -0.03f}, {0.24f, -0.15f, 0.05f}, {0.40f, -1.0f, 0.10f}, {0.35f, -1.0f, 0.10f}, {0.08f, 0.00f, 0.16f}},
         .seat = {{0.17f, 0.08f, -0.21f}, {0.16f, 0.42f, -0.28f}, {-0.025f, -0.01f, -0.004f}, {0.01f, 0.24f, -0.04f}, {0.14f, -0.18f, 0.02f}, {0.40f, -1.0f, 0.10f}, {0.35f, -1.0f, 0.10f}, {0.12f, 0.06f, 0.14f}},
         .end = {{0.17f, 0.03f, -0.26f}, {0.05f, 0.12f, -0.08f}, {-0.008f, 0.01f, -0.004f}, {0.05f, 0.10f, 0.00f}, {0.04f, -0.02f, 0.00f}, {0.35f, -1.0f, 0.15f}, {0.35f, -1.0f, 0.20f}, {0.06f, 0.04f, 0.10f}}},
    }};
    return all;
}

// A curve through the keys, softly into the first and out of the last. It goes through each with the
// speed it needs for the next one, but not beyond it.
vec3 through(std::span<const Key> keys, vec3 ReloadBody::*part, float t) {
    const auto value = [&](size_t i) { return keys[i].pose->*part; };
    size_t i = 0;
    while (i + 2 < keys.size() && t >= keys[i + 1].when) ++i;
    const auto speed = [&](size_t k) {
        if (k == 0 || k + 1 >= keys.size()) return vec3(0.0f);
        const vec3 in = (value(k) - value(k - 1)) / std::max(keys[k].when - keys[k - 1].when, 1e-3f), out = (value(k + 1) - value(k)) / std::max(keys[k + 1].when - keys[k].when, 1e-3f);
        vec3 s;
        for (int a = 0; a < 3; ++a) s[a] = in[a] * out[a] <= 0.0f ? 0.0f : 2.0f * in[a] * out[a] / (in[a] + out[a]);
        return s;
    };
    const float h = std::max(keys[i + 1].when - keys[i].when, 1e-3f), u = math::saturate((t - keys[i].when) / h), v = 1.0f - u;
    return value(i) * (v * v * (1.0f + 2.0f * u)) + value(i + 1) * (u * u * (3.0f - 2.0f * u)) + (speed(i) * v - speed(i + 1) * u) * (u * v * h);
}

} // namespace

ReloadBody reloadBody(const ReloadView& v, int weapon) {
    const Steps& s = steps()[static_cast<size_t>(gunLike(weapon))];
    std::array<Key, 13> keys;
    size_t n = 0;
    ReloadBody haul;
    const auto add = [&](float when, const ReloadBody& pose) { keys[n++] = {when, &pose}; };
    if (v.shells) { // one at a time: a handful from the pouch, then the gun stays up and nods to each
        if (v.loaded > 0) add(0.0f, s.seat), add(0.45f, s.meet), add(1.0f, s.seat);
        else add(0.0f, s.look), add(0.45f, s.pouch), add(1.0f, s.seat);
    } else {
        const ReloadBeats& b = reloadBeats(weapon, v.dry);
        const bool bolt = b.reach >= 0.0f;
        add(0.0f, bolt ? s.reach : s.look);
        if (bolt) add(b.reach, s.reach), add(b.back, s.back);
        add(b.grip, s.grip);
        haul = s.grip; // the whole body gives a tug before it comes
        haul.at += vec3(-0.015f, -0.045f, 0.030f), haul.turn += vec3(0.05f, -0.13f, -0.12f), haul.hips += vec3(-0.020f, -0.015f, -0.022f), haul.chest += vec3(0.07f, 0.10f, -0.03f), haul.head += vec3(0.08f, -0.04f, 0.0f), haul.shoulders.y -= 0.10f;
        add(b.pull + 0.01f, haul);
        add(kMagazineOut + 0.02f, s.pull);
        add(0.5f * (b.stow + b.draw), s.pouch);
        add(b.up - 0.01f, s.meet);
        add(b.in + 0.03f, s.seat);
        if (b.slap >= 0.0f) add(b.slap, s.slap);
        if (b.home >= 0.0f) add(b.home + 0.02f, b.slap >= 0.0f ? s.back : s.seat);
        add(1.0f, s.end);
    }
    // How far each is ahead of the hands, seconds: hips, chest and eyes lead.
    static constexpr float kLeads[ReloadBody::kParts.size()] = {0.00f, 0.00f, 0.07f, 0.045f, 0.08f, 0.00f, 0.00f, 0.03f};
    ReloadBody out;
    for (size_t i = 0; i < ReloadBody::kParts.size(); ++i) out.*ReloadBody::kParts[i] = through({keys.data(), n}, ReloadBody::kParts[i], v.at + kLeads[i] / std::max(v.length, 0.1f));
    return out;
}

} // namespace wl

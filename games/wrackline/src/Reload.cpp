#include "Reload.h"

namespace wl {

namespace {

float smooth(float t) {
    t = math::saturate(t);
    return t * t * (3.0f - 2.0f * t);
}
float span(float t, float from, float to) { return math::saturate((t - from) / std::max(to - from, 1e-4f)); }
// From 0 to 1, setting off and arriving with these speeds.
float glide(float u, float off, float on) {
    u = math::saturate(u);
    return u * (off + u * (3.0f - 2.0f * off - on + u * (off + on - 2.0f)));
}
// The knock a gun gets, `s` seconds after it: up within 35 ms, then dying away.
float knock(float s) {
    constexpr float kRise = 0.035f;
    return s <= 0.0f ? 0.0f : s / kRise * std::exp(1.0f - s / kRise);
}

// How each gun is held while it is worked on, against the line of the shot. Turned out to the side it is on:
// from behind the shoulder, where the player looks from, the body would hide all of it. Not so far that it
// stands before the middle of the view.
struct Hold {
    vec3 shift, turn;
    float out, rock; // how far the magazine has to come out before it can go anywhere, and how much it tips on the way
    float weight;    // how hard knocks move it
};
// By gunLike(): as a rifle, as a shotgun, as a pistol.
constexpr std::array<Hold, 3> kHolds{{
    {{0.05f, -0.03f, 0.03f}, {0.42f, -0.28f, 0.60f}, 0.17f, 0.10f, 1.0f},
    {{0.04f, -0.06f, 0.08f}, {0.36f, -0.22f, 0.45f}, 0.18f, 0.35f, 1.1f},
    {{0.07f, 0.01f, 0.04f}, {0.40f, -0.12f, 0.40f}, 0.12f, 0.00f, 0.8f},
}};

// The same with the body carrying it: in front of the chest, its underside turned to the free hand and the eyes.
constexpr std::array<Workplace, 3> kPlaces{{
    {{0.31f, 0.05f, -0.15f}, {0.10f, 0.22f, -0.42f}},
    {{0.27f, -0.08f, -0.08f}, {0.26f, 0.26f, -0.55f}},
    {{0.13f, -0.02f, -0.13f}, {0.34f, 0.40f, -0.40f}},
}};
// What the hands do to it there: metres right, up and back; radians yaw to the left, pitch, roll to the left.
struct Move {
    vec3 shift, turn;
};
struct Handling {
    Move wait, bolt, meet; // while the free hand is at the pouch; while it works the bolt; towards the new magazine
    float knock;           // how hard it is thrown about
    float glance, dig;     // how much head and shoulders go along to the pouch
};
constexpr std::array<Handling, 3> kHandling{{
    {{{0.015f, -0.055f, 0.015f}, {0.07f, -0.20f, 0.24f}}, {{-0.03f, 0.03f, -0.02f}, {0.05f, -0.16f, 0.52f}}, {{0.0f, 0.030f, 0.0f}, {-0.03f, 0.07f, -0.16f}}, 1.0f, 1.0f, 1.0f},
    {{{0.010f, -0.040f, 0.030f}, {0.16f, -0.12f, 0.16f}}, {}, {{-0.01f, 0.045f, 0.0f}, {-0.06f, 0.09f, -0.20f}}, 1.35f, 0.8f, 1.15f},
    {{{0.005f, -0.030f, 0.020f}, {0.10f, -0.14f, 0.18f}}, {}, {{0.0f, 0.020f, 0.0f}, {-0.04f, 0.06f, -0.14f}}, 0.75f, 0.45f, 0.7f},
}};
void add(ReloadPose& p, const Move& m, float w) { p.shift += m.shift * w, p.turn += vec3(m.turn.y, m.turn.x, -m.turn.z) * w; }

} // namespace

const Workplace& workplace(int weapon) { return kPlaces[static_cast<size_t>(gunLike(weapon))]; }

const ReloadBeats& reloadBeats(int weapon, bool dry) {
    static const std::array<std::array<ReloadBeats, 2>, 3> beats = [] {
        std::array<std::array<ReloadBeats, 2>, 3> b{};
        // From empty the Halyard's bolt is locked back first and knocked shut at the end.
        b[kHalyard][1] = {.grip = 0.31f, .pull = 0.335f, .stow = 0.53f, .draw = 0.565f, .up = 0.685f, .in = 0.735f, .front = 0.96f,
                          .reach = 0.125f, .back = 0.19f, .slap = 0.835f, .home = 0.86f};
        b[kScupper][0] = {.grip = 0.16f, .pull = 0.29f, .stow = 0.56f, .draw = 0.60f, .up = 0.75f, .in = 0.815f, .front = 0.94f};
        b[kScupper][1] = b[kScupper][0], b[kScupper][1].home = 0.89f;
        b[kBodkin][0] = {.grip = 0.22f, .pull = 0.30f, .stow = 0.56f, .draw = 0.60f, .up = 0.74f, .in = 0.80f, .front = 0.95f};
        b[kBodkin][1] = b[kBodkin][0], b[kBodkin][1].home = 0.88f;
        return b;
    }();
    return beats[static_cast<size_t>(gunLike(weapon))][dry ? 1 : 0];
}

ReloadPose reloadPose(const ReloadView& v, int weapon, bool carried) {
    using P = ReloadPose;
    ReloadPose p;
    p.action = v.open[static_cast<size_t>(weapon)] ? 1.0f : 0.0f;
    if (!v.active) return p;
    const Hold& hold = kHolds[static_cast<size_t>(gunLike(weapon))];
    const float t = v.at;
    if (v.shells) {
        // The first one brings the gun over and fetches a handful; the others are in the hand already.
        const bool first = v.loaded == 0;
        p.work = first ? smooth(t / 0.45f) : 1.0f;
        if (first && t < 0.44f) p.from = P::Front, p.to = P::Pouch, p.way = glide(t / 0.40f, 0.0f, 0.0f);
        else if (first) p.from = P::Pouch, p.to = P::Port, p.way = glide(span(t, 0.46f, 1.0f), 0.0f, 0.4f);
        else p.from = P::Port, p.to = P::Magazine, p.way = 0.45f * std::sin(math::kPi * glide(t, 1.0f, 1.0f)); // back a little for the next
        p.dig = first ? smooth(t / 0.40f) * (1.0f - smooth(span(t, 0.46f, 0.9f))) : 0.0f;
        p.look = 0.8f * p.work;
        p.shift = hold.shift * p.work;
        p.turn = hold.turn * p.work;
        if (!first) p.shift.y += 0.006f * knock(t * v.length);
        if (carried) {
            p.shift -= hold.shift * p.work, p.turn -= hold.turn * p.work;
            add(p, kHandling[static_cast<size_t>(gunLike(weapon))].wait, p.dig);
            p.glance = 0.8f * p.dig, p.look *= 1.0f - 0.7f * p.dig;
        }
        return p;
    }

    const ReloadBeats& b = reloadBeats(weapon, v.dry);
    const auto since = [&](float beat) { return beat < 0.0f ? -1.0f : (t - beat) * v.length; }; // seconds
    p.work = smooth(t / (0.9f * std::min(b.grip, 0.20f))) * (1.0f - smooth(span(t, std::max(b.in, b.home) + 0.02f, 0.995f)));

    // --- The magazine ---
    constexpr float kPullEnds = 1.0f; // it leaves the gun moving, and the hand goes on with it
    if (t < kMagazineOut) p.pulled = v.resumed ? hold.out : hold.out * glide(span(t, b.pull, kMagazineOut), 0.0f, 1.0f + kPullEnds);
    else if (t < b.up) p.pulled = hold.out;
    else p.pulled = hold.out * (1.0f - glide(span(t, b.up, b.in), 0.6f, 1.6f));
    p.rock = hold.rock * smooth(p.pulled / hold.out);
    if (t < b.stow) p.carried = glide(span(t, kMagazineOut, b.stow), 1.0f, 0.0f);
    else p.carried = 1.0f - glide(span(t, b.draw, b.up), 0.0f, 0.5f);
    const float half = 0.5f * (b.stow + b.draw);
    p.inPouch = smooth(span(t, b.stow - 0.02f, half)) * (1.0f - smooth(span(t, half, b.draw + 0.02f)));

    // --- The hand ---
    const auto on = [&](P::Place from, P::Place to, float start, float end) { p.from = from, p.to = to, p.way = smooth(span(t, start, end)); };
    const bool bolt = b.reach >= 0.0f;
    if (bolt && t < b.reach) on(P::Front, P::Bolt, 0.02f, b.reach);
    else if (bolt && t < b.back + 0.01f) on(P::Bolt, P::Bolt, b.reach, b.back);
    else if (t < b.grip) on(bolt ? P::Bolt : P::Front, P::Magazine, bolt ? b.back + 0.01f : 0.02f, b.grip);
    else if (t < b.in + 0.01f) on(P::Magazine, P::Magazine, b.grip, b.in);
    else if (b.slap >= 0.0f && t < b.slap) on(P::Magazine, P::Bolt, b.in + 0.01f, b.slap);
    else if (b.slap >= 0.0f && t < b.home + 0.01f) on(P::Bolt, P::Bolt, b.slap, b.home);
    else on(b.slap >= 0.0f ? P::Bolt : P::Magazine, P::Front, (b.slap >= 0.0f ? b.home : b.in) + 0.01f, b.front);
    if (b.slap >= 0.0f) p.lift = 0.07f * smooth(span(t, b.in, b.slap)) * (1.0f - std::pow(span(t, b.slap, b.home), 2.0f)); // over it, and down on it

    // --- The action ---
    if (v.dry && b.home >= 0.0f) {
        const float shut = span(t, b.home - 0.02f / std::max(v.length, 0.1f), b.home); // a spring does that: 20 ms
        p.action = (bolt ? smooth(span(t, b.reach, b.back)) : 1.0f) * (1.0f - shut);
        if (v.resumed && t < b.home) p.action = 1.0f - shut;
    } else p.action = 0.0f;

    // --- The gun ---
    const float w = hold.weight;
    p.shift = hold.shift * p.work;
    p.turn = hold.turn * p.work;
    if (!v.resumed) {
        // It leans against the pull, and jumps when it lets go.
        const float pull = smooth(span(t, b.grip, b.pull)) * (1.0f - smooth(span(t, b.pull, kMagazineOut)));
        p.shift.y -= 0.024f * w * pull;
        p.turn.x -= 0.100f * w * pull;
        p.turn.z += 0.120f * w * pull;
        p.turn.x += 0.060f * w * knock(since(kMagazineOut));
        p.turn.z -= 0.050f * w * knock(since(kMagazineOut));
        p.shift.z += 0.016f * w * knock(since(b.back));
    }
    // While the hand is at the pouch the gun sinks a little and rolls open for the next one, then comes up to meet it.
    const float waits = smooth(span(t, kMagazineOut, b.stow)) * (1.0f - smooth(span(t, b.draw + 0.03f, b.up)));
    p.shift.y -= 0.018f * w * waits;
    p.turn.x += 0.070f * w * waits;
    p.turn.z += 0.110f * w * waits;
    const float meets = smooth(span(t, b.up - 0.03f, b.in)) * (1.0f - smooth(span(t, b.in, b.in + 0.05f)));
    p.turn.x -= 0.050f * w * meets;
    p.shift.y += 0.026f * w * knock(since(b.in));
    p.turn.x += 0.070f * w * knock(since(b.in));
    p.turn.z -= 0.090f * w * knock(since(b.in));
    p.shift.z -= 0.012f * w * knock(since(b.home));
    p.turn.x -= 0.030f * w * knock(since(b.home));

    // --- The rest of the body ---
    p.dig = p.carried;
    p.look = p.work * (1.0f - 0.65f * p.dig);
    if (!carried) return p;

    // --- The same, carried by the body ---
    const Handling& h = kHandling[static_cast<size_t>(gunLike(weapon))];
    const float k = h.knock;
    p.shift = p.turn = vec3(0.0f);
    // It sinks and turns away while the hand is off for the new magazine, and comes up to meet it.
    const float gone = smooth(span(t, kMagazineOut - 0.02f, b.stow)) * (1.0f - smooth(span(t, b.draw - 0.01f, b.up)));
    add(p, h.wait, gone);
    add(p, h.meet, smooth(span(t, b.draw + 0.04f, b.up)) * (1.0f - smooth(span(t, b.in, b.in + 0.10f))));
    // Its left side comes over to the hand on the bolt.
    if (bolt) add(p, h.bolt, smooth(span(t, 0.0f, b.reach)) * (1.0f - smooth(span(t, b.back, b.grip))) + smooth(span(t, b.in + 0.01f, b.slap)) * (1.0f - smooth(span(t, b.home, b.front))));
    // The hand sets on the magazine, and pulls: the gun goes with it, and jumps when it lets go.
    if (!v.resumed) {
        const float pull = smooth(span(t, b.grip, b.pull)) * (1.0f - smooth(span(t, kMagazineOut - 0.04f, kMagazineOut + 0.02f)));
        p.shift.y -= k * (0.022f * pull - 0.026f * knock(since(kMagazineOut)) + 0.008f * knock(since(b.grip)));
        p.turn.x += k * (-0.055f * pull + 0.060f * knock(since(kMagazineOut)));
        p.turn.z += k * (0.060f * pull - 0.050f * knock(since(kMagazineOut)));
        if (bolt) p.shift.z += 0.034f * knock(since(b.back)), p.turn.y -= 0.050f * knock(since(b.back)), p.turn.x += 0.035f * knock(since(b.back));
    }
    // It gives when the new one touches it, and is knocked up when that goes home.
    p.shift.y += k * (0.034f * knock(since(b.in)) - 0.010f * smooth(span(t, b.up - 0.02f, b.up + 0.01f)) * (1.0f - smooth(span(t, b.in - 0.02f, b.in))));
    p.turn.x += k * 0.085f * knock(since(b.in));
    p.turn.z -= k * 0.090f * knock(since(b.in));
    // The bolt runs home: forwards, and the muzzle dips.
    p.shift.z -= k * 0.030f * knock(since(b.home));
    p.turn.x -= k * 0.075f * knock(since(b.home));
    p.dig = h.dig * p.carried;
    p.glance = h.glance * p.work * smooth(span(t, kMagazineOut + 0.01f, b.stow)) * (1.0f - smooth(span(t, b.stow + 0.01f, b.up - 0.02f)));
    p.look = p.work * (1.0f - p.glance);
    return p;
}

} // namespace wl

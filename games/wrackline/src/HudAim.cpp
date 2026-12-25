#include "HudAim.h"
#include "HudHint.h"
#include "GunKinds.h"
#include <algorithm>
#include <cmath>
#include <utility>

namespace wl {

float conditionOf(const HudState::Target& t) { return math::saturate(t.core); }

namespace {

using namespace hud;

// What the aim of a gun looks like. The gap is always the real spread.
enum class Look {
    Rifle,   // four ticks
    Post,    // three, the lowest is long: for a gun that fires one at a time
    Heavy,   // ticks between brackets
    Ring,    // where the pellets go
    Pair,    // the same for a narrow cone: two pieces
    Pistol,  // two slanted ticks and a short one under them
    Quick,   // four short pieces of a ring
    Far,     // long level arms and a ladder under the middle
};
Look lookOf(int gun) {
    switch (gun) {
    case kHalyard: return Look::Rifle;
    case kScupper: return Look::Ring;
    case kBodkin: return Look::Pistol;
    default: break;
    }
    const std::string item = weaponItem(gun);
    if (item == "gaff") return Look::Post;
    if (item == "sprat") return Look::Quick;
    if (item == "longshore") return Look::Far;
    if (item == "windlass") return Look::Ring;
    if (item == "bollard") return Look::Pair;
    if (item == "donkey" || item == "keelson") return Look::Heavy;
    return isPistol(gun) ? Look::Pistol : Look::Rifle;
}

// The research's lives; a stronger mark takes the place of a weaker one.
struct MarkLook {
    int rank = 0;
    float life = 0.2f;
};
MarkLook lookOf(Mark m) {
    switch (m) {
    case Mark::Plate: return {1, 0.22f};
    case Mark::Hit: return {2, 0.20f};
    case Mark::Weak: return {3, 0.28f};
    case Mark::PlateBreak: return {4, 0.36f};
    case Mark::PartBreak: return {5, 0.40f};
    case Mark::Kill: return {6, 0.50f};
    default: return {};
    }
}

constexpr float kHurtLife = 1.6f, kHalfTurn = 0.5f * kTurn;
// Where you were hurt from: how much decides which of three marks, `less` steps smaller; half of what each covers, as in hud_aim.py.
int sizeOf(float damage, int less = 0) { return std::max((damage < 10.0f ? 0 : damage < 26.0f ? 1 : 2) - less, 0); }
float halfOf(float damage, int less = 0) {
    constexpr float kHalf[] = {18.0f, 29.0f, 40.0f};
    return math::radians(kHalf[sizeOf(damage, less)]);
}
constexpr vec4 kDark(0.02f, 0.025f, 0.03f, 0.74f);
// Who hunts you, unseen: how far from the aim their marks lie, outside those of where you were hurt; how many there are at most;
// within which angle two machines are one mark; seconds unseen until one counts, and m from which on it does.
constexpr float kSideRing = 276.0f, kOneSide = 0.42f, kUnseen = 0.4f, kHuntsNear = 70.0f, kFiresOn = 2.0f;
constexpr size_t kSides = 2;
float apart(float a, float b) { return std::remainder(b - a, kTurn); }
// "38 m", its unit smaller; all figures equally wide, so that it stands still while it counts.
float farWidth(HudInk& ink, float m, float points) {
    const std::string t = metres(m);
    const size_t gap = t.find(' ');
    return ink.figuresWidth(t.substr(0, gap), points, HudInk::Bold) + 0.18f * points + ink.measure(t.substr(gap + 1), 0.82f * points).x;
}
void farAway(HudInk& ink, float m, vec2 at, float points, vec4 colour) {
    const std::string t = metres(m);
    const size_t gap = t.find(' ');
    const float n = ink.figures(t.substr(0, gap), at, points, colour, HudInk::Left, HudInk::Bold);
    ink.line(t.substr(gap + 1), at + vec2(n + 0.18f * points, 0.06f * points), 0.82f * points, fade(colour, 0.8f));
}
float gone(float age, float life, float last) { return math::saturate((life - age) / std::max(last, 1e-3f)); }

// A stroke over the open world with a thin dark edge all round it.
void tick(HudInk& ink, vec2 a, vec2 b, vec4 colour, float thick = 2.0f) {
    const vec2 d = b - a, e = glm::length(d) > 0.01f ? glm::normalize(d) * 1.4f : vec2(0.0f);
    ink.stroke(a - e, b + e, fade(kDark, colour.a), thick + 2.8f, 1.0f);
    ink.stroke(a, b, colour, thick);
}
void ringPiece(HudInk& ink, vec2 centre, float radius, float at, float half, vec4 colour, float thick) {
    ink.arc(centre, radius, at - half - 1.2f / radius, at + half + 1.2f / radius, fade(kDark, colour.a), thick + 2.4f);
    ink.arc(centre, radius, at - half, at + half, colour, thick);
}
} // namespace

void HudAim::start(const HudState& s) {
    *this = {};
    m = s;
    m_spread = s.spreadPixels;
}

void HudAim::mark(Mark k) {
    const MarkLook next = lookOf(k), now = lookOf(m_did.mark);
    if (next.rank == 0) return;
    if (m_did.age < 0.6f * now.life && next.rank < now.rank) return;
    // The same one again only holds: automatic fire doesn't flicker.
    m_did.age = k == m_did.mark && m_did.age < now.life ? std::min(m_did.age, 0.05f) : 0.0f;
    m_did.mark = k;
}

void HudAim::hurt(float angle, float damage, VestTook vest) {
    for (Hurt& h : m_hurts) // one burst from one gun is one mark that grows
        if (h.vest == vest && std::abs(apart(h.angle, angle)) < 0.20f && h.age < 0.5f) {
            h.damage += damage, h.angle = angle, h.age = std::min(h.age, 0.10f);
            damage = 0.0f;
        }
    if (damage > 0.0f)
        for (Hurt& h : m_hurts) // an earlier one from there makes room
            if (std::abs(apart(h.angle, angle)) < 0.35f) h.age = std::max(h.age, 0.9f * kHurtLife);
    if (damage > 0.0f) {
        Hurt now{angle, damage, 0.0f, vest};
        if (std::any_of(m_hurts.begin(), m_hurts.end(), [&](const Hurt& h) { return h.age < 0.8f * kHurtLife && std::abs(apart(h.angle, angle)) < halfOf(h.damage, h.room) + halfOf(damage) - 0.09f; })) now.room = 1; // or it would lie on the other
        m_hurts.push_back(now);
    }
    if (m_hurts.size() > 6) m_hurts.erase(m_hurts.begin());
    if (vest != kVestAll) m_flash = std::min(m_flash + 0.45f + damage / 40.0f, 1.0f);
}

void HudAim::turned(float by) {
    for (Hurt& h : m_hurts) h.angle -= by;
    for (Side& o : m_sides) o.angle -= by;
    for (Hunter& h : m_hunters) h.angle -= by;
}

void HudAim::update(const HudState& s, float dt) {
    if (s.weapon != m.weapon) m_empty = 0.0f, m_low = 10.0f;
    const bool low = s.ammo * 4 <= s.magazine, was = m.ammo * 4 <= m.magazine;
    m_low = low && !was ? 0.0f : m_low + dt;
    m_empty = s.ammo == 0 && s.reload >= 1.0f && s.swap >= 1.0f ? m_empty + dt : s.ammo == 0 && s.weapon == m.weapon && m_busy < 1.0f ? m_empty : 0.0f; // held while it goes
    // A shot opens the gap at once; it closes slower.
    m_spread = math::damp(m_spread, s.spreadPixels, s.spreadPixels > m_spread ? 38.0f : 16.0f, dt);
    m_aimed = math::damp(m_aimed, s.aimBlend, 22.0f, dt);
    m_on = math::damp(m_on, s.onRobot ? 1.0f : 0.0f, 20.0f, dt);
    m_weak = math::damp(m_weak, s.onWeak ? 1.0f : 0.0f, 30.0f, dt);
    m_weakFor = s.onWeak && s.target ? 0.0f : m_weakFor + dt; // on its plate it stays a moment: hands shake
    m_sign = math::damp(m_sign, m_weakFor < 0.25f ? 1.0f : 0.0f, m_weakFor < 0.25f ? 30.0f : 12.0f, dt);
    const auto held = [&](Words& w, const std::string& now) { // words come and go softly, the last stay while they go
        if (!now.empty()) w.text = now;
        w.shown = math::saturate(w.shown + (now.empty() ? -dt : dt) / 0.10f);
    };
    held(m_line, s.atDot), held(m_doing, s.doing);
    if (!s.atDot.empty()) m_works = math::damp(m_works, s.dotWorks ? 1.0f : 0.0f, 22.0f, dt);
    m_blocked = math::damp(m_blocked, s.blocked ? 1.0f : 0.0f, 20.0f, dt);
    const bool hands = s.bandage < 1.0f || s.stim < 1.0f;
    const bool changing = s.reload < 1.0f || s.swap < 1.0f; // the ring comes and goes softly, and goes full
    m_busy = math::saturate(m_busy + (changing ? dt : -dt) / 0.10f);
    m_busyShare = changing ? math::saturate(s.reload < 1.0f ? s.reload : s.swap) : 1.0f;
    m_there = math::damp(m_there, s.showAim && !hands ? 1.0f : 0.0f, 18.0f, dt);
    m_tended = math::saturate(m_tended + (hands ? dt : -dt) / 0.14f);
    // What it says is a round number; between two it would only shake.
    m_metres = s.aimMetres < 0.0f ? -1.0f : m_metres < 0.0f || std::abs(s.aimMetres - m_metres) > 0.75f ? s.aimMetres : m_metres;

    // It comes when the aim has rested on a machine for a moment, and stays when it slips off for one.
    const bool on = s.target && s.aimBlend > 0.4f && s.showAim;
    const bool other = on && s.target->id != m_target.id;
    m_targetOn = on ? m_targetOn + dt : std::max(m_targetOn - 2.0f * dt, 0.0f);
    if (m_targetOn > 0.4f) m_targetOn = 0.4f;
    if (other && m_targetShown > 0.0f && m_targetOff < 0.15f) m_targetOff += dt; // the old one first
    else if (on && m_targetOn > 0.15f) {
        std::vector<float> was;
        const float core = other ? s.target->core : std::max(s.target->core, m_target.core - 2.5f * dt); // it runs down, it doesn't jump
        if (other) m_targetShown = std::min(m_targetShown, 0.35f), m_weakFor = 10.0f, m_sign = 0.0f; // another plate, not the old one changed
        if (!other)
            for (const auto& p : m_target.pieces) was.push_back(p.left);
        const float far = other || std::abs(m_target.metres - s.target->metres) > 0.75f ? s.target->metres : m_target.metres;
        m_target = *s.target, m_target.metres = far, m_target.core = core;
        for (size_t i = 0; i < std::min(was.size(), m_target.pieces.size()); ++i) m_target.pieces[i].left = was[i] - math::clamp(was[i] - m_target.pieces[i].left, 0.0f, 2.5f * dt);
        m_targetOff = 0.0f;
    } else if (!on) m_targetOff += dt;
    const bool stays = m_target.id >= 0 && m_targetOff < (m_did.mark == Mark::Kill && m_did.age < 1.0f ? 0.4f : 1.0f) && s.aimBlend > 0.2f && s.showAim;
    m_targetShown = math::saturate(m_targetShown + (stays ? dt / 0.10f : -dt / 0.20f));

    if (m_did.age < 10.0f) m_did.age += dt;
    for (Hurt& h : m_hurts) h.age += dt;
    std::erase_if(m_hurts, [](const Hurt& h) { return h.age >= kHurtLife; });
    m_flash = std::max(m_flash - dt / 0.35f, 0.0f);
    const float share = s.health / std::max(s.maxHealth, 1.0f), near = s.alive ? math::saturate((kLowHealth + 0.01f - share) / 0.22f) : 0.0f;
    m_nearAge = near > 0.0f && share <= 0.25f ? m_nearAge + dt : 0.0f;
    m_near = math::damp(m_near, near, near > m_near ? 9.0f : 4.0f, dt);
    const HudState before = std::exchange(m, s);
    if (hands) return watch(dt);
    m.bandage = before.bandage, m.stim = before.stim; // what is shown while it goes
    watch(dt);
}

void HudAim::watch(float dt) {
    for (Hunter& h : m_hunters) h.there = false;
    for (const HudState::Watcher& w : m.watchers) {
        if (w.mood != Mood::Hostile) continue; // who only looks or listens is on the compass
        Hunter* found = nullptr; // where nobody says which is which it is the one of its kind that was nearest to there
        for (Hunter& h : m_hunters)
            if (!h.there && h.w.id == w.id && (w.id >= 0 || (h.w.kind == w.kind && std::abs(apart(h.angle, w.angle)) < 0.6f)) && (!found || std::abs(apart(h.angle, w.angle)) < std::abs(apart(found->angle, w.angle)))) found = &h;
        if (!found) found = &m_hunters.emplace_back();
        found->w = w;
        found->angle = w.angle;
        found->there = true;
        found->soon = w.warning ? kFiresOn : std::max(found->soon - dt, 0.0f);
        // Not for every post it walks behind. One that is about to fire is told of sooner.
        found->unseen = std::clamp(found->unseen + (w.inView ? -2.0f : w.warning ? 4.0f : 1.0f) * dt, 0.0f, kUnseen);
        if (found->unseen >= kUnseen) found->hidden = true;
        if (found->unseen <= 0.0f) found->hidden = false;
    }
    std::erase_if(m_hunters, [](const Hunter& h) { return !h.there; });

    // At most two, and one for each direction: the nearest, but first who is about to fire. Who is told of stays for longer.
    const auto told = [&](const Hunter& h) { return h.w.id >= 0 && std::any_of(m_sides.begin(), m_sides.end(), [&](const Side& o) { return o.there && o.id == h.w.id; }); };
    const auto rank = [&](const Hunter& h) { return h.w.metres - (told(h) ? 12.0f : 0.0f) - (h.soon > 0.0f ? 1000.0f : 0.0f); };
    std::vector<std::pair<float, const Hunter*>> all;
    for (const Hunter& h : m_hunters)
        if (h.hidden && (h.soon > 0.0f || h.w.metres < kHuntsNear + (told(h) ? 8.0f : 0.0f))) all.push_back({rank(h), &h});
    std::stable_sort(all.begin(), all.end(), [](const auto& a, const auto& b) { return a.first < b.first; });
    std::vector<const Hunter*> chosen;
    for (const auto& [r, h] : all)
        if (chosen.size() < kSides && std::none_of(chosen.begin(), chosen.end(), [&](const Hunter* c) { return std::abs(apart(c->angle, h->angle)) < kOneSide; })) chosen.push_back(h);

    for (Side& o : m_sides) o.there = false;
    for (const Hunter* h : chosen) {
        Side* side = nullptr;
        for (Side& o : m_sides)
            if (!o.there && std::abs(apart(o.angle, h->angle)) < 1.5f * kOneSide && (!side || std::abs(apart(o.angle, h->angle)) < std::abs(apart(side->angle, h->angle)))) side = &o;
        if (!side && m_sides.size() >= kSides) continue; // one goes before the next comes
        if (!side) side = &m_sides.emplace_back(Side{.angle = h->angle});
        side->there = true;
        side->id = h->w.id;
        side->angle += apart(side->angle, h->angle) * (1.0f - std::exp(-9.0f * dt));
        side->fires = math::damp(side->fires, h->w.warning ? 1.0f : 0.0f, h->w.warning ? 12.0f : 2.5f, dt); // it doesn't beat with every burst
    }
    for (Side& o : m_sides) o.shown = math::saturate(o.shown + (o.there ? dt / 0.20f : -dt / 0.35f));
    std::erase_if(m_sides, [](const Side& o) { return !o.there && o.shown <= 0.0f; });
}

void HudAim::draw(HudInk& ink) const {
    const vec2 middle = ink.size * 0.5f;
    edges(ink);
    sides(ink, middle);
    hurts(ink, middle);
    if (m_there > 0.01f) aim(ink, middle);
    else if (m.gadgetDot) {
        ink.box(middle - vec2(4.0f), vec2(8.0f), fade(kDark, 1.0f), 4.0f);
        ink.box(middle - vec2(2.5f), vec2(5.0f), kWhite, 2.5f);
        ringPiece(ink, middle, 15.0f, 0.0f, kHalfTurn, fade(kWhite, 0.7f), 1.5f);
    }
    if (m_line.shown > 0.0f || m.linePulls > 0.0f) lineGun(ink, middle);
    if (m_targetShown > 0.01f) target(ink, middle);
    did(ink, middle);
    if (m_tended > 0.0f) tending(ink, middle);
    if (m_doing.shown > 0.0f) doing(ink);
}

// --- The aim ----------------------------------------------------------------------------------

void HudAim::aim(HudInk& ink, vec2 at) const {
    const float before = std::exchange(ink.alpha, ink.alpha * m_there);
    const float out = std::max(m_spread / ink.k, math::lerp(5.0f, 10.0f, m_on)), busyNow = math::lerp(1.0f, 0.35f, m_busy);
    const vec4 light = fade(kWhite, busyNow * math::lerp(0.95f, 0.40f, m_blocked)), quiet = fade(light, 0.75f);
    const float a = m_aimed;
    const Look look = lookOf(m.weapon);
    const float n = math::lerp(11.0f, 7.0f, a); // hip: longer, as they stand further out
    const auto ray = [&](vec2 d, float from, float length, vec4 colour, float thick = 2.0f) { tick(ink, at + d * from, at + d * (from + length), colour, thick); };
    switch (look) {
    case Look::Rifle:
        for (const vec2 d : {vec2(1, 0), vec2(-1, 0), vec2(0, 1)}) ray(d, out, n, light);
        ray({0, -1}, out, 0.6f * n, quiet);
        break;
    case Look::Post:
        for (const vec2 d : {vec2(1, 0), vec2(-1, 0)}) ray(d, out + 2.0f, 1.3f * n, light);
        ray({0, 1}, out, 2.0f * n, light, 2.5f);
        break;
    case Look::Heavy: {
        for (const vec2 d : {vec2(1, 0), vec2(-1, 0)}) ray(d, out, n, light);
        const float r = out + n + 5.0f, h = math::lerp(13.0f, 10.0f, a), in = 5.0f;
        for (const float s : {1.0f, -1.0f}) {
            const vec2 c = at + vec2(s * r, 0.0f);
            tick(ink, c - vec2(0.0f, h), c + vec2(0.0f, h), light);
            for (const float v : {1.0f, -1.0f}) {
                ink.stroke(c + vec2(-s * 1.0f, v * h), c + vec2(-s * (in + 1.4f), v * h), fade(kDark, light.a), 4.8f);
                ink.stroke(c + vec2(s * 1.0f, v * h), c + vec2(-s * in, v * h), light, 2.0f);
            }
        }
        ray({0, 1}, out, 0.7f * n, quiet);
        break;
    }
    case Look::Ring: {
        const float r = std::max(out, 16.0f);
        const int pieces = weaponItem(m.weapon) == std::string("windlass") ? 6 : 4;
        for (int i = 0; i < pieces; ++i) ringPiece(ink, at, r, kTurn * (static_cast<float>(i) + 0.5f) / static_cast<float>(pieces), kHalfTurn / static_cast<float>(pieces) - 7.0f / r, light, 2.0f);
        if (pieces == 4)
            for (const vec2 d : {vec2(1, 0), vec2(-1, 0), vec2(0, 1), vec2(0, -1)}) ray(d, r - 3.0f, 6.0f, quiet, 1.6f);
        break;
    }
    case Look::Pair: {
        const float r = std::max(out, 14.0f);
        for (const float s : {0.25f, 0.75f}) ringPiece(ink, at, r, s * kTurn, 0.62f, light, 2.5f);
        ray({0, 1}, r, 0.8f * n, quiet);
        break;
    }
    case Look::Pistol:
        for (const float s : {1.0f, -1.0f}) {
            const vec2 c = at + vec2(s * (out + 2.0f), 0.0f);
            ink.stroke(c + vec2(s * 0.5f, 0.0f), c + vec2(s * -3.1f, 7.2f), fade(kDark, light.a), 4.8f);
            tick(ink, c, c + vec2(s * n, 0.0f), light);
            ink.stroke(c + vec2(s * 0.5f, 0.0f), c + vec2(s * -2.5f, 6.0f), light, 2.0f);
        }
        ray({0, 1}, out + 5.0f, 0.55f * n, quiet);
        break;
    case Look::Quick: {
        const float r = std::max(out, math::lerp(10.0f, 14.0f, m_on)); // clear of the ring on a machine
        for (int i = 0; i < 4; ++i) ringPiece(ink, at, r, kTurn * (static_cast<float>(i) + 0.5f) / 4.0f, 0.36f, light, 2.0f);
        for (const vec2 d : {vec2(1, 0), vec2(-1, 0)}) ray(d, r + 2.0f, 5.0f, quiet, 1.6f);
        break;
    }
    case Look::Far: {
        for (const vec2 d : {vec2(1, 0), vec2(-1, 0)}) {
            ray(d, out, 14.0f, light);
            tick(ink, at + d * (out + 17.0f), at + d * (out + 17.0f + 20.0f * a), fade(quiet, a), 1.4f);
        }
        ray({0, -1}, out, 0.6f * n, quiet);
        ink.stroke(at + vec2(0.0f, out - 1.4f), at + vec2(0.0f, out + 13.4f + 36.0f * a), fade(kDark, light.a), 4.4f);
        for (int i = 1; i <= 3 && a > 0.3f; ++i) {
            const float y = out + 12.0f * static_cast<float>(i) + 2.0f, w = 8.4f - 1.5f * static_cast<float>(i);
            ink.stroke(at + vec2(-w, y), at + vec2(w, y), fade(kDark, a * light.a), 4.4f);
        }
        ink.stroke(at + vec2(0.0f, out), at + vec2(0.0f, out + 12.0f + 36.0f * a), light, 1.6f);
        for (int i = 1; i <= 3 && a > 0.3f; ++i) { // a ladder without numbers: it helps to come back to the same spot
            const float y = out + 12.0f * static_cast<float>(i) + 2.0f, w = 7.0f - 1.5f * static_cast<float>(i);
            ink.stroke(at + vec2(-w, y), at + vec2(w, y), fade(light, a), 1.6f);
        }
        break;
    }
    }

    // The point itself. On a machine it gets a ring; over a weak point ring and point are amber.
    const vec4 point = glm::mix(kWhite, kAmber, m_weak);
    const bool under = m_did.mark == Mark::Kill && m_did.age < lookOf(Mark::Kill).life; // the cross takes its place
    if (m_on > 0.02f && !under) {
        const float r = math::lerp(12.0f, 6.2f, m_on);
        ringPiece(ink, at, r, 0.0f, kHalfTurn, fade(point, m_on * busyNow * math::lerp(0.85f, 1.0f, m_weak)), 1.5f + 0.7f * m_weak);
    }
    const float r = math::lerp(1.9f, 2.4f, std::max(a, m_weak));
    ink.box(at - vec2(r + 1.2f), vec2(2.0f * r + 2.4f), fade(kDark, busyNow), r + 1.2f);
    ink.box(at - vec2(r), vec2(2.0f * r), fade(point, math::lerp(1.0f, 0.5f, m_blocked)), r);

    if (m_blocked > 0.02f) { // the shot would end here
        const vec2 b = m.blockedAt / ink.k;
        const vec4 c = fade(kWhite, m_blocked);
        const float s = 10.0f + 6.0f * (1.0f - m_blocked);
        ink.arc(b, s, 0.0f, kTurn, fade(kDark, m_blocked), 5.0f);
        ink.stroke(b + s * vec2(-0.707f, 0.707f), b + s * vec2(0.707f, -0.707f), fade(kDark, m_blocked), 5.0f);
        ink.arc(b, s, 0.0f, kTurn, c, 2.4f);
        ink.stroke(b + s * vec2(-0.707f, 0.707f), b + s * vec2(0.707f, -0.707f), c, 2.4f);
    }
    const float all = ink.alpha;
    if (m_busy > 0.01f) ink.alpha = all * m_busy, busy(ink, at);
    if (m_busy < 0.99f) ink.alpha = all * (1.0f - m_busy), beside(ink, at, out);
    ink.alpha = before;
}

// Few rounds left are one number, and how far it is to what you aim at; for a machine its plate says that.
void HudAim::beside(HudInk& ink, vec2 at, float out) const {
    const float x = std::max(out + 24.0f, 48.0f);
    if (m.ammo * 4 <= m.magazine && m.magazine > 0) { // turned over: dark on pale
        const std::string n = std::to_string(m.ammo);
        const float w = std::max(ink.figuresWidth(n, 21.0f), 14.0f) + 14.0f, pulse = m.ammo == 0 ? HudInk::pulses(m_empty) : 1.0f, in = ease(m_low / 0.15f);
        const vec2 c = at + vec2(x + 6.0f * (1.0f - in), -13.0f);
        const float before = std::exchange(ink.alpha, ink.alpha * in);
        ink.ceramic(c, {w, 26.0f}, vec4(1.0f, 1.0f, 1.0f, 0.45f + 0.55f * pulse));
        ink.figures(n, c + vec2(0.5f * w, 13.0f), 21.0f, kInk, HudInk::Middle);
        if (m.ammo == 0 && m_empty > 0.25f) {
            const float now = ease((m_empty - 0.25f) / 0.15f);
            ink.alpha *= now;
            const vec2 under = at + vec2(0.0f, std::max(out + 40.0f, 74.0f) + 44.0f * m_targetShown);
            if (m.reserve == 0) {
                const vec2 e = ink.measure("No rounds left", 21.0f);
                ink.plate(under - vec2(0.5f * e.x + 14.0f, 2.0f), {e.x + 28.0f, 34.0f});
                ink.line("No rounds left", under + vec2(0.0f, 15.0f), 21.0f, kWhite, HudInk::Middle);
            } else {
                const float word = ink.measure("Reload", 21.0f, HudInk::Bold).x, all = 28.0f + 10.0f + word;
                ink.plate(under - vec2(0.5f * all + 10.0f, 4.0f), {all + 24.0f, 38.0f});
                ink.key(m.keys.reload, under + vec2(-0.5f * all, 1.0f), 28.0f);
                ink.line("Reload", under + vec2(-0.5f * all + 38.0f, 15.0f), 21.0f, kWhite, HudInk::Left, HudInk::Bold);
            }
        }
        ink.alpha = before;
    }
    if (const float a = m_aimed * (1.0f - m_targetShown); a > 0.05f && m_metres >= 0.0f) {
        const vec2 c = at + vec2(x, 26.0f);
        const float w = farWidth(ink, m_metres, 18.0f);
        ink.box(c, {w + 11.0f, 21.0f}, fade(kDark, 0.85f * a), 2.0f);
        farAway(ink, m_metres, c + vec2(5.5f, 10.5f), 18.0f, fade(kWhite, a));
    }
}

// The machine you aim at: its name and how far. The red bar is its condition: what its core can still take.
// Over it lies its armour, a tile for each plate, and where one is off the slot is empty. The square at the end is its weak
// point: quiet, and full of amber while a shot would hit it or just did.
void HudAim::target(HudInk& ink, vec2 middle) const {
    const HudState::Target& t = m_target;
    const float in = ease(m_targetShown), before = std::exchange(ink.alpha, ink.alpha * in);
    std::vector<const HudState::Target::Piece*> plates;
    for (const auto& p : t.pieces)
        if (p.plate) plates.push_back(&p);
    const float parts = 1.0f, works = conditionOf(t); // the bar is its core: wheels and guns can all be whole on one that is nearly dead
    constexpr float kEdge = 13.0f, kTiles = 12.0f, kBar = 8.0f;
    const float name = ink.measure(t.name, 20.0f, HudInk::Bold).x, far = farWidth(ink, t.metres, 19.0f), sign = t.weak ? 28.0f : 0.0f;
    const vec2 e(std::max({name + far + 46.0f, 184.0f, 2.0f * kEdge + sign + 18.0f * static_cast<float>(plates.size())}), 32.0f + (plates.empty() ? 0.0f : kTiles + 3.0f) + kBar + 3.0f + 8.0f);
    const float gap = std::max(m_spread / ink.k + 26.0f, 52.0f);
    const vec2 at = middle + vec2(std::min(gap, 150.0f) + 8.0f * (1.0f - in), 24.0f);
    ink.sliced("hud/aim_tag.png", 40.0f, 0.42f, at, e, vec4(1.0f), kGraphite);
    ink.line(t.name, at + vec2(kEdge, 17.0f), 20.0f, kWhite, HudInk::Left, HudInk::Bold);
    farAway(ink, t.metres, at + vec2(e.x - kEdge - far, 17.0f), 19.0f, kSoft);
    const float x = at.x + kEdge, wide = e.x - 2.0f * kEdge - sign, top = at.y + 32.0f;
    float y = top;
    if (!plates.empty()) {
        const float step = (wide + 3.0f) / static_cast<float>(plates.size());
        const auto tile = [&](size_t i, float share, vec4 tint) { ink.sliced("hud/aim_armour.png", 14.0f, 0.30f, {x + step * static_cast<float>(i), y}, {std::max((step - 3.0f) * share, 4.0f), kTiles}, tint, tint); };
        for (size_t i = 0; i < plates.size(); ++i) {
            tile(i, 1.0f, vec4(0.20f, 0.23f, 0.25f, 1.0f));
            if (plates[i]->left > 0.0f) tile(i, plates[i]->left, plates[i]->aimed ? vec4(1.0f) : vec4(0.80f, 0.80f, 0.80f, 1.0f));
        }
        y += kTiles + 3.0f;
    }
    if (parts > 0.0f) {
        ink.crisp({x, y}, {wide, kBar}, fade(kRed, 0.24f));
        if (works > 0.0f) ink.crisp({x, y}, {std::max(wide * works / parts, 2.0f), kBar}, kRed);
        y += kBar + 3.0f;
    }
    if (t.weak) {
        const float struck = m_did.mark == Mark::Weak ? 1.0f - math::saturate((m_did.age - 0.35f) / 0.15f) : 0.0f, lit = std::max(m_sign, struck);
        const vec2 c(at.x + e.x - kEdge - 9.0f, 0.5f * (top + y - 3.0f));
        const auto square = [&](float r, vec4 colour) { ink.stroke(c - vec2(0.5f * r), c + vec2(0.5f * r), colour, 1.41421356f * r); }; // r: to its corners
        square(9.0f, glm::mix(vec4(0.42f, 0.46f, 0.48f, 1.0f), kAmber, lit));
        square(6.2f, glm::mix(kGraphite, kAmber, lit));
    }
    ink.alpha = before;
}

// The line gun: a hook with three claws in place of a gun's aim, and what it would do there. While the winch pulls, a
// ring that fills round the machine you hold.
void HudAim::lineGun(HudInk& ink, vec2 at) const {
    if (m.linePulls > 0.0f) {
        const float r = 27.0f, share = math::saturate(m.linePulls);
        ink.arc(at, r, 0.0f, kTurn, fade(kDark, 0.9f), 8.5f);
        ink.arc(at, r, 0.0f, kTurn, fade(kWhite, 0.24f), 4.0f);
        ink.arc(at, r, 0.0f, kTurn * share, kWhite, 4.5f);
        const vec2 d = toward(kTurn * share);
        tick(ink, at + d * (r - 7.0f), at + d * (r + 7.0f), kWhite, 2.4f);
    }
    if (m_line.shown <= 0.0f) return;
    const float before = std::exchange(ink.alpha, ink.alpha * m_line.shown);
    const std::string& says = m_line.text;
    const bool works = m_works > 0.5f;
    const vec4 c = glm::mix(fade(kSoft, 0.85f), kWhite, m_works); // it closes on what it can hold
    const float r = math::lerp(20.0f, 15.0f, m_works), half = 0.62f;
    for (const bool under : {true, false})
        for (const float a : {0.0f, 1.0f / 3.0f, 2.0f / 3.0f}) { // each claw lies on a ring and bends in at one end
            const float mid = a * kTurn, end = mid + half, more = under ? 1.4f : 0.0f;
            const vec2 tip = toward(end);
            ink.arc(at, r, mid - half - more / r, end + 0.8f / r, under ? kDark : c, under ? 5.4f : 2.6f);
            ink.stroke(at + tip * (r + 1.0f), at + toward(end + 0.10f) * (r - 7.5f - more), under ? kDark : c, under ? 5.4f : 2.6f, 1.0f);
        }
    ink.box(at - vec2(3.4f), vec2(6.8f), kDark, 3.4f);
    ink.box(at - vec2(2.2f), vec2(4.4f), c, 2.2f);
    const float w = ink.measure(says, 21.0f, works ? HudInk::Bold : HudInk::Plain).x;
    const vec2 p = at + vec2(36.0f, -18.0f);
    ink.plate(p, {w + 28.0f, 36.0f});
    ink.line(says, p + vec2(14.0f, 18.0f), 21.0f, works ? kWhite : kSoft, HudInk::Left, works ? HudInk::Bold : HudInk::Plain);
    ink.alpha = before;
}

void HudAim::busy(HudInk& ink, vec2 at) const {
    const float ring = 30.0f;
    ink.arc(at, ring, 0.0f, kTurn, fade(kDark, 0.80f), 7.0f);
    ink.arc(at, ring, 0.0f, kTurn, fade(kWhite, 0.22f), 3.5f);
    ink.arc(at, ring, 0.0f, kTurn * m_busyShare, kWhite, 3.5f);
}

// --- What a shot did ----------------------------------------------------------------------------

void HudAim::did(HudInk& ink, vec2 at) const {
    const MarkLook how = lookOf(m_did.mark);
    if (how.rank == 0 || m_did.age >= how.life) return;
    const float t = m_did.age / how.life, in = ease(m_did.age / 0.05f), a = gone(m_did.age, how.life, 0.36f * how.life);
    constexpr float kFour[] = {0.125f, 0.375f, 0.625f, 0.875f};
    const auto cross = [&](float from, float length, vec4 colour, float thick) {
        for (const float q : kFour) {
            const vec2 d = toward(q * kTurn);
            tick(ink, at + d * from, at + d * (from + length), colour, thick);
        }
    };
    const TextureRef dart = art("hud/aim_dart.png");
    switch (m_did.mark) {
    case Mark::Hit: cross(math::lerp(8.0f, 11.0f, in), 10.0f, fade(kWhite, a), 2.4f); break;
    case Mark::Plate: // it glances off: the corners of a plate, and nothing in the middle
        for (const float q : kFour) {
            const vec2 p = at + toward(q * kTurn) * math::lerp(20.0f, 26.0f, ease(t));
            ink.chevron(p, q * kTurn, 6.5f, fade(kWhite, a), 2.8f, true);
        }
        break;
    case Mark::Weak:
        for (const float q : kFour) {
            const vec2 p = at + toward(q * kTurn) * math::lerp(26.0f, 19.0f, in);
            if (dart) {
                ink.turned(dart, p, {12.5f, 24.0f}, q * kTurn, vec4(0.0f, 0.0f, 0.0f, 0.6f * a));
                ink.turned(dart, p, {8.0f, 19.0f}, q * kTurn, fade(kAmber, a));
            } else tick(ink, p - toward(q * kTurn) * 8.0f, p + toward(q * kTurn) * 8.0f, fade(kAmber, a), 3.5f);
        }
        break;
    case Mark::PlateBreak: // the same angles, solid, and each breaks into its two arms
        for (const vec2 q : {vec2(1, 1), vec2(-1, 1), vec2(1, -1), vec2(-1, -1)}) {
            const float open = ease(t), away = 1.5f + 9.0f * open, turn = 0.45f * open;
            const vec2 p = at + q * math::lerp(11.0f, 15.0f, open), flat = p + vec2(0.0f, q.y * away), up = p + vec2(q.x * away, 0.0f);
            tick(ink, flat, flat - vec2(q.x * std::cos(turn), q.y * std::sin(turn)) * 11.0f, fade(kWhite, a), 3.4f);
            tick(ink, up, up - vec2(q.x * std::sin(turn), q.y * std::cos(turn)) * 11.0f, fade(kWhite, a), 3.4f);
        }
        break;
    case Mark::PartBreak: { // a ring that opens, in four pieces
        const float r = math::lerp(14.0f, 36.0f, ease(t));
        for (const float q : kFour) ringPiece(ink, at, r, q * kTurn, math::lerp(0.60f, 0.42f, t), fade(kWhite, a), math::lerp(5.0f, 2.5f, t));
        cross(9.0f, 7.0f, fade(kWhite, a * (1.0f - t)), 2.4f);
        break;
    }
    case Mark::Kill: { // it closes to a cross, and a ring shuts round it
        const float close = ease(m_did.age / 0.13f);
        cross(math::lerp(20.0f, 6.5f, close), 14.0f, fade(kWhite, a), 3.6f);
        ringPiece(ink, at, math::lerp(44.0f, 30.0f, close), 0.0f, kHalfTurn, fade(kWhite, 0.9f * a * close), 2.0f);
        break;
    }
    default: break;
    }
}

// --- Where it hurts -----------------------------------------------------------------------------

void HudAim::hurts(HudInk& ink, vec2 middle) const {
    for (const Hurt& h : m_hurts) {
        constexpr const char* kSizes[] = {"small", "medium", "large"};
        const int size = sizeOf(h.damage, h.room);
        const float a = gone(h.age, kHurtLife, 0.3f * kHurtLife) * math::saturate(h.age / 0.03f + 0.4f);
        const float slide = 30.0f * (1.0f - ease(h.age / 0.10f)), scale = size < 2 ? 0.80f : 0.86f, r = 250.0f * scale + slide;
        const vec2 extent = vec2(420.0f, 120.0f) * scale;
        // The upper edge of the picture is 290 from the middle of the ring, which is 250 to its outer side.
        const vec2 at = middle + toward(h.angle) * (r + (290.0f - 250.0f) * scale - 0.5f * extent.y);
        const std::string file = std::string("hud/aim_hurt_") + kSizes[size];
        const auto lay = [&](const char* part, vec4 colour) { ink.turned(art(file + part), at, extent, h.angle, colour); };
        lay("_dark.png", vec4(0.0f, 0.0f, 0.0f, 0.62f * a));
        // Red and full: your health. Pale and empty: the vest took it. Both: red with a pale rim.
        if (h.vest != kVestAll) lay("_fill.png", fade(kRed, a));
        if (h.vest != kVestNone) lay("_rim.png", fade(kWhite, a));
    }
}

void HudAim::edges(HudInk& ink) const {
    const TextureRef edge = art("hud/aim_edge.png");
    if (!edge) return;
    if (m_near > 0.01f) {
        const float beat = 0.86f + 0.14f * HudInk::pulses(m_nearAge);
        ink.stretched(edge, {0, 0}, ink.size, fade(kGraphite, 0.88f * m_near * beat));
    }
    if (m_flash > 0.01f) ink.stretched(edge, {0, 0}, ink.size, fade(kRed, 0.26f * m_flash * m_flash));
}

// --- Who hunts you, unseen --------------------------------------------------------------------------

// A thin red piece of a ring that itself is not drawn, always as far from the aim: that way. About to fire: thicker and longer.
// Nothing else is said here, and nothing for a machine that you see; the compass has them all.
void HudAim::sides(HudInk& ink, vec2 middle) const {
    for (const Side& o : m_sides) {
        const float a = ease(o.shown) * math::lerp(0.80f, 1.0f, o.fires);
        ringPiece(ink, middle, kSideRing, o.angle, math::lerp(0.090f, 0.150f, o.fires), fade(kRed, a), math::lerp(4.0f, 8.0f, o.fires));
    }
}

// --- Busy hands -----------------------------------------------------------------------------------

void HudAim::tending(HudInk& ink, vec2 at) const {
    const bool cloth = m.bandage < 1.0f || m.stim >= 1.0f;
    const float share = math::saturate(cloth ? m.bandage : m.stim), before = std::exchange(ink.alpha, ink.alpha * m_tended);
    const float r = 37.0f;
    ink.glow(at - vec2(r), vec2(2.0f * r), vec4(0.0f, 0.0f, 0.0f, 0.35f), r, 12.0f);
    if (const TextureRef bed = art("hud/aim_dial.png")) ink.picture(bed, at - vec2(48.0f), vec2(96.0f));
    else ink.box(at - vec2(48.0f), vec2(96.0f), fade(kGraphite, 0.88f), 14.0f);
    // Three parts along each of its eight sides, clockwise from the upper left corner.
    const auto side = [&](float a) { return at + toward(a) * (r / std::cos(std::remainder(a, 0.125f * kTurn))); };
    ink.picture(pictureOf(cloth ? "bandage" : "stim"), at - vec2(27.0f), vec2(54.0f));
    constexpr int kParts = 24;
    for (int i = 0; i < kParts; ++i) {
        const float from = kTurn * (static_cast<float>(i) - 1.5f) / kParts, lit = math::saturate(share * kParts - static_cast<float>(i));
        ink.stroke(side(from + 0.028f), side(from + kTurn / kParts - 0.028f), fade(kWhite, 0.16f + 0.84f * lit), 4.5f);
    }
    const char* what = cloth ? "Bandaging" : "Using a stim";
    const vec2 e = ink.measure(what, kText);
    ink.plate({at.x - 0.5f * e.x - 14.0f, at.y + r + 17.0f}, {e.x + 28.0f, 34.0f});
    ink.line(what, at + vec2(0.0f, r + 34.0f), kText, kWhite, HudInk::Middle);
    ink.alpha = before;
}

// Its keys stand in [ ]; one with three spaces behind it may come first instead: "E   Cut the cable".
void HudAim::doing(HudInk& ink) const {
    const size_t gap = m_doing.text.find("   ");
    const KeyedText t = keyedText(ink, gap == std::string::npos || gap > 8 ? m_doing.text : "[" + m_doing.text.substr(0, gap) + "] " + m_doing.text.substr(gap + 3), kText, 0.42f * ink.size.x);
    const vec2 top(0.5f * ink.size.x, ink.size.y * 0.825f - 4.0f);
    const float before = std::exchange(ink.alpha, ink.alpha * m_doing.shown);
    ink.plate(top - vec2(0.5f * t.size.x + 20.0f, 5.0f), t.size + vec2(40.0f, 10.0f));
    wl::draw(ink, t, top, kWhite);
    ink.alpha = before;
}

} // namespace wl

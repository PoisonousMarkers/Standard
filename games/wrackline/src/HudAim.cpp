#include "HudAim.h"
#include "GunKinds.h"
#include <algorithm>
#include <cmath>
#include <utility>

namespace wl {

vec2 onRing(float angle, float high) {
    const float up = std::min(245.0f * high / 1080.0f, 0.5f * high - 260.0f); // on a low screen it stays under the clock and what is said there
    return {std::sin(angle) * 470.0f * high / 1080.0f, -std::cos(angle) * up};
}

float besideFigure(float angle, vec2 boxFrom, vec2 boxTo, float high) {
    const vec2 room(76.0f, 40.0f); // half of a mark, with its arrow
    const auto clear = [&](float a) {
        const vec2 p = onRing(a, high);
        return p.x + room.x < boxFrom.x || p.x - room.x > boxTo.x || p.y + room.y < boxFrom.y || p.y - room.y > boxTo.y;
    };
    constexpr float kStep = math::kTau / 240.0f;
    for (int i = 0; i <= 120; ++i)
        for (const float to : {1.0f, -1.0f})
            if (const float a = angle + to * kStep * static_cast<float>(i); clear(a)) return a;
    return angle;
}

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
constexpr vec4 kDark(0.02f, 0.025f, 0.03f, 0.74f);
// The plate that names a machine: how high it is, and the machine's picture and the row of lights on it.
constexpr float kTagHigh = 52.0f, kLightsWide = 66.0f;
constexpr vec2 kTagPicture(48.0f, 36.0f);

const char* signOf(RobotKind k) {
    switch (k) {
    case RobotKind::Lark: return "robot_lark";
    case RobotKind::Picker: return "robot_picker";
    case RobotKind::Bulwark: return "robot_bulwark";
    case RobotKind::Locker: return "robot_locker";
    case RobotKind::Gantry: return "robot_gantry";
    case RobotKind::Skua: return "robot_skua";
    case RobotKind::Rookery: return "robot_rookery";
    case RobotKind::Lurcher: return "robot_lurcher";
    case RobotKind::Mantlet: return "robot_mantlet";
    case RobotKind::Bailiff: return "robot_bailiff";
    case RobotKind::Heron: return "robot_heron";
    case RobotKind::Gannet: return "robot_gannet";
    case RobotKind::Urchin: return "robot_urchin";
    case RobotKind::Conger: return "robot_conger";
    default: return "robot_drover";
    }
}
// 0 works, 1 searches, 2 notices you, 3 hunts you, 4 is about to fire.
int danger(const HudState::Watcher& w) {
    if (w.mood == Mood::Hostile) return w.warning ? 4 : 3;
    if (w.mood == Mood::Searching) return 1;
    return w.mood != Mood::Working || w.notice > 0.02f ? 2 : 0;
}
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
    m_ammo = s.ammo;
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
    if (damage > 0.0f) m_hurts.push_back({angle, damage, 0.0f, vest});
    if (m_hurts.size() > 6) m_hurts.erase(m_hurts.begin());
    if (vest != kVestAll) m_flash = std::min(m_flash + 0.45f + damage / 40.0f, 1.0f);
}

void HudAim::turned(float by) {
    for (Hurt& h : m_hurts) h.angle -= by;
    for (Watched& o : m_watched) { // or their marks would come after you at every turn of the view
        if (std::abs(apart(o.place, o.angle)) < 0.02f) o.place -= by;
        o.angle -= by;
    }
}

void HudAim::update(const HudState& s, float dt) {
    if (s.weapon != m.weapon) m_ammo = s.ammo, m_empty = 0.0f, m_low = 10.0f;
    if (s.ammo < m_ammo) m_shot = 0.0f;
    if (s.reload >= 1.0f && m.reload < 1.0f && s.ammo > 0) m_done = 0.0f;
    const bool low = s.ammo * 4 <= s.magazine, was = m.ammo * 4 <= m.magazine;
    m_low = low && !was ? 0.0f : m_low + dt;
    m_ammo = s.ammo;
    m_shot += dt, m_done += dt;
    m_empty = s.ammo == 0 && s.reload >= 1.0f && s.swap >= 1.0f ? m_empty + dt : 0.0f;
    // A shot opens the gap at once; it closes slower.
    m_spread = math::damp(m_spread, s.spreadPixels, s.spreadPixels > m_spread ? 38.0f : 16.0f, dt);
    m_aimed = math::damp(m_aimed, s.aimBlend, 22.0f, dt);
    m_on = math::damp(m_on, s.onRobot ? 1.0f : 0.0f, 20.0f, dt);
    m_weak = math::damp(m_weak, s.onWeak ? 1.0f : 0.0f, 30.0f, dt);
    m_blocked = math::damp(m_blocked, s.blocked ? 1.0f : 0.0f, 20.0f, dt);
    const bool hands = s.bandage < 1.0f || s.stim < 1.0f;
    m_there = math::damp(m_there, s.showAim && !hands ? 1.0f : 0.0f, 18.0f, dt);
    m_tended = math::saturate(m_tended + (hands ? dt : -dt) / 0.14f);
    // What it says is a round number; between two it would only shake.
    m_metres = s.aimMetres < 0.0f ? -1.0f : m_metres < 0.0f || std::abs(s.aimMetres - m_metres) > 0.75f ? s.aimMetres : m_metres;

    if (m_did.age < 10.0f) m_did.age += dt;
    for (Hurt& h : m_hurts) h.age += dt;
    std::erase_if(m_hurts, [](const Hurt& h) { return h.age >= kHurtLife; });
    m_flash = std::max(m_flash - dt / 0.35f, 0.0f);
    const float share = s.health / std::max(s.maxHealth, 1.0f), near = s.alive ? math::saturate((0.36f - share) / 0.22f) : 0.0f;
    m_nearAge = near > 0.0f && share <= 0.25f ? m_nearAge + dt : 0.0f;
    m_near = math::damp(m_near, near, near > m_near ? 9.0f : 4.0f, dt);
    const HudState before = std::exchange(m, s);
    if (hands) return watch(dt);
    m.bandage = before.bandage, m.stim = before.stim; // what is shown while it goes
    watch(dt);
}

void HudAim::watch(float dt) {
    const float k = std::max(std::sqrt(m.screen.x / 1920.0f * m.screen.y / 1080.0f), 1e-3f); // as applyUiLook sets it
    const vec2 size = m.screen / k, middle = 0.5f * size;
    for (Watched& o : m_watched) o.there = false;
    for (const HudState::Watcher& w : m.watchers) {
        if (danger(w) == 0) continue;
        // Nobody says which is which: it is the one of its kind that was nearest to there.
        Watched* found = nullptr;
        for (Watched& o : m_watched)
            if (!o.there && o.w.kind == w.kind && std::abs(apart(o.angle, w.angle)) < 0.6f && (!found || std::abs(apart(o.angle, w.angle)) < std::abs(apart(found->angle, w.angle)))) found = &o;
        const float place = besideFigure(w.angle, m.figureFrom / k - middle, m.figureTo / k - middle, size.y);
        if (!found) {
            m_watched.push_back({.w = w, .angle = w.angle, .place = place, .notice = w.notice, .seen = w.inView && w.at ? 1.0f : 0.0f, .quiet = w.inView && !w.warning ? 1.0f : 0.0f});
            found = &m_watched.back();
            found->state = w.mood == Mood::Hostile ? 0.0f : 10.0f;
        }
        if (danger(w) != danger(found->w)) found->state = 0.0f;
        found->w = w;
        found->there = true;
        found->angle += apart(found->angle, w.angle) * (1.0f - std::exp(-24.0f * dt));
        found->place += apart(found->place, place) * (1.0f - std::exp(-15.0f * dt));
        found->notice = math::damp(found->notice, w.notice, 14.0f, dt);
        found->seen = math::damp(found->seen, w.inView && w.at ? 1.0f : 0.0f, 9.0f, dt);
        if (w.at) found->at = *w.at / k;
        found->quiet = math::damp(found->quiet, w.inView && !w.warning ? 1.0f : 0.0f, 7.0f, dt);
    }
    // Of several in one direction the worst speaks for all, and at most four speak.
    const auto near = [](const Watched& o) { return o.w.metres - (o.shown > 0.5f ? 6.0f : 0.0f); }; // who speaks goes on speaking
    std::stable_sort(m_watched.begin(), m_watched.end(), [&](const Watched& a, const Watched& b) { return a.there != b.there ? a.there : danger(a.w) != danger(b.w) ? danger(a.w) > danger(b.w) : near(a) < near(b); });
    std::vector<Watched*> speak;
    for (Watched& o : m_watched) {
        o.state += dt;
        bool shows = o.there;
        if (shows) {
            o.more = 1;
            const bool own = o.w.inView && o.w.at; // its mark is at the machine, not on the ring
            for (Watched* t : own ? std::vector<Watched*>() : speak)
                if (const vec2 d = glm::abs(onRing(t->place, size.y) - onRing(o.place, size.y)), room = o.shown > 0.5f && t->shown > 0.5f ? vec2(134.0f, 66.0f) : vec2(152.0f, 80.0f); d.x < room.x && d.y < room.y) {
                    if (danger(o.w) >= 3 && danger(t->w) >= 3) ++t->more;
                    shows = false;
                    break;
                }
            if (shows && !own && speak.size() >= 4) shows = false;
            if (shows && !own) speak.push_back(&o);
        }
        o.shown = math::saturate(o.shown + (shows ? dt / 0.12f : -dt / 0.25f));
    }
    std::erase_if(m_watched, [](const Watched& o) { return !o.there && o.shown <= 0.0f; });
    // Those you see side by side stand in rows, not over one another.
    struct Row {
        vec2 at, half;
    };
    std::vector<Row> rows;
    for (Watched& o : m_watched) {
        if (o.seen < 0.05f) continue;
        Row r{over(o, size), glm::mix(vec2(70.0f, 36.0f), vec2(46.0f, 15.0f), o.quiet)};
        const float from = r.at.y;
        for (size_t i = 0; i < rows.size();) {
            const vec2 room = rows[i].half + r.half, d = glm::abs(rows[i].at - r.at);
            if (d.x >= room.x || d.y >= room.y) ++i;
            else r.at.y = rows[i].at.y - room.y - 4.0f, i = 0;
        }
        rows.push_back(r);
        const float up = from - r.at.y;
        o.lift = math::damp(o.lift, up, 14.0f, dt);
    }
}

vec2 HudAim::over(const Watched& o, vec2 size) {
    const vec2 middle = 0.5f * size, edge(kSideMargin + 70.0f, kTopMargin + 190.0f);
    vec2 at = o.at - vec2(0.0f, math::lerp(54.0f, 34.0f, o.quiet));
    const float aside = math::saturate((std::abs(at.x - middle.x) - 60.0f) / 200.0f); // clear of the aim
    at.y = std::min(at.y, middle.y - 92.0f + 900.0f * aside * aside);
    return glm::clamp(at, edge, glm::max(size - edge, edge));
}

void HudAim::draw(HudInk& ink) const {
    const vec2 middle = ink.size * 0.5f;
    edges(ink);
    watchers(ink, middle);
    hurts(ink, middle);
    if (m_there > 0.01f) aim(ink, middle);
    else if (m.gadgetDot) {
        ink.box(middle - vec2(4.0f), vec2(8.0f), fade(kDark, 1.0f), 4.0f);
        ink.box(middle - vec2(2.5f), vec2(5.0f), kWhite, 2.5f);
        ringPiece(ink, middle, 15.0f, 0.0f, kHalfTurn, fade(kWhite, 0.7f), 1.5f);
    }
    did(ink, middle);
    if (m_tended > 0.0f) tending(ink, middle);
    if (!m.doing.empty()) doing(ink);
}

// --- The aim ----------------------------------------------------------------------------------

void HudAim::aim(HudInk& ink, vec2 at) const {
    const float before = std::exchange(ink.alpha, ink.alpha * m_there);
    const float out = std::max(m_spread / ink.k, math::lerp(5.0f, 10.0f, m_on)), busyNow = m.reload < 1.0f || m.swap < 1.0f ? 0.35f : 1.0f;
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
    if (m.reload < 1.0f || m.swap < 1.0f) busy(ink, at, out);
    else beside(ink, at, out);
    ink.alpha = before;
}

// What is in the magazine as a piece of a ring to the right, and how far it is to what you aim at. Both only while you
// aim; from the hip a magazine that is low is one number.
void HudAim::beside(HudInk& ink, vec2 at, float out) const {
    const bool low = m.ammo * 4 <= m.magazine;
    const float show = std::max(m_aimed, gone(m_done, 1.4f, 0.4f));
    const float r = std::max(out + 34.0f, 62.0f);
    if (show > 0.02f && m.magazine > 0) {
        const int parts = m.magazine <= 40 ? m.magazine : 20, full = m.magazine <= 40 ? m.ammo : (m.ammo * parts + m.magazine - 1) / m.magazine;
        const float half = 0.62f, step = 2.0f * half / static_cast<float>(parts), gap = std::min(1.6f / r, 0.3f * step);
        ink.arc(at, r, 0.25f * kTurn - half - 3.0f / r, 0.25f * kTurn + half + 3.0f / r, fade(kDark, 0.85f * show), 9.0f);
        for (int i = 0; i < parts; ++i) { // the last round is the lowest
            const float from = 0.25f * kTurn + half - step * static_cast<float>(i + 1) + 0.5f * gap;
            const bool there = i < full;
            const float just = i == full && m_shot < 0.12f ? 1.0f - m_shot / 0.12f : 0.0f; // the one that went
            ink.arc(at, r, from, from + step - gap, fade(kWhite, show * (there ? 0.95f : 0.22f + 0.78f * just)), 4.5f);
        }
    }
    if (low && m.magazine > 0) { // the number at the aim, turned over: dark on pale
        const std::string n = std::to_string(m.ammo);
        const float w = std::max(ink.figuresWidth(n, 21.0f), 14.0f) + 14.0f, pulse = m.ammo == 0 ? HudInk::pulses(m_empty) : 1.0f, in = ease(m_low / 0.15f);
        const vec2 c = at + vec2(math::lerp(std::max(out + 24.0f, 44.0f), r + 14.0f, ease(m_aimed)) + 6.0f * (1.0f - in), -13.0f);
        const float before = std::exchange(ink.alpha, ink.alpha * in);
        ink.ceramic(c, {w, 26.0f}, vec4(1.0f, 1.0f, 1.0f, 0.45f + 0.55f * pulse));
        ink.figures(n, c + vec2(0.5f * w, 13.0f), 21.0f, kInk, HudInk::Middle);
        if (m.ammo == 0 && m_empty > 0.25f) {
            const float now = ease((m_empty - 0.25f) / 0.15f);
            ink.alpha *= now;
            const vec2 under = at + vec2(0.0f, std::max(out + 40.0f, 74.0f));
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
    if (m_aimed > 0.05f && m_metres >= 0.0f) {
        // On a tab at the foot of it.
        const vec2 c = at + r * toward(0.25f * kTurn + 0.62f) + vec2(-1.0f, 7.0f);
        const float w = farWidth(ink, m_metres, 18.0f);
        ink.box(c, {w + 11.0f, 21.0f}, fade(kDark, 0.85f * m_aimed), 2.0f);
        farAway(ink, m_metres, c + vec2(5.5f, 10.5f), 18.0f, fade(kWhite, m_aimed));
    }
}

void HudAim::busy(HudInk& ink, vec2 at, float out) const {
    const bool loads = m.reload < 1.0f;
    const float share = loads ? m.reload : m.swap, r = std::max(out + 34.0f, 62.0f);
    if (loads) { // the piece of a ring that shows the magazine fills again
        const float half = 0.62f, from = 0.25f * kTurn + half;
        ink.arc(at, r, from - 2.0f * half - 3.0f / r, from + 3.0f / r, fade(kDark, 0.85f), 9.0f);
        ink.arc(at, r, from - 2.0f * half, from, fade(kWhite, 0.20f), 4.5f);
        ink.arc(at, r, from - 2.0f * half * share, from, kCeramic, 4.5f);
        const vec2 d = toward(from - 2.0f * half * share);
        tick(ink, at + d * (r - 7.0f), at + d * (r + 7.0f), kWhite, 2.0f);
    }
    const float ring = 30.0f;
    ink.arc(at, ring, 0.0f, kTurn, fade(kDark, 0.75f), 6.0f);
    ink.arc(at, ring, 0.0f, kTurn, fade(kWhite, 0.20f), 3.0f);
    ink.arc(at, ring, 0.0f, kTurn * math::saturate(share), loads ? kCeramic : kWhite, 3.0f);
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
        const char* size = h.damage < 10.0f ? "small" : h.damage < 26.0f ? "medium" : "large";
        const float a = gone(h.age, kHurtLife, 0.3f * kHurtLife) * math::saturate(h.age / 0.03f + 0.4f);
        const float slide = 30.0f * (1.0f - ease(h.age / 0.10f)), scale = 0.80f, r = 250.0f * scale + slide;
        const vec2 extent = vec2(420.0f, 120.0f) * scale;
        // The upper edge of the picture is 290 from the middle of the ring, which is 250 to its outer side.
        const vec2 at = middle + toward(h.angle) * (r + (290.0f - 250.0f) * scale - 0.5f * extent.y);
        const std::string file = std::string("hud/aim_hurt_") + size;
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

// --- Who watches --------------------------------------------------------------------------------

// One small armour plate for each machine that has something to do with you: which it is, how far, and under them a row of
// lights that says how much it knows. The arrow outside goes round the plate and points at the machine.
//   it looks for you: one light runs to and fro    it notices you: they fill    it hunts you: all are red
//   it is about to fire: the whole plate is red, and there are two arrows
// For one that you see yourself it goes to the machine, and only the lights and the arrow stay until it is about to fire.
void HudAim::watchers(HudInk& ink, vec2 middle) const {
    const float all = ink.alpha;
    for (size_t i = m_watched.size(); i-- > 0;) { // the worst comes last, over the others
        const Watched& o = m_watched[i];
        if (o.shown <= 0.0f) continue;
        const int d = danger(o.w);
        const bool hunts = d >= 3, fires = d == 4;
        const float snap = hunts ? 1.0f - ease(o.state / 0.26f) : 0.0f, in = ease(o.shown), full = 1.0f - o.quiet;
        const float beat = fires ? 0.5f + 0.5f * std::cos(o.state * 15.0f) : 0.0f;
        const vec4 colour = hunts ? kRed : kWhite, print = fires ? kInk : hunts ? kWhite : kSoft;

        const std::string many = hunts && o.more > 1 ? "x" + std::to_string(o.more) : "";
        const float farWide = std::max(farWidth(ink, o.w.metres, 21.0f), 42.0f), manyWide = many.empty() ? 0.0f : ink.measure(many, 19.0f, HudInk::Bold).x + 8.0f;
        const vec2 e(8.0f + kTagPicture.x + 7.0f + farWide + manyWide + 11.0f, kTagHigh);
        vec2 at = middle + onRing(o.place, ink.size.y) * (0.94f + 0.06f * in);
        if (o.seen > 0.0f) at = glm::mix(at, over(o, ink.size) - vec2(0.0f, o.lift), ease(o.seen));
        const vec2 c = at - 0.5f * e;
        const vec2 half = glm::mix(0.5f * vec2(kLightsWide + 12.0f, 16.0f), 0.5f * e, full); // of what is seen of it now

        // The arrows, on a path round the plate.
        const float way = o.angle + apart(o.angle, kHalfTurn) * ease(o.seen); // down to it, then
        const vec2 to = toward(way), q = glm::abs(to) / (half + vec2(20.0f + 1.0f * o.quiet));
        const float path = 1.0f / std::pow(std::pow(q.x, 4.0f) + std::pow(q.y, 4.0f), 0.25f);
        ink.alpha = all * in * math::lerp(1.0f, 0.80f, o.quiet);
        for (int n = fires ? 1 : 0; n >= 0; --n) {
            const vec2 tip = at + to * (path + 13.0f * static_cast<float>(n) + 3.0f * beat);
            ink.wedge(tip + to * 3.4f, way, 21.5f, 14.0f, vec4(vec3(kDark), 0.9f));
            ink.wedge(tip, way, 15.0f, 10.0f, colour);
        }

        const float whole = ink.alpha;
        if (full > 0.02f) {
            ink.alpha = whole * full;
            ink.glow(c + vec2(0.0f, 2.0f), e, vec4(0.0f, 0.0f, 0.0f, 0.34f), 6.0f, 10.0f);
            const auto lay = [&](const char* part, vec4 tint, float more = 0.0f) { ink.sliced(part, 40.0f, 0.5f, c - vec2(more), e + vec2(2.0f * more), tint, fade(kGraphite, tint.a)); };
            if (!fires) lay("hud/aim_tag.png", vec4(1.0f));
            else lay("hud/aim_tag.png", vec4(1.0f)), lay("hud/aim_tag_full.png", fade(kRed, 0.80f + 0.20f * beat));
            if (hunts && !fires) lay("hud/aim_tag_line.png", kRed);
            if (snap > 0.0f) lay("hud/aim_tag_line.png", fade(kRed, 1.0f - snap), 16.0f * snap), lay("hud/aim_tag_full.png", fade(kWhite, 0.75f * snap * snap));
            ink.picture(sign(signOf(o.w.kind)), c + vec2(8.0f, 4.0f), kTagPicture, fires ? kInk : d == 1 ? fade(kWhite, 0.75f) : colour);
            const float x = c.x + 8.0f + kTagPicture.x + 7.0f, y = c.y + 4.0f + 0.5f * kTagPicture.y;
            farAway(ink, o.w.metres, {x, y}, 21.0f, print);
            if (!many.empty()) ink.line(many, {x + farWide + 8.0f, y}, 19.0f, fires ? kInk : kSoft, HudInk::Left, HudInk::Bold);
        }

        // The lights: in the foot of the plate, or by themselves.
        const float wide = math::lerp(kLightsWide, e.x - 26.0f, full), y = math::lerp(at.y, c.y + e.y - 8.5f, full);
        constexpr int kLights = 9;
        ink.alpha = whole;
        if (o.quiet > 0.02f) ink.box({at.x - 0.5f * wide - 6.0f, y - 8.0f}, {wide + 12.0f, 16.0f}, vec4(vec3(kGraphite), 0.86f * o.quiet), 2.5f, 1.2f, fade(hunts ? kRed : kSoft, 0.45f * o.quiet));
        const float step = wide / kLights, run = 0.5f - 0.5f * std::cos(ink.time * 3.6f);
        for (int n = 0; n < kLights; ++n) {
            const float x = at.x - 0.5f * wide + step * (static_cast<float>(n) + 0.5f);
            const float lit = hunts ? 1.0f : d == 1 ? math::saturate(1.35f - std::abs(run * (kLights - 1) - static_cast<float>(n))) : math::saturate(o.notice * kLights - static_cast<float>(n));
            const vec4 on = fires ? kInk : colour;
            ink.stroke({x - 0.5f * step + 1.9f, y + 1.0f}, {x + 0.5f * step - 0.4f, y - 1.0f}, fade(on, 0.20f + 0.80f * lit), 4.0f);
        }
    }
    ink.alpha = all;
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

// "E   Cut the cable": what stands before three spaces is a key.
void HudAim::doing(HudInk& ink) const {
    const size_t gap = m.doing.find("   ");
    const std::string key = gap == std::string::npos || gap > 8 ? "" : m.doing.substr(0, gap), words = key.empty() ? m.doing : m.doing.substr(gap + 3);
    const float word = ink.measure(words, kText).x, cap = key.empty() ? 0.0f : std::max(ink.measure(key, 19.8f, HudInk::Bold).x + 16.5f, 30.0f) + 12.0f;
    const vec2 at(0.5f * (ink.size.x - word - cap), ink.size.y * 0.825f);
    ink.plate(at - vec2(20.0f, 7.0f), {word + cap + 40.0f, 46.0f});
    if (!key.empty()) ink.key(key, at + vec2(0.0f, 1.0f));
    ink.line(words, at + vec2(cap, 15.0f), kText, kWhite);
}

} // namespace wl

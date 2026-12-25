#include "Marks.h"
#include "Footwork.h"
#include <algorithm>

namespace wl {

namespace {

// --- Numbers to change ------------------------------------------------------------------------

// How many are kept at full detail; the oldest goes when there are more.
constexpr float kSurfaces = 256.0f, kMachines = 64.0f, kFeet = 128.0f, kTracks = 512.0f;
constexpr float kLeast = 0.25f; // of those, at the lowest detail
// Seconds until one goes by itself, and how long it takes to.
constexpr float kSurfaceLife = 360.0f, kMachineLife = 360.0f, kTrackLife = 300.0f, kTrackFade = 60.0f;
constexpr float kFootLife = 75.0f, kFootFade = 45.0f; // whole for 30 s, then it fades
constexpr float kGone = 0.6f, kWashed = 1.6f;         // s to go when it is replaced, or under water

// How strongly each darkens: 1 is as dark as the pictures are painted.
constexpr float kBullet[] = {1.0f, 1.0f, 1.0f, 0.75f}; // Ground
constexpr float kOnMachine = 0.95f, kBurnt = 1.15f, kFoot = 1.1f, kTrack = 0.95f;
constexpr float kRelief = 0.9f; // how much the walls of a dent catch of the sun

// Metres.
constexpr float kBoot = 0.30f;           // length of a sole
constexpr float kDroverTread = 0.13f, kDroverWheel = 0.25f, kBulwarkTread = 0.22f;
constexpr float kLongest = 1.0f;         // piece of a track; shorter in a bend
constexpr float kShortest = 0.10f;
constexpr float kBend = 0.12f;           // radians a piece may be off the way
constexpr float kMarch = 0.05f;          // a wheel's way is looked at this often
constexpr float kHeard = 80.0f;          // machines further from you leave no tracks
constexpr float kJump = 1.5f;            // further than this in a frame it was put there

// How deep the box is that a picture falls through, each way.
constexpr float kFlatDepth = 0.04f, kMachineDepth = 0.07f, kTrackDepth = 0.05f;

// The pictures are wider than what they are named for.
constexpr float kAroundHole = 2.8f, kAroundScorch = 1.25f, kAroundBoot = 1.11f;

// Where a mark covers this share of the picture's height it is whole, and gone at half of that.
constexpr float kFar = 0.0065f, kFarTrack = 0.0030f;

// --- The one picture they all come from -------------------------------------------------------
// 1792 x 1024: four by four bullet marks (Ground down, versions across), the tyre track at its full height, so
// that it repeats, and the scorch with the footprint under it. Every edge is clear, so nothing leaks over.

constexpr int kTile = 256, kAtlasWide = 7 * kTile, kAtlasHigh = 4 * kTile;
constexpr const char* kNames[] = {"concrete", "steel", "shell", "silt"};

vec4 tile(int x, int y, int wide, int high) { // u0, v0, u1, v1
    return vec4(static_cast<float>(x) / kAtlasWide, static_cast<float>(y) / kAtlasHigh, static_cast<float>(x + wide) / kAtlasWide, static_cast<float>(y + high) / kAtlasHigh);
}
vec4 bulletTile(Ground g, int version) { return tile(version * kTile, static_cast<int>(g) * kTile, kTile, kTile); }
const vec4 kTrackTile = tile(4 * kTile, 0, kTile, 4 * kTile), kScorchTile = tile(5 * kTile, 0, 2 * kTile, 2 * kTile), kFootTile = tile(5 * kTile, 2 * kTile, kTile, kTile);

// Turns the painted pictures into what the decal shader wants: how much light is left (red, a half is all of
// it) and how the ground slopes into the dark parts (green and blue).
Image atlasImage() {
    std::vector<float> left(static_cast<size_t>(kAtlasWide) * kAtlasHigh, 1.0f); // 1: nothing there
    const auto at = [&](int x, int y) -> float& { return left[static_cast<size_t>(y) * kAtlasWide + static_cast<size_t>(x)]; };
    // Paint this bright, in linear light, would leave a surface as it is.
    constexpr float kNeutral = 0.13f;
    const auto put = [&](const std::string& name, int x0, int y0) {
        const auto bytes = assets::readBytes("fx/" + name + ".png");
        const auto image = bytes ? Image::decode(bytes->data(), bytes->size()) : std::nullopt;
        if (!image) {
            SD_WARN("no picture for a mark: fx/{}.png", name);
            return;
        }
        for (int y = 0; y < std::min(static_cast<int>(image->height), kAtlasHigh - y0); ++y)
            for (int x = 0; x < std::min(static_cast<int>(image->width), kAtlasWide - x0); ++x) {
                const u8* p = &image->pixels[(static_cast<size_t>(y) * image->width + static_cast<size_t>(x)) * 4];
                const float paint = color::toLinear(static_cast<float>(p[0] + p[1] + p[2]) / (3.0f * 255.0f));
                at(x0 + x, y0 + y) = math::lerp(1.0f, std::min(paint / kNeutral, 2.0f), static_cast<float>(p[3]) / 255.0f);
            }
    };
    for (int g = 0; g < 4; ++g)
        for (int v = 0; v < 4; ++v) put(std::string("fx_mark_") + kNames[g] + "_" + std::to_string(v + 1), v * kTile, g * kTile);
    put("fx_tyre_track", 4 * kTile, 0);
    put("fx_scorch", 5 * kTile, 0);
    put("fx_footprint", 5 * kTile, 2 * kTile);

    Image out;
    out.width = kAtlasWide;
    out.height = kAtlasHigh;
    out.pixels.resize(left.size() * 4);
    const auto byte = [](float v) { return static_cast<u8>(math::saturate(v) * 255.0f + 0.5f); };
    for (int y = 0; y < kAtlasHigh; ++y)
        for (int x = 0; x < kAtlasWide; ++x) {
            // The dark is deep: how much darker it gets over three pixels each way is how steep it is.
            float du = 0.0f, dv = 0.0f;
            for (int i = 1; i <= 3; ++i) {
                du += at(std::max(x - i, 0), y) - at(std::min(x + i, kAtlasWide - 1), y);
                dv += at(x, (y - i + kAtlasHigh) % kAtlasHigh) - at(x, (y + i) % kAtlasHigh); // the track goes round
            }
            u8* p = &out.pixels[(static_cast<size_t>(y) * kAtlasWide + static_cast<size_t>(x)) * 4];
            p[0] = byte(at(x, y) * 0.5f);
            p[1] = byte(0.5f + du * 0.16f);
            p[2] = byte(0.5f + dv * 0.16f);
            p[3] = 255;
        }
    return out;
}

// --- Marks that are kept ----------------------------------------------------------------------

struct Kept {
    float age = 0.0f, strength = 1.0f;
    float going = -1.0f, takes = 1.0f; // seconds since it began to go, and how long that takes; below 0: it stays
    void go(float seconds) {
        if (going < 0.0f) going = 0.0f, takes = seconds;
    }
    float share() const { return going < 0.0f ? 1.0f : math::saturate(1.0f - going / takes); }
};
struct Flat : Kept { // on the ground or a wall
    vec3 at{0.0f}, across{1, 0, 0}, along{0, 0, -1};
    float half = 0.1f;
    vec4 uv{0.0f};
};
struct Stuck : Kept { // on a part of a robot, in its own space but for its size
    Entity part = kNullEntity;
    vec3 at{0.0f}, across{1, 0, 0}, along{0, 0, -1};
    float half = 0.1f;
    vec4 uv{0.0f};
};
struct Piece : Kept { // of a track, from a to b
    vec3 a{0.0f}, b{0.0f};
    vec3 joinA{0.0f}, joinB{0.0f}; // the way the track goes at its ends: the neighbour ends on the same plane
    float width = 0.13f, from = 0.0f; // from: metres of the track before it
    float startStrength = 1.0f, endStrength = 1.0f;
    bool right = false;
};

// Oldest first. Never more than twice its cap: those over it are fading.
template <class T>
struct Pool {
    std::vector<T> all;
    size_t cap = 0;

    void keep(size_t n) {
        cap = n;
        all.reserve(2 * n);
        trim();
    }
    T& add(const T& t) {
        if (all.size() >= std::max(2 * cap, size_t(1))) all.erase(all.begin()); // many at once: no time to fade
        all.push_back(t);
        trim();
        return all.back();
    }
    size_t staying() const {
        return static_cast<size_t>(std::count_if(all.begin(), all.end(), [](const T& t) { return t.going < 0.0f; }));
    }
    void trim() {
        size_t over = staying();
        for (size_t i = 0; i < all.size() && over > cap; ++i)
            if (all[i].going < 0.0f) all[i].go(kGone), --over;
    }
    void update(float dt, float life, float fade) {
        if (all.empty()) return;
        bool done = false;
        for (T& t : all) {
            t.age += dt;
            if (t.going >= 0.0f) t.going += dt;
            else if (t.age > life - fade) t.go(fade);
            done |= t.going >= t.takes;
        }
        if (done) std::erase_if(all, [](const T& t) { return t.going >= t.takes; });
    }
};

// Square to `normal`, turned by `roll`.
void basis(const vec3& normal, float roll, vec3& across, vec3& along) {
    const vec3 side = glm::normalize(glm::cross(std::abs(normal.y) < 0.9f ? math::kUp : math::kRight, normal));
    const vec3 other = glm::cross(normal, side);
    across = side * std::cos(roll) + other * std::sin(roll);
    along = glm::cross(normal, across); // so that across x along is the normal
}

vec3 unit(const vec3& v, const vec3& otherwise = math::kUp) {
    const float l = glm::length(v);
    return l > 1.0e-4f ? v / l : otherwise;
}

// A piece as the shader draws it: cut at both ends where its neighbours are.
DecalInstance drawn(const Piece& p, float strength) {
    const vec3 way = p.b - p.a;
    const float length = std::max(glm::length(way), 1.0e-4f);
    const vec3 along = way / length, across = unit(glm::cross(along, math::kUp), math::kRight);
    const auto cut = [&](const vec3& join) { return math::clamp(-glm::dot(across, join) / std::max(glm::dot(along, join), 0.2f), -1.0f, 1.0f); };
    const float turn = 4.0f * p.width; // metres that the picture is long
    const float v0 = std::fmod(p.from, turn) / turn;
    DecalInstance d;
    d.centerStrength = vec4(0.5f * (p.a + p.b), strength * p.startStrength);
    d.acrossHalfWidth = vec4(across, 0.5f * p.width);
    d.alongHalfLength = vec4(along, 0.5f * length);
    d.uv = p.right ? vec4(kTrackTile.z, v0, kTrackTile.x, v0 + length / turn) : vec4(kTrackTile.x, v0, kTrackTile.z, v0 + length / turn);
    d.shape = vec4(kTrackDepth, cut(p.joinA), cut(p.joinB), strength * p.endStrength);
    return d;
}

} // namespace

Ground groundAt(const Sim& sim, const vec3& at) {
    if (const Field* field = sim.field()) {
        const bool bare = field->ground && std::abs(field->ground(at) - at.y) < 0.12f;
        return bare && !(field->hard && field->hard(at)) ? Ground::Silt : Ground::Concrete;
    }
    return sim.yard().footing(at).silt ? Ground::Silt : Ground::Concrete;
}

// How wide the ground is burnt under a wreck, in metres.
static float wreckScorch(RobotKind k) {
    switch (k) {
    case RobotKind::Bulwark: return 3.9f;
    case RobotKind::Locker: return 2.8f;
    case RobotKind::Picker:
    case RobotKind::Lurcher:
    case RobotKind::Urchin:
    case RobotKind::Lark: return 2.4f;
    default: return 3.1f;
    }
}

struct Marks::Impl {
    // A wheel and the piece of track it is making.
    struct Wheel {
        int robot = 0, index = 0;
        bool rolling = false, covered = false, fresh = true;
        vec3 at{0.0f};      // where it was looked at last
        vec3 way{0.0f};     // it went there
        vec3 startWay{0.0f};
        float along = 0.0f; // metres
        Piece open;         // a: where it began; b: where the wheel is
    };
    struct Foot {
        bool stood = false;
        vec3 last{1.0e6f};
    };

    World* world = nullptr;
    TextureRef atlas;
    Pool<Flat> surfaces;
    Pool<Stuck> machines;
    Pool<Flat> soles;
    Pool<Piece> tracks;
    std::vector<Wheel> wheels;
    std::array<Foot, 2> feet;
    std::vector<int> burnt; // wrecks that have their scorch
    std::vector<DecalInstance> instances;
    float water = -1.0e9f;
    u32 seed = 11;

    float random() { // 0..1
        seed = seed * 1664525u + 1013904223u;
        return static_cast<float>(seed >> 8) / 16777216.0f;
    }
    vec4 version(Ground g) { return bulletTile(g, std::min(static_cast<int>(random() * 4.0f), 3)); }

    void flat(Pool<Flat>& pool, const vec3& at, const vec3& normal, float roll, float half, const vec4& uv, float strength) {
        Flat f;
        f.at = at;
        basis(unit(normal), roll, f.across, f.along);
        f.half = half;
        f.uv = uv;
        f.strength = strength;
        pool.add(f);
    }

    // The track is there already, so the wheel leaves none: the back wheels run in the front ones', and a round
    // is driven more than once.
    bool runsIn(const Wheel& w, const vec3& at, const vec3& way, float width) {
        const float within = width * (w.covered ? 0.45f : 0.25f);
        const auto on = [&](const Piece& p) {
            const vec3 d = p.b - p.a;
            const float reach = kLongest + 0.5f;
            if (std::abs(at.x - p.a.x) > reach || std::abs(at.z - p.a.z) > reach) return false;
            const float l2 = glm::dot(d, d);
            if (l2 < 1.0e-6f || p.width < 0.7f * width || p.going >= 0.0f) return false;
            if (std::abs(glm::dot(d, way)) < 0.94f * std::sqrt(l2)) return false;
            const float t = glm::dot(at - p.a, d) / l2;
            return t > -0.02f && t < 1.02f && glm::length(at - (p.a + d * t)) < within;
        };
        for (const Wheel& o : wheels) // what others are making
            if (&o != &w && o.rolling && !o.covered && on(o.open)) return true;
        bool found = false;
        for (size_t i = 0; i < tracks.all.size(); ++i) {
            Piece& p = tracks.all[i];
            if (p.right == w.open.right && p.b == w.open.a) continue; // its own last one
            if (!on(p)) continue;
            p.age = std::min(p.age, 1.0f); // rolled over again
            found = true;
        }
        return found;
    }

    void begin(Wheel& w, const vec3& at, const vec3& way, bool joined) {
        w.open.a = w.open.b = at;
        w.open.joinA = way;
        w.open.from = w.along;
        w.open.startStrength = joined ? 1.0f : 0.0f;
        w.open.endStrength = 1.0f;
        w.startWay = way;
    }
    void close(Wheel& w, const vec3& way, bool goesOn) {
        const float length = glm::length(w.open.b - w.open.a);
        if (length < 0.01f) return;
        w.along = w.open.from + length; // as it is drawn, straight, so that the picture runs on exactly
        w.open.joinB = way;
        w.open.endStrength = goesOn ? 1.0f : 0.0f;
        tracks.add(w.open);
    }
    void lift(Wheel& w) {
        if (w.rolling && !w.covered && !w.fresh) close(w, w.way, false);
        w.rolling = false;
    }

    // On by one step of kMarch, or what is left of the way.
    void march(Wheel& w, const vec3& to, float width) {
        const vec3 d = to - w.at;
        const float step = glm::length(d);
        if (step < 1.0e-5f) return;
        const vec3 way = d / step;
        const bool turned = !w.fresh && glm::dot(way, w.way) < 0.3f; // back the way it came, or thrown aside
        const bool in = runsIn(w, to, way, width);
        if (w.fresh) {
            w.covered = in;
            begin(w, w.at, way, false);
            w.fresh = false;
        } else if (turned) {
            if (!w.covered) close(w, w.way, false);
            w.covered = in;
            begin(w, w.at, way, false);
        } else if (in != w.covered) {
            if (in) close(w, way, false);
            w.covered = in;
            begin(w, w.at, way, false);
        }
        w.at = to;
        w.way = way;
        if (w.covered) return;
        w.open.b = to;
        const vec3 chord = to - w.open.a;
        const float length = glm::length(chord);
        const bool bent = length > kShortest && (glm::dot(way, w.startWay) < std::cos(2.0f * kBend) || glm::dot(chord, w.startWay) < std::cos(kBend) * length);
        if (length < kLongest - 0.5f * kMarch && !bent) return;
        close(w, way, true);
        begin(w, to, way, true);
    }

    Wheel& wheel(int robot, int index) {
        for (Wheel& w : wheels)
            if (w.robot == robot && w.index == index) return w;
        wheels.push_back({});
        wheels.back().robot = robot;
        wheels.back().index = index;
        return wheels.back();
    }

    // The part of a robot that is nearest there, and the way its side faces that was hit.
    Entity partAt(const vec3& at) const {
        Entity best = kNullEntity;
        float least = 0.15f;
        for (auto [e, shape] : world->registry().view<HitShape>().each()) {
            if (world->pendingDestroy(e)) continue;
            const mat4 where = world->worldMatrix(e);
            const vec3 away = at - vec3(where[3]);
            if (glm::dot(away, away) > 16.0f) continue;
            vec3 outside(0.0f);
            float inside = -1.0e9f;
            for (int i = 0; i < 3; ++i) { // every shape fits a box of its size
                const float size = std::max(glm::length(vec3(where[i])), 1.0e-4f);
                const float over = std::abs(glm::dot(away, vec3(where[i])) / size) - 0.5f * size;
                outside[i] = std::max(over, 0.0f);
                inside = std::max(inside, over);
            }
            const float off = inside > 0.0f ? glm::length(outside) : -inside;
            if (off < least) least = off, best = e;
        }
        return best;
    }
};

void Marks::begin(World& world) {
    m = std::make_shared<Impl>();
    m->world = &world;
    setDetail(1.0f);
}

void Marks::build(World& world, Renderer& renderer) {
    begin(world);
    m->atlas = renderer.createTexture(atlasImage(), false);
}

void Marks::setDetail(float share) {
    if (!m) return;
    const auto kept = [&](float all) { return static_cast<size_t>(std::round(all * math::clamp(share, kLeast, 1.0f))); };
    m->surfaces.keep(kept(kSurfaces));
    m->machines.keep(kept(kMachines));
    m->soles.keep(kept(kFeet));
    m->tracks.keep(kept(kTracks));
}

void Marks::bullet(const vec3& at, const vec3& normal, Ground ground, float size) {
    if (!m) return;
    Impl& b = *m;
    if (ground == Ground::Wood) ground = Ground::Concrete;
    const float half = 0.5f * size * kAroundHole * (0.85f + 0.35f * b.random());
    b.flat(b.surfaces, at, normal, b.random() * math::kTau, half, b.version(ground), kBullet[static_cast<size_t>(ground)]);
}

void Marks::scorch(const vec3& at, const vec3& normal, float size) {
    if (!m) return;
    m->flat(m->surfaces, at, normal, m->random() * math::kTau, 0.5f * size * kAroundScorch, kScorchTile, kBurnt);
}

void Marks::machine(const vec3& at, const vec3& normal, bool plate, float size) {
    if (!m || !m->world) return;
    if (const Entity part = m->partAt(at); part != kNullEntity) machine(part, at, normal, plate, size);
}

void Marks::machine(Entity part, const vec3& at, const vec3& normal, bool plate, float size) {
    if (!m || !m->world || !m->world->valid(part)) return;
    Impl& b = *m;
    const mat4 where = b.world->worldMatrix(part);
    const mat4 stands = withoutScale(where);
    const vec3 back = unit(normal), away = at - vec3(where[3]);
    // The side that was hit: of those that face the gun, the one it is closest to.
    vec3 face = back;
    float nearest = 1.0e9f;
    const auto* shape = b.world->tryGet<CollisionShape>(part);
    if (shape && shape->type == CollisionShape::Type::Sphere) face = unit(away, back);
    else
        for (int i = 0; i < 3; ++i) {
            const float side = glm::dot(vec3(stands[i]), back) < 0.0f ? -1.0f : 1.0f;
            const float off = std::abs(0.5f * glm::length(vec3(where[i])) - side * glm::dot(away, vec3(stands[i])));
            if (glm::dot(vec3(stands[i]), back) * side > 0.1f && off < nearest) nearest = off, face = vec3(stands[i]) * side;
        }
    vec3 across, along;
    basis(face, b.random() * math::kTau, across, along);
    const mat4 in = glm::inverse(stands);
    Stuck s;
    s.part = part;
    s.at = vec3(in * vec4(at, 1.0f));
    s.across = vec3(in * vec4(across, 0.0f));
    s.along = vec3(in * vec4(along, 0.0f));
    s.half = 0.5f * size * kAroundHole * 1.25f * (0.85f + 0.35f * b.random()); // its hole is painted smaller, for longer cracks
    s.uv = b.version(plate ? Ground::Shell : Ground::Steel);
    s.strength = kOnMachine;
    b.machines.add(s);
}

void Marks::step(const vec3& ankle, float heading, const vec3& up, bool left) {
    if (!m) return;
    const vec3 ahead = yawForward(heading), across = unit(glm::cross(ahead, up), yawRight(heading));
    Flat f;
    f.along = glm::cross(up, across); // to the toes
    f.across = across;
    f.at = ankle + f.along * (0.5f * (kBallAhead - kHeelBehind) + 0.02f);
    f.half = 0.5f * kBoot * kAroundBoot;
    // The toes are at the top of the picture, and it is of the left boot.
    f.uv = left ? vec4(kFootTile.x, kFootTile.w, kFootTile.z, kFootTile.y) : vec4(kFootTile.z, kFootTile.w, kFootTile.x, kFootTile.y);
    f.strength = kFoot;
    m->soles.add(f);
}

void Marks::feet(const Sim& sim, const Footwork* steps, float water) {
    if (!m) return;
    const bool walks = steps && sim.alive() && sim.motor().state() == MoveState::Ground;
    for (int s = 0; s < 2; ++s) {
        Impl::Foot& f = m->feet[static_cast<size_t>(s)];
        if (!walks) {
            f.stood = false;
            continue;
        }
        const Foothold& h = steps->foot(s);
        const bool planted = h.standing && (!f.stood || glm::length(h.at - f.last) > 0.25f);
        f.stood = h.standing;
        if (!planted) continue;
        if (glm::length(h.at - f.last) < 0.04f) continue; // the same place again
        f.last = h.at;
        if (h.up.y < 0.9f || h.at.y < std::max(water, sim.waterAt(h.at)) || groundAt(sim, h.at) != Ground::Silt) continue;
        step(h.at, h.heading, h.up, s == 0);
    }
}

void Marks::roll(const WheelAt& at) {
    if (!m) return;
    Impl& b = *m;
    Impl::Wheel& w = b.wheel(at.robot, at.wheel);
    if (!at.down) return b.lift(w);
    const vec3 d = at.at - w.at;
    const float far = glm::length(d);
    if (!w.rolling || far > kJump) {
        b.lift(w);
        w.rolling = w.fresh = true;
        w.covered = false;
        w.at = at.at;
        w.open.width = at.width;
        w.open.right = at.right;
        return;
    }
    // In steps of one length, whatever the time between two pictures was: what is left over waits.
    const vec3 from = w.at;
    for (int i = 1; static_cast<float>(i) * kMarch <= far; ++i) b.march(w, from + d * (static_cast<float>(i) * kMarch / far), at.width);
}

void Marks::follow(const Sim& sim, float water, float) {
    if (!m || !m->world) return;
    Impl& b = *m;
    b.water = water;
    const vec3 you = sim.motor().feet();
    // The wheels of robots that are gone.
    std::erase_if(b.wheels, [&](Impl::Wheel& w) {
        for (const auto& r : sim.robots())
            if (r->id() == w.robot) return false;
        b.lift(w);
        return true;
    });
    std::erase_if(b.burnt, [&](int id) { return std::none_of(sim.robots().begin(), sim.robots().end(), [id](const auto& r) { return r->id() == id; }); });
    for (const auto& r : sim.robots()) {
        if (r->finished() && r->finishedFor() < 2.0f && std::find(b.burnt.begin(), b.burnt.end(), r->id()) == b.burnt.end()) {
            b.burnt.push_back(r->id());
            if (sim.waterAt(r->position()) < r->position().y) scorch(r->position(), math::kUp, wreckScorch(r->kind()));
        }
        const Chassis* c = r->chassis();
        if (!c) continue;
        const bool near = !r->dead() && glm::length(r->position() - you) < kHeard;
        const float width = r->kind() == RobotKind::Bulwark ? kBulwarkTread : kDroverTread * c->radius() / kDroverWheel;
        for (size_t i = 0; i < c->legs().size(); ++i) {
            const Chassis::Leg& leg = c->legs()[i];
            const vec3 hub = vec3(b.world->worldMatrix(leg.hub)[3]);
            WheelAt w{r->id(), static_cast<int>(i), vec3(hub.x, leg.ground, hub.z), width, leg.right, false};
            w.down = near && !leg.lost && hub.y - c->radius() - leg.ground < 0.05f && w.at.y > std::max(water, sim.waterAt(w.at)) && groundAt(sim, w.at) == Ground::Silt;
            roll(w);
        }
    }
}

void Marks::wash(float water) {
    if (!m) return;
    m->water = water;
    for (Flat& f : m->soles.all)
        if (f.at.y < water) f.go(kWashed);
    for (Piece& p : m->tracks.all)
        if (std::max(p.a.y, p.b.y) < water) p.go(kWashed);
}

void Marks::update(float dt) {
    if (!m) return;
    Impl& b = *m;
    wash(b.water);
    b.surfaces.update(dt, kSurfaceLife, 5.0f);
    std::erase_if(b.machines.all, [&](const Stuck& s) { return !b.world->valid(s.part) || b.world->pendingDestroy(s.part) || !b.world->has<HitShape>(s.part); });
    b.machines.update(dt, kMachineLife, 5.0f);
    b.soles.update(dt, kFootLife, kFootFade);
    b.tracks.update(dt, kTrackLife, kTrackFade);
}

const std::vector<DecalInstance>& Marks::seen(const vec3& eye, const vec3& ahead, float cone, float alpha) {
    static const std::vector<DecalInstance> none;
    if (!m) return none;
    Impl& b = *m;
    b.instances.clear();
    const bool look = glm::dot(ahead, ahead) > 0.5f;
    const float sine = std::sin(cone), cosine = std::cos(cone);
    // How much of a mark shows from here: nothing outside the view, less far away.
    const auto shows = [&](const vec3& at, float radius, float across, float far) {
        const vec3 d = at - eye;
        const float distance = glm::length(d);
        if (look && distance > radius) {
            const float front = glm::dot(d, ahead), side = std::sqrt(std::max(distance * distance - front * front, 0.0f));
            if (side * cosine - front * sine > radius) return 0.0f; // outside a cone round the picture
        }
        return math::saturate(2.0f * across / (far * std::max(distance, 0.1f)) - 1.0f);
    };
    const auto put = [&](const vec3& at, const vec3& across, const vec3& along, float half, const vec4& uv, float depth, float strength) {
        DecalInstance d;
        d.centerStrength = vec4(at, strength);
        d.acrossHalfWidth = vec4(across, half);
        d.alongHalfLength = vec4(along, half);
        d.uv = uv;
        d.shape = vec4(depth, 0.0f, 0.0f, strength);
        b.instances.push_back(d);
    };
    for (const Pool<Flat>* pool : {&b.surfaces, &b.soles})
        for (const Flat& f : pool->all) {
            const float s = f.strength * f.share() * shows(f.at, 1.5f * f.half, 2.0f * f.half, kFar);
            if (s > 0.004f) put(f.at, f.across, f.along, f.half, f.uv, std::max(kFlatDepth, 0.12f * f.half), s);
        }
    for (const Stuck& k : b.machines.all) {
        const mat4 stands = withoutScale(b.world->interpolatedWorldMatrix(k.part, alpha));
        const vec3 at = vec3(stands * vec4(k.at, 1.0f));
        const float s = k.strength * k.share() * shows(at, 1.5f * k.half, 2.0f * k.half, kFar);
        if (s > 0.004f) put(at, vec3(stands * vec4(k.across, 0.0f)), vec3(stands * vec4(k.along, 0.0f)), k.half, k.uv, kMachineDepth, s);
    }
    const auto piece = [&](const Piece& p, float share) {
        const float s = kTrack * share * shows(0.5f * (p.a + p.b), 0.5f * glm::length(p.b - p.a) + p.width, p.width, kFarTrack);
        if (s > 0.004f) b.instances.push_back(drawn(p, s));
    };
    for (const Piece& p : b.tracks.all) piece(p, p.share());
    for (const Impl::Wheel& w : b.wheels) { // up to where the wheels are
        if (!w.rolling || w.covered || w.fresh || w.open.a == w.open.b) continue;
        Piece p = w.open;
        p.joinB = w.way;
        piece(p, 1.0f);
    }
    return b.instances;
}

void Marks::draw(Renderer& renderer, float alpha) {
    if (!m || !m->atlas) return;
    const Camera& c = renderer.camera();
    const float up = std::tan(0.5f * c.fovY);
    const std::vector<DecalInstance>& all = seen(c.position, c.forward(), std::atan(up * std::sqrt(1.0f + 2.4f * 2.4f)), alpha); // no window is wider
    if (!all.empty()) renderer.drawDecals(all, m->atlas, kRelief);
}

void Marks::clear() {
    if (!m) return;
    m->surfaces.all.clear();
    m->machines.all.clear();
    m->soles.all.clear();
    m->tracks.all.clear();
    m->wheels.clear();
    m->feet = {};
}

Marks::Count Marks::count() const {
    if (!m) return {};
    return {m->surfaces.staying(), m->machines.staying(), m->soles.staying(), m->tracks.staying()};
}

} // namespace wl

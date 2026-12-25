#pragma once
// How deep the figure and the guns are in each other, as they are drawn: every point on the skin of a gun
// against the real shape of the body and what it wears, bone by bone.
#include "Contact.h"
#include "Feel.h"

namespace wl {

struct Overlap {
    float depth = 0.0f; // metres
    std::string where;  // the bone, or the other gun
    float time = 0.0f;
    vec3 on{0.0f};      // on the gun, in its file's space
};

struct Touching : Feel {
    std::array<std::shared_ptr<const Shape>, kWeaponCount> gunShapes;
    struct Worn { ModelRef model; std::shared_ptr<const Shape> shape; };
    std::vector<Worn> all; // the figure, then what it can wear on the back and the breast
    enum Of { Trunk, Head, Legs, Arms, Hands, Gear, Gun, kOf };
    static const char* name(int of) { return std::array<const char*, kOf>{"trunk", "head", "legs", "arms", "hands", "gear", "gun"}[static_cast<size_t>(of)]; }

    Touching() {
        const FigureShapes& shapes = *art.shapes;
        all.push_back({art.player, shapes.body});
        const auto wear = [&](ModelRef& model, const char* name, FigureShapes::Wear what) { model = bonesOf(modelFile(name), name), all.push_back({model, shapes.worn[what]}); };
        wear(art.smallPack, "small_pack", FigureShapes::SmallPack), wear(art.pack, "pack", FigureShapes::StandardPack), wear(art.bigPack, "big_pack", FigureShapes::BigPack);
        wear(art.vest50, "vest_50", FigureShapes::Vest50), wear(art.vest75, "vest_75", FigureShapes::Vest75);
        for (int g = 0; g < kWeaponCount; ++g) gunShapes[static_cast<size_t>(g)] = shapes.guns[static_cast<size_t>(g)];
    }

    static Of partOf(const std::string& bone) {
        for (const char* n : {"hand", "thumb", "index", "grip", "fore_twist"}) if (bone.starts_with(n)) return Hands;
        for (const char* n : {"arm", "fore", "elbow"}) if (bone.starts_with(n)) return Arms;
        for (const char* n : {"thigh", "shin", "foot", "toe", "knee", "hip_", "pouch"}) if (bone.starts_with(n)) return Legs;
        for (const char* n : {"head", "neck"}) if (bone.starts_with(n)) return Head;
        for (const char* n : {"pack", "hose", "back"}) if (bone.starts_with(n)) return Gear;
        return Trunk;
    }

    // The solids as they are drawn now.
    Solid worn(const ModelRef& model, const std::shared_ptr<const Shape>& shape) {
        Solid s;
        s.set(shape);
        const RobotModel* last = nullptr;
        for (auto [e, m] : world.registry().view<RobotModel>().each())
            if (m.model == model && m.opacity > 0.0f && !last) last = &m; // the newest comes first
        if (!last) return s;
        for (size_t i = 0; i < last->joints.size(); ++i)
            if (last->joints[i] != kNullEntity) s.put(static_cast<int>(i), world.get<Transform>(last->joints[i]).matrix());
        s.rest();
        return s;
    }
    Solid gunNow(int g) {
        Solid s;
        const GunFrame& f = figure.gunFrame(g);
        if (f.opacity <= 0.0f || !sim->guns().has(g)) return s;
        s.set(gunShapes[static_cast<size_t>(g)]);
        s.moveAll(f.body);
        const Shape& shape = *s.shape();
        for (size_t i = 0; i < shape.names.size(); ++i) {
            const mat4 bind = glm::inverse(shape.unposed[i]);
            if (shape.names[i] == "bolt" || shape.names[i] == "slide") s.put(static_cast<int>(i), f.action * bind);
            if (shape.names[i] == "magazine") s.put(static_cast<int>(i), f.magazine * bind);
        }
        return s;
    }

    // Every bone's own part of the body is cut off from the next: where a joint bends wide open, a place just under
    // the skin there counts as deep in one of them. So no place is deeper than the nearest skin is away.
    struct Skin {
        std::vector<vec3> at;
        void of(const Solid& s) {
            at.clear();
            for (const Shape::Point& p : s.shape()->skin) at.push_back(s.world(p));
        }
        float depth(const vec3& p, float d) const {
            float least = d * d;
            for (const vec3& q : at) least = std::min(least, glm::dot(q - p, q - p));
            return std::sqrt(least);
        }
    };

    // The deepest of now, by what it is in. first: the gun in the hands; second: those that are carried.
    using Row = std::array<Overlap, kOf>;
    std::array<Row, 2> now(float time, bool fingersToo = true) {
        std::array<Row, 2> r;
        std::vector<Solid> body;
        for (const Worn& w : all) body.push_back(worn(w.model, w.shape));
        std::vector<std::pair<int, Solid>> guns;
        for (int g = 0; g < kWeaponCount; ++g)
            if (Solid s = gunNow(g); s.shape()) guns.push_back({g, std::move(s)});
        const int held = sim->guns().current();
        std::vector<Skin> skins(body.size());
        for (const auto& [g, gun] : guns) {
            Row& row = r[g == held ? 0 : 1];
            for (const Shape::Point& p : gun.shape()->skin) {
                if (gun.shape()->names[static_cast<size_t>(p.bone)] == "magazine" && figure.gunFrame(g).magazineSize < 0.99f) continue;
                const vec3 at = gun.world(p);
                const auto take = [&](Of of, float distance, const std::string& where) {
                    if (-distance > row[of].depth) row[of] = {-distance, where, time, p.at};
                };
                for (size_t b = 0; b < body.size(); ++b) {
                    if (!body[b].shape()) continue;
                    for (int k = 0; k < 1; ++k) {
                        const Solid::Touch t = body[b].touch(at, 0.0f);
                        if (t.bone == Shape::kNoBone) continue;
                        const std::string& bone = body[b].shape()->names[static_cast<size_t>(t.bone)];
                        const Of of = b ? Gear : partOf(bone);
                        if (of == Hands && !fingersToo) continue;
                        if (-t.distance <= row[of].depth) continue;
                        if (t.distance < -0.015f && skins[b].at.empty()) skins[b].of(body[b]);
                        take(of, t.distance < -0.015f ? -skins[b].depth(at, -t.distance) : t.distance, bone);
                    }
                }
                for (const auto& [o, other] : guns)
                    if (o != g) {
                        const Solid::Touch t = other.touch(at, 0.0f);
                        if (t.bone != Shape::kNoBone) take(Gun, t.distance, weaponItem(o));
                    }
            }
        }
        return r;
    }

    void give(std::initializer_list<int> guns, int inHands, float vest = 0.0f) {
        (void)vest;
        Sim::Supplies all = sim->supplies();
        all.guns.guns.fill(false);
        for (const int g : guns) all.guns.guns[static_cast<size_t>(g)] = true;
        sim->supply(all);
        in.selectWeapon = inHands;
    }
};

// What the player does, for looking for overlaps.
struct Doing {
    const char* name;
    float from, to; // of the pictures that count
    std::function<void(Feel&, float)> play;
};
inline const std::vector<Doing>& doings() {
    static const auto once = [](float t, float at) { return std::abs(t - at) < 0.001f; };
    static const std::vector<Doing> all{
        {"stand", 0.9f, 1.6f, [](Feel&, float) {}},
        {"jog", 1.0f, 2.0f, [](Feel& f, float) { f.in.move = {0, 1}; }},
        {"strafe", 1.0f, 2.0f, [](Feel& f, float) { f.in.move = {1, 0}; }},
        {"sprint", 1.0f, 2.0f, [](Feel& f, float) { f.in.move = {0, 1}, f.in.sprint = true; }},
        {"aim", 1.0f, 1.8f, [](Feel& f, float t) { f.in.aim = t > 0.6f, f.in.move = {0, t > 1.4f ? 1.0f : 0.0f}; }},
        {"aim up", 1.0f, 1.5f, [](Feel& f, float) { f.in.aim = true, f.sim->setLook(-0.5f * math::kPi, 0.9f); }},
        {"aim down", 1.0f, 1.5f, [](Feel& f, float) { f.in.aim = true, f.sim->setLook(-0.5f * math::kPi, -0.9f); }},
        {"aim left shoulder", 0.6f, 1.8f, [](Feel& f, float t) { f.in.aim = true; if (once(t, 0.6f)) f.sim->swapShoulder(); }},
        {"fire", 0.9f, 1.6f, [](Feel& f, float t) { f.in.fireHeld = t > 0.9f, f.in.firePressed |= once(t, 0.9f) || once(t, 1.3f); }},
        {"crouch", 0.8f, 1.6f, [](Feel& f, float t) { f.in.crouchPressed |= once(t, 0.4f); }},
        {"crouch walk", 1.0f, 2.0f, [](Feel& f, float t) { f.in.crouchPressed |= once(t, 0.3f), f.in.move = {0, 1}; }},
        {"crouch aim", 1.0f, 1.8f, [](Feel& f, float t) { f.in.crouchPressed |= once(t, 0.3f), f.in.aim = true, f.in.move = {0, t > 1.4f ? 1.0f : 0.0f}; }},
        {"slide", 1.4f, 2.6f, [](Feel& f, float t) { f.in.move = {0, 1}, f.in.sprint = true, f.in.crouchPressed |= once(t, 1.4f); }},
        {"roll", 1.0f, 2.1f, [](Feel& f, float t) { f.in.move = {0, 1}, f.in.rollPressed |= once(t, 1.0f); }},
        {"jump", 1.0f, 2.2f, [](Feel& f, float t) { f.in.move = {0, 1}, f.in.jumpPressed |= once(t, 1.0f); }},
        {"reload", 1.0f, 3.6f, [](Feel& f, float t) { f.in.firePressed |= once(t, 0.7f), f.in.reloadPressed |= once(t, 1.0f); }},
        {"swap", 0.8f, 2.6f, [](Feel& f, float t) { if (once(t, 0.8f)) f.in.selectWeapon = f.sim->guns().has(kBodkin) && f.sim->guns().current() != kBodkin ? kBodkin : kHalyard; if (once(t, 1.7f)) f.in.selectWeapon = kGaff; }},
    };
    return all;
}

} // namespace wl

#include "LineGunView.h"
#include "Effects.h" // ringMesh
#include "Props.h"
#include <algorithm>

namespace wl {

namespace {
const vec3 kSteel = color::hex(0x5c6468), kDark = color::hex(0x26292b), kPaint = color::hex(0xb8452f), kBrass = color::hex(0xc8963c), kRope = color::hex(0x060708);
const vec3 kAmber = color::hex(0xffa326), kPale = color::hex(0xf2f4f5);
constexpr float kRopeThick = 0.007f, kRopeMore = 0.0013f; // m, and more for each metre from your eye, so that it still shows
constexpr int kPieces = 14;          // of one line

quat upTo(const vec3& way) {
    const vec3 n = glm::length(way) > 1e-4f ? glm::normalize(way) : math::kUp;
    if (n.y < -0.9999f) return glm::angleAxis(math::kPi, math::kRight);
    return glm::normalize(glm::rotation(math::kUp, n));
}
quat ahead(const vec3& way) { // -Z goes there
    const vec3 n = glm::length(way) > 1e-4f ? glm::normalize(way) : vec3(0, 0, -1);
    return glm::quatLookAt(n, std::abs(n.y) > 0.99f ? vec3(0, 0, 1) : math::kUp);
}
} // namespace

LineGunHold lineGunHeld(const GunLine& gun, float side) {
    LineGunHold h;
    h.turn = ahead(gun.direction);
    h.at = gun.grip + h.turn * vec3(0.13f * side, -0.05f, -0.22f); // a little out to the side, where you see it past your arm
    return h;
}

struct LineGunView::Impl {
    struct Model {
        std::vector<Entity> parts;
        std::vector<Transform> rest;
    };
    World* world = nullptr;
    Art art;
    Model gun, trolley;
    std::vector<Model> hooks, anchors;
    std::vector<Entity> rope;
    size_t roped = 0;
    Entity mark = kNullEntity;

    void show(Entity e, bool on) {
        if (auto* mr = world->tryGet<MeshRenderer>(e)) mr->visible = on;
    }
    Entity thing(const MeshRef& mesh, const Material& look) {
        const Entity e = world->create(Transform{});
        world->add<NoInterpolation>(e);
        if (mesh) world->add<MeshRenderer>(e, mesh, look).visible = false;
        return e;
    }
    static Material plain(const vec3& colour, float metallic, float roughness) {
        Material m;
        m.color = vec4(colour, 1.0f);
        m.metallic = metallic;
        m.roughness = roughness;
        return m;
    }
    void part(Model& m, const MeshRef& mesh, const vec3& at, const vec3& size, const vec3& colour, const quat& turn = quat(1, 0, 0, 0), float metallic = 0.6f) {
        m.parts.push_back(thing(mesh, plain(colour, metallic, 0.45f)));
        m.rest.push_back({at, turn, size});
    }
    bool model(Model& m, const char* name) {
        const Prop* prop = art.props ? art.props->find(name) : nullptr;
        if (!prop) return false;
        for (const PropPart& p : prop->parts) m.parts.push_back(thing(p.mesh, p.material)), m.rest.push_back(Transform{vec3(p.rest[3])});
        return true;
    }
    void put(Model& m, const vec3& at, const quat& turn) {
        for (size_t i = 0; i < m.parts.size(); ++i) {
            world->get<Transform>(m.parts[i]) = Transform{at + turn * m.rest[i].position, turn * m.rest[i].rotation, m.rest[i].scale};
            show(m.parts[i], true);
        }
    }
    void hide(Model& m) {
        for (const Entity e : m.parts) show(e, false);
    }

    Model makeGun() {
        Model m;
        if (model(m, "line_gun")) return m;
        const quat across = glm::angleAxis(0.5f * math::kPi, vec3(0, 0, 1)), along = glm::angleAxis(0.5f * math::kPi, math::kRight);
        part(m, art.cube, {0, -0.02f, 0.02f}, {0.04f, 0.13f, 0.06f}, kDark, glm::angleAxis(-0.25f, math::kRight), 0.1f); // grip
        part(m, art.cube, {0, 0.05f, -0.10f}, {0.07f, 0.08f, 0.36f}, kPaint, quat(1, 0, 0, 0), 0.3f);
        part(m, art.cylinder, {0, -0.02f, -0.18f}, {0.20f, 0.085f, 0.20f}, kRope, across, 0.1f); // the line on its drum
        for (const float side : {-1.0f, 1.0f}) part(m, art.cylinder, {0.05f * side, -0.02f, -0.18f}, {0.24f, 0.014f, 0.24f}, kSteel, across);
        part(m, art.cylinder, {0.085f, -0.02f, -0.18f}, {0.05f, 0.05f, 0.05f}, kBrass, across);
        part(m, art.cylinder, {0, 0.05f, -0.42f}, {0.055f, 0.34f, 0.055f}, kSteel, along);
        part(m, art.cylinder, {0, 0.05f, -0.56f}, {0.08f, 0.05f, 0.08f}, kDark, along);
        part(m, art.cube, {0, -0.03f, -0.36f}, {0.035f, 0.12f, 0.045f}, kDark, quat(1, 0, 0, 0), 0.1f); // for the other hand
        return m;
    }
    Model makeHook() { // its point is at the origin, its way in -Z
        Model m;
        if (model(m, "line_hook")) return m;
        const quat along = glm::angleAxis(0.5f * math::kPi, math::kRight);
        part(m, art.cylinder, {0, 0, 0.09f}, {0.028f, 0.20f, 0.028f}, kSteel, along, 0.8f);
        for (int i = 0; i < 3; ++i) {
            const quat round = glm::angleAxis(math::kTau * static_cast<float>(i) / 3.0f, vec3(0, 0, 1));
            part(m, art.cube, round * vec3(0, 0.045f, 0.045f), {0.018f, 0.018f, 0.12f}, kBrass, round * glm::angleAxis(-0.7f, math::kRight), 0.8f);
        }
        return m;
    }
    Model makeAnchor() { // stands on the origin
        Model m;
        if (model(m, "line_anchor")) return m;
        part(m, art.cylinder, {0, 0.85f, 0}, {0.05f, 1.70f, 0.05f}, kSteel, quat(1, 0, 0, 0), 0.8f);
        part(m, art.cylinder, {0, 0.02f, 0}, {0.30f, 0.04f, 0.30f}, kDark);
        part(m, art.cylinder, {0, 1.70f, 0}, {0.10f, 0.06f, 0.10f}, kPaint, quat(1, 0, 0, 0), 0.3f);
        for (int i = 0; i < 3; ++i) { // legs
            const quat round = glm::angleAxis(math::kTau * static_cast<float>(i) / 3.0f, math::kUp);
            part(m, art.cylinder, round * vec3(0, 0.30f, 0.16f), {0.03f, 0.68f, 0.03f}, kDark, round * glm::angleAxis(-0.5f, math::kRight));
        }
        return m;
    }
    Model makeTrolley() { // the line goes through the origin, along Z
        Model m;
        if (model(m, "line_trolley")) return m;
        const quat across = glm::angleAxis(0.5f * math::kPi, vec3(0, 0, 1));
        for (const float z : {-0.07f, 0.07f}) part(m, art.cylinder, {0, 0.025f, z}, {0.07f, 0.03f, 0.07f}, kBrass, across, 0.8f);
        part(m, art.cube, {0, -0.01f, 0}, {0.05f, 0.07f, 0.24f}, kPaint, quat(1, 0, 0, 0), 0.3f);
        part(m, art.cylinder, {0, -0.06f, 0}, {0.03f, 0.40f, 0.03f}, kDark, across); // to hold on to
        return m;
    }

    // One straight piece of it.
    void stretch(const vec3& a, const vec3& b, const vec3& eye) {
        const float length = glm::length(b - a);
        if (length < 1.0e-3f) return;
        if (roped == rope.size()) rope.push_back(thing(art.cylinder, plain(kRope, 0.0f, 0.9f)));
        const Entity e = rope[roped++];
        const float thick = kRopeThick + kRopeMore * glm::length(0.5f * (a + b) - eye);
        world->get<Transform>(e) = Transform{0.5f * (a + b), upTo(b - a), {thick, length, thick}};
        show(e, true);
    }
    // From the drum to the hook: slack while it flies or comes back, straight while the winch pulls.
    void hang(const vec3& a, const vec3& b, float sag, const vec3& eye) {
        vec3 before = a;
        for (int i = 1; i <= kPieces; ++i) {
            const float u = static_cast<float>(i) / static_cast<float>(kPieces);
            const vec3 p = math::lerp(a, b, u) - math::kUp * (4.0f * sag * u * (1.0f - u));
            stretch(before, p, eye);
            before = p;
        }
    }
};

void LineGunView::build(World& world, const Art& art) {
    m = std::make_shared<Impl>();
    Impl& b = *m;
    b.world = &world;
    b.art = art;
    b.gun = b.makeGun();
    b.trolley = b.makeTrolley();
    Material glow = Impl::plain(vec3(0.0f), 0.0f, 1.0f);
    glow.unlit = true;
    glow.castShadows = false;
    glow.emissive = kAmber;
    glow.emissiveIntensity = 4.0f;
    b.mark = b.thing(art.make ? art.make(ringMesh(40, 0.8f)) : nullptr, glow);
}

void LineGunView::update(const Sim& sim, float alpha) {
    if (!m) return;
    Impl& b = *m;
    const LineGun& line = sim.line();
    const vec3 eye = sim.camera(alpha).eye;
    b.roped = 0;
    size_t hooks = 0;
    const auto hook = [&](const vec3& at, const vec3& way) {
        if (hooks == b.hooks.size()) b.hooks.push_back(b.makeHook());
        b.put(b.hooks[hooks++], at, ahead(way));
    };

    // --- In the hands, with its line out ---
    const GunLine g = sim.gun(alpha);
    LineGunHold held = lineGunHeld(g, sim.cameraRig().side(alpha));
    if (line.busy()) {
        if (line.pulling()) held.at += held.turn * vec3(0.0f, 0.0f, -0.012f * std::sin(sim.time() * 47.0f)); // it strains
        b.put(b.gun, held.at, held.turn);
    } else {
        b.hide(b.gun);
    }
    const vec3 tip = line.busy() ? held.point(kLineGunTip) : g.grip - math::kUp * 0.5f; // from the hip while it winds in with the gun up
    if (line.out()) {
        vec3 at = math::lerp(line.hookBefore(), line.hook(), alpha);
        float sag = 0.02f;
        if (line.state() == LineGun::State::Reeling) {
            const float u = math::saturate(1.6f * line.ready());
            at = math::lerp(at, tip, u * u);
            sag = 0.05f * (1.0f - u);
        } else if (line.pulling()) {
            sag = 0.0f;
        }
        if (glm::length(at - tip) > 0.05f) {
            hook(at, at - tip);
            b.hang(tip, at, sag * glm::length(at - tip), eye);
        }
    } else if (line.aiming()) {
        hook(held.point(kLineGunTip + vec3(0, 0.03f, -0.04f)), g.direction);
    }

    // --- Lines that hang ---
    size_t anchors = 0;
    for (const FixedLine& l : line.lines()) {
        if (anchors == b.anchors.size()) b.anchors.push_back(b.makeAnchor());
        const vec3 out = l.to - l.from;
        b.put(b.anchors[anchors++], l.from - math::kUp * 1.7f, glm::angleAxis(std::atan2(-out.x, -out.z), math::kUp));
        hook(l.to, out);
        const float length = l.length();
        vec3 before = l.at(0.0f);
        for (int i = 1; i <= kPieces; ++i) {
            const vec3 p = l.at(length * static_cast<float>(i) / static_cast<float>(kPieces));
            b.stretch(before, p, eye);
            before = p;
        }
    }
    if (const LineGun::Ride* ride = line.riding(); ride && ride->slides) { // hand over hand there is only the line
        const FixedLine& l = line.lines()[static_cast<size_t>(ride->line)];
        const float at = ride->at - (ride->out ? 1.0f : -1.0f) * ride->speed * (1.0f - alpha) / 60.0f;
        b.put(b.trolley, l.at(at), ahead(l.at(at + 0.1f) - l.at(at)));
    } else {
        b.hide(b.trolley);
    }

    // --- Where the dot would send it ---
    bool marked = false;
    if (line.aiming()) {
        const LineAim a = sim.lineAim();
        if (a.on != LineOn::Nothing && a.on != LineOn::TooFar) {
            marked = true;
            const float size = 0.10f + 0.008f * glm::length(a.at - eye);
            b.world->get<Transform>(b.mark) = Transform{a.at + a.normal * 0.03f, upTo(a.normal), {size, 1.0f, size}};
            if (auto* mr = b.world->tryGet<MeshRenderer>(b.mark)) mr->material.emissive = a.works() ? kAmber : kPale, mr->visible = true;
        }
    }
    if (!marked) b.show(b.mark, false);
    for (size_t i = b.roped; i < b.rope.size(); ++i) b.show(b.rope[i], false);
    for (size_t i = hooks; i < b.hooks.size(); ++i) b.hide(b.hooks[i]);
    for (size_t i = anchors; i < b.anchors.size(); ++i) b.hide(b.anchors[i]);
}

} // namespace wl

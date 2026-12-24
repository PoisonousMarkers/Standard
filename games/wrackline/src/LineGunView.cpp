#include "LineGunView.h"
#include "Effects.h" // ringMesh
#include "Props.h"
#include <algorithm>
#include <cmath>

namespace wl {

namespace {
const vec3 kRope = color::hex(0x2c261d), kAmber = color::hex(0xffa326), kPale = color::hex(0xf2f4f5);
constexpr float kRopeThick = 0.006f, kRopeMore = 0.0020f; // m, and more for each metre from your eye, so that it still shows
constexpr int kPieces = 24;          // of one line
constexpr float kDrumRound = 0.060f; // m from the drum's middle to the line on it
// The hook, in the space of its file: its point is the origin and it goes ahead in -Z.
constexpr float kHinge = 0.021f, kHingeBack = 0.075f, kTail = 0.226f; // of the claws, out and back; the eye the line is tied to
constexpr float kShut = -0.27f, kOpen = 0.62f, kBites = 0.16f;       // radians a claw stands out: in the mouth of the gun, in the air, in something
constexpr float kDeep = 0.035f;      // m its point goes in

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

struct LineGunView::Impl {
    struct Model {
        std::vector<Entity> parts;
        std::vector<mat4> rest;
        std::vector<std::string> names;
    };
    struct Hook {
        Model shank;
        std::array<Model, 4> claws;
    };
    World* world = nullptr;
    Art art;
    Model gun, trolley;
    std::vector<Hook> hooks;
    std::vector<Model> anchors;
    std::vector<float> anchorThere; // less of one that stands between your eye and you
    std::vector<Entity> rope;
    size_t roped = 0;
    Entity mark = kNullEntity;
    vec3 trolleyAt{0.0f};
    quat trolleyTurn{1.0f, 0.0f, 0.0f, 0.0f};
    float trolleyThere = 0.0f;
    float turned = 0.0f, paidOut = 0.0f, tight = 0.0f, clock = 0.0f; // the drum; m of line that is out; the pull has it straight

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
    Model make(const char* name, const char* only = nullptr, const char* without = nullptr) {
        Model m;
        if (const Prop* prop = art.props ? art.props->find(name) : nullptr)
            for (const PropPart& p : prop->parts) {
                if ((only && p.name != only) || (without && p.name == without)) continue;
                m.parts.push_back(thing(p.mesh, p.material));
                m.rest.push_back(p.rest);
                m.names.push_back(p.name);
            }
        return m;
    }
    Hook makeHook() {
        Hook h;
        h.shank = make("line_hook", nullptr, "claw");
        for (Model& c : h.claws) c = make("line_hook", "claw");
        return h;
    }
    void put(Model& m, const vec3& at, const quat& turn, float opacity = 1.0f) {
        const mat4 to = glm::translate(mat4(1.0f), at) * glm::mat4_cast(turn);
        for (size_t i = 0; i < m.parts.size(); ++i) {
            mat4 rest = m.rest[i];
            if (m.names[i] == "drum") rest = rest * glm::mat4_cast(glm::angleAxis(turned, math::kRight));
            world->get<Transform>(m.parts[i]) = Transform::fromMatrix(to * rest);
            if (auto* mr = world->tryGet<MeshRenderer>(m.parts[i])) mr->visible = opacity > 0.02f, mr->material.color.a = opacity;
        }
    }
    void hide(Model& m) {
        for (const Entity e : m.parts) show(e, false);
    }
    void put(Hook& h, const vec3& at, const quat& turn, float open) {
        put(h.shank, at, turn);
        for (size_t i = 0; i < h.claws.size(); ++i) {
            const quat round = glm::angleAxis(math::kPi * (0.25f + 0.5f * static_cast<float>(i)), vec3(0, 0, 1));
            put(h.claws[i], at + turn * (round * vec3(0.0f, kHinge, 0.0f) + vec3(0.0f, 0.0f, kHingeBack)), turn * round * glm::angleAxis(open, math::kRight));
        }
    }
    void hide(Hook& h) {
        hide(h.shank);
        for (Model& c : h.claws) hide(c);
    }

    // One straight piece of it.
    void stretch(const vec3& a, const vec3& b, const vec3& eye) {
        const float length = glm::length(b - a);
        if (length < 1.0e-3f) return;
        if (roped == rope.size()) rope.push_back(thing(art.cylinder, plain(kRope, 0.0f, 0.95f)));
        const Entity e = rope[roped++];
        const float thick = kRopeThick + kRopeMore * glm::length(0.5f * (a + b) - eye);
        world->get<Transform>(e) = Transform{0.5f * (a + b), upTo(b - a), {thick, length + 0.4f * thick, thick}};
        show(e, true);
    }
    // From the gun to the hook. Loose it hangs through and runs in waves that die away towards both ends.
    void hang(const vec3& a, const vec3& b, float sag, float waves, const vec3& eye) {
        const vec3 way = b - a;
        const float length = glm::length(way);
        const quat turn = ahead(way);
        vec3 before = a;
        for (int i = 1; i <= kPieces; ++i) {
            const float u = static_cast<float>(i) / static_cast<float>(kPieces), free = 4.0f * u * (1.0f - u), along = 5.5f * u * length - 26.0f * clock;
            const vec3 p = math::lerp(a, b, u) - math::kUp * (sag * free) + turn * vec3(std::sin(along), std::cos(1.3f * along), 0.0f) * (waves * free);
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
    b.gun = b.make("line_gun");
    b.trolley = b.make("line_trolley");
    Material glow = Impl::plain(vec3(0.0f), 0.0f, 1.0f);
    glow.unlit = true;
    glow.castShadows = false;
    glow.emissive = kAmber;
    glow.emissiveIntensity = 4.0f;
    b.mark = b.thing(art.make ? art.make(ringMesh(40, 0.8f)) : nullptr, glow);
}

void LineGunView::update(const Sim& sim, const PlayerModel& player, float alpha, float dt) {
    if (!m) return;
    Impl& b = *m;
    b.clock = std::fmod(b.clock + dt, 1000.0f);
    const LineGun& line = sim.line();
    const vec3 eye = sim.camera(alpha).eye, chest = sim.motor().feet() + vec3(0.0f, 1.3f, 0.0f);
    b.roped = 0;
    size_t hooks = 0;
    const auto hook = [&](const vec3& at, const vec3& way, float open) {
        if (hooks == b.hooks.size()) b.hooks.push_back(b.makeHook());
        b.put(b.hooks[hooks++], at, ahead(way), open);
        return at - ahead(way) * vec3(0, 0, -kTail);
    };

    // --- The gun, on the pack or in the hands, with its line out ---
    const PlayerModel::ToolFrame& gun = player.toolFrame();
    const auto on = [&](const vec3& p) { return gun.at + gun.turn * p; };
    const vec3 tip = on(kLineGunTip);
    float out = 0.0f;
    if (line.out()) {
        vec3 at = math::lerp(line.hookBefore(), line.hook(), alpha);
        const vec3 mouth = on(kLineGunPoint);
        vec3 way = at - tip;
        float open = kOpen, sag = 0.0f, waves = 0.0f;
        const float far = glm::length(way);
        b.tight = line.pulling() ? math::damp(b.tight, 1.0f, 22.0f, dt) : 0.0f;
        if (line.state() == LineGun::State::Reeling) {
            const float u = math::saturate(1.35f * line.ready()), drawn = u * u * (3.0f - 2.0f * u);
            // Out of what it was in, down to the ground if it is far, and back to the mouth of the gun.
            at = math::lerp(at, mouth, drawn);
            at.y -= std::min(0.05f * far, 0.7f) * 4.0f * drawn * (1.0f - drawn);
            way = at - tip;
            sag = 0.05f * (1.0f - u), waves = 0.05f * (1.0f - u);
            open = math::lerp(kOpen, kShut, math::saturate(2.0f * u));
        } else if (line.pulling()) {
            sag = 0.03f * (1.0f - b.tight);
            waves = 0.030f * (1.0f - b.tight) + 0.0035f;
            open = kBites;
        } else { // the claws spring out as soon as they are free of the mouth
            open = math::lerp(kShut, kOpen, math::saturate((far - 0.4f) / 1.8f));
            sag = 0.022f, waves = 0.012f + 0.004f * far;
        }
        if (far > 0.05f && glm::length(way) > 0.12f) {
            const vec3 tail = hook(line.pulling() ? at + glm::normalize(way) * kDeep : at, way, open);
            b.hang(tip, tail, sag * glm::length(way), std::min(waves, 0.10f), eye);
            out = glm::length(way);
        }
    } else {
        b.tight = 0.0f;
        if (gun.opacity > 0.5f && line.has()) { // loaded, its eye held by a short loop from the rollers
            const quat turn = gun.turn;
            hook(on(kLineGunPoint), turn * vec3(0, 0, -1), kShut);
            b.stretch(tip, on(kLineGunPoint + vec3(0.0f, -0.040f, 0.055f)), eye);
        }
    }
    // The drum gives out what is needed; the motor winds it back.
    b.turned = std::fmod(b.turned + (out - b.paidOut) / kDrumRound, math::kTau);
    b.paidOut = out;
    if (gun.opacity > 0.02f) b.put(b.gun, gun.at, gun.turn, gun.opacity);
    else b.hide(b.gun);

    // --- Lines that hang ---
    size_t anchors = 0;
    const LineGun::Ride* ride = line.riding();
    for (size_t n = 0; n < line.lines().size(); ++n) {
        const FixedLine& l = line.lines()[n];
        if (anchors == b.anchors.size()) b.anchors.push_back(b.make("line_anchor")), b.anchorThere.push_back(1.0f);
        const vec3 way = l.to - l.from;
        const float length = l.length();
        const vec3 into = glm::normalize(way);
        const vec2 post = vec2(l.from.x, l.from.z) - vec2(eye.x, eye.z), you = vec2(chest.x, chest.z) - vec2(eye.x, eye.z);
        const float far = std::max(glm::length(you), 0.01f), along = glm::dot(post, you) / far, aside = std::abs(post.x * you.y - post.y * you.x) / far;
        float& there = b.anchorThere[anchors];
        there = math::damp(there, along > -0.3f && along < far - 0.25f && aside < 0.55f ? 0.12f : 1.0f, 14.0f, dt);
        b.put(b.anchors[anchors++], l.from - math::kUp * 1.7f, glm::angleAxis(std::atan2(-way.x, -way.z), math::kUp), there > 0.98f ? 1.0f : there);
        hook(l.to + into * kDeep, l.to - l.at(length - 0.3f), kBites);
        // Someone's weight draws it down where they hang, straight to both ends.
        const float hangsAt = ride && ride->line == static_cast<int>(n) ? ride->at : -1.0f;
        std::vector<vec3> points;
        const float end = length - kTail + kDeep;
        for (int i = 0; i <= kPieces; ++i) points.push_back(l.at(end * static_cast<float>(i) / static_cast<float>(kPieces)));
        if (hangsAt >= 0.0f) {
            points.push_back(l.at(hangsAt));
            std::sort(points.begin(), points.end(), [&](const vec3& p, const vec3& q) { return glm::dot(p, into) < glm::dot(q, into); });
            const vec3 weight = l.at(hangsAt);
            const float here = glm::dot(weight - l.from, into);
            for (vec3& p : points) { // both halves go straight from their end to the hands
                const float at = glm::dot(p - l.from, into), u = at < here ? at / std::max(here, 1e-3f) : (length - at) / std::max(length - here, 1e-3f);
                p = math::lerp(at < here ? l.from : l.to, weight, math::saturate(u));
            }
        }
        for (size_t i = 1; i < points.size(); ++i) b.stretch(points[i - 1], points[i], eye);
    }
    if (ride && ride->slides) { // hand over hand there is only the line
        const FixedLine& l = line.lines()[static_cast<size_t>(ride->line)];
        const float at = ride->at - (ride->out ? 1.0f : -1.0f) * ride->speed * (1.0f - alpha) / 60.0f;
        b.trolleyAt = l.at(at), b.trolleyTurn = ahead((l.at(at + 0.1f) - l.at(at)) * (ride->out ? 1.0f : -1.0f));
    }
    b.trolleyThere = math::clamp(b.trolleyThere + (ride && ride->slides ? dt : -dt) / 0.12f, 0.0f, 1.0f);
    b.put(b.trolley, b.trolleyAt, b.trolleyTurn, b.trolleyThere);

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

#include "RaidProps.h"
#include "RaidGround.h"
#include "PlayerMotor.h"
#include <algorithm>
#include <cmath>

namespace wl {

namespace {
constexpr float kCable = 14.0f; // height of the skips' cable on the grey ground
constexpr float kCableOver = 15.0f; // on the Flats: over the place where you board
// Origins in the models of what moves.
const vec3 kDrum(0.0f, 0.708f, 0.0f), kBell(0.0f, 2.058f, 0.0f), kRod(0.0f, 2.46f, 0.0f);
constexpr u32 kAmberPaint = 0xffa326, kSteel = 0x5d666b, kDark = 0x2a3034, kGold = 0xe3b23c;
} // namespace

RaidProps::Prop RaidProps::prop(const vec3& at) { return {m_world->create(Transform{at}), {}, {}}; }

Entity RaidProps::piece(Prop& p, const MeshRef& mesh, const vec3& at, const vec3& size, u32 colour, bool lit) {
    const Entity e = m_world->create(Transform{at, quat(1, 0, 0, 0), size});
    m_world->setParent(e, p.root, false);
    Material m;
    m.color = color::hex(colour, 1.0f);
    m.roughness = 0.7f;
    m.unlit = lit;
    m.castShadows = !lit;
    m_world->add<MeshRenderer>(e, mesh, m);
    p.pieces.push_back(e);
    return e;
}

// A lamp's glass: dark in its own colour, and lit from inside, so its shape still shows.
static void shine(Material& m, u32 colour) {
    const vec3 c(color::hex(colour, 1.0f));
    m.color = vec4(0.35f * c, 1.0f);
    m.emissive = c;
    m.emissiveIntensity = 2.4f;
}

bool RaidProps::model(Prop& p, const std::string& name, u32 lamp, const mat4& at) {
    const wl::Prop* m = m_models ? m_models->find(name) : nullptr;
    if (!m) return false;
    for (const PropPart& part : m->parts) {
        const Entity e = m_world->create(Transform::fromMatrix(at * part.rest));
        m_world->setParent(e, p.root, false);
        Material look = part.material;
        if (part.name == "lamp" || part.name == "button") {
            look.albedo = nullptr;
            look.emissiveMap = nullptr;
            look.roughness = 0.25f;
            look.unlit = false;
            look.castShadows = false;
            shine(look, lamp);
            PointLightComponent light; // a touch of its colour on what is around it
            light.color = vec3(color::hex(lamp, 1.0f));
            light.intensity = part.name == "lamp" ? 3.0f : 0.8f;
            light.radius = part.name == "lamp" ? 9.0f : 3.0f;
            light.castShadows = false;
            m_world->add<PointLightComponent>(e, light);
        }
        m_world->add<MeshRenderer>(e, part.mesh, look);
        p.pieces.push_back(e);
        p.named.emplace_back(part.name, e);
    }
    return true;
}

void RaidProps::move(Prop& p, std::string_view mesh, const quat& turn, const vec3& from, const vec3& size) {
    for (auto& [name, e] : p.named)
        if (name == mesh) m_world->get<Transform>(e) = Transform{from, turn, size};
}

void RaidProps::solid(const vec3& at, const vec3& size) {
    const Entity e = m_world->create(Transform{at});
    m_world->add<RigidBody>(e, RigidBody::fixed(kLayerWorld));
    m_world->add<CollisionShape>(e, CollisionShape::box(size * 0.5f));
}

void RaidProps::put(Prop& p, const vec3& at, bool visible, bool jump, float yaw) {
    const Transform to{at, glm::angleAxis(yaw, math::kUp)};
    if (jump) m_world->setTransformImmediate(p.root, to);
    else m_world->get<Transform>(p.root) = to;
    for (const Entity e : p.pieces) m_world->get<MeshRenderer>(e).visible = visible;
}

namespace {

constexpr float kOpenSea = 1700.0f; // m from the middle of the map
constexpr float kSeaWind = 22.0f; // degrees: where the weather's clouds go too (Weather.cpp)

// The ground as the water sees it, one height for each of the terrain's.
std::shared_ptr<const WaterBed> groundUnder(const RaidLand& land, const RaidLand::Sea& wide) {
    auto bed = std::make_shared<WaterBed>();
    bed->cell = std::max(wide.size.x, wide.size.y) / 1024.0f;
    bed->origin = wide.middle - 0.5f * wide.size;
    bed->width = static_cast<int>(wide.size.x / bed->cell) + 1;
    bed->height = static_cast<int>(wide.size.y / bed->cell) + 1;
    bed->heights.reserve(static_cast<size_t>(bed->width) * static_cast<size_t>(bed->height));
    for (int z = 0; z < bed->height; ++z)
        for (int x = 0; x < bed->width; ++x)
            bed->heights.push_back(land.height(bed->origin.x + static_cast<float>(x) * bed->cell, bed->origin.y + static_cast<float>(z) * bed->cell));
    return bed;
}

} // namespace

void RaidProps::build(World& world, const Art& art, const RaidMap& map, const RaidRules& rules, const RaidLand& land) {
    m_world = &world;
    m_map = map;
    m_flats = map.lockdown || land.key() == std::string(kFlatsLand);
    const RaidLand::Sea wide = land.sea();
    m_low = map.lockdown ? -1.0e9f : rules.tide.start;
    m_models = art.props;
    if (map.lockdown && art.make) buildControls(art);
    const MeshRef cube = art.cube, ball = art.sphere, tube = art.cylinder;
    constexpr float w = RaidGround::kHalfWidth, shore = RaidGround::kShore, barrage = RaidGround::kBarrage;

    if (!map.lockdown) {
        m_water = m_world->create(Transform{{wide.middle.x, m_low, wide.middle.y}}, "Sea");
        WaterVolume sea;
        sea.size = wide.size;
        if (m_flats) { // it goes on to the horizon beyond the barrage, not only to the end of the ground
            sea.size = {kOpenSea * 2.0f, 0.5f * wide.size.y + kOpenSea};
            m_world->get<Transform>(m_water).position.z = wide.middle.y + 0.5f * (sea.size.y - wide.size.y);
        }
        sea.depth = 20.0f;
        sea.waveHeight = 0.07f;
        sea.waveLength = 5.0f;
        sea.windAngle = kSeaWind;
        sea.rippleCell = 0.08f; // fine enough for the rings of a drop, and 20 m of them round the eye
        sea.wind = 5.0f; // from setWind() on, the weather's
        sea.buoyancy = sea.absorbFluid = false;
        sea.look.color = vec3(0.345f, 0.33f, 0.285f); // silt: grey-brown, never green or blue
        sea.look.tintDistance = 0.42f;               // the ground is gone under a good half metre of it
        sea.look.foam = 0.5f;
        sea.bed = groundUnder(land, wide);
        m_world->add<WaterVolume>(m_water, sea);
    }

    if (!m_flats) { // there it is in the land's model
        Prop cable = prop({RaidGround::kSkips, kCable, 0.5f * (shore + barrage)});
        piece(cable, cube, {}, {0.08f, 0.08f, shore - barrage}, kDark);
    }

    m_goes.assign(map.exits.size(), -10.0);
    for (const ExitPlace& e : map.exits) {
        Gate& gate = m_gates.emplace_back();
        Prop thing, ride, winch;
        if (m_flats) flatsExit(e, art, thing, ride, winch);
        else switch (e.kind) {
        case ExitKind::Breach:
        case ExitKind::Hoist: break; // only on the Uplands
        case ExitKind::Gate: {
            // An arch on the left wall; you leave over the plate in front of it.
            Prop arch = prop({-w, e.at.y, e.at.z});
            piece(arch, cube, {0.05f, 2.1f, 0.0f}, {0.1f, 4.2f, 4.0f}, 0x1d2326);
            for (const float side : {-1.0f, 1.0f}) solid(vec3(-w, e.at.y, e.at.z) + vec3(0.5f, 2.1f, side * 2.35f), {1.0f, 4.2f, 0.7f});
            piece(arch, cube, {e.at.x + w, 0.01f, 0.0f}, {2.0f * e.half.x, 0.03f, 2.0f * e.half.y}, 0x6fae88);
            gate.body = prop({-w + 0.5f, e.at.y, e.at.z}); // its front is -Z and has to look away from the wall
            if (model(gate.body, "exit_gate", 0xffffff, glm::mat4_cast(glm::angleAxis(-0.5f * math::kPi, math::kUp)))) break;
            for (const float side : {-1.0f, 1.0f}) piece(arch, cube, {0.5f, 2.1f, side * 2.35f}, {1.0f, 4.2f, 0.7f}, 0x4f8f6a);
            piece(arch, cube, {0.5f, 4.6f, 0.0f}, {1.0f, 0.8f, 5.4f}, 0x4f8f6a);
            gate.lamp = prop({-w + 1.05f, e.at.y + 4.6f, e.at.z});
            piece(gate.lamp, cube, {}, {0.1f, 0.3f, 2.4f}, 0xffffff, true);
            break;
        }
        case ExitKind::Skip: {
            // A mast with an arm over the place where the car stops, and the post with the call button.
            Prop pylon = prop({0.0f, 0.0f, 0.0f});
            const float high = kCable - e.board.y;
            const vec3 foot = e.board + vec3(3.4f, 0.5f * high, 0.0f);
            piece(pylon, cube, foot, {0.6f, high, 0.6f}, 0x3f6f9a);
            solid(foot, {0.6f, high, 0.6f});
            piece(pylon, cube, {e.board.x + 1.6f, kCable - 0.2f, e.board.z}, {4.2f, 0.4f, 0.4f}, 0x3f6f9a);
            solid(e.at + vec3(0.0f, 0.65f, 0.0f), {0.35f, 1.3f, 0.35f});
            thing = prop(e.at);
            if (!model(thing, "exit_call_post", 0x7cc4ff)) {
                piece(pylon, cube, e.at + vec3(0.0f, 0.65f, 0.0f), {0.35f, 1.3f, 0.35f}, 0x3f6f9a);
                piece(pylon, cube, e.at + vec3(0.0f, 1.4f, 0.0f), {0.3f, 0.2f, 0.3f}, 0x7cc4ff, true);
            }
            // The winch that is heard for a hundred metres stands behind the mast.
            const vec3 back = e.board + vec3(3.4f, 0.0f, 0.8f);
            winch = prop(back);
            if (model(winch, "exit_winch", 0xffffff)) solid(back + vec3(0.0f, 0.6f, 0.0f), {1.6f, 1.2f, 1.0f});
            // The car: something to stand on, four posts and a roof on a rod.
            ride = prop(e.board);
            if (model(ride, "exit_skip_car", kAmberPaint)) break;
            piece(ride, cube, {0.0f, 0.06f, 0.0f}, {2.2f, 0.12f, 2.2f}, 0x7cb0dc);
            for (const float x : {-1.0f, 1.0f})
                for (const float z : {-1.0f, 1.0f}) piece(ride, cube, {x, 1.2f, z}, {0.1f, 2.3f, 0.1f}, 0x3f6f9a);
            piece(ride, cube, {0.0f, 2.4f, 0.0f}, {2.3f, 0.12f, 2.3f}, 0x7cb0dc);
            piece(ride, ball, {0.0f, 2.6f, 0.0f}, vec3(0.35f), kAmberPaint, true);
            piece(ride, cube, {}, vec3(1.0f), kDark); // the rod: its length is set in placeProps()
            break;
        }
        case ExitKind::Boat: {
            thing = prop(e.at);
            if (!model(thing, "exit_bell_buoy", 0xfff0a0)) {
                piece(thing, tube, {0.0f, 0.15f, 0.0f}, {1.2f, 0.7f, 1.2f}, 0xc8452f);
                piece(thing, art.cone, {0.0f, 1.2f, 0.0f}, {0.9f, 1.4f, 0.9f}, 0xe07a4a);
                piece(thing, ball, {0.0f, 1.95f, 0.0f}, vec3(0.42f), kGold);          // the bell
                piece(thing, cube, {0.0f, 2.35f, 0.0f}, {0.16f, 0.4f, 0.16f}, 0xfff0a0, true);
            }
            ride = prop(e.board);
            if (model(ride, "exit_boat", kAmberPaint)) break;
            piece(ride, cube, {0.0f, 0.05f, 0.0f}, {2.2f, 0.3f, 5.0f}, 0x7a4a32);
            for (const float x : {-1.1f, 1.1f}) piece(ride, cube, {x, 0.35f, 0.0f}, {0.12f, 0.5f, 5.0f}, 0xb5583a);
            for (const float z : {-2.5f, 2.5f}) piece(ride, cube, {0.0f, 0.35f, z}, {2.3f, 0.5f, 0.12f}, 0xb5583a);
            piece(ride, cube, {0.0f, 1.7f, 1.9f}, {0.12f, 3.0f, 0.12f}, kSteel);
            piece(ride, ball, {0.0f, 3.3f, 1.9f}, vec3(0.35f), kAmberPaint, true);
            break;
        }
        case ExitKind::Hatch: {
            Prop& hatch = thing;
            hatch = prop(e.at);
            if (model(hatch, "exit_hatch", 0xc9a6ff)) break;
            piece(hatch, cube, {0.0f, 0.06f, 0.0f}, {2.4f, 0.12f, 2.4f}, 0x6b4f8c);
            piece(hatch, tube, {0.0f, 0.17f, 0.0f}, {1.5f, 0.12f, 1.5f}, 0xa98bd0);
            piece(hatch, cube, {0.0f, 0.28f, 0.0f}, {0.8f, 0.1f, 0.12f}, kDark);
            piece(hatch, cube, {1.6f, 1.5f, 0.0f}, {0.1f, 3.0f, 0.1f}, 0x6b4f8c);
            piece(hatch, cube, {1.6f, 3.1f, 0.0f}, {0.3f, 0.3f, 0.3f}, 0xc9a6ff, true);
            break;
        }
        }
        if (e.kind == ExitKind::Skip) {
            // A square grab rail under the roof can be reached from any entrance.
            const size_t rod = ride.pieces.size() - 1;
            constexpr float half = ExitMotion::railHalf, height = ExitMotion::railHeight;
            for (float end : {-half, half}) {
                piece(ride, cube, {end, height, 0.0f}, {0.04f, 0.04f, 1.0f}, 0xb7b6a1);
                piece(ride, cube, {0.0f, height, end}, {0.92f, 0.04f, 0.04f}, 0xb7b6a1);
                for (float cross : {-half, half})
                    piece(ride, tube, {end, 2.12f, cross}, {0.042f, 0.46f, 0.042f}, kSteel);
            }
            if (ride.named.empty()) std::swap(ride.pieces[rod], ride.pieces.back()); // fallback rod goes last
        }
        if (e.kind == ExitKind::Hatch && !thing.named.empty()) {
            // A dark well just above the baked floor and two inset ladder rungs.
            piece(thing, tube, {0.0f, 0.031f, 0.0f}, {1.35f, 0.014f, 1.35f}, 0x080c10, true);
            for (float x : {-0.26f, 0.26f})
                piece(thing, cube, {x, 0.065f, 0.54f}, {0.043f, 0.05f, 0.25f}, 0x22282a);
            piece(thing, cube, {0.0f, 0.067f, 0.56f}, {0.52f, 0.035f, 0.042f}, 0x353c3d);
            piece(thing, cube, {0.0f, 0.055f, 0.44f}, {0.52f, 0.030f, 0.036f}, 0x151a1d);
        }
        if (e.kind == ExitKind::Boat) {
            // Mooring cleats, clear of the boarding space amidships.
            for (float x : {-1.10f, 1.10f}) {
                piece(ride, cube, {x, 0.635f, 1.48f}, {0.11f, 0.06f, 0.16f}, kSteel);
                piece(ride, cube, {x, 0.68f, 1.48f}, {0.075f, 0.04f, 0.32f}, 0x969b90);
            }
            // A swimmer can pull the lanyard from either side of the buoy.
            thing.named.emplace_back("lanyard", piece(thing, cube, {}, {0.023f, 1.5f, 0.023f}, 0xb7aa89));
            thing.named.emplace_back("grip", piece(thing, tube, {}, {0.075f, 0.17f, 0.075f}, 0xdcd0ae));
        }
        if (e.kind == ExitKind::Gate) {
            // A telescoping grille sits behind the arch. The plate that trips it remains clear.
            gate.shutter = prop({});
            gate.guides = prop({});
            gate.plate = prop({});
            piece(gate.plate, cube, {0.0f, 0.0f, 0.10f}, {0.40f, 0.31f, 0.12f}, 0x283338);
            piece(gate.plate, cube, {0.0f, 0.0f, 0.05f}, {0.31f, 0.22f, 0.06f}, 0x748489);
            piece(gate.plate, cube, {}, {0.17f, 0.12f, 0.03f}, 0x92c5bc, true);
            for (float x : {-0.17f, 0.17f}) {
                for (float y : {-0.12f, 0.12f})
                    piece(gate.plate, cube, {x, y, 0.032f}, vec3(0.026f), 0xb2b4a6);
                for (float edge : {-1.95f, 1.95f})
                    piece(gate.guides, cube, {edge, 2.10f, 0.35f + x}, {0.095f, 4.2f, 0.065f}, 0x263238);
            }
            for (int n = 0; n < 12; ++n)
                piece(gate.shutter, cube, {}, {4.04f, 0.355f, 0.08f}, n == 0 ? 0x314341 : n % 2 == 0 ? 0x404944 : 0x3c4641);
        }
        m_exitProps.push_back(std::move(thing));
        m_rides.push_back(std::move(ride));
        m_winches.push_back(std::move(winch));
    }

    // Tall enough to be seen from anywhere on the ground.
    m_packProp = prop({});
    piece(m_packProp, cube, {0.0f, 6.5f, 0.0f}, {0.12f, 11.0f, 0.12f}, kAmberPaint, true); // from over the pack; first: what packThere() asks
    if (!model(m_packProp, "loot_lost_pack", 0)) piece(m_packProp, cube, {0.0f, 0.3f, 0.0f}, {0.75f, 0.6f, 0.5f}, 0x8a5a2c);

}

void RaidProps::place(const Raid* raid, bool jump, const ExitMotion& motion) {
    const auto paint = [&](Entity e, u32 colour) { m_world->get<MeshRenderer>(e).material.color = color::hex(colour, 1.0f); };
    Transform sea;
    sea.position.y = m_low;
    if (!m_map.lockdown) {
        sea = m_world->get<Transform>(m_water);
        sea.position.y = raid ? raid->water() : m_low;
        if (jump) m_world->setTransformImmediate(m_water, sea);
        else m_world->get<Transform>(m_water) = sea;
    }

    for (size_t i = 0; i < m_exitProps.size(); ++i) {
        const ExitPlace& place = raid ? raid->place(i) : m_map.exits[i];
        const ExitMotion m = motion.index == static_cast<int>(i) ? motion : ExitMotion{};
        if (place.kind == ExitKind::Breach || place.kind == ExitKind::Hoist) {
            moveExtraction(i, place, raid, m, jump);
            continue;
        }
        if (place.kind == ExitKind::Gate) {
            Gate& gate = m_gates[i];
            const vec3 at = m_flats ? place.at : m_world->get<Transform>(gate.body.root).position;
            const float yaw = m_flats ? place.yaw : -0.5f * math::kPi;
            put(gate.shutter, at, true, jump, yaw);
            put(gate.guides, at, true, jump, yaw);
            const float stroke = m.stroke();
            put(gate.plate, m.gateButton(place) + yawForward(yaw) * stroke, true, jump, yaw);
            m_world->get<Transform>(gate.plate.pieces[2]).position.z = stroke;
            for (size_t n = 0; n < gate.shutter.pieces.size(); ++n) {
                const float h = 0.18f + 0.35f * static_cast<float>(n);
                m_world->get<Transform>(gate.shutter.pieces[n]).position = {0.0f, std::min(h + ExitMotion::shutterLift * m.gate(), 4.19f), 0.35f + 0.009f * static_cast<float>(n)};
            }
            const u32 lamp = !raid || raid->open(i) ? 0x9dffb8 : 0xff5a4a;
            for (const auto light : gate.lamp.pieces) paint(light, lamp);
            for (const auto& [name, e] : gate.body.named)
                if (name == "lamp") {
                    shine(m_world->get<MeshRenderer>(e).material, lamp);
                    m_world->get<PointLightComponent>(e).color = vec3(color::hex(lamp, 1.0f));
                }
        }
        const auto afloat = [&](const vec3& at) { return vec3(at.x, std::max(at.y, sea.position.y), at.z); };
        const bool coming = m.film ? m.until > 0.0f : raid && raid->exit(i).state == Raid::ExitState::Coming;
        const float t = m.film ? m.call : raid ? static_cast<float>(raid->seconds()) + std::max(m.left, 0.0f) : 0.0f;
        if (place.kind == ExitKind::Hatch) {
            move(m_exitProps[i], "lid", m.lidTurn(), ExitMotion::hinge);
            move(m_exitProps[i], "lock", m.lockTurn(), m.lockCentre());
        }
        if (place.kind == ExitKind::Skip) {
            move(m_exitProps[i], "button", quat(1, 0, 0, 0), {0.0f, m.skipButton(), 0.0f});
        }
        if (place.kind == ExitKind::Skip && coming) move(m_winches[i], "drum", glm::angleAxis(std::fmod(3.0f * t, math::kTau), math::kRight), kDrum);
        if (place.kind == ExitKind::Boat) {
            const float ring = coming ? 0.40f * std::sin(5.0f * t) : 0.06f * std::sin(1.1f * t);
            move(m_exitProps[i], "bell", glm::angleAxis(ring, math::kRight), kBell);
            const vec3 grip = glm::angleAxis(-place.yaw, math::kUp) * (m.bellGrip(place, sea.position.y) - afloat(place.at));
            const vec3 top = kBell - glm::angleAxis(ring, math::kRight) * (math::kUp * 0.33f);
            move(m_exitProps[i], "lanyard", glm::rotation(math::kUp, glm::normalize(top - grip)), 0.5f * (top + grip), {0.023f, glm::length(top - grip), 0.023f});
            move(m_exitProps[i], "grip", quat(1, 0, 0, 0), grip, {0.075f, 0.17f, 0.075f});
        }
        if (m_exitProps[i].root != kNullEntity) put(m_exitProps[i], place.kind == ExitKind::Boat ? afloat(place.at) : place.at, true, jump, place.yaw);
        if (m_rides[i].root == kNullEntity) continue;
        const bool here = m.film ? m.until <= 0.0f : raid && raid->exit(i).state == Raid::ExitState::Here;
        const float until = m.film ? m.until : coming ? static_cast<float>(raid->exit(i).comes - raid->seconds()) : 0.0f;
        if (jump) m_goes[i] = -10.0;
        if (here && raid && !m.film) m_goes[i] = raid->exit(i).goes;
        const float missed = raid ? static_cast<float>(raid->seconds() - m_goes[i]) : -1.0f;
        const bool gone = !here && !coming && missed >= 0.0f && missed < 3.4f;
        const vec3 at = ridePosition(place, sea.position.y, until, gone ? missed + ExitMotion::departureDelay(place.kind) : m.left);
        const bool visible = here || (coming && until <= ExitMotion::approach) || gone;
        put(m_rides[i], at, visible, jump || !rideThere(i), place.yaw);
        for (const auto& [name, e] : m_rides[i].named)
            if (name == "lamp") {
                // An absent ride should not take a slot from a visible light.
                auto& light = m_world->get<PointLightComponent>(e);
                light.enabled = visible;
                light.intensity = visible ? 3.0f : 0.0f;
            }
        if (place.kind == ExitKind::Skip) {
            const float cable = m_flats ? place.board.y + kCableOver : kCable;
            if (!m_rides[i].named.empty()) { // up to the cable, whatever the height; its eye goes with the end of it
                const float rod = std::max(0.1f, cable - at.y - kRod.y);
                move(m_rides[i], "rod", quat(1, 0, 0, 0), kRod, {1.0f, rod, 1.0f});
                move(m_rides[i], "rod_eye", quat(1, 0, 0, 0), kRod + vec3(0.0f, rod + 0.075f, 0.0f));
                continue;
            }
            const float rod = std::max(0.1f, cable - at.y - 2.4f);
            m_world->setTransformImmediate(m_rides[i].pieces.back(), Transform{{0.0f, 2.4f + 0.5f * rod, 0.0f}, quat(1, 0, 0, 0), {0.08f, rod, 0.08f}});
        }
    }
    const bool lost = raid && raid->lostPack();
    put(m_packProp, lost ? raid->lostPack()->at : vec3(0.0f), lost, jump);
}

bool RaidProps::rideThere(size_t exit) const { return m_rides[exit].root != kNullEntity && m_world->get<MeshRenderer>(m_rides[exit].pieces[0]).visible; }
bool RaidProps::packThere() const { return m_world->get<MeshRenderer>(m_packProp.pieces[0]).visible; }
void RaidProps::setWind(float speed) {
    if (m_map.lockdown) return;
    WaterVolume& sea = m_world->get<WaterVolume>(m_water);
    sea.wind = std::clamp(speed, 1.0f, 12.0f);
    sea.waveHeight = 0.03f + 0.008f * sea.wind;
}

void RaidProps::setSubmergedView(bool submerged) {
    if (m_map.lockdown || m_water == kNullEntity) return;
    // Give the swimmer sight of a doorway across a room. Above water the
    // original shallow tint still hides the bed and submerged objects.
    m_world->get<WaterVolume>(m_water).look.tintDistance = submerged ? 2.4f : 0.42f;
}

float RaidProps::sea() const { return m_map.lockdown ? m_low : m_world->get<Transform>(m_water).position.y; }

} // namespace wl

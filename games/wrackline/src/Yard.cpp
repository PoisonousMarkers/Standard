#include "Yard.h"
#include "RobotModel.h"
#include <algorithm>

namespace wl {

namespace {
const vec3 kGround = color::hex(0x8b8d88), kWall = color::hex(0xa9aaa4), kBlock = color::hex(0xb9b6ab);
const vec3 kClimb = color::hex(0xe0b43a), kNoClimb = color::hex(0xb8452f), kRamp = color::hex(0x9fa89f);
const vec3 kCover = color::hex(0x8f9aa0), kRuin = color::hex(0xb0a798), kTank = color::hex(0x6f8587);
constexpr float kHalfX = 60.0f, kHalfZ = 40.0f;
} // namespace

const char* areaName(Area a) {
    switch (a) {
    case Area::Course: return "Movement course";
    case Area::Water: return "Water tank";
    case Area::Range: return "Firing lane";
    case Area::Pen: return "Drover pen";
    case Area::Arena: return "Mixed arena";
    case Area::Heavy: return "Bulwark ground";
    case Area::Show: return "Model show";
    default: return "";
    }
}

const char* areaHint(Area a) {
    switch (a) {
    case Area::Course: return "Yellow edges can be climbed: press Space as you reach one. Red edges are too high.";
    case Area::Water: return "Steps down to 0.3, 0.7, 1.2 and 2 metres. The dark strip is deep silt: slow, but quiet.";
    case Area::Range: return "Targets at 10, 25, 50 and 80 metres, a rack of plates, and a Drover that stands and turns.";
    case Area::Pen: return "One Drover on patrol. Its radiator is in its back, behind louvres that open when it runs hot.";
    case Area::Arena: return "A Drover, a Lark, two Pickers. The Lark leaves you alone under a roof; ledges and jumps beat the Pickers' pulses.";
    case Area::Heavy: return "Get out of the red line before it freezes. Its radiators, back and roof, open after every shot.";
    case Area::Show: return "Every new model side by side. The Locker and the Gantry are only here, and only to look at.";
    default: return "";
    }
}

MeshData Art::gridBox(const vec3& size) {
    MeshData m = primitives::box(size * 0.5f);
    for (Vertex& v : m.vertices) {
        const vec3 n = glm::abs(v.normal);
        const vec3 p = v.position + size * 0.5f;
        v.uv = n.x > 0.5f ? vec2(p.z, p.y) : n.y > 0.5f ? vec2(p.x, p.z) : vec2(p.x, p.y);
    }
    return m;
}

namespace {
// Both halves of each tile on the Bulwark's hull, cut level with the arm that goes through it.
void cutSideTiles(Renderer& r, Model& model, const std::string& file) {
    const auto data = gltf::parseFile(assets::path(file));
    if (!data) return;
    for (const char* name : {"plate_side_L_1", "plate_side_L_2", "plate_side_L_3", "plate_side_R_1", "plate_side_R_2", "plate_side_R_3"})
        for (size_t i = 0; i < data->parts.size(); ++i) { // the model has the same ones first, in the same order
            const ModelData::Part& p = data->parts[i];
            if (p.name != name || i >= model.parts.size() || model.parts[i].name != name) continue;
            const Material material = model.parts[i].material;
            const mat4 at = model.parts[i].transform;
            for (const bool above : {true, false})
                model.parts.push_back({name + std::string(above ? kUpperHalf : kLowerHalf), r.createMesh(Art::cutAt(p.mesh, 1.34f, above)), material, at});
        }
}
} // namespace

MeshData Art::cutAt(const MeshData& mesh, float height, bool above) {
    MeshData out;
    const float side = above ? 1.0f : -1.0f;
    const bool skinned = mesh.skinned();
    struct Corner { Vertex v; SkinVertex skin; };
    const auto add = [&](const Corner& c) {
        out.vertices.push_back(c.v);
        if (skinned) out.skin.push_back(c.skin);
        return static_cast<u32>(out.vertices.size() - 1);
    };
    std::vector<std::pair<Corner, Corner>> edges; // of the cut, from where the outline leaves this side to where it comes back
    for (size_t i = 0; i + 2 < mesh.indices.size(); i += 3) {
        std::vector<Corner> kept, cut;
        std::vector<bool> leaves;
        for (size_t k = 0; k < 3; ++k) {
            const auto corner = [&](size_t n) {
                const u32 at = mesh.indices[i + n % 3];
                return Corner{mesh.vertices[at], skinned ? mesh.skin[at] : SkinVertex{}};
            };
            const Corner a = corner(k), b = corner(k + 1);
            const float da = side * (a.v.position.y - height), db = side * (b.v.position.y - height);
            if (da >= 0.0f) kept.push_back(a);
            if ((da >= 0.0f) == (db >= 0.0f)) continue;
            const float t = da / (da - db);
            Corner c = a;
            c.v.position = glm::mix(a.v.position, b.v.position, t);
            c.v.position.y = height;
            c.v.normal = glm::normalize(glm::mix(a.v.normal, b.v.normal, t));
            c.v.uv = glm::mix(a.v.uv, b.v.uv, t);
            kept.push_back(c);
            cut.push_back(c);
            leaves.push_back(da >= 0.0f);
        }
        if (kept.size() < 3) continue;
        std::vector<u32> at;
        for (const Corner& c : kept) at.push_back(add(c));
        for (size_t k = 1; k + 1 < at.size(); ++k) out.indices.insert(out.indices.end(), {at[0], at[k], at[k + 1]});
        if (cut.size() == 2) edges.push_back(leaves[0] ? std::pair{cut[0], cut[1]} : std::pair{cut[1], cut[0]});
    }
    // The cut face: a fan over every closed outline. A tile's are simple blocks.
    while (!edges.empty()) {
        std::vector<Corner> loop{edges.back().first, edges.back().second};
        edges.pop_back();
        for (bool more = true; more;) {
            more = false;
            for (size_t i = 0; i < edges.size(); ++i) {
                if (glm::length(edges[i].first.v.position - loop.back().v.position) > 1.0e-5f) continue;
                loop.push_back(edges[i].second);
                edges.erase(edges.begin() + static_cast<std::ptrdiff_t>(i));
                more = true;
                break;
            }
        }
        Corner middle = loop.front();
        middle.v.position = vec3(0.0f);
        for (const Corner& c : loop) middle.v.position += c.v.position / static_cast<float>(loop.size());
        middle.v.normal = {0.0f, -side, 0.0f};
        const u32 centre = add(middle);
        for (size_t k = 0; k + 1 < loop.size(); ++k) {
            Corner a = loop[k], b = loop[k + 1];
            a.v.normal = b.v.normal = middle.v.normal;
            const u32 ia = add(a), ib = add(b);
            out.indices.insert(out.indices.end(), {centre, ib, ia});
        }
    }
    return out;
}

void Art::loadModels(Renderer& r, bool pass02, bool bulwarkV03, bool cutTiles) {
    const std::string at = pass02 ? "models/" : "models/stage-03/";
    drover = r.loadModel(at + "drover.glb");
    lark = r.loadModel(at + "lark.glb");
    const std::string heavy = bulwarkV03 && !pass02 ? "models/bulwark-v03/bulwark.glb" : at + "bulwark.glb";
    bulwark = r.loadModel(heavy);
    if (pass02) return;
    if (bulwark && cutTiles) cutSideTiles(r, *bulwark, heavy);
    picker = r.loadModel(at + "picker.glb");
    locker = r.loadModel(at + "locker.glb");
    gantry = r.loadModel(at + "gantry.glb");
    player = r.loadModel(at + "wracker.glb");
    guns = {r.loadModel(at + "halyard.glb"), r.loadModel(at + "scupper.glb"), r.loadModel(at + "bodkin.glb")};
}

MeshData Art::tyre(int sides) {
    MeshData m;
    m.append(tube(0.5f, sides), glm::mat4_cast(glm::angleAxis(0.5f * math::kPi, vec3(0, 0, 1))));
    return m;
}

MeshData Art::tube(float top, int sides) {
    MeshData m;
    const float bottom = 0.5f;
    const float slope = bottom - top;
    auto ring = [&](int i) {
        const float a = math::kTau * static_cast<float>(i) / static_cast<float>(sides);
        return vec3(std::cos(a), 0.0f, -std::sin(a));
    };
    for (int i = 0; i <= sides; ++i) {
        const vec3 r = ring(i);
        const vec3 n = glm::normalize(r + vec3(0.0f, slope, 0.0f));
        const float u = static_cast<float>(i) / static_cast<float>(sides);
        m.vertices.push_back({r * bottom + vec3(0, -0.5f, 0), n, {u, 0}});
        m.vertices.push_back({r * top + vec3(0, 0.5f, 0), n, {u, 1}});
    }
    for (u32 i = 0; i < static_cast<u32>(sides); ++i)
        for (const u32 k : {0u, 2u, 3u, 0u, 3u, 1u}) m.indices.push_back(i * 2 + k);
    for (const float y : {-0.5f, 0.5f}) {
        const float radius = y < 0.0f ? bottom : top;
        if (radius <= 0.0f) continue;
        const u32 centre = static_cast<u32>(m.vertices.size());
        const vec3 n(0.0f, y < 0.0f ? -1.0f : 1.0f, 0.0f);
        m.vertices.push_back({vec3(0, y, 0), n, {0.5f, 0.5f}});
        for (int i = 0; i <= sides; ++i) m.vertices.push_back({ring(i) * radius + vec3(0, y, 0), n, {0.5f, 0.5f}});
        for (u32 i = 0; i < static_cast<u32>(sides); ++i) {
            m.indices.push_back(centre);
            m.indices.push_back(centre + 1 + (y < 0.0f ? i + 1 : i));
            m.indices.push_back(centre + 1 + (y < 0.0f ? i : i + 1));
        }
    }
    return m;
}

Entity Yard::box(const vec3& lo, const vec3& hi, const vec3& colour, float roughness) {
    const vec3 size = hi - lo;
    const Entity e = m_world->create(Transform{(lo + hi) * 0.5f});
    m_world->add<RigidBody>(e, RigidBody::fixed(kLayerWorld));
    m_world->add<CollisionShape>(e, CollisionShape::box(size * 0.5f));
    if (m_art->make) {
        Material mat;
        mat.color = vec4(colour, 1.0f);
        mat.roughness = roughness;
        mat.albedo = m_art->grid;
        m_world->add<MeshRenderer>(e, m_art->make(Art::gridBox(size)), mat);
    }
    return e;
}

Entity Yard::ramp(float x0, float x1, float z0, float z1, float y0, float y1, const vec3& colour) {
    // A slab whose top runs exactly from (x0, y0) to (x1, y1).
    const vec3 a(x0, y0, 0.5f * (z0 + z1)), b(x1, y1, 0.5f * (z0 + z1));
    const float length = glm::length(b - a), thickness = 0.4f;
    const quat turn = glm::angleAxis(std::atan2(y1 - y0, std::abs(x1 - x0)) * (x1 > x0 ? 1.0f : -1.0f), vec3(0, 0, 1));
    const Entity e = box(vec3(-0.5f * length, -0.5f * thickness, -0.5f * (z1 - z0)), vec3(0.5f * length, 0.5f * thickness, 0.5f * (z1 - z0)), colour);
    Transform& t = m_world->get<Transform>(e);
    t.rotation = turn;
    t.position = 0.5f * (a + b) - turn * vec3(0.0f, 0.5f * thickness, 0.0f);
    m_world->setTransformImmediate(e, t);
    return e;
}

void Yard::edge(const vec3& lo, const vec3& hi, const vec3& colour) {
    if (!m_art->make) return;
    const Entity e = m_world->create(Transform{(lo + hi) * 0.5f, quat(1, 0, 0, 0), hi - lo});
    Material mat;
    mat.color = vec4(colour, 1.0f);
    mat.roughness = 0.7f;
    m_world->add<MeshRenderer>(e, m_art->cube, mat);
}

void Yard::build(World& world, const Art& art) {
    m_world = &world;
    m_art = &art;
    // Ground, with a hole for the tank.
    const float b = -3.0f;
    box({-kHalfX, b, -kHalfZ}, {kHalfX, 0, tank.min.y}, kGround);
    box({-kHalfX, b, tank.max.y}, {kHalfX, 0, kHalfZ}, kGround);
    box({-kHalfX, b, tank.min.y}, {tank.min.x, 0, tank.max.y}, kGround);
    box({tank.max.x, b, tank.min.y}, {kHalfX, 0, tank.max.y}, kGround);
    // Outer walls.
    const float h = 4.5f;
    box({-kHalfX - 1, 0, -kHalfZ - 1}, {44, h, -kHalfZ}, kWall); // a gap of 8 m to the Bulwark's ground
    box({52, 0, -kHalfZ - 1}, {kHalfX + 1, h, -kHalfZ}, kWall);
    box({-kHalfX - 1, 0, kHalfZ}, {-4, h, kHalfZ + 1}, kWall); // and one to the models
    box({4, 0, kHalfZ}, {kHalfX + 1, h, kHalfZ + 1}, kWall);
    box({-kHalfX - 1, 0, -kHalfZ}, {-kHalfX, h, kHalfZ}, kWall);
    box({kHalfX, 0, -kHalfZ}, {kHalfX + 1, h, kHalfZ}, kWall);
    course();
    water();
    lane();
    droverPen();
    mixedArena();
    heavyGround();
    showGround();
    // Beside the ways in, on the way round the pen, in the ruin, and where the drops land.
    bandageSpots = {{-17.0f, 0, -9.5f}, {-36.5f, 0, -25.7f}, {-36.5f, 0, -0.3f}, {15.0f, 0, -7.0f}, {43.0f, 0, -7.0f}, {54.5f, 0, -24.0f}, {39.5f, 0, 31.0f}, {55.5f, 0, -44.0f}, {2.0f, 0, -80.0f}};
}

void Yard::course() {
    // First leg, along +X from the start: hurdles, a crawl space and one wall too tall to climb.
    struct Hurdle { float x, height, depth; };
    for (const Hurdle& k : {Hurdle{-47, 0.5f, 1.0f}, Hurdle{-41, 1.0f, 1.0f}, Hurdle{-35, 1.2f, 1.2f}, Hurdle{-28, 2.0f, 2.0f}}) {
        box({k.x, 0, 14}, {k.x + k.depth, k.height, 20}, kBlock);
        edge({k.x - 0.01f, k.height - 0.1f, 13.99f}, {k.x + k.depth + 0.01f, k.height + 0.005f, 20.01f}, kClimb);
    }
    // Crawl space, 1.3 m high. Far enough on to land from the 2 m wall and still slide in.
    box({-17, 1.3f, 14}, {-10, 2.6f, 20}, kBlock);
    box({-17, 0, 13.6f}, {-10, 2.6f, 14}, kBlock);
    box({-17, 0, 20}, {-10, 2.6f, 20.4f}, kBlock);
    box({-4, 0, 17}, {-3, 2.4f, 20.4f}, kBlock); // 2.4 m: go round it
    edge({-4.01f, 2.3f, 16.99f}, {-2.99f, 2.405f, 20.41f}, kNoClimb);
    box({-56, 0, 20.4f}, {-22, 1.0f, 20.8f}, kWall); // between the two legs

    // Second leg, back along -X: up 15 degrees, a 4 m gap, a 6 m gap, down 8 degrees.
    const float up = 3.0f;
    ramp(16.0f, 4.8f, 26, 32, 0, up, kRamp);
    box({-1, 0, 26}, {4.8f, up, 32}, kBlock);
    box({-11, 0, 26}, {-5, up, 32}, kBlock);
    box({-23, 0, 26}, {-17, up, 32}, kBlock);
    ramp(-44.35f, -23.0f, 26, 32, 0, up, kRamp);
    for (const float x : {-1.0f, -5.1f, -11.0f, -17.1f}) edge({x, up - 0.1f, 25.99f}, {x + 0.1f, up + 0.005f, 32.01f}, kClimb);

    // The drop tower: 25 degree ramps to platforms at 3, 5 and 8 m, all open on the -Z side.
    ramp(22.0f, 28.43f, 34, 38, 0, 3, kRamp);
    box({28.43f, 0, 34}, {33, 3, 38}, kBlock);
    ramp(33.0f, 37.29f, 34, 38, 3, 5, kRamp);
    box({37.29f, 0, 34}, {42, 5, 38}, kBlock);
    ramp(42.0f, 48.43f, 34, 38, 5, 8, kRamp);
    box({48.43f, 0, 34}, {54, 8, 38}, kBlock);
    box({22.0f, 0, 38}, {54, 1.0f, 38.4f}, kWall);
    for (const vec3& p : {vec3(28.43f, 3, 33), vec3(37.29f, 5, 42), vec3(48.43f, 8, 54)})
        edge({p.x, p.y - 0.1f, 33.99f}, {p.z, p.y + 0.005f, 34.1f}, kNoClimb);
}

void Yard::water() {
    // Floors 0.3, 0.7, 1.2 and 2.0 m under the surface, with a half step where one is too tall to wade up.
    const float z0 = tank.min.y, z1 = tank.max.y, b = -3.0f;
    struct Step { float x0, x1, depth; };
    for (const Step& s : {Step{28, 33, 0.3f}, Step{33, 38, 0.7f}, Step{38, 39, 0.95f}, Step{39, 45, 1.2f}, Step{45, 56, 2.0f}})
        box({s.x0, b, z0}, {s.x1, kWater - s.depth, z1}, kTank);
    if (m_art->make) {
        const Entity e = m_world->create(Transform{{0.5f * (tank.min.x + tank.max.x), kWater, 0.5f * (z0 + z1)}}, "Tank water");
        WaterVolume w;
        w.size = {tank.max.x - tank.min.x, z1 - z0};
        w.depth = 2.0f;
        w.waveHeight = 0.02f;
        w.waveLength = 3.0f;
        m_world->add<WaterVolume>(e, w);
        // Deep silt: darker and glossy.
        const Entity s = m_world->create(Transform{silt.centre() + vec3(0, 0.004f, 0), quat(1, 0, 0, 0),
                                                   vec3(silt.max.x - silt.min.x, 0.012f, silt.max.y - silt.min.y)}, "Silt");
        Material m;
        m.color = color::hex(0x2e2b25, 1.0f);
        m.roughness = 0.18f;
        m_world->add<MeshRenderer>(s, m_art->cube, m);
    }
}

void Yard::lane() {
    // The shooter stands at x = -56 and fires along +X.
    box({-59, 0, -31}, {-52, 1.1f, -30.6f}, kWall); // low at the firing line, so you can walk in
    box({-49, 0, -31}, {34, 3.2f, -30.4f}, kWall);
    box({-55, 0, -38}, {-54.6f, 1.0f, -32}, kCover); // the counter
    box({31, 0, -40}, {33, 4.5f, -31}, kWall);       // backstop
    targetSpots = {{-46, 0, -36.5f}, {-31, 0, -33.5f}, {-6, 0, -36.5f}, {24, 0, -34.5f}};
    for (int i = 0; i < 4; ++i) plateSpots.push_back({-44.0f, 1.0f, -34.6f + 0.75f * static_cast<float>(i)});
    box({-43.9f, 0, -35.2f}, {-43.6f, 0.62f, -31.8f}, kCover); // the rack's foot
    // Distance marks across the floor.
    for (const float x : {-46.0f, -31.0f, -6.0f, 24.0f}) edge({x + 0.4f, 0, -40}, {x + 0.5f, 0.006f, -31}, kClimb);
}

void Yard::droverPen() {
    const float h = 3.0f, x0 = pen.min.x, x1 = pen.max.x, z0 = pen.min.y, z1 = pen.max.y;
    box({x0 - 0.4f, 0, z0 - 0.4f}, {x1 + 0.4f, h, z0}, kWall);
    box({x0 - 0.4f, 0, z1}, {x1 + 0.4f, h, z1 + 0.4f}, kWall);
    box({x0 - 0.4f, 0, z0}, {x0, h, z1}, kWall);
    box({x1, 0, z0}, {x1 + 0.4f, h, -17}, kWall); // the way in: z -17 to -9
    box({x1, 0, -9}, {x1 + 0.4f, h, z1}, kWall);
    // Long walls along both sides: the two ways round.
    box({-44, 0, -23.4f}, {-29, 2.6f, -23}, kCover);
    box({-44, 0, -3}, {-29, 2.6f, -2.6f}, kCover);
    // High cover.
    box({-31, 0, -18}, {-29.4f, 2.5f, -15.5f}, kCover);
    box({-31, 0, -10}, {-29.4f, 2.5f, -7.5f}, kCover);
    box({-41, 0, -14.5f}, {-38, 2.5f, -11.5f}, kCover);
    // Low cover, 1.1 m: crouch behind it, climb over it.
    for (const vec3& p : {vec3(-26, 0, -13.5f), vec3(-35, 0, -19.5f), vec3(-35, 0, -7.0f), vec3(-46.5f, 0, -13), vec3(-26.5f, 0, -24.8f), vec3(-26.5f, 0, -1.2f)}) {
        box({p.x - 0.4f, 0, p.z - 1.3f}, {p.x + 0.4f, 1.1f, p.z + 1.3f}, kCover);
        edge({p.x - 0.41f, 1.0f, p.z - 1.31f}, {p.x + 0.41f, 1.105f, p.z + 1.31f}, kClimb);
    }
    penRoute = {{-33, 0, -13}, {-34.3f, 0, -21.7f}, {-44, 0, -20.5f}, {-49.5f, 0, -13}, {-44, 0, -5}, {-34.5f, 0, -4.6f}};
}

void Yard::mixedArena() {
    const float h = 3.0f, x0 = arena.min.x, x1 = arena.max.x, z0 = arena.min.y, z1 = arena.max.y;
    box({x0, 0, z0 - 0.4f}, {x1 + 0.4f, h, z0}, kWall);
    box({x0, 0, z1}, {x1 + 0.4f, h, z1 + 0.4f}, kWall);
    box({x1, 0, z0}, {x1 + 0.4f, h, z1}, kWall);
    box({x0 - 0.4f, 0, z0 - 0.4f}, {x0, h, -15}, kWall); // the way in: z -15 to -6
    box({x0 - 0.4f, 0, -6}, {x0, h, z1 + 0.4f}, kWall);
    // The ruin: 13 by 11 m, a door in each long side, broken corners, one inner wall and a climb to its roof.
    const vec3 c(39, 0, -10);
    const float w = 6.5f, d = 5.5f, t = 0.4f, top = 3.2f;
    box({c.x - w, 0, c.z - d}, {c.x - 1.2f, top, c.z - d + t}, kRuin);
    box({c.x + 1.2f, 0, c.z - d}, {c.x + w, top, c.z - d + t}, kRuin);
    box({c.x - w, 0, c.z + d - t}, {c.x - 2.5f, top, c.z + d}, kRuin);
    box({c.x - 0.5f, 0, c.z + d - t}, {c.x + w, 1.0f, c.z + d}, kRuin); // knocked down to a sill
    box({c.x - w, 0, c.z - d + t}, {c.x - w + t, top, c.z - 1.0f}, kRuin);
    box({c.x - w, 0, c.z - 1.0f}, {c.x - w + t, 1.0f, c.z + 1.5f}, kRuin); // window
    box({c.x - w, 0, c.z + 1.5f}, {c.x - w + t, top, c.z + d - t}, kRuin);
    box({c.x + w - t, 0, c.z - d + t}, {c.x + w, top, c.z + 1.0f}, kRuin);
    box({c.x + 0.8f, 0, c.z - d + t}, {c.x + 1.2f, 2.4f, c.z - 1.0f}, kRuin);
    box({c.x + 1.2f, top, c.z - d}, {c.x + w, top + 0.3f, c.z + 1.0f}, kRuin); // what is left of the roof
    box({c.x + w, 0, c.z - d + 0.5f}, {c.x + w + 1.8f, 1.7f, c.z - d + 3.0f}, kRuin); // rubble to climb it by
    edge({c.x + w, 1.6f, c.z - d + 0.49f}, {c.x + w + 1.81f, 1.705f, c.z - d + 3.01f}, kClimb);
    // Cover around it.
    for (const vec3& p : {vec3(25, 0, -20), vec3(25, 0, -2), vec3(30, 0, 4), vec3(47, 0, 4), vec3(52, 0, -5), vec3(51, 0, -20), vec3(38, 0, -23)}) {
        box({p.x - 1.3f, 0, p.z - 0.4f}, {p.x + 1.3f, 1.1f, p.z + 0.4f}, kCover);
        edge({p.x - 1.31f, 1.0f, p.z - 0.41f}, {p.x + 1.31f, 1.105f, p.z + 0.41f}, kClimb);
    }
    for (const vec3& p : {vec3(29, 0, -26), vec3(46, 0, -26), vec3(54, 0, 5), vec3(23, 0, 5)})
        box({p.x - 0.9f, 0, p.z - 0.9f}, {p.x + 0.9f, 2.6f, p.z + 0.9f}, kCover);
    // A roof over one corner, on a post, and somewhere to step up out of the pulses.
    box({shelter.min.x, 2.9f, shelter.min.y}, {shelter.max.x, 3.1f, shelter.max.y}, kRuin);
    box({shelter.min.x, 0, shelter.max.y - 0.35f}, {shelter.min.x + 0.35f, 2.9f, shelter.max.y}, kRuin);
    ledges = {{{18, -4.4f}, {21, -2}}, {{52.3f, -14.2f}, {54.7f, -11.8f}}, {{37, 1.6f}, {40, 4}}, {{38.8f, -30}, {41.8f, -27.6f}}};
    for (const Zone& l : ledges) {
        box({l.min.x, 0, l.min.y}, {l.max.x, 0.6f, l.max.y}, kCover);
        edge({l.min.x - 0.01f, 0.5f, l.min.y - 0.01f}, {l.max.x + 0.01f, 0.605f, l.max.y + 0.01f}, kClimb);
    }
    arenaRoute = {{48.6f, 0, -14}, {47, 0, -1}, {33, 0, 2}, {28, 0, -9}, {33, 0, -21}, {46, 0, -22}};
    pickerSpots = {{33, 0, -24}, {55, 0, -26}, {55, 0, 0}, {41, 0, 7}, {27, 0, 1}, {39, 0, -8}, {21, 0, -26}};
}

// Open ground of 63 by 47 m: concrete to hide behind, thin screens that do not help, and a platform
// to drop onto its roof from.
void Yard::heavyGround() {
    const float x0 = -5, x1 = kHalfX, z0 = -90, z1 = -kHalfZ, h = 4.5f;
    box({x0, -3, z0}, {x1, 0, z1}, kGround);
    box({x0 - 1, 0, z0 - 1}, {x1 + 1, h, z0}, kWall);
    box({x0 - 1, 0, z0}, {x0, h, z1 - 1}, kWall);
    box({x1, 0, z0}, {x1 + 1, h, z1 - 1}, kWall);
    // Concrete, high and low.
    for (const vec4& b : {vec4(6, -60, 10, -57), vec4(41, -60, 44, -56), vec4(22, -80, 26, -77), vec4(46, -79, 49, -75), vec4(1, -76, 4, -72)}) box({b.x, 0, b.y}, {b.z, 2.5f, b.w}, kCover);
    for (const vec4& b : {vec4(46, -51, 50, -50), vec4(24, -54, 28, -53), vec4(7, -68, 8, -64), vec4(52, -67, 53, -63), vec4(35, -80, 39, -79), vec4(10, -50, 14, -49)}) {
        box({b.x, 0, b.y}, {b.z, 1.2f, b.w}, kCover);
        edge({b.x - 0.01f, 1.1f, b.y - 0.01f}, {b.z + 0.01f, 1.205f, b.w + 0.01f}, kClimb);
    }
    // Sheet metal: hides you, stops bullets, but not the rail gun.
    for (const vec4& b : {vec4(37, -71, 40, -70.9f), vec4(13, -66, 13.1f, -62)}) box({b.x, 0, b.y}, {b.z, 2.2f, b.w}, kRamp);
    // The platform, 3 m, with a block to climb it by.
    box({24, 0, -67}, {30, 3, -63}, kRuin);
    box({30, 0, -66.2f}, {32, 1.4f, -63.8f}, kRuin);
    edge({29.9f, 2.9f, -67.01f}, {30.01f, 3.005f, -62.99f}, kClimb);
    edge({30, 1.3f, -66.21f}, {32.01f, 1.405f, -63.79f}, kClimb);
    heavyRoute = {{36, 0, -61}, {19, 0, -60.5f}, {17.5f, 0, -71}, {33, 0, -73}};
}

// Bare ground of 44 by 29 m, and something to put the small ones on.
void Yard::showGround() {
    const float x = 22, z0 = kHalfZ, z1 = 70, h = 6.0f; // higher than from the Gantry's feet
    box({-x, -3, z0}, {x, 0, z1}, kGround);
    box({-x - 1, 0, z0 + 1}, {-x, h, z1 + 1}, kWall);
    box({x, 0, z0 + 1}, {x + 1, h, z1 + 1}, kWall);
    box({-x, 0, z1}, {x, h, z1 + 1}, kWall);
    const Stands& s = kStands;
    box({s.lark.x - 0.8f, 0, s.lark.z - 0.6f}, {s.lark.x + 0.8f, s.lark.y, s.lark.z + 0.6f}, kCover);
    box({s.halyard.x - 0.8f, 0, s.halyard.z - 0.25f}, {s.bodkin.x + 0.5f, s.halyard.y, s.halyard.z + 0.25f}, kCover);
}

NavMeshSettings Yard::wideNavigation() const {
    NavMeshSettings s = navigation();
    s.agentRadius = 1.5f; // gaps of 3 m
    s.agentHeight = 2.7f;
    s.maxClimb = 0.5f;
    s.bounds.min = {heavy.min.x - 1.0f, -1.0f, heavy.min.y - 1.0f};
    s.bounds.max = {heavy.max.x + 1.0f, 6.0f, heavy.max.y + 1.0f};
    return s;
}

NavMeshSettings Yard::navigation() {
    NavMeshSettings s;
    s.agentRadius = 0.9f; // a Drover from its middle to its wheels, a little less than to its corners
    s.agentHeight = 1.7f;
    s.maxClimb = 0.4f;
    s.maxSlopeDegrees = 30.0f;
    s.layerMask = kLayerWorld;
    s.includeMeshSources = false;
    return s;
}

Spot Yard::start(Area a) const {
    const float east = -0.5f * math::kPi, west = 0.5f * math::kPi;
    switch (a) {
    case Area::Course: return {{-54, 0, 17}, east};
    case Area::Water: return {{16, 0, 19.5f}, east};
    case Area::Range: return {{-56.5f, 0, -35}, east};
    case Area::Pen: return {{-18.5f, 0, -13}, west};
    case Area::Arena: return {{13, 0, -10.5f}, east};
    case Area::Heavy: return {{48, 0, -43.5f}, 0.0f};
    case Area::Show: return {{4, 0, 42.5f}, math::kPi};
    default: return {};
    }
}

Area Yard::areaAt(const vec3& p) const {
    if (p.z < -kHalfZ) return Area::Heavy;
    if (p.z > kHalfZ) return Area::Show;
    if (range.contains(p)) return Area::Range;
    if (p.x < -14.0f && p.z < 8.0f) return Area::Pen;
    if (p.x > 8.0f && p.z < 11.0f) return Area::Arena;
    if (p.x > 10.0f && p.z < 28.5f) return Area::Water;
    return Area::Course;
}

Footing Yard::footing(const vec3& feet) const {
    Footing f;
    if (tank.contains(feet)) f.waterSurface = kWater;
    f.silt = silt.contains(feet) && feet.y < 0.2f;
    return f;
}

} // namespace wl

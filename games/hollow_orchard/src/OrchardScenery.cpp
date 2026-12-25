// The look beyond the play area, after the GDD's Painted storybook mockup: the meadow's
// wildflowers, Mabry's lower rows running down the hill, the valley with its lake, the far
// mountains and a few painted clouds.
#include "Orchard.h"
#include "TreeMesh.h"
#include <algorithm>
#include <cctype>
#include <cmath>

namespace ho {

namespace {

float smoothstep01(float x) {
    x = std::clamp(x, 0.0f, 1.0f);
    return x * x * (3.0f - 2.0f * x);
}

float hash01(uint32_t x) {
    x ^= x >> 16;
    x *= 0x7feb352du;
    x ^= x >> 15;
    x *= 0x846ca68bu;
    x ^= x >> 16;
    return static_cast<float>(x & 0xffffff) / static_cast<float>(0x1000000);
}

// A polar grid of land around the hill, from just inside the terrain's edge out to `r1`.
// `height(x, z)` gives each vertex; normals come from the grid. `calm` (0..1) turns them towards
// a plain slope facing the hill, so land far off is lit as one painted shape.
template <typename Fn>
MeshData ringMesh(float r0, float r1, int rings, int segments, Fn&& height, float calm = 0.0f) {
    MeshData m;
    std::vector<float> radii(static_cast<size_t>(rings + 1));
    for (int i = 0; i <= rings; ++i) {
        const float t = static_cast<float>(i) / static_cast<float>(rings);
        radii[static_cast<size_t>(i)] = r0 + (r1 - r0) * t * t; // denser near the hill
    }
    auto point = [&](int ring, int seg) {
        const float a = math::kTau * static_cast<float>(seg) / static_cast<float>(segments);
        const float r = radii[static_cast<size_t>(ring)];
        const float x = std::cos(a) * r, z = std::sin(a) * r;
        return vec3(x, height(x, z), z);
    };
    for (int i = 0; i <= rings; ++i)
        for (int s = 0; s <= segments; ++s) {
            const vec3 p = point(i, s);
            const vec3 pr = point(std::min(i + 1, rings), s) - point(std::max(i - 1, 0), s);
            const vec3 ps = point(i, s + 1) - point(i, s - 1 < 0 ? segments - 1 : s - 1);
            vec3 n = glm::normalize(glm::cross(ps, pr));
            if (n.y < 0.0f) n = -n;
            n = glm::normalize(glm::mix(n, glm::normalize(vec3(-p.x, 2.0f * glm::length(vec2(p.x, p.z)), -p.z)), calm));
            m.vertices.push_back(Vertex{p, n, vec2(p.x, p.z) * 0.05f});
        }
    const auto row = static_cast<uint32_t>(segments + 1);
    for (uint32_t i = 0; i < static_cast<uint32_t>(rings); ++i)
        for (uint32_t s = 0; s < static_cast<uint32_t>(segments); ++s) {
            const uint32_t a = i * row + s, b = a + row;
            m.indices.insert(m.indices.end(), {a, a + 1, b, a + 1, b + 1, b}); // facing up
        }
    return m;
}

} // namespace

void OrchardScene::buildBackdrop() {
    Renderer& r = app().renderer();
    // The terrain is 240 m square around the hill. Past its edge the land runs on at the
    // edge's height, eases down to the valley floor, dips into the lake downhill (+Z), then
    // rises into the far mountains.
    const vec2 lakeCentre{60.0f, 330.0f};
    const vec2 lakeRadii{190.0f, 95.0f};
    const auto lake = [&](float x, float z) {
        const vec2 q = (vec2(x, z) - lakeCentre) / lakeRadii;
        return 1.0f - smoothstep01((glm::length(q) - 0.75f) / 0.35f);
    };
    const auto edgeHeight = [&](float x, float z) {
        const float ex = std::clamp(x, -118.0f, 118.0f), ez = std::clamp(z, -118.0f, 118.0f);
        return ground(ex, ez);
    };
    const auto land = [&](float x, float z) {
        if (std::abs(x) < 119.0f && std::abs(z) < 119.0f) return ground(x, z) - 0.4f; // under the terrain
        const float beyond = std::max(std::abs(x), std::abs(z)) - 119.0f;
        const float floor = -2.0f + 3.0f * terrain::fbm(vec2(x, z) * 0.006f, 3, 21);
        float h = glm::mix(edgeHeight(x, z) - 0.4f, floor, smoothstep01(beyond / 90.0f));
        h += 4.0f * terrain::fbm(vec2(x, z) * 0.012f, 3, 22) * smoothstep01(beyond / 60.0f); // rolling fields
        h = glm::mix(h, -9.0f, lake(x, z));
        return h;
    };
    const auto mountains = [&](float x, float z) {
        const float r = std::sqrt(x * x + z * z);
        const float a = std::atan2(z, x);
        const float ridge = 0.5f + 0.5f * terrain::fbm(vec2(std::cos(a), std::sin(a)) * 3.2f, 5, 31);
        const float peaks = 1.0f - std::abs(terrain::fbm(vec2(std::cos(a), std::sin(a)) * 7.0f, 3, 32));
        // By direction alone, the slopes would be straight folds from the foot to the top.
        const float spurs = 22.0f * terrain::fbm(vec2(x, z) * 0.009f, 4, 33);
        const float rise = smoothstep01((r - 470.0f) / 260.0f);
        return glm::mix(land(x, z), 10.0f + 120.0f * ridge + 50.0f * peaks * ridge + spurs, rise);
    };
    Material meadow{color::hex(0xa9ae6e, 1.0f)};
    meadow.roughness = 0.95f;
    meadow.macroVariation = 1.0f;
    Entity fields = world().create(Transform{}, "Far fields");
    world().add<MeshRenderer>(fields, r.createMesh(ringMesh(112.0f, 520.0f, 60, 160, land)), meadow);
    Material rock{color::hex(0x9ba2c0, 1.0f)};
    rock.roughness = 0.9f;
    rock.macroVariation = 0.8f;
    rock.castShadows = false;
    Entity hills = world().create(Transform{}, "Far mountains");
    world().add<MeshRenderer>(hills, r.createMesh(ringMesh(480.0f, 1150.0f, 36, 200, mountains, 0.75f)), rock);
    m_farMountains = hills;
    // The lake: still water catching the sky.
    MeshData disc = primitives::sphere(1.0f, 48, 4);
    for (Vertex& v : disc.vertices) {
        v.position.y = 0.0f;
        v.normal = {0, 1, 0};
    }
    Material water{color::hex(0x9db7c4, 1.0f)};
    water.roughness = 0.06f;
    water.castShadows = false;
    Entity lakeEntity = world().create(Transform{{lakeCentre.x, -5.0f, lakeCentre.y}, quat(1, 0, 0, 0), vec3(lakeRadii.x, 1.0f, lakeRadii.y)},
                                       "Lake water");
    world().add<MeshRenderer>(lakeEntity, r.createMesh(disc), water);

    // Painted clouds: soft heaps of lumps, lit only by their own warm colour.
    MeshData cloud;
    const MeshData lump = primitives::sphere(1.0f, 12, 8);
    Rng rng(4242u);
    for (int c = 0; c < 16; ++c) {
        const float a = rng.range(-0.3f, math::kPi + 0.3f); // mostly over the valley (+Z) and the sides
        const float dist = rng.range(650.0f, 1050.0f);
        const vec3 centre{std::cos(a) * dist, rng.range(170.0f, 280.0f), std::sin(a) * dist};
        const float size = rng.range(28.0f, 55.0f);
        for (int k = 0; k < 7; ++k) {
            const vec3 off{rng.range(-1.1f, 1.1f) * size, rng.range(-0.15f, 0.35f) * size, rng.range(-0.5f, 0.5f) * size};
            const float s = size * rng.range(0.45f, 0.85f);
            cloud.append(lump, glm::translate(mat4(1.0f), centre + off) * glm::scale(mat4(1.0f), vec3(s, s * 0.45f, s * 0.8f)));
        }
    }
    Material puff{color::hex(0xfbefe3, 1.0f)};
    puff.unlit = true;
    puff.emissive = color::hex(0xfff1e2);
    puff.emissiveIntensity = 1.6f;
    puff.castShadows = false;
    Entity clouds = world().create(Transform{}, "Clouds");
    world().add<MeshRenderer>(clouds, r.createMesh(cloud), puff);
    m_clouds = clouds;
}

void OrchardScene::buildLowerRows() {
    // Mabry's lower rows run down the hill below the house, every tree the same perfect
    // shape. Six trees are grown; the rest of each row repeats them (too perfect, on purpose).
    const size_t first = m_trees.size();
    std::vector<vec3> spots;
    for (int row = 0; row < 4; ++row) {
        const float z = 27.0f + static_cast<float>(row) * 5.5f;
        for (float x = -34.0f; x <= 34.0f; x += 4.4f) {
            const float pathX = 1.2f * std::sin(z * 0.08f);
            if (std::abs(x - pathX) < 3.0f) continue;
            if (x > 5.0f && x < 19.0f && z < 25.0f) continue; // the yard
            spots.push_back({x, 0.0f, z + std::sin(x * 0.7f) * 0.2f});
        }
    }
    if (m_rowTreeModels[0]) {
        // The art set's whole apple tree, the same one every time, turned in quarter turns.
        for (size_t i = 0; i < spots.size(); ++i) {
            const vec3 p = spots[i];
            Entity e = world().create(Transform{{p.x, ground(p.x, p.z) - 0.05f, p.z},
                                                glm::angleAxis(math::kPi * 0.5f * static_cast<float>(i % 4), math::kUp), vec3(0.92f)},
                                      "Lower-row tree");
            world().add<ModelRenderer>(e, ModelRenderer{m_rowTreeModels[0]});
            RigidBody body;
            body.type = RigidBody::Type::Static;
            world().add<RigidBody>(e, body);
            CollisionShape trunk = CollisionShape::capsule(0.2f, 0.6f);
            trunk.offset = {0, 0.8f, 0};
            world().add<CollisionShape>(e, trunk);
            m_rowTrees.push_back(e);
            m_lodProps.push_back({e, p, m_rowTreeModels[0]});
        }
        return;
    }
    constexpr int kTemplates = 6;
    for (int t = 0; t < kTemplates && t < static_cast<int>(spots.size()); ++t) {
        const vec3 p = spots[static_cast<size_t>(t * 7 % static_cast<int>(spots.size()))];
        addTree(makeTree(t % 3, 11 + t % 4, 500u + static_cast<uint32_t>(t), true), {p.x, ground(p.x, p.z), p.z}, 0.6f * static_cast<float>(t),
                "one of the lower rows", false, 1.0f);
    }
    m_decor.assign(std::make_move_iterator(m_trees.begin() + static_cast<std::ptrdiff_t>(first)), std::make_move_iterator(m_trees.end()));
    m_trees.erase(m_trees.begin() + static_cast<std::ptrdiff_t>(first), m_trees.end());
    for (size_t i = 0; i < spots.size(); ++i) {
        const vec3 p = spots[i];
        if (std::any_of(m_decor.begin(), m_decor.end(), [&](const TreeSlot& s) { return glm::distance(vec2(s.base.x, s.base.z), vec2(p.x, p.z)) < 0.5f; }))
            continue;
        DecorTree d;
        d.from = static_cast<int>(hash01(static_cast<uint32_t>(i) * 31u + 5u) * kTemplates) % kTemplates;
        // The same tree, turned only in exact quarter turns.
        d.root = world().create(Transform{{p.x, ground(p.x, p.z), p.z}, glm::angleAxis(math::kPi * 0.5f * static_cast<float>(i % 4), math::kUp)},
                                "Lower-row tree");
        RigidBody body;
        body.type = RigidBody::Type::Static;
        world().add<RigidBody>(d.root, body);
        CollisionShape trunk = CollisionShape::capsule(0.18f, 0.6f);
        trunk.offset = {0, 0.8f, 0};
        world().add<CollisionShape>(d.root, trunk);
        for (Entity* part : {&d.bark, &d.leaves, &d.blossom}) {
            *part = world().create("Part");
            world().setParent(*part, d.root, false);
            world().add<MeshRenderer>(*part, MeshRef{}, Material{});
        }
        m_decorCopies.push_back(d);
    }
}

void OrchardScene::refreshDecor() {
    if (!m_rowTrees.empty()) {
        const size_t s = static_cast<size_t>(m_cal.season());
        const ModelRef& model = m_rowTreeModels[s] ? m_rowTreeModels[s] : m_rowTreeModels[0];
        for (LodProp& p : m_lodProps)
            if (std::find(m_rowTrees.begin(), m_rowTrees.end(), p.entity) != m_rowTrees.end()) {
                p.full = model;
                world().get<ModelRenderer>(p.entity).model = lodModel(model, p.level);
            }
        return;
    }
    for (TreeSlot& s : m_decor) {
        s.meshDirty = true;
        refreshTree(s);
    }
    for (const DecorTree& d : m_decorCopies) {
        const TreeSlot& from = m_decor[static_cast<size_t>(d.from)];
        world().get<MeshRenderer>(d.bark) = world().get<MeshRenderer>(from.bark);
        world().get<MeshRenderer>(d.leaves) = world().get<MeshRenderer>(from.leaves);
        world().get<MeshRenderer>(d.blossom) = world().get<MeshRenderer>(from.blossom);
    }
}

// The wildflowers are out in spring and summer. A layer with no cull distance is skipped when
// the frame is drawn; its plants stay where they were sown, so nothing is rebuilt.
void OrchardScene::refreshMeadow() {
    const Season season = m_cal.season();
    const bool out = season == Season::Spring || season == Season::Summer;
    for (FoliageLayer& layer : world().get<Terrain>(m_terrain).foliage)
        if (layer.name == "Daisies" || layer.name == "Buttercups") layer.cullDistance = out ? kFlowerDistance : 0.0f;
}

// The Old Grove's year, made from its one model in blossom: the same meshes without the flowers,
// the leaves in the lower rows' summer and autumn colours, and no leaves in winter. Parts are
// known by their names. A model with no such parts looks the same all year.
void OrchardScene::buildGroveLooks(const ModelRef& full) {
    m_groveLooks.fill(full);
    const auto named = [](const ModelPart& part, std::initializer_list<std::string_view> words) {
        std::string name = part.name;
        std::transform(name.begin(), name.end(), name.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
        return std::any_of(words.begin(), words.end(), [&](std::string_view w) { return name.find(w) != std::string::npos; });
    };
    const auto isBlossom = [&](const ModelPart& p) { return named(p, {"blossom", "petal", "flower", "bloom"}); };
    const auto isLeaf = [&](const ModelPart& p) { return !isBlossom(p) && named(p, {"leaf", "leaves", "foliage"}); };
    // Something has to be left standing in winter.
    if (std::all_of(full->parts.begin(), full->parts.end(), [&](const ModelPart& p) { return isBlossom(p) || isLeaf(p); })) return;

    const auto look = [&](const ModelRef& from, GroveLook which) {
        auto model = std::make_shared<Model>(*from);
        std::erase_if(model->parts, [&](const ModelPart& p) { return isBlossom(p) || (which == GroveLook::Winter && isLeaf(p)); });
        if (which != GroveLook::Summer && which != GroveLook::Autumn) return model;
        // Every tree in the art set has its leaves on the same sheet of four by four.
        const ModelRef& row = m_rowTreeModels[static_cast<size_t>(which == GroveLook::Summer ? Season::Summer : Season::Autumn)];
        const ModelPart* leaf = nullptr;
        if (row)
            if (const auto it = std::find_if(row->parts.begin(), row->parts.end(), isLeaf); it != row->parts.end()) leaf = &*it;
        for (ModelPart& p : model->parts) {
            if (!isLeaf(p)) continue;
            if (leaf && leaf->material.albedo && p.material.albedo) {
                p.material.albedo = leaf->material.albedo;
                p.material.color = leaf->material.color;
            } else {
                p.material.color *= which == GroveLook::Summer ? vec4(0.8f, 0.9f, 0.7f, 1.0f) : vec4(1.0f, 0.62f, 0.25f, 1.0f);
            }
        }
        return model;
    };
    for (GroveLook which : {GroveLook::Leaf, GroveLook::Summer, GroveLook::Autumn, GroveLook::Winter}) {
        const ModelRef model = look(full, which);
        if (const auto it = m_lods.find(full.get()); it != m_lods.end()) {
            const std::array<ModelRef, 2> levels{look(it->second[0], which), look(it->second[1], which)};
            m_lods.emplace(model.get(), levels);
        }
        m_groveLooks[static_cast<size_t>(which)] = model;
    }
}

void OrchardScene::updateGlove(Entity tool, bool shown) {
    // A stand-in work glove round the held tool's grip until the glove model lands.
    if (m_glove == kNullEntity) {
        {
            m_glove = world().create("Glove");
            world().add<NoInterpolation>(m_glove);
            Material cloth{color::hex(0x6b6a3c, 1.0f)};
            cloth.roughness = 0.95f;
            cloth.castShadows = false;
            for (int k = 0; k < 4; ++k) { // fist and knuckles
                Entity e = part(m_glove, m_sphere, {0.0f, 0.0f, 0.0f}, vec3(1.0f), 0x6b6a3c);
                world().get<MeshRenderer>(e).material = cloth;
                m_gloveParts[static_cast<size_t>(k)] = e;
            }
            world().get<Transform>(m_gloveParts[0]) = Transform{{0.0f, 0.0f, 0.02f}, quat(1, 0, 0, 0), {0.085f, 0.075f, 0.1f}};   // fist
            world().get<Transform>(m_gloveParts[1]) = Transform{{0.0f, 0.0f, 0.1f}, quat(1, 0, 0, 0), {0.07f, 0.07f, 0.12f}};    // cuff
            world().get<Transform>(m_gloveParts[2]) = Transform{{-0.035f, 0.03f, -0.03f}, quat(1, 0, 0, 0), {0.05f, 0.04f, 0.05f}}; // knuckles
            world().get<Transform>(m_gloveParts[3]) = Transform{{0.04f, 0.02f, -0.02f}, quat(1, 0, 0, 0), {0.035f, 0.03f, 0.05f}};  // thumb
        }
    }
    if (m_gloveIsModel) {
        setShown(m_glove, shown);
    } else {
        for (Entity e : m_gloveParts) setShown(e, shown);
    }
    if (!shown || tool == kNullEntity) return;
    // Sit the glove on the grip: the shears' handles, the can's carrying handle.
    const Transform& t = world().get<Transform>(tool);
    Transform& g = world().get<Transform>(m_glove);
    const vec3 grip = m_tool == Tool::Can ? vec3(0.0f, 0.36f, -0.08f) : vec3(0.0f, 0.0f, 0.05f);
    g.position = t.position + t.rotation * grip;
    g.rotation = t.rotation * (m_tool == Tool::Can ? glm::angleAxis(math::kPi * 0.5f, math::kRight) : quat(1, 0, 0, 0));
    g.scale = vec3(1.0f);
}

} // namespace ho

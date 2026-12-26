#include "SiteView.h"
#include "core/Profile.h"
#include "scene/SurfaceMotion.h"
#include "SiteMesh.h"
#include <algorithm>
#include <cmath>
#include <filesystem>
#include <numeric>

namespace wl {

namespace {
// The files say how strong a lamp is among the others. In a hall as dark as shaders/rooms.hlsli leaves it they are what you go by.
constexpr float kLampPower = 1.1f;

// Each place has the lamps of the people who built it. The files give every lamp the same white; a place whose lamp
// has a colour of its own there (the mast's) keeps that one. Pale enough that a machine's amber still says something.
constexpr vec3 kFileWhite{0.86f, 0.93f, 1.0f};
struct Tint { const char* site; vec3 color; };
constexpr Tint kTints[] = {{"causeway", {1.0f, 0.86f, 0.66f}}, {"marigold", {1.0f, 0.82f, 0.60f}}, {"pumphouse", {0.91f, 1.0f, 0.89f}}, {"ponds", {0.78f, 0.95f, 1.0f}},
                           {"keelyard", {1.0f, 0.88f, 0.72f}}, {"outfall", {1.0f, 0.78f, 0.52f}}};
vec3 tint(const std::string& site, const vec3& own) {
    if (glm::length(own - kFileWhite) < 0.02f)
        for (const Tint& t : kTints)
            if (site == t.site) return t.color;
    return own;
}
constexpr float kTubeGlow = 2.2f; // of a good tube

// PLACEHOLDER: keep silhouettes down to about eight pixels at 1080p. Give a step's leeway at each switch.
constexpr float kSpeck = 0.008f, kStep = 1.0f;
constexpr float kPropSpeck = 0.012f; // retain the shorter reach for props without an authored distant model

const vec3 kDamp{1.0f, 0.975f, 0.93f}; // wet concrete and sand are a little brown

} // namespace

// The sea was here a few hours ago: the lower and the flatter, the wetter.
void SiteView::soak(Material& m, const std::string& name) {
    // Do not shift these maps. The scuppers, form ties and tide marks line up with the model.
    // Only the loose steel has no seams to give away a second, finer copy of its normal map.
    struct Finish { const char* name; float variation, relief; };
    static constexpr Finish kFinish[] = { // PLACEHOLDER
        {"cast", 0.90f, 1.25f}, {"cast_low", 0.75f, 1.12f}, {"hull", 0.85f, 1.15f},
        {"barge", 0.75f, 1.15f}, {"lightship", 0.65f, 1.0f}, {"wreck", 0.60f, 1.0f},
        {"steel", 0.70f, 1.15f}, {"frame", 0.60f, 1.0f}
    };
    for (const Finish& f : kFinish)
        if (name == f.name) {
            m.macroVariation = f.variation;
            m.normalScale *= f.relief;
            if (name == "steel") m.detailScale = 5.0f, m.detailStrength = 0.32f;
            break;
        }

    // tone: how light it is against its picture. Concrete that the sea covers twice a day never dries through, and the sand that
    // lies on a floor is the sand outside: FlatsLand.cpp darkens that by as much.
    struct Wet { const char* name; float tone, wetness, puddles; };
    static constexpr Wet kWet[] = {{"deep", 0.85f, 0.7f, 0.35f}, {"silt", 0.70f, 0.5f, 0.2f}, {"sand", 0.70f, 0.0f, 0.0f}, {"drift", 0.58f, 0.0f, 0.0f}, {"rim", 0.58f, 0.0f, 0.0f}, {"bits", 0.56f, 0.0f, 0.0f}, {"road", 0.70f, 0.2f, 0.15f},
                                   {"weed", 1.0f, 0.5f, 0.0f}, {"cast", 0.54f, 0.15f, 0.0f}, {"cast_low", 0.64f, 0.45f, 0.0f}, {"top", 0.60f, 0.25f, 0.2f}, {"floor", 0.70f, 0.62f, 0.58f}, {"floor_in", 0.74f, 0.0f, 0.0f},
                                   {"lime", 0.8f, 0.0f, 0.0f}, {"salt", 0.7f, 0.0f, 0.0f}, {"hull", 0.80f, 0.35f, 0.0f}, {"barge", 0.58f, 0.0f, 0.0f}, {"riser", 0.62f, 0.35f, 0.0f}, {"steel", 0.60f, 0.0f, 0.0f}, {"iron", 0.70f, 0.0f, 0.0f}, {"rubber", 0.62f, 0.0f, 0.0f}, {"seal", 1.3f, 0.0f, 0.0f}, {"relic", 0.72f, 0.0f, 0.0f}, {"wreck", 1.0f, 0.2f, 0.0f}, {"frame", 1.0f, 0.2f, 0.0f}};
    for (const Wet& w : kWet)
        if (name == w.name) {
            m.color *= vec4(w.tone * kDamp, 1.0f);
            // It has no picture of its own: dried mud in patches, or a whole side of a carrier is one flat dark sheet.
            if (name == "rubber" || name == "seal") m.color *= vec4(1.12f, 1.0f, 0.80f, 1.0f), m.macroVariation = 1.0f;
            if (w.wetness > 0.0f) m.wetness = w.wetness, m.puddles = w.puddles, m.puddleScale = 0.35f;
        }
}

void SiteDetail::add(Part part, const AABB& box, Reach reach) {
    bounds = parts.empty() ? box : AABB{glm::min(bounds.min, box.min), glm::max(bounds.max, box.max)};
    const float speck = reach == Reach::NoFarModel ? kPropSpeck : kSpeck;
    seen = reach == Reach::NearOnly ? SiteView::kNear : std::max(SiteView::kNear, glm::length(bounds.max - bounds.min) / speck);
    if (reach == Reach::Backdrop) {
        if (parts.empty()) allowNear = allowFar = false;
        if (part.from < SiteView::kFar) allowNear = true;
        else allowFar = true;
    }
    parts.push_back(part);
    shown = -2.0f; // update even if a new part belongs to the version already on screen
}

bool SiteDetail::select(const vec3& eye, float zoom, bool loading) {
    if (parts.empty()) return false;
    const vec3 off = (eye - bounds.closestPoint(eye)) * zoom;
    const float distance = glm::length(off);
    float next = -1.0f;
    // Only after both files have settled do we know which parts the artists left out.
    const bool allowed = loading || (distance < SiteView::kFar ? allowNear : allowFar);
    if (allowed && distance < seen + (shown >= 0.0f ? kStep : 0.0f)) {
        // Models arrive out of order. Keep an available version on screen until its replacement is ready.
        float first = parts.front().from;
        for (const Part& p : parts) {
            first = std::min(first, p.from);
            const float margin = shown < 0.0f ? 0.0f : shown < p.from ? kStep : -kStep;
            if (distance >= p.from + margin) next = std::max(next, p.from);
        }
        if (next < 0.0f) next = first;
    }
    if (next == shown) return false;
    shown = next;
    return true;
}

SiteView::SiteView(World& world, Renderer& renderer, const FlatsLand& land) : m_world(world), m_tube(renderer.createMesh(primitives::box({0.632f, 0.027f, 0.068f}))), m_growth(world, renderer, land) {
    int set = 0; // versions of one thing have the same number
    for (const SiteFile& s : land.files()) {
        const vec3 lamps = tint(s.key, kFileWhite);
        for (const std::string& file : s.models) {
            ++set;
            m_loading.push_back({renderer.loadModelAsync(file, SiteMesh::site(s.land())), Transform{s.at}, true, 0.0f, lamps, set});
            m_loading.push_back({renderer.loadModelAsync(file, SiteMesh::site(s.land(), 0.12f)), Transform{s.at}, true, kSiteLittle, lamps, set});
            m_loading.push_back({renderer.loadModelAsync(file, SiteMesh::site(s.land(), kFartherCell)), Transform{s.at}, true, kFarther, lamps, set});
        }
        for (const SiteFile::Prop& p : s.props) {
            const Transform at{p.at.position, glm::angleAxis(p.at.yaw, math::kUp)};
            std::string far = p.model;
            if (far.ends_with(".glb")) far.insert(far.size() - 4, "_far");
            const bool two = far != p.model && std::filesystem::exists(assets::path(far));
            ++set;
            const bool behind = two && std::filesystem::path(p.model).filename().string().starts_with("far_");
            using Reach = SiteDetail::Reach;
            const Reach reach = behind ? Reach::Backdrop : two ? Reach::Normal : Reach::NoFarModel;
            const auto prop = [&](const std::string& model, float cell, float from) {
                m_loading.push_back({renderer.loadModelAsync(model, SiteMesh::prop(cell)), at, false, from, vec3(1.0f), set, reach});
            };
            prop(p.model, 0.0f, 0.0f);
            prop(p.model, 0.04f, kSome);
            prop(p.model, 0.12f, kLittle);
            if (two) prop(far, 0.0f, kFar);
            if (behind) prop(far, kFartherCell, kFarther);
        }
        hang(s);
        lid(s, renderer);
    }
    std::erase_if(m_loading, [](const Loading& l) { return !l.model; });
    m_all = m_loading.size();
    for (int i = 0; i < kLamps; ++i) {
        PointLightComponent light;
        light.enabled = false;
        light.volumetric = 0.5f;
        light.sourceRadius = 0.15f;
        const Entity e = world.create(Transform{}, "Site lamp");
        world.add<PointLightComponent>(e, light);
        world.add<NoInterpolation>(e);
        m_lights.push_back({e});
    }
}

SiteView::~SiteView() {
    for (const SiteDetail& detail : m_details)
        for (const auto& p : detail.parts) m_world.destroy(p.entity);
    for (const Light& l : m_lights) m_world.destroy(l.entity);
    for (const Lamp& l : m_lamps)
        if (l.tube != kNullEntity) m_world.destroy(l.tube);
    for (const Entity e : m_lids) m_world.destroy(e);
}

// The slabs over the rooms are hollow in the models, and have joints: up through one you would look out at the sky,
// a line of daylight in a cellar. So there is a dark sheet in each slab, a hand's width above the ceiling, that only
// shows from below.
void SiteView::lid(const SiteFile& site, Renderer& renderer) {
    constexpr float kOver = 0.35f; // m past the room's walls, for the joint along them
    MeshData all;
    for (const SiteFile::Room& room : site.rooms)
        for (const SiteFile::Box& b : site.solids) {
            if (std::abs(b.lo.y - room.hi.y) > 0.3f || b.hi.y - b.lo.y < 0.2f) continue;
            const vec3 lo = glm::max(b.lo, room.lo - kOver), hi = glm::min(b.hi, room.hi + kOver);
            if (hi.x - lo.x < 0.1f || hi.z - lo.z < 0.1f) continue;
            const float y = b.lo.y + std::min(0.12f, 0.4f * (b.hi.y - b.lo.y));
            const mat4 at = glm::translate(mat4(1.0f), vec3(0.5f * (lo.x + hi.x), y, 0.5f * (lo.z + hi.z))) * glm::rotate(mat4(1.0f), math::kPi, vec3(1.0f, 0.0f, 0.0f));
            all.append(primitives::plane(hi.x - lo.x, hi.z - lo.z), at);
        }
    if (all.indices.empty()) return;
    MeshRenderer r{renderer.createMesh(all), {}};
    r.material.color = vec4(0.10f, 0.10f, 0.095f, 1.0f);
    r.material.roughness = 1.0f;
    r.material.castShadows = false;
    const Entity e = m_world.create(Transform{}, "Site lids");
    m_world.add<MeshRenderer>(e, r);
    m_world.add<NoInterpolation>(e);
    m_lids.push_back(e);
}

void SiteView::hang(const SiteFile& site) {
    const auto roofed = [&](const SiteFile::Lamp& l) { return l.down && site.roomAt(l.at) != nullptr; };
    int n = 0;
    const size_t first = m_lamps.size();
    for (const SiteFile::Lamp& l : site.lamps) {
        Lamp lamp{l, site.roomAt(l.at) != nullptr};
        lamp.color = tint(site.key, l.color);
        ++n;
        if (roofed(l)) {
            // Which ones are old is the same in every raid: you find your way by them.
            const float luck = glm::fract(static_cast<float>(n) * 0.618034f + 0.31f * static_cast<float>(site.key.size()));
            const auto near = std::count_if(site.lamps.begin(), site.lamps.end(), [&](const SiteFile::Lamp& o) { return &o != &l && roofed(o) && glm::length(o.at - l.at) < 13.0f; });
            const bool alone = near < 2 || std::any_of(m_lamps.begin() + static_cast<ptrdiff_t>(first), m_lamps.end(), [&](const Lamp& o) { return o.share < 0.1f && glm::length(o.at - l.at) < 13.0f; });
            lamp.share = luck < 0.16f && !alone ? 0.02f : luck < 0.42f ? 0.45f : 1.25f;
            lamp.stutters = luck > 0.90f;

            MeshRenderer r{m_tube, {}};
            r.material.color = vec4(0.5f, 0.5f, 0.48f, 1.0f);
            r.material.roughness = 0.5f;
            r.material.emissive = lamp.color;
            r.material.castShadows = false;
            lamp.tube = m_world.create(Transform{l.at + vec3(0.0f, -0.016f, 0.0f)}, "Site tube");
            m_world.add<MeshRenderer>(lamp.tube, r);
            m_world.add<NoInterpolation>(lamp.tube);
        }
        m_lamps.push_back(lamp);
    }
}

// Dips of a bad tube: three or four within a second, every few seconds, never quite out. Not a strobe.
float SiteView::Lamp::glow(double seconds) const {
    if (!stutters) return share;
    const double t = seconds + static_cast<double>(at.x) * 1.7 + static_cast<double>(at.z) * 0.9;
    const float round = static_cast<float>(t - std::floor(t / 7.3) * 7.3);
    float dip = 0.0f;
    for (const float when : {0.35f, 0.62f, 1.25f}) dip = std::max(dip, 1.0f - math::saturate(std::abs(round - when) / 0.09f));
    return share * (1.0f - 0.75f * dip);
}

void SiteView::place(const Loading& l) {
    const bool proxy = std::any_of(l.model->parts.begin(), l.model->parts.end(), [](const ModelPart& p) { return SiteMesh::materialOf(p.name) == "shadow"; });
    for (const ModelPart& part : l.model->parts) {
        const mat4 at = l.at.matrix() * part.transform;
        const Entity e = m_world.create(Transform::fromMatrix(at), part.name);
        MeshRenderer& r = m_world.add<MeshRenderer>(e, part.mesh, part.material);
        const std::string material = SiteMesh::materialOf(part.name);
        soak(r.material, material);
        // What stands about has been out here as long as the walls.
        for (const char* kind : {"prop_", "hall_", "old_"})
            if (part.name.starts_with(kind)) r.material.color *= vec4(0.70f * kDamp, 1.0f);
        if (l.site) {
            r.material.castShadows = SiteMesh::casts(material);
            if (material == "lamp") r.material.emissive = l.tint;
        }
        // Nothing just stands on the sand. What lies there flat stays to be seen.
        static constexpr const char* kGround[] = {"sand", "silt", "deep", "road", "drift", "rim", "floor", "floor_in", "wet", "weed", "frond", "lamp", "glass"};
        if (std::none_of(std::begin(kGround), std::end(kGround), [&](const char* g) { return material == g; }))
            r.material.silts = l.site ? (material == "hull" || material == "wreck" || material == "rubber" || material == "seal" ? 0.75f : 0.34f) : std::min(0.34f, 0.3f * (part.mesh->bounds().max.y - part.mesh->bounds().min.y));
        if (l.site || proxy) r.material.shadowMaps = material == "shadow" ? ShadowMaps::Proxy : ShadowMaps::Proxied;
        r.visible = false; // until update() has seen where you are
        m_world.add<NoInterpolation>(e);
        m_world.add<WorldSurface>(e);
        // A prop's far model can have different materials and a shorter outline. Change the entire
        // prop at once, including its shadow. The town and the sites span too much land for one box.
        std::string key = std::to_string(l.set);
        if (l.site || l.reach == SiteDetail::Reach::Backdrop) key += ":" + part.name;
        const auto [it, fresh] = m_versions.try_emplace(key, m_details.size());
        if (fresh) m_details.emplace_back();
        const bool nearOnly = l.site && part.name.starts_with("n");
        m_details[it->second].add({e, l.from}, geom::transformBounds(part.mesh->bounds(), at), nearOnly ? SiteDetail::Reach::NearOnly : l.reach);
    }
}

void SiteView::finish(Renderer& renderer) {
    renderer.asyncLoader().finishAll();
    settle();
}

void SiteView::settle() {
    std::erase_if(m_loading, [&](const Loading& l) {
        if (l.model->loading) return false;
        place(l);
        return true;
    });
}

void SiteView::update(const vec3& eye, float fovY, float dt, bool still) {
    SD_PROFILE_SCOPE("Sites");
    m_clock += static_cast<double>(dt);
    settle();
    const float zoom = std::tan(0.5f * fovY) / std::tan(math::radians(30.0f));
    for (SiteDetail& detail : m_details) {
        if (!detail.select(eye, zoom, !m_loading.empty())) continue;
        for (const auto& part : detail.parts)
            m_world.get<MeshRenderer>(part.entity).visible = part.from == detail.shown;
    }
    light(eye);
    m_growth.update(eye, fovY, dt, still);
}

// The nearest lamps, each on the same light for as long as it is one of them. They fade in with distance, or you
// would see the last one go on and off.
void SiteView::light(const vec3& eye) {
    for (const Lamp& l : m_lamps) {
        if (l.tube == kNullEntity) continue;
        MeshRenderer& r = m_world.get<MeshRenderer>(l.tube);
        r.visible = glm::length(l.at - eye) < 110.0f;
        r.material.emissiveIntensity = kTubeGlow * l.glow(m_clock);
    }
    std::vector<std::pair<float, int>> order;
    order.reserve(m_lamps.size());
    for (size_t i = 0; i < m_lamps.size(); ++i) order.push_back({glm::length(m_lamps[i].at - eye), static_cast<int>(i)});
    const size_t lit = std::min(order.size(), m_lights.size());
    const bool more = order.size() > lit;
    std::partial_sort(order.begin(), order.begin() + static_cast<ptrdiff_t>(std::min(order.size(), lit + 1)), order.end());
    const float edge = more ? order[lit].first : 1.0e9f; // where the first that is not lit stands

    const auto rank = [&](int lamp) {
        for (size_t i = 0; i < lit; ++i)
            if (order[i].second == lamp) return static_cast<int>(i);
        return -1;
    };
    for (Light& l : m_lights)
        if (l.lamp >= 0 && rank(l.lamp) < 0) l.lamp = -1;
    for (size_t i = 0; i < lit; ++i) {
        const int lamp = order[i].second;
        if (std::any_of(m_lights.begin(), m_lights.end(), [&](const Light& l) { return l.lamp == lamp; })) continue;
        std::find_if(m_lights.begin(), m_lights.end(), [](const Light& l) { return l.lamp < 0; })->lamp = lamp;
    }
    for (const Light& l : m_lights) {
        PointLightComponent& p = m_world.get<PointLightComponent>(l.entity);
        p.enabled = l.lamp >= 0;
        if (!p.enabled) continue;
        const Lamp& lamp = m_lamps[static_cast<size_t>(l.lamp)];
        const int place = rank(l.lamp);
        m_world.get<Transform>(l.entity).position = lamp.at;
        p.color = lamp.color;
        p.radius = lamp.radius;
        p.intensity = lamp.intensity * lamp.glow(m_clock) * kLampPower * math::saturate((edge - order[static_cast<size_t>(place)].first) / 8.0f);
        p.spotAngle = lamp.down ? 140.0f : 0.0f;
        p.spotSoftness = 0.6f;
        p.direction = {0.0f, -1.0f, 0.0f};
        p.castShadows = place < 2 && lamp.roofed; // under the open sky you would not see them
    }
}

} // namespace wl

#include "SiteView.h"
#include "SiteMesh.h"
#include <algorithm>
#include <cmath>
#include <filesystem>
#include <numeric>

namespace wl {

namespace {
// The files say how strong a lamp is among the others. In a hall as dark as shaders/rooms.hlsli leaves it they are what you go by.
constexpr float kLampPower = 1.1f;

// A part is not drawn when it is smaller than this share of its distance: 8 pixels of 1080. A prop, which goes as a
// whole and not a corner of a wall, a little sooner.
constexpr float kSpeck = 0.008f, kPropSpeck = 0.012f;

// The sea was here a few hours ago: the lower and the flatter, the wetter.
void soak(Material& m, const std::string& name) {
    struct Wet { const char* name; float wetness, puddles; };
    static constexpr Wet kWet[] = {{"deep", 0.7f, 0.35f}, {"silt", 0.5f, 0.2f}, {"weed", 0.5f, 0.0f}, {"cast_low", 0.3f, 0.0f}, {"floor", 0.3f, 0.25f}, {"hull", 0.2f, 0.0f}, {"road", 0.2f, 0.15f}};
    for (const Wet& w : kWet)
        if (name == w.name) m.wetness = w.wetness, m.puddles = w.puddles, m.puddleScale = 0.35f;
}
} // namespace

SiteView::SiteView(World& world, Renderer& renderer, const FlatsLand& land) : m_world(world) {
    for (const SiteFile& s : land.files()) {
        for (const std::string& file : s.models) {
            m_loading.push_back({renderer.loadModelAsync(file, SiteMesh::site(s.land())), Transform{s.at}, true, 0.0f, kSiteLittle});
            m_loading.push_back({renderer.loadModelAsync(file, SiteMesh::site(s.land(), 0.12f)), Transform{s.at}, true, kSiteLittle});
        }
        for (const SiteFile::Prop& p : s.props) {
            const Transform at{p.at.position, glm::angleAxis(p.at.yaw, math::kUp)};
            std::string far = p.model;
            if (far.ends_with(".glb")) far.insert(far.size() - 4, "_far");
            const bool two = far != p.model && std::filesystem::exists(assets::path(far));
            m_loading.push_back({renderer.loadModelAsync(p.model, SiteMesh::prop()), at, false, 0.0f, kSome});
            m_loading.push_back({renderer.loadModelAsync(p.model, SiteMesh::prop(0.04f)), at, false, kSome, kLittle});
            m_loading.push_back({renderer.loadModelAsync(p.model, SiteMesh::prop(0.12f)), at, false, kLittle, two ? kFar : 1.0e9f});
            if (two) m_loading.push_back({renderer.loadModelAsync(far, SiteMesh::prop()), at, false, kFar, 1.0e9f});
        }
        for (const SiteFile::Lamp& l : s.lamps) m_lamps.push_back({l, s.roomAt(l.at) != nullptr});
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
    for (const Part& p : m_parts) m_world.destroy(p.entity);
    for (const Light& l : m_lights) m_world.destroy(l.entity);
}

void SiteView::place(const Loading& l) {
    const bool proxy = std::any_of(l.model->parts.begin(), l.model->parts.end(), [](const ModelPart& p) { return SiteMesh::materialOf(p.name) == "shadow"; });
    for (const ModelPart& part : l.model->parts) {
        const mat4 at = l.at.matrix() * part.transform;
        const Entity e = m_world.create(Transform::fromMatrix(at), part.name);
        MeshRenderer& r = m_world.add<MeshRenderer>(e, part.mesh, part.material);
        const std::string material = SiteMesh::materialOf(part.name);
        if (l.site) {
            soak(r.material, material);
            r.material.castShadows = SiteMesh::casts(material);
        }
        if (l.site || proxy) r.material.shadowMaps = material == "shadow" ? ShadowMaps::Proxy : ShadowMaps::Proxied;
        r.visible = false; // until update() has seen where you are
        m_world.add<NoInterpolation>(e);
        const AABB& b = part.mesh->bounds();
        Part p{e, vec3(1.0e9f), vec3(-1.0e9f), l.from, kNear};
        for (int i = 0; i < 8; ++i) {
            const vec3 corner(at * vec4(i & 1 ? b.max.x : b.min.x, i & 2 ? b.max.y : b.min.y, i & 4 ? b.max.z : b.min.z, 1.0f));
            p.lo = glm::min(p.lo, corner), p.hi = glm::max(p.hi, corner);
        }
        const float size = glm::length(p.hi - p.lo);
        if (material == "shadow" && l.site) p.seen = std::max(size / kSpeck, kNear);
        else if (!l.site || !part.name.starts_with("n")) p.seen = std::min(l.to, std::max(size / (l.site ? kSpeck : kPropSpeck), kNear));
        m_parts.push_back(p);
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

void SiteView::update(const vec3& eye, float fovY) {
    settle();
    const float zoom = std::tan(0.5f * fovY) / std::tan(math::radians(30.0f));
    for (const Part& p : m_parts) {
        const vec3 off = (eye - glm::clamp(eye, p.lo, p.hi)) * zoom;
        const float far = glm::dot(off, off);
        m_world.get<MeshRenderer>(p.entity).visible = far >= p.from * p.from && far < p.seen * p.seen;
    }
    light(eye);
}

// The nearest lamps, each on the same light for as long as it is one of them. They fade in with distance, or you
// would see the last one go on and off.
void SiteView::light(const vec3& eye) {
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
        p.intensity = lamp.intensity * kLampPower * math::saturate((edge - order[static_cast<size_t>(place)].first) / 8.0f);
        p.spotAngle = lamp.down ? 140.0f : 0.0f;
        p.spotSoftness = 0.6f;
        p.direction = {0.0f, -1.0f, 0.0f};
        p.castShadows = place < 2 && lamp.roofed; // under the open sky you would not see them
    }
}

} // namespace wl

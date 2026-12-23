#include "SiteView.h"
#include <algorithm>
#include <numeric>

namespace wl {

namespace {
// The files say how strong a lamp is among the others. PLACEHOLDER: a hall you can find your way in, no more.
constexpr float kLampPower = 0.35f;

constexpr float kSpeck = 0.008f; // a part is not drawn when it is smaller than this share of its distance: 8 pixels of 1080
constexpr const char* kNoShadow[] = {"silt", "sand", "deep", "road", "lamp", "seal", "blue"};

// "c-3_1_cast_low" -> "cast_low"
std::string materialOf(const std::string& part) {
    const size_t x = part.find('_'), z = x == std::string::npos ? x : part.find('_', x + 1);
    return z == std::string::npos ? part : part.substr(z + 1);
}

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
        for (const std::string& file : s.models) m_loading.push_back({renderer.loadModelAsync(file), Transform{s.at}});
        for (const SiteFile::Prop& p : s.props) m_loading.push_back({renderer.loadModelAsync(p.model), Transform{p.at.position, glm::angleAxis(p.at.yaw, math::kUp)}});
        for (const SiteFile::Lamp& l : s.lamps) m_lamps.push_back({l, s.roomAt(l.at) != nullptr});
    }
    std::erase_if(m_loading, [](const Loading& l) { return !l.model; });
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
    for (const ModelPart& part : l.model->parts) {
        if (part.name.starts_with("col_")) continue;
        const mat4 at = l.at.matrix() * part.transform;
        const Entity e = m_world.create(Transform::fromMatrix(at), part.name);
        MeshRenderer& r = m_world.add<MeshRenderer>(e, part.mesh, part.material);
        const std::string material = materialOf(part.name);
        soak(r.material, material);
        // Flat on the ground, or too small: a shadow nobody would miss, but each is drawn into every map.
        r.material.castShadows = std::none_of(std::begin(kNoShadow), std::end(kNoShadow), [&](const char* m) { return material == m; });
        r.visible = false; // until update() has seen where you are
        m_world.add<NoInterpolation>(e);
        const AABB& b = part.mesh->bounds();
        Part p{e, vec3(1.0e9f), vec3(-1.0e9f), kNear};
        for (int i = 0; i < 8; ++i) {
            const vec3 corner(at * vec4(i & 1 ? b.max.x : b.min.x, i & 2 ? b.max.y : b.min.y, i & 4 ? b.max.z : b.min.z, 1.0f));
            p.lo = glm::min(p.lo, corner), p.hi = glm::max(p.hi, corner);
        }
        if (!part.name.starts_with("n")) p.seen = std::max(glm::length(p.hi - p.lo) / kSpeck, kNear);
        m_parts.push_back(p);
    }
}

void SiteView::finish(Renderer& renderer) {
    renderer.asyncLoader().finishAll();
}

void SiteView::update(const vec3& eye) {
    std::erase_if(m_loading, [&](const Loading& l) {
        if (l.model->loading) return false;
        place(l);
        return true;
    });
    for (const Part& p : m_parts) {
        const vec3 off = eye - glm::clamp(eye, p.lo, p.hi);
        m_world.get<MeshRenderer>(p.entity).visible = glm::dot(off, off) < p.seen * p.seen;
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

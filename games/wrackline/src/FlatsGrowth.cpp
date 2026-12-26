#include "FlatsGrowth.h"
#include "core/Profile.h"
#include "scene/SurfaceMotion.h"
#include <algorithm>
#include <cmath>
#include <cstring>

namespace wl {

namespace {
constexpr float kHalf = 0.5f * FlatsLand::kSize;
constexpr vec2 kWind{0.8f, 0.6f};   // where it blows to (xz), as on the sea
constexpr float kSwayed = 55.0f;    // m: beyond you would not see them move
constexpr float kSpare = 0.06f;     // radians: how much wider than the picture, and twice what the camera turned in the last frame
constexpr float kWide = 1.6f;       // m from the middle of a plant to the end of its longest blade
constexpr float kTall = 2.5f;       // m, the highest of them
} // namespace

bool FlatsGrowth::read(const std::vector<u8>& bytes, std::vector<Kind>& kinds, std::vector<Plant>& plants) {
    size_t at = 0;
    const auto take = [&](void* to, size_t n) {
        if (bytes.size() - at < n) return false;
        std::memcpy(to, bytes.data() + at, n);
        at += n;
        return true;
    };
    char sign[4];
    u32 version = 0, many = 0;
    if (!take(sign, 4) || std::memcmp(sign, "WLPL", 4) != 0 || !take(&version, 4) || version != 2 || !take(&many, 4) || many > 64) return false;
    std::vector<u32> counts(many);
    kinds.resize(many);
    for (u32 k = 0; k < many; ++k) {
        char name[17] = {};
        float f[5];
        u32 lies = 0;
        if (!take(name, 16) || !take(f, sizeof f) || !take(&lies, 4) || !take(&counts[k], 4)) return false;
        kinds[k] = {name, f[0], {f[1], f[2], f[3]}, f[4], lies != 0};
        kinds[k].grass = kinds[k].name == "cordgrass" || kinds[k].name == "marram";
        kinds[k].rigid = kinds[k].name == "cobbles" || kinds[k].name == "shells" || kinds[k].name == "mussels";
    }
    for (u32 k = 0; k < many; ++k)
        for (u32 i = 0; i < counts[k]; ++i) {
            u16 p[2];
            u8 b[4];
            if (!take(p, 4) || !take(b, 4)) return false;
            plants.push_back({static_cast<float>(p[0]) / 65535.0f * FlatsLand::kSize - kHalf, static_cast<float>(p[1]) / 65535.0f * FlatsLand::kSize - kHalf, static_cast<float>(b[0]) / 256.0f * math::kTau,
                              static_cast<float>(b[1]) / 100.0f, static_cast<float>(b[2]) / 255.0f, static_cast<u8>(k), static_cast<u8>(b[3] % kVariants)});
        }
    return true;
}

FlatsGrowth::FlatsGrowth(World& world, Renderer& renderer, const FlatsLand& land) : m_world(world), m_renderer(renderer) {
    const std::optional<std::vector<u8>> bytes = assets::readBytes("sites/" + land.chart() + ".plants");
    std::vector<Plant> plants;
    if (!bytes || !read(*bytes, m_kinds, plants)) {
        SD_WARN("sites/flats.plants is not there or not whole: the flats are bare");
        return;
    }
    const auto cell = [](const Plant& p) {
        const auto of = [](float v) { return std::clamp(static_cast<int>((v + kHalf) / kCell), 0, kCells - 1); };
        return of(p.z) * kCells + of(p.x);
    };
    std::stable_sort(plants.begin(), plants.end(), [&](const Plant& a, const Plant& b) { return cell(a) < cell(b); });
    m_first.assign(kCells * kCells + 1, 0);
    m_lowest.assign(kCells * kCells, 1.0e9f);
    m_highest.assign(kCells * kCells, -1.0e9f);
    m_stands.reserve(plants.size());
    for (const Plant& p : plants) {
        const float y = land.height(p.x, p.z);
        quat turn = glm::angleAxis(p.yaw, math::kUp);
        if (m_kinds[p.kind].lies) {
            constexpr float kStep = 0.45f;
            const vec3 n = glm::normalize(vec3(land.height(p.x - kStep, p.z) - land.height(p.x + kStep, p.z), 2.0f * kStep, land.height(p.x, p.z - kStep) - land.height(p.x, p.z + kStep)));
            turn = glm::rotation(math::kUp, n) * turn;
        }
        const size_t c = static_cast<size_t>(cell(p));
        ++m_first[c + 1];
        m_lowest[c] = std::min(m_lowest[c], y), m_highest[c] = std::max(m_highest[c], y);
        m_stands.push_back({vec3(p.x, y, p.z), turn, p.scale, p.tone, p.kind, p.variant});
    }
    for (size_t c = 0; c + 1 < m_first.size(); ++c) m_first[c + 1] += m_first[c];
    for (const Kind& k : m_kinds) m_reach = std::max(m_reach, k.reach);
    m_model = renderer.loadModelAsync("models/env/plant_growth.glb");
}

FlatsGrowth::~FlatsGrowth() {
    for (const Slot& s : m_slots) m_world.destroy(s.entity);
}

void FlatsGrowth::sort() {
    m_sorted = true;
    m_meshes.resize(m_kinds.size() * kVariants * kLevels);
    for (const ModelPart& p : m_model->parts) {
        const size_t cut = p.name.rfind('_');
        if (cut == std::string::npos || p.name.size() != cut + 3) continue;
        const auto kind = std::find_if(m_kinds.begin(), m_kinds.end(), [&](const Kind& k) { return k.name == p.name.substr(0, cut); });
        const int variant = p.name[cut + 1] - 'a', level = p.name[cut + 2] - '0';
        if (kind == m_kinds.end() || variant < 0 || variant >= kVariants || level < 0 || level >= kLevels) continue;
        m_meshes[static_cast<size_t>((kind - m_kinds.begin()) * kVariants * kLevels + variant * kLevels + level)] = p.mesh;
        m_material = p.material;
    }
    m_material.castShadows = false; // a soft day, and there are thousands; their feet are dark in the picture
}

u8 FlatsGrowth::Kind::level(float distance, u8 previous) const {
    const auto next = static_cast<u8>(std::count_if(std::begin(from), std::end(from), [&](float f) { return distance >= f; }));
    // A step can take the eye back and forth over the same boundary. Keep the current blades
    // within 20 cm of it, but pick the right mesh immediately after a jump or a change of sight.
    constexpr float margin = 0.20f;
    if (grass && previous < kLevels) {
        if (next == previous + 1 && distance < from[previous] + margin) return previous;
        if (previous == next + 1 && distance >= from[next] - margin) return previous;
    }
    return next;
}

void FlatsGrowth::Kind::fade(Transform& t, float scale, float remaining, float thin, float height) const {
    // Scaling a cluster moves each stone sideways. Lower it vertically, even on a slope.
    if (rigid) {
        t.scale = vec3(scale);
        if (remaining < 1.0f) t.position.y -= scale * (1.0f - remaining) * height / t.up().y;
    } else {
        t.scale = vec3(scale * remaining * (1.0f + 0.35f * thin));
    }
}

void FlatsGrowth::update(const vec3& eye, float fovY, float dt, bool still) {
    if (!m_model || m_model->loading || m_stands.empty()) return;
    SD_PROFILE_SCOPE("Growth");
    if (!m_sorted) sort();
    m_clock += static_cast<double>(dt);
    const float zoom = std::tan(0.5f * fovY) / std::tan(math::radians(30.0f));
    const float seconds = static_cast<float>(std::fmod(m_clock, 3600.0));

    // Where the camera looked in the last frame; none of it when it has gone elsewhere since.
    const Camera& last = m_renderer.camera();
    const bool same = glm::length(last.position - eye) < 3.0f;
    const vec3 ahead = same ? last.forward() : vec3(0.0f, 0.0f, -1.0f);
    const float turned = same ? std::acos(std::clamp(glm::dot(ahead, m_ahead), -1.0f, 1.0f)) : 0.0f;
    m_ahead = ahead;
    const ivec2 frame = m_renderer.frameSize();
    const float aspect = frame.y > 0 ? static_cast<float>(frame.x) / static_cast<float>(frame.y) : 2.4f;
    const float spare = kSpare + 2.0f * turned;
    const float halfWide = std::min(std::atan(std::tan(0.5f * fovY) * aspect) + spare, math::kPi), cosWide = std::cos(halfWide), sinWide = std::sin(halfWide);
    const vec3 aside = glm::normalize(glm::cross(ahead, math::kUp) + vec3(1.0e-6f, 0.0f, 0.0f));
    const float half = std::atan(std::tan(0.5f * fovY) * std::hypot(1.0f, aspect)) + spare; // to the corner of the screen
    const float cosHalf = std::cos(std::min(half, math::kPi)), sinHalf = std::sin(std::min(half, math::kPi));

    const bool cone = same && half < 0.5f * math::kPi;
    size_t used = 0;
    const auto show = [&](Stand& s) {
        const Kind& k = m_kinds[s.kind];
        const vec3 to = s.at + vec3(0.0f, 0.4f, 0.0f) - eye;
        if (cone) { // one by one: the renderer takes or leaves a whole patch of them
            const float along = glm::dot(to, ahead), off = std::abs(glm::dot(to, aside));
            if (off * cosWide - along * sinWide > kWide) return;
        }
        const float away = glm::length(s.at - eye) * zoom, reach = k.reach * (0.85f + 0.15f * s.tone);
        if (away > reach) return;
        const float lot = s.tone * 53.0f - std::floor(s.tone * 53.0f); // which of them go first
        // Thin out the stands with distance. Broaden the surviving plants.
        const float thin = std::clamp((away / k.reach - 0.25f) / 0.45f, 0.0f, 1.0f) * 0.5f;
        float shrink = std::min({1.0f, (reach - away) / (0.22f * reach), (lot - thin * 1.25f) * 8.0f + 1.0f});
        if (k.reach > 180.0f) shrink *= std::clamp((glm::length(vec2(to.x, to.z)) - 0.35f) / 0.8f, 0.0f, 1.0f); // reeds: who stands in them has pushed them aside
        if (shrink <= 0.0f) return;
        const float changes = away * (0.88f + 0.24f * s.tone); // not all of them at the same distance
        s.level = still ? k.level(changes) : k.level(changes, s.level);
        const MeshRef& mesh = m_meshes[(static_cast<size_t>(s.kind) * kVariants + s.variant) * kLevels + s.level];
        if (!mesh) return;
        Transform at{s.at, s.turn};
        k.fade(at, s.scale, shrink, thin, k.rigid ? mesh->bounds().max.y : 0.0f);
        if (at.scale.x < 0.05f) return;
        if (used == m_slots.size()) {
            Slot fresh{m_world.create(Transform{}, "Growth")};
            m_world.add<MeshRenderer>(fresh.entity, mesh, m_material);
            m_world.add<NoInterpolation>(fresh.entity);
            // The slot may stand for a different rock or plant next frame. Nothing travelled between them.
            m_world.add<WorldSurface>(fresh.entity);
            m_slots.push_back(fresh);
        }
        Slot& slot = m_slots[used++];
        MeshRenderer& r = m_world.get<MeshRenderer>(slot.entity);
        if (slot.mesh != mesh.get()) r.mesh = mesh, slot.mesh = mesh.get();
        if (slot.tone != s.tone) {
            const float light = 0.80f + 0.34f * s.tone, warm = 0.05f * std::sin(s.tone * 37.0f);
            r.material.color = vec4(light * (1.0f + warm), light, light * (1.0f - warm), 1.0f);
            slot.tone = s.tone;
        }
        if (!slot.shown) r.visible = slot.shown = true;
        Transform& t = m_world.get<Transform>(slot.entity);
        t = at;
        if (k.sway > 0.0f && away < kSwayed) {
            // A slow gust that travels over the field, and a quicker flutter of each.
            const float phase = glm::dot(vec2(s.at.x, s.at.z), kWind) * 0.35f - seconds * 1.6f;
            const float gust = 0.35f + 0.60f * std::sin(phase) + 0.25f * std::sin(phase * 2.7f + s.tone * 6.28f);
            const float lean = k.sway * gust * (1.0f - away / kSwayed);
            t.rotation = glm::angleAxis(lean, vec3(kWind.y, 0.0f, -kWind.x)) * s.turn;
        }
    };

    const auto of = [](float v) { return std::clamp(static_cast<int>((v + kHalf) / kCell), 0, kCells - 1); };
    const float far = m_reach / std::max(zoom, 0.05f);
    const float around = 0.5f * kCell * 1.4143f + 1.5f;
    for (int cz = of(eye.z - far); cz <= of(eye.z + far); ++cz)
        for (int cx = of(eye.x - far); cx <= of(eye.x + far); ++cx) {
            const size_t c = static_cast<size_t>(cz * kCells + cx);
            if (m_first[c] == m_first[c + 1]) continue;
            const vec3 middle((static_cast<float>(cx) + 0.5f) * kCell - kHalf, 0.5f * (m_lowest[c] + m_highest[c] + kTall), (static_cast<float>(cz) + 0.5f) * kCell - kHalf);
            const float r = around + 0.5f * (m_highest[c] - m_lowest[c] + kTall);
            const vec3 to = middle - eye;
            if (glm::length(to) - r > far) continue;
            if (cone) {
                const float along = glm::dot(to, ahead), off = std::sqrt(std::max(glm::dot(to, to) - along * along, 0.0f));
                if (off * cosHalf - along * sinHalf > r) continue; // beside the cone
            }
            for (u32 i = m_first[c]; i < m_first[c + 1]; ++i) show(m_stands[i]);
        }
    for (size_t i = used; i < m_slots.size(); ++i)
        if (m_slots[i].shown) m_world.get<MeshRenderer>(m_slots[i].entity).visible = m_slots[i].shown = false;
}

} // namespace wl

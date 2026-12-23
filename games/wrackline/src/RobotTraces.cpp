#include "RobotTraces.h"
#include <algorithm>

namespace wl {

namespace {
constexpr float kLift = 0.012f; // m over the ground
constexpr float kSeen = 70.0f;  // m; further off they are left out

// The bone of one row: the mesh's X runs from the left tyre to the right one.
mat4 rowOf(const Axle& a) {
    const vec3 across = (a.right - a.left) / a.gauge;
    const vec3 along = glm::cross(across, a.up);
    return {vec4(across, 0.0f), vec4(a.up, 0.0f), vec4(along, 0.0f), vec4(0.5f * (a.left + a.right) + a.up * kLift, 1.0f)};
}

SkinVertex on(int bone) {
    SkinVertex s;
    s.joints[0] = static_cast<u16>(bone);
    s.weights[0] = 1.0f;
    return s;
}

// Both ways round: which of them shows depends on whether it drives forwards.
void quad(MeshData& m, u32 a, u32 b, u32 c, u32 d) {
    for (const u32 i : {a, b, c, c, b, d, a, c, b, c, d, b}) m.indices.push_back(i);
}
} // namespace

MeshData RobotTraces::stripMesh(float gauge, float tyre) {
    MeshData m;
    for (const float side : {-0.5f, 0.5f})
        for (int row = 0; row < kRows; ++row)
            for (const float edge : {-0.5f, 0.5f}) {
                m.vertices.push_back({{side * gauge + edge * tyre, 0.0f, 0.0f}, math::kUp, {edge + 0.5f, 0.25f * static_cast<float>(row)}});
                m.skin.push_back(on(row));
            }
    for (u32 side = 0; side < 2; ++side)
        for (u32 row = 0; row + 1 < static_cast<u32>(kRows); ++row) {
            const u32 at = (side * static_cast<u32>(kRows) + row) * 2;
            quad(m, at, at + 1, at + 2, at + 3);
        }
    return m;
}

MeshData RobotTraces::scorchMesh() {
    MeshData m;
    for (int z = 0; z < kGrid; ++z)
        for (int x = 0; x < kGrid; ++x) {
            m.vertices.push_back({vec3(0.0f), math::kUp, vec2(static_cast<float>(x), static_cast<float>(z)) / static_cast<float>(kGrid - 1)});
            m.skin.push_back(on(z * kGrid + x));
        }
    for (u32 z = 0; z + 1 < static_cast<u32>(kGrid); ++z)
        for (u32 x = 0; x + 1 < static_cast<u32>(kGrid); ++x) quad(m, z * kGrid + x, z * kGrid + x + 1, (z + 1) * kGrid + x, (z + 1) * kGrid + x + 1);
    return m;
}

void RobotTraces::build(Renderer& r) {
    m_track.albedo = r.loadTexture("fx/fx_tyre_track.png");
    m_track.color = vec4(0.62f, 0.60f, 0.57f, 0.80f);
    m_track.roughness = 0.95f;
    m_track.castShadows = false;
    m_burn = m_track;
    m_burn.albedo = r.loadTexture("fx/fx_scorch.png");
    m_burn.color = vec4(0.80f, 0.76f, 0.72f, 0.90f);
    m_scorchMesh = r.createMesh(scorchMesh());
}

const MeshRef& RobotTraces::meshFor(Renderer& r, float gauge, float tyre) const {
    for (const Look& l : m_looks)
        if (std::abs(l.gauge - gauge) < 1.0e-3f && std::abs(l.tyre - tyre) < 1.0e-3f) return l.mesh;
    m_looks.push_back({gauge, tyre, r.createMesh(stripMesh(gauge, tyre))});
    return m_looks.back().mesh;
}

RobotTraces::Strip& RobotTraces::fresh(int robot, const Axle& axle) {
    if (m_strips.size() >= kMostStrips) m_strips.erase(m_strips.begin());
    Strip s;
    s.robot = robot;
    s.gauge = axle.gauge;
    s.tyre = axle.tyre;
    s.rows.fill(rowOf(axle));
    s.used = 1;
    s.middle = 0.5f * (axle.left + axle.right);
    m_strips.push_back(s);
    return m_strips.back();
}

void RobotTraces::rolls(int robot, const Axle& axle) {
    auto last = std::find_if(m_last.begin(), m_last.end(), [&](const Last& l) { return l.robot == robot; });
    if (last == m_last.end()) {
        m_last.push_back({robot, axle});
        return; // a track starts once it moves
    }
    const auto moved = [&] { return std::max(glm::length(axle.left - last->axle.left), glm::length(axle.right - last->axle.right)); };
    if (moved() > 3.0f) {
        lifts(robot);
        m_last.push_back({robot, axle});
        return;
    }
    for (float left = moved(); left >= axle.tyre; left = moved()) {
        auto strip = std::find_if(m_strips.begin(), m_strips.end(), [&](const Strip& s) { return s.robot == robot && s.open; });
        Strip& s = strip != m_strips.end() ? *strip : fresh(robot, last->axle);
        const float u = axle.tyre / left;
        Axle next = axle;
        next.left = math::lerp(last->axle.left, axle.left, u);
        next.right = math::lerp(last->axle.right, axle.right, u);
        const mat4 row = rowOf(next);
        for (int i = s.used; i < kRows; ++i) s.rows[static_cast<size_t>(i)] = row; // those to come wait there
        ++s.used;
        s.age = 0.0f;
        s.middle = vec3(s.rows[static_cast<size_t>(s.used / 2)][3]);
        if (s.used >= kRows) s.open = false;
        last->axle = next;
        if (!s.open) fresh(robot, next); // the next one goes on where this one ends
    }
}

void RobotTraces::lifts(int robot) {
    std::erase_if(m_last, [&](const Last& l) { return l.robot == robot; });
    for (Strip& s : m_strips)
        if (s.robot == robot) s.open = false;
}

void RobotTraces::scorch(int robot, const vec3& at, float radius, float turn, const std::function<float(const vec3&)>& height) {
    if (std::any_of(m_scorches.begin(), m_scorches.end(), [&](const Scorch& s) { return s.robot == robot; })) return;
    if (m_scorches.size() >= kMostScorches) m_scorches.erase(m_scorches.begin());
    Scorch s;
    s.robot = robot;
    s.middle = at;
    const float c = std::cos(turn), n = std::sin(turn);
    for (int z = 0; z < kGrid; ++z)
        for (int x = 0; x < kGrid; ++x) {
            const vec2 d = (2.0f * vec2(static_cast<float>(x), static_cast<float>(z)) / static_cast<float>(kGrid - 1) - 1.0f) * radius;
            vec3 p = at + vec3(c * d.x - n * d.y, 0.0f, n * d.x + c * d.y);
            if (height) p.y = height(p);
            p.y += 1.5f * kLift;
            s.bones[static_cast<size_t>(z * kGrid + x)] = glm::translate(mat4(1.0f), p);
        }
    m_scorches.push_back(s);
}

void RobotTraces::update(float dt) {
    for (size_t i = 0; i < m_strips.size(); ++i) {
        Strip& s = m_strips[i];
        s.age += dt;
        // Room for the ones to come: the oldest dozen thin out before they are taken away.
        const float crowd = math::saturate(static_cast<float>(i + kMostStrips - m_strips.size()) / 12.0f);
        s.shown = math::damp(s.shown, crowd, 2.0f, dt);
    }
    for (Scorch& s : m_scorches) s.age += dt;
    std::erase_if(m_strips, [](const Strip& s) { return s.age > kTrackStays + kTrackFades; });
    std::erase_if(m_scorches, [](const Scorch& s) { return s.age > kScorchStays + kScorchFades; });
}

void RobotTraces::draw(Renderer& r) const {
    if (!m_scorchMesh) return;
    const vec3 eye = r.camera().position;
    for (const Strip& s : m_strips) {
        if (s.used < 2) continue;
        const float away = glm::length(s.middle - eye);
        const float a = s.shown * math::saturate((kTrackStays + kTrackFades - s.age) / kTrackFades) * math::saturate((kSeen - away) / 15.0f);
        if (a < 0.01f || !r.inView(AABB::fromCenterHalf(s.middle, vec3(0.5f * s.tyre * static_cast<float>(kRows) + s.gauge)))) continue;
        Material m = m_track;
        m.color.a *= a;
        r.drawSkinnedMesh(*meshFor(r, s.gauge, s.tyre), mat4(1.0f), m, s.rows);
    }
    for (const Scorch& s : m_scorches) {
        const float a = glm::smoothstep(0.0f, 1.2f, s.age) * math::saturate((kScorchStays + kScorchFades - s.age) / kScorchFades) * math::saturate((1.4f * kSeen - glm::length(s.middle - eye)) / 15.0f);
        if (a < 0.01f) continue;
        Material m = m_burn;
        m.color.a *= a;
        r.drawSkinnedMesh(*m_scorchMesh, mat4(1.0f), m, s.bones);
    }
}

float RobotTraces::trackLength() const {
    float sum = 0.0f;
    for (const Strip& s : m_strips) sum += s.tyre * static_cast<float>(s.used - 1);
    return sum;
}

void RobotTraces::clear() {
    m_strips.clear();
    m_scorches.clear();
    m_last.clear();
}

} // namespace wl

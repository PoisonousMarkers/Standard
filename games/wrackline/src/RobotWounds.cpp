#include "RobotWounds.h"
#include <algorithm>

namespace wl {

namespace {
const vec3 kSoot = color::hex(0x332e2a);

struct Chance {
    u32 seed;
    float operator()(float lo, float hi) {
        seed = seed * 1664525u + 1013904223u;
        return lo + (hi - lo) * static_cast<float>(seed >> 8) / 16777216.0f;
    }
};

// The bone that moves most of a part, and its box in the pose of the file.
int boneOf(const ModelPart& p, AABB& box) {
    if (!p.mesh) return -1; // a test, with nothing on a GPU
    int bone = -1;
    float most = 0.0f;
    const auto& boxes = p.mesh->jointBounds();
    for (size_t j = 0; j < boxes.size(); ++j) {
        const vec3 size = boxes[j].max - boxes[j].min;
        if (size.x >= 0.0f && glm::length(size) > most) most = glm::length(size), bone = static_cast<int>(j);
    }
    box = p.mesh->bounds();
    return bone;
}

// A strip of sheet metal between two edges, seen from both sides.
void sheet(MeshData& m, const vec3& a, const vec3& b, const vec3& c, const vec3& d) {
    const vec3 n = glm::normalize(glm::cross(b - a, c - a) + vec3(1.0e-6f));
    for (const float side : {1.0f, -1.0f}) {
        const u32 at = static_cast<u32>(m.vertices.size());
        for (const vec3& p : {a, b, c, d}) m.vertices.push_back({p + n * (0.012f * side), n * side, vec2(0.0f)});
        if (side > 0.0f) for (const u32 i : {0u, 1u, 2u, 2u, 1u, 3u}) m.indices.push_back(at + i);
        else for (const u32 i : {0u, 2u, 1u, 1u, 2u, 3u}) m.indices.push_back(at + i);
    }
}
} // namespace

float burntBy(float since) { return glm::smoothstep(0.05f, 1.2f, since); }
float heatAt(float since) { return since < 0.0f ? 0.0f : math::saturate(since / 0.25f) * std::exp(-0.30f * since) * math::saturate((16.0f - since) / 4.0f); }

void scorched(Material& m, float scorch, float seed, float tone) {
    if (scorch <= 0.0f) return;
    m.color = vec4(vec3(m.color) * math::lerp(vec3(1.0f), vec3(1.0f, 0.95f, 0.89f) * tone, scorch), m.color.a);
    m.roughness = math::lerp(m.roughness, 0.96f, 0.85f * scorch);
    m.metallic *= 1.0f - 0.6f * scorch;
    m.macroVariation = std::max(m.macroVariation, scorch);
    // The fired skin has burst off in patches, with soot under it. No glow along their edges: outlines read as lava or rust.
    m.paintLoss = scorch * math::lerp(0.36f, 0.16f, math::saturate((tone - 0.38f) / 0.40f)); // the darker, the more of it
    m.flakeSize = 0.036f; // crumbs: large flakes with their hard edges read as camouflage
    m.paintSeed = seed;
    m.underColor = kSoot;
    m.underRoughness = 0.97f;
    m.underGrid = 0.0f;
    m.seamGlow = 0.0f;
}

mat4 Torn::on(const World& world, float alpha) const {
    const mat4 base = withoutScale(world.interpolatedWorldMatrix(node, alpha));
    const quat turn = out.y < -0.9999f ? glm::angleAxis(math::kPi, math::kRight) : glm::normalize(glm::rotation(math::kUp, out));
    return base * glm::translate(mat4(1.0f), at) * glm::mat4_cast(turn);
}

int hiddenParts(const RobotModel& robot) {
    return static_cast<int>(std::count_if(robot.looks.begin(), robot.looks.end(), [](const RobotModel::Look& l) { return l.hidden; }));
}

void findTorn(const World& world, const RobotModel& robot, std::vector<Torn>& found) {
    const std::vector<ModelPart>& parts = robot.model->parts;
    const std::vector<Joint>& bones = robot.model->skeleton.joints;
    if (robot.joints.size() != bones.size() || robot.looks.size() != parts.size()) return;
    // What still stands on each bone: a hole needs something round it.
    std::vector<int> body(bones.size(), -1);
    std::vector<AABB> bodyBox(bones.size());
    for (size_t i = 0; i < parts.size(); ++i) {
        if (!parts[i].name.starts_with("body_") || robot.looks[i].hidden) continue;
        AABB box;
        const int bone = boneOf(parts[i], box);
        if (bone >= 0 && body[static_cast<size_t>(bone)] < 0) body[static_cast<size_t>(bone)] = static_cast<int>(i), bodyBox[static_cast<size_t>(bone)] = box;
    }
    std::vector<Torn> now;
    for (size_t i = 0; i < parts.size() && now.size() < kMostTorn; ++i) {
        const std::string& name = parts[i].name;
        if (!robot.looks[i].hidden || (i > 0 && parts[i - 1].name == name)) continue;
        if (!name.starts_with("plate_") && !name.starts_with("part_") && !name.starts_with("weak_") && name != "body_turret") continue;
        if (name == "part_sight" || name == "weak_camera_ring") continue; // too small; goes with the camera
        AABB box;
        int bone = boneOf(parts[i], box);
        if (bone < 0) continue;
        for (size_t k = i + 1; k < parts.size() && parts[k].name == name; ++k)
            if (parts[k].mesh) box.min = glm::min(box.min, parts[k].mesh->bounds().min), box.max = glm::max(box.max, parts[k].mesh->bounds().max);
        const int own = bone;
        while (bone >= 0 && body[static_cast<size_t>(bone)] < 0) bone = bones[static_cast<size_t>(bone)].parent;
        // What stood on the turret went with it: only the turret's own ring is torn open then.
        const bool turretGone = robot.looks[i].hidden && [&] {
            const int turret = robot.model->skeleton.find("turret");
            for (int b = own; b >= 0; b = bones[static_cast<size_t>(b)].parent)
                if (b == turret) return body[static_cast<size_t>(b)] < 0;
            return false;
        }();
        if (bone < 0 || (turretGone && name != "body_turret")) continue;
        const auto b = static_cast<size_t>(bone);
        if (robot.joints[b] == kNullEntity || !world.valid(robot.joints[b])) continue;
        // Out is the way it came off: from the middle of what is left, along the axis it is thinnest in for that.
        const vec3 size = glm::max(box.max - box.min, vec3(0.02f)), middle = box.center(), d = (middle - bodyBox[b].center()) / size;
        int axis = std::abs(d.x) > std::abs(d.y) ? 0 : 1;
        if (std::abs(d.z) > std::abs(d[axis])) axis = 2;
        if (name.starts_with("part_wheel")) axis = 0;
        if (name == "body_turret") axis = 1;
        vec3 out(0.0f);
        out[axis] = d[axis] < 0.0f ? -1.0f : 1.0f;
        Torn t;
        t.part = static_cast<int>(i);
        t.node = robot.joints[b];
        // On the face of what is left, and no bigger than that.
        const AABB& stays = bodyBox[b];
        const vec3 half = stays.halfExtents();
        vec3 at = glm::clamp(middle, stays.center() - 0.6f * half, stays.center() + 0.6f * half);
        at[axis] = stays.center()[axis] + out[axis] * half[axis];
        vec3 across = glm::min(0.95f * size, 2.6f * half);
        if (name.starts_with("part_emitter")) { // the Picker's: its mount is narrower where they sit than anywhere else
            at = stays.center() + vec3(0, 0.1f * half.y, 0), at[axis] += out[axis] * 0.68f * half[axis];
            across = glm::min(across, 0.85f * half);
        }
        const mat4& back = bones[b].inverseBind;
        t.at = vec3(back * vec4(at, 1.0f));
        t.out = glm::normalize(mat3(back) * out);
        // The mesh's X and Z once it is turned to look along `out`.
        const quat turn = out.y < -0.5f ? glm::angleAxis(math::kPi, math::kRight) : glm::rotation(math::kUp, out);
        const vec3 x = glm::abs(turn * math::kRight), z = glm::abs(turn * vec3(0, 0, 1));
        t.size = {glm::dot(x, across), glm::dot(z, across)};
        if (name.starts_with("part_wheel")) t.size = vec2(0.42f * size.y);
        if (name == "body_turret") t.size = vec2(0.7f * std::min(size.x, size.z));
        now.push_back(t);
    }
    // In the order they came: what was there keeps its place.
    std::erase_if(found, [&](const Torn& t) { return std::none_of(now.begin(), now.end(), [&](const Torn& n) { return n.part == t.part; }); });
    for (const Torn& n : now)
        if (std::none_of(found.begin(), found.end(), [&](const Torn& t) { return t.part == n.part; })) found.push_back(n);
}

MeshData tornMesh(u32 seed) {
    MeshData m;
    Chance some{seed * 7919u + 13u};
    // Teeth of plate round the hole, bent outwards, no two alike.
    constexpr int kTeeth = 11;
    for (int i = 0; i < kTeeth; ++i) {
        if (some(0, 1) < 0.18f) continue;
        const float a = math::kTau * (static_cast<float>(i) + some(-0.2f, 0.2f)) / static_cast<float>(kTeeth), wide = some(0.07f, 0.16f);
        const vec3 way(std::cos(a), 0.0f, std::sin(a)), side(-way.z, 0.0f, way.x);
        const vec3 foot = way * some(0.36f, 0.46f), tip = foot + way * some(-0.03f, 0.10f) + vec3(0, some(0.06f, 0.24f), 0) + side * some(-0.08f, 0.08f);
        sheet(m, foot - side * wide - vec3(0, 0.03f, 0), foot + side * wide - vec3(0, 0.03f, 0), tip - side * wide * some(0.15f, 0.8f), tip + side * wide * some(0.05f, 0.6f));
    }
    // Broken stays and cable ends out of the middle.
    for (int i = 0; i < 5; ++i) {
        vec3 at(some(-0.25f, 0.25f), -0.02f, some(-0.25f, 0.25f)), way = glm::normalize(vec3(some(-0.7f, 0.7f), 1.0f, some(-0.7f, 0.7f)));
        const float thick = i < 2 ? 0.045f : 0.022f, length = i < 2 ? 0.10f : 0.09f;
        const vec3 bend(some(-0.8f, 0.8f), some(-0.7f, 0.1f), some(-0.8f, 0.8f));
        for (int k = 0; k < (i < 2 ? 2 : 4); ++k) {
            const vec3 next = at + way * length, u = glm::normalize(glm::cross(way, vec3(0.31f, 0.2f, 0.93f))) * thick, v = glm::normalize(glm::cross(way, u)) * thick;
            sheet(m, at - u, at + u, next - u, next + u);
            sheet(m, at - v, at + v, next - v, next + v);
            at = next;
            if (i >= 2) way = glm::normalize(way + bend * 0.45f);
        }
    }
    return m;
}

MeshData sootMesh() {
    MeshData m;
    for (const vec2 c : {vec2(-0.5f, -0.5f), vec2(0.5f, -0.5f), vec2(-0.5f, 0.5f), vec2(0.5f, 0.5f)}) m.vertices.push_back({{c.x, 0.0f, c.y}, math::kUp, c + 0.5f});
    m.indices = {0, 2, 1, 1, 2, 3};
    return m;
}

} // namespace wl

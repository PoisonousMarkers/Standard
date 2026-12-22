#include "render/Mesh.h"
#include "rhi/GpuDevice.h"
#include <SDL3/SDL_gpu.h>
#include <algorithm>
#include <atomic>
#include <cmath>
#include <limits>

namespace sd {

AABB MeshData::bounds() const {
    if (vertices.empty()) return {};
    AABB b{vec3(std::numeric_limits<float>::max()), vec3(std::numeric_limits<float>::lowest())};
    for (const auto& v : vertices) {
        b.min = glm::min(b.min, v.position);
        b.max = glm::max(b.max, v.position);
    }
    return b;
}

void MeshData::append(const MeshData& other, const mat4& transform) {
    const u32 base = static_cast<u32>(vertices.size());
    const mat3 normalMat = glm::transpose(glm::inverse(mat3(transform)));
    for (const auto& v : other.vertices) {
        Vertex out = v;
        out.position = vec3(transform * vec4(v.position, 1.0f));
        out.normal = glm::normalize(normalMat * v.normal);
        vertices.push_back(out);
    }
    const size_t first = indices.size();
    for (u32 i : other.indices) indices.push_back(base + i);
    if (glm::determinant(mat3(transform)) < 0.0f) // mirrored: keep the front in front
        for (size_t i = first; i + 2 < indices.size(); i += 3) std::swap(indices[i + 1], indices[i + 2]);
}

namespace primitives {

namespace {
// Adds a quad of (seg x seg) cells spanning u in [-1,1] and v in [-1,1] scaled by halfU/halfV,
// centered at `center`, with tangent axes u x v = normal (so winding is CCW from the front).
void addFace(MeshData& m, vec3 center, vec3 normal, vec3 u, vec3 v, float halfU, float halfV, int seg) {
    const u32 base = static_cast<u32>(m.vertices.size());
    for (int j = 0; j <= seg; ++j) {
        for (int i = 0; i <= seg; ++i) {
            float s = static_cast<float>(i) / seg;
            float t = static_cast<float>(j) / seg;
            vec3 p = center + u * ((s * 2.0f - 1.0f) * halfU) + v * ((t * 2.0f - 1.0f) * halfV);
            m.vertices.push_back({p, normal, {s, 1.0f - t}});
        }
    }
    const u32 row = static_cast<u32>(seg + 1);
    for (int j = 0; j < seg; ++j) {
        for (int i = 0; i < seg; ++i) {
            u32 a = base + j * row + i;
            u32 b = a + 1;
            u32 c = a + row + 1;
            u32 d = a + row;
            m.indices.insert(m.indices.end(), {a, b, c, a, c, d});
        }
    }
}
} // namespace

MeshData box(const vec3& h) {
    MeshData m;
    addFace(m, {h.x, 0, 0}, {1, 0, 0}, {0, 0, -1}, {0, 1, 0}, h.z, h.y, 1);
    addFace(m, {-h.x, 0, 0}, {-1, 0, 0}, {0, 0, 1}, {0, 1, 0}, h.z, h.y, 1);
    addFace(m, {0, h.y, 0}, {0, 1, 0}, {1, 0, 0}, {0, 0, -1}, h.x, h.z, 1);
    addFace(m, {0, -h.y, 0}, {0, -1, 0}, {1, 0, 0}, {0, 0, 1}, h.x, h.z, 1);
    addFace(m, {0, 0, h.z}, {0, 0, 1}, {1, 0, 0}, {0, 1, 0}, h.x, h.y, 1);
    addFace(m, {0, 0, -h.z}, {0, 0, -1}, {-1, 0, 0}, {0, 1, 0}, h.x, h.y, 1);
    return m;
}

MeshData cube(float size) { return box(vec3(size * 0.5f)); }

MeshData plane(float width, float depth, int subdivisions) {
    MeshData m;
    addFace(m, {0, 0, 0}, {0, 1, 0}, {1, 0, 0}, {0, 0, -1}, width * 0.5f, depth * 0.5f,
            subdivisions < 1 ? 1 : subdivisions);
    return m;
}

MeshData sphere(float radius, int segments, int rings) {
    MeshData m;
    if (segments < 3) segments = 3;
    if (rings < 2) rings = 2;
    for (int r = 0; r <= rings; ++r) {
        float v = static_cast<float>(r) / rings;
        float theta = v * math::kPi; // 0 at top
        for (int s = 0; s <= segments; ++s) {
            float u = static_cast<float>(s) / segments;
            float phi = u * math::kTau;
            vec3 n{std::sin(theta) * std::cos(phi), std::cos(theta), -std::sin(theta) * std::sin(phi)};
            m.vertices.push_back({n * radius, n, {u, v}});
        }
    }
    const u32 row = static_cast<u32>(segments + 1);
    for (int r = 0; r < rings; ++r) {
        for (int s = 0; s < segments; ++s) {
            u32 a = r * row + s;     // top-left
            u32 b = a + row;         // bottom-left
            u32 c = b + 1;           // bottom-right
            u32 d = a + 1;           // top-right
            if (r != 0) m.indices.insert(m.indices.end(), {a, b, d});
            if (r != rings - 1) m.indices.insert(m.indices.end(), {d, b, c});
        }
    }
    return m;
}

} // namespace primitives

std::vector<AABB> computeJointBounds(const MeshData& data) {
    std::vector<AABB> bounds;
    if (!data.skinned()) return bounds;
    const AABB none{vec3(std::numeric_limits<float>::max()), vec3(std::numeric_limits<float>::lowest())};
    for (size_t i = 0; i < data.vertices.size(); ++i) {
        const SkinVertex& sv = data.skin[i];
        for (int k = 0; k < 4; ++k) {
            if (sv.weights[k] <= 0.0f) continue;
            if (sv.joints[k] >= bounds.size()) bounds.resize(static_cast<size_t>(sv.joints[k]) + 1, none);
            AABB& b = bounds[sv.joints[k]];
            b.min = glm::min(b.min, data.vertices[i].position);
            b.max = glm::max(b.max, data.vertices[i].position);
        }
    }
    return bounds;
}

AABB skinnedBounds(const std::vector<AABB>& jointBounds, std::span<const mat4> skinMatrices, const mat4& model,
                   const AABB& fallback) {
    AABB out{vec3(std::numeric_limits<float>::max()), vec3(std::numeric_limits<float>::lowest())};
    bool any = false;
    const size_t count = std::min(jointBounds.size(), skinMatrices.size());
    for (size_t j = 0; j < count; ++j) {
        const AABB& b = jointBounds[j];
        if (b.min.x > b.max.x) continue;
        // A skinned vertex is a weighted average of where each of its joints would put it,
        // so it stays inside the union of the joints' transformed boxes.
        const mat4 m = model * skinMatrices[j];
        const vec3 c = vec3(m * vec4((b.min + b.max) * 0.5f, 1.0f));
        const vec3 e = (b.max - b.min) * 0.5f;
        vec3 r(0.0f);
        for (int i = 0; i < 3; ++i)
            for (int a = 0; a < 3; ++a) r[i] += std::abs(m[a][i]) * e[a];
        out.min = glm::min(out.min, c - r);
        out.max = glm::max(out.max, c + r);
        any = true;
    }
    return any ? out : fallback;
}

Mesh::Mesh(GpuDevice& device, const MeshData& data) : m_device(device.handle()) {
    static std::atomic<u64> nextId{1};
    m_id = nextId++;
    m_indexCount = static_cast<u32>(data.indices.size());
    m_vertexCount = static_cast<u32>(data.vertices.size());
    m_bounds = data.bounds();
    const u32 vbytes = static_cast<u32>(data.vertices.size() * sizeof(Vertex));
    const u32 ibytes = static_cast<u32>(data.indices.size() * sizeof(u32));
    m_vertexBuffer = device.createBuffer(SDL_GPU_BUFFERUSAGE_VERTEX, vbytes);
    m_indexBuffer = device.createBuffer(SDL_GPU_BUFFERUSAGE_INDEX, ibytes);
    device.uploadBuffer(m_vertexBuffer, data.vertices.data(), vbytes);
    device.uploadBuffer(m_indexBuffer, data.indices.data(), ibytes);
    if (data.skinned()) {
        const u32 sbytes = static_cast<u32>(data.skin.size() * sizeof(SkinVertex));
        m_skinBuffer = device.createBuffer(SDL_GPU_BUFFERUSAGE_VERTEX, sbytes);
        device.uploadBuffer(m_skinBuffer, data.skin.data(), sbytes);
        m_jointBounds = computeJointBounds(data);
    }
}

Mesh::~Mesh() {
    if (m_vertexBuffer) SDL_ReleaseGPUBuffer(m_device, m_vertexBuffer);
    if (m_indexBuffer) SDL_ReleaseGPUBuffer(m_device, m_indexBuffer);
    if (m_skinBuffer) SDL_ReleaseGPUBuffer(m_device, m_skinBuffer);
}

} // namespace sd

#include "render/Mesh.h"
#include "rhi/GpuDevice.h"
#include <SDL3/SDL_gpu.h>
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
    for (u32 i : other.indices) indices.push_back(base + i);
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

Mesh::Mesh(GpuDevice& device, const MeshData& data) : m_device(device.handle()) {
    m_indexCount = static_cast<u32>(data.indices.size());
    m_bounds = data.bounds();
    const u32 vbytes = static_cast<u32>(data.vertices.size() * sizeof(Vertex));
    const u32 ibytes = static_cast<u32>(data.indices.size() * sizeof(u32));
    m_vertexBuffer = device.createBuffer(SDL_GPU_BUFFERUSAGE_VERTEX, vbytes);
    m_indexBuffer = device.createBuffer(SDL_GPU_BUFFERUSAGE_INDEX, ibytes);
    device.uploadBuffer(m_vertexBuffer, data.vertices.data(), vbytes);
    device.uploadBuffer(m_indexBuffer, data.indices.data(), ibytes);
}

Mesh::~Mesh() {
    if (m_vertexBuffer) SDL_ReleaseGPUBuffer(m_device, m_vertexBuffer);
    if (m_indexBuffer) SDL_ReleaseGPUBuffer(m_device, m_indexBuffer);
}

} // namespace sd

#pragma once
#include "core/Types.h"
#include "math/Geometry.h"
#include "math/Math.h"
#include <span>
#include <vector>

struct SDL_GPUBuffer;
struct SDL_GPUDevice;

namespace sd {

class GpuDevice;

struct Vertex {
    vec3 position;
    vec3 normal;
    vec2 uv;
};
static_assert(sizeof(Vertex) == 32);

// Skinning data of one vertex: up to four joints (indices into the model's Skeleton)
// and how much each moves the vertex. Weights sum to 1; unused slots have weight 0.
struct SkinVertex {
    u16 joints[4] = {0, 0, 0, 0};
    float weights[4] = {0.0f, 0.0f, 0.0f, 0.0f};
};
static_assert(sizeof(SkinVertex) == 24);

// CPU-side mesh data. Triangles are counter-clockwise when seen from the front.
struct MeshData {
    std::vector<Vertex> vertices;
    std::vector<u32> indices;
    std::vector<SkinVertex> skin; // empty, or one per vertex for a skinned mesh

    bool skinned() const { return !skin.empty() && skin.size() == vertices.size(); }
    AABB bounds() const;
    // Appends vertices and indices. Skin data is not carried over.
    void append(const MeshData& other, const mat4& transform = mat4(1.0f));
};

namespace primitives {
MeshData cube(float size = 1.0f);                                  // centered unit cube
MeshData box(const vec3& halfExtents);
MeshData sphere(float radius = 0.5f, int segments = 32, int rings = 16);
MeshData plane(float width = 1.0f, float depth = 1.0f, int subdivisions = 1); // XZ plane facing +Y
} // namespace primitives

// GPU mesh. Create through Renderer::createMesh.
class Mesh {
public:
    Mesh(GpuDevice& device, const MeshData& data);
    ~Mesh();
    Mesh(const Mesh&) = delete;
    Mesh& operator=(const Mesh&) = delete;

    SDL_GPUBuffer* vertexBuffer() const { return m_vertexBuffer; }
    SDL_GPUBuffer* indexBuffer() const { return m_indexBuffer; }
    u32 indexCount() const { return m_indexCount; }
    u32 vertexCount() const { return m_vertexCount; }
    u64 id() const { return m_id; } // never reused, unlike the address
    const AABB& bounds() const { return m_bounds; }

    // Skinned meshes carry a second vertex buffer (SkinVertex) and are drawn with
    // Renderer::drawSkinnedMesh.
    bool skinned() const { return m_skinBuffer != nullptr; }
    SDL_GPUBuffer* skinBuffer() const { return m_skinBuffer; }
    // Bounds of the vertices each joint moves, in bind-pose mesh space (min > max for a
    // joint that moves none). Used to bound the animated mesh for culling.
    const std::vector<AABB>& jointBounds() const { return m_jointBounds; }

private:
    SDL_GPUDevice* m_device = nullptr;
    SDL_GPUBuffer* m_vertexBuffer = nullptr;
    SDL_GPUBuffer* m_indexBuffer = nullptr;
    SDL_GPUBuffer* m_skinBuffer = nullptr;
    u32 m_indexCount = 0;
    u32 m_vertexCount = 0;
    u64 m_id = 0;
    AABB m_bounds;
    std::vector<AABB> m_jointBounds;
};

// Per-joint bounds of a skinned mesh (see Mesh::jointBounds). Empty for unskinned data.
std::vector<AABB> computeJointBounds(const MeshData& data);
// World-space box around a skinned mesh in its current pose: the union of every joint's
// box moved by model * skinMatrices[joint]. Falls back to `fallback` if no joint has vertices.
AABB skinnedBounds(const std::vector<AABB>& jointBounds, std::span<const mat4> skinMatrices, const mat4& model,
                   const AABB& fallback);

using MeshRef = Ref<Mesh>;

} // namespace sd

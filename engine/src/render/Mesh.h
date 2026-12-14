#pragma once
#include "core/Types.h"
#include "math/Geometry.h"
#include "math/Math.h"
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

// CPU-side mesh data. Triangles are counter-clockwise when seen from the front.
struct MeshData {
    std::vector<Vertex> vertices;
    std::vector<u32> indices;

    AABB bounds() const;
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
    const AABB& bounds() const { return m_bounds; }

private:
    SDL_GPUDevice* m_device = nullptr;
    SDL_GPUBuffer* m_vertexBuffer = nullptr;
    SDL_GPUBuffer* m_indexBuffer = nullptr;
    u32 m_indexCount = 0;
    AABB m_bounds;
};

using MeshRef = Ref<Mesh>;

} // namespace sd

// Shared shader declarations.
//
// SDL GPU resource binding rules (both DXIL and SPIR-V):
//   vertex   stage: textures/storage buffers in space0 (t), uniform buffers in space1 (b)
//   fragment stage: textures/storage buffers in space2 (t), uniform buffers in space3 (b)
// Vertex inputs use TEXCOORD<n>, where n is the vertex attribute location.
// Matrices are column-major (matching GLM); transform with mul(M, v).

#define MAX_POINT_LIGHTS 16

float3 linearToSrgb(float3 c) {
    return pow(max(c, 0.0), 1.0 / 2.2);
}

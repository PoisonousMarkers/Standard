// Paint mask: where meshes have lost their paint (Material::paintLoss), for the painterly
// post-process (painterly.frag.hlsl), which leaves those pixels crisp; and, on meshes that move,
// the place on the mesh, so that the brush strokes ride along.
#define PREPASS 1
#define PAINTMASK 1
#include "mesh.frag.hlsl"

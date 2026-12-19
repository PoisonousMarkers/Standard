// Paint mask: where meshes have lost their paint (Material::paintLoss), for the painterly
// post-process (painterly.frag.hlsl), which leaves those pixels crisp.
#define PREPASS 1
#define PAINTMASK 1
#include "mesh.frag.hlsl"

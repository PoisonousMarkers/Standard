// How far what moves by itself has moved on the screen since last frame. The rest of the picture moves
// only with the camera, which the depth tells.
#define PREPASS 1
#define MOVERS 1
#define SD_MOTION 1
#include "mesh.frag.hlsl"

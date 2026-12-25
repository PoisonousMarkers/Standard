# Graphics, paused again on 23 December, 21:25 UTC

Read this, then PAUSED-2.md (state, faults and what is not done, still valid), then NOTE.md.

Bundle: `wrackline-graphics-3-paused.bundle` (needs base 12, `cc55ed55`), branch `wrackline-water`, commit `491c8c8b`. It replaces the three branches of `wrackline-graphics-2-paused.bundle`.

## New since PAUSED-2
- Light and effects are joined on one branch, with the demo's fix 4b (the Direct3D 12 crash of the graphics driver).
- Smoke and spray now use the new haze, the live sky's light and the daylight in rooms, instead of the old fog formula. Changed: `particle.vert.hlsl`, `particle.frag.hlsl`, two more textures in the particle pipeline.
- **This join was never built.** The build was stopped early on; no picture and no test exists of it.

## Next
1. Build `wrackline-water`, fix what the compiler says, take the fixed views.
2. Find the "Segmentation fault" after a run of all effect pictures.
3. The almost white dry floors indoors, the jagged roof openings.
4. The water.

## Water: the design in more detail
- A sea mode for large water in `water.frag.hlsl` and `water.vert.hlsl`. The small tank keeps `liquid.hlsli`.
- Short waves: two tiles of 128 x 128 (about 24 m and 5 m wide), a wind-directional spectrum worked out on the processor each frame. Each pixel holds slope x, slope z, slope squared and height. The smaller mips then give the lost roughness (mean of the squares minus square of the mean), so distance makes water dull instead of flickering.
- Patches of 60 m where the wind ruffles the water, and slicks between them.
- Reflection: the normal is tilted towards the viewer by the mean slope of the facets that can be seen, s*s*P / (t*P + s*p), with t the tangent of the viewing angle, s the spread of slopes, P and p the normal distribution's integral and density at t/s. Then the sky map, and the walking reflections that `mesh.frag.hlsl` has now, moved to a shared file.
- Shoreline: a height map of the ground under the sea for the water's true depth. Waves die in the shallows, a thin lapping sheet, foam along lines of equal depth, drifting strips of foam on open water.
- Rings and wakes: `ripples` is off for the sea in RaidProps.cpp; the engine's ripple window follows the camera already.
- Under water: murky daylight from above, a bright window straight up, no black.

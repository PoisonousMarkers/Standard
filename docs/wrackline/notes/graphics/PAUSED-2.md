> Newer: read PAUSED-3.md first. The three branches below are joined there.

# Graphics, second round: paused on 23 December, 15:21 UTC

Read this first, then NOTE.md. The part is about a third done. **None of it is ready to be joined into the game.**

Bundle: `wrackline-graphics-2-paused.bundle` (needs base 12, `cc55ed55`). Three branches, each on `wrackline-water`:

| Branch | Commit | What is in it |
|---|---|---|
| `wrackline-water` | `1d2ea216` | `--view` and `--drawn` for pictures from anywhere, and a live picture of the sky for water and pools to mirror |
| `wl2-light` | `7d816e13` | New clouds, haze in the sky's colour, longer reflections, daylight through holes into halls |
| `wl2-fx` | `d2eab27d` | Simulated and lit smoke, blasts and spray, low mist, fog under the particles |

## State
- **Water: not rebuilt.** Only studied. The water shader does not use the sky picture yet. What players see is the old water. The design is below.
- **Light:** first look usable, pictures `pictures/2-light-now.jpg` and `pictures/2-halls.jpg`. The program was built at 15:14. Seen and still weak: some clouds look like separate cotton balls, the overview is still pale, the cable hall and the Outfall tunnel are very dark, floors in halls still have pale dry parts.
- **Effects:** built at 15:18, the last changes hardly looked at. Pictures of the state before those: `pictures/2-effects-now.jpg`, on the grey yard. **One run of all the effect pictures ended with a "Segmentation fault"** after its last picture (15:14, moment "shots"). The cause is unknown, look at it first.

## Not done
- No tests on any of the three branches: no engine tests, game tests, self-tests or comparison pictures.
- The three branches were never joined. `wl2-light` and `wl2-fx` both change Renderer.cpp/.h, RendererPasses.cpp, frame.hlsli and engine/CMakeLists.txt, so expect conflicts there.
- `shaders/prebuilt` is not refreshed. Nothing was tried on Windows or a real graphics card. The cost of a frame was not measured.
- No flicker films, no critic, no second pass, no final pictures.

## Reported from demo version 4 on a real graphics card (RTX 4060, Vulkan)
- The dry part of floors indoors turns almost white, like snow, round the dark wet patches. Clearest in causeway_toll, also causeway_wall, causeway_gate and cable-halls_switch-room. Suspected: sky reflection or probe light in roofed rooms.
- The roof openings in cable-halls_hall-b have jagged bright edges.
- The overview pictures are mostly washed out by fog.
- Outdoors the wet ground looks right.

## Water, as designed
1. Keep the 6 long waves for shape and floating. Add short waves with a wind direction, as tiles with their own mips and with roughness from their spread, so nothing flickers.
2. Grey-olive silt water, the bed visible in the first decimetres and gone by about 0.8 m.
3. Mirror the live sky (`SkyMap`, sampler slot 8, helpers in `shaders/skymap.hlsli`), with longer screen-space reflections. Dark rooms respected.
4. A shoreline: waves die in the shallows, soft edge, lapping, foam lines, a dark wet band.
5. Ripples and foam round legs and objects.
6. Under water: murky light, the surface from below, no black.
7. The black oval in Marigold's pool and the blue tank in the yard.

## Owed to other threads
- Places: the commit with the first overcast look (`ba94e0ee`, use `--weather 0`, see `tools-2/FIRST_LOOK.txt`). The far plane is 1,800 m in it.
- Frame rate: we change `passSkyMap`, the sky map and its pipelines in Renderer.cpp and RendererPasses.cpp, the fog passes, and fields at the end of FrameConstants.

## To go on
`tools-2/` has the brief for helpers, the scripts for the fixed views and the wrapper for working copies. Join light and effects first, find the crash, run the tests, then rebuild the water.

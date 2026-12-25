# Graphics, handed over on 24 December

Bundle: `wrackline-graphics-5.bundle` (needs base 12, `cc55ed55`), branch `wrackline-water`. It replaces every earlier graphics bundle. The commit is named at the end of this file.

## What it brings
- The sea: waves worked out from the wind, true depth over the flats, foam at edges, on breaking waves and where something burst, rings and wakes, murky water from below.
- Light: haze that the sun and lamps shine through, daylight in rooms, a colour for the lamps of each place, tubes that are weak, dead or stutter.
- Weather: five kinds, sky and light turn with the raid, sheets of rain in the squall, puddles and a wet line that follows the tide.
- Effects: simulated smoke, fire, mud and splashes, hits by material, scorch marks, a flash and a fire light.
- Picture: walking reflections with four shared rays, steady edges, a sharpening without dark outlines.

## Things to know when merging
- `FluidSystem::froth(point, radius, seconds)` and `WaterDraw::froth`: foam that stays. The water constants grew by eight float4.
- `Temporal.x` now holds the number of frames since a cut, not 0 or 1.
- `Effects::seenFrom(eye)` before `play()`.
- `Field::steel` says which things ring when hit.
- `shaders/prebuilt` is renewed. No file under `assets/textures/env` and no site file was changed.
- Two views of the same moment: `--fx-at "shell, rocket, shots, splash" --view "..."`.

## Checked
- 22 of 22 parts of the unit tests, six of six game self-tests, nine of nine reference pictures of the engine (six of them renewed after looking at each).
- Four films of 20 frames for flicker.

## Weak, or not checked
- No real graphics card here: the frame rate is not measured (`--bench-graphics` needs a visible window). Windows with Direct3D 12 was not run.
- A faint grain in the soft borders of floor reflections, and the far end of the drain grating in the dry dock sparkles a little.
- Puddle edges at the Marigold's pool and dark patches on the outfall's floors are straight: these are borders of mesh pieces, a matter for the places.
- Some lone clouds in clear weather look like cotton balls.
- The strips of foam on open water are a little too even and too white close up.
- Judged from stills and short films only. Nobody has played a whole raid with it by hand.

Commit: `04dd7cea`

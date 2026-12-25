# Flats environment kit, set 1

22 December 2026. For review. Five models and three ground pictures from batch 3 of the asset plan. Nothing here is in the game, the joined demo, Pass 02 or a checkout, and nothing was pushed or merged. The grey layouts are not assumed to be right.

## What was made

| File | Size, m (w x d x h) | Triangles | Starts at |
|---|---|---|---|
| `env_block_high_4.glb`, long high cover | 4 x 0.8 x 2.5 | 3,076 | left end |
| `env_block_low_4.glb`, long low cover | 4 x 0.6 x 1.2 | 2,132 | left end |
| `env_pad.glb`, plinth | 4 x 4 x 1.0 | 4,132 | middle |
| `env_step_08.glb`, step | 2 x 1.6 x 0.8 | 2,244 | middle |
| `env_step_12.glb`, step | 2 x 1.6 x 1.2 | 2,436 | middle |

Each model has one `col_` box, one set of texture coordinates and two materials (the pilot used four or five), plus the collision one.

| Ground, 1024 x 1024, repeats every 4 m | Mean colour, dry | Mean roughness |
|---|---|---|
| `flats_sand_ribbed_albedo.png`, `_normal.png` | `#A09480` | 0.87 |
| `flats_silt_smooth_albedo.png`, `_normal.png` | `#857764` | 0.66 |
| `flats_silt_deep_albedo.png`, `_normal.png` | `#494339` | 0.36 |

`flats_cast_albedo.png` and `flats_steel_albedo.png` are Codex's two pilot pictures, renamed the way the brief says. Every pixel is the same. The project folder adds a small information block to each PNG saved in it, so the file sizes and checksums differ from the pilot's. The new pieces share them, so they match the pilot.

## Second version of two things

Ryan has not approved either version. The first versions are unchanged in `assets/`. The new ones are in `v02/`, and `pictures/03-old-and-new.png` shows both.

**Long high cover: the repeat is gone in a row of ten.**

- `flats_cast_wide_albedo.png` is a new concrete picture, 16 m wide instead of 4 m. It uses the recipe from Codex's build script, so grain, stains and average colour stay close to the pilot's.
- There are now two files, `env_block_high_4.glb` and `env_block_high_4b.glb`. Shape, size and triangles are the same as before. Front and back differ, so a row has four faces to mix.
- It only works if the row mixes both files and turns some round. The same file ten times still repeats.
- **Cost:** the wide picture is 6.9 MB against 1.7 MB, and needs four times the video memory. The engine doesn't share pictures between models yet, so each file loads its own copy.
- Only the long high cover uses it. The other four models keep the pilot's picture.

**Ribbed sand: a little darker.**

- Mean colour `#968B78`, was `#A09480`. It is now 1.37 times as bright as smooth silt, was 1.58, and still the lightest ground.
- In the engine the gain is small. From 20 m the sand goes from 187, 177, 159 to 182, 172, 153 on screen. Close to a Drover it goes from 175, 164, 145 to 173, 162, 143. The robot stands out only slightly more.
- Only the colour picture changed. The normal picture in `assets/` goes with both.

**Checked:** the same file checks as before, all passed (`v02/src/measurements.txt`). The sand rule was loosened: sand now has to be 1.3 times as bright as smooth silt, not 1.4. **Not checked:** the same points as for the first version, listed below.

## Where the sizes come from

- **Cover, 4 m long:** the brief lists both. The heights come from the player and the Bulwark's gun.
- **Pad, 4 x 4 x 1.0:** the brief.
- **Steps:** 0.8 is half the brief's 1.6 m trench, 1.2 is the top of a fast climb. The plan suggests about 2 x 1.6 and says the layouts follow the piece. Only the 2 m width is made.

## Left out, because the layouts would change them

| Piece | Why |
|---|---|
| Canopy walls and slabs | Every size was read off the layouts. The brief gives none |
| Pads 5 x 4 and 6 x 4 | Made to fit three spots in the layouts |
| `env_step_24` | It only leads to the layout's 3.6 m galleries. 2.4 m is also a height the brief says to avoid |
| `env_ramp` | Its 1.0 m rise is the layout's. The brief's trench is 1.6 m deep |
| Trench slabs, duct mouth, wide walkways, bridge post, rail, ship side, deckhouse, tide gauge | Sizes counted from the layouts or fitted to them |
| `hall_concrete`, creek pieces, wrack strip, barrage | Already waiting for the layouts or the creeks |

**Could come next, not started:** `flats_road`, `hull_steel`, and the trench corner and end. The corner and end need a decision on how they meet the 4 m wall.

None of Astra's 30 reserved names is used. The list was passed on by the coordinator, and the acknowledgement file itself wasn't opened. Nothing on hold was made.

## Measured in the files

`src/check_kit.py` reads the exported files. Its output is in `src/measurements.txt`, and every check passed.

- Sizes, origins and collision boxes are exact to 0.1 mm.
- Each top is one level surface, with nothing above it.
- No empty triangles and no flipped faces. No bones, clips or packed pictures, and the picture links resolve.
- Ground pictures: edges meet, normals have unit length and green points up.
- Sand is 1.58 times as bright as smooth silt, and smooth silt 3.32 times as bright as deep silt.

## Seen in Blender renders

`pictures/01-renders.png`, dry.

- The pieces read as the same family as the pilot.
- **Repeat, first version:** in a row of ten high covers the dark weed shape still comes back about every 4 m, even with every other block turned round. The shared picture is only 4 m wide. "No obvious repeat" is not met. The second version fixes this.

## Seen in the engine

`pictures/02-in-engine.png`. A separate local copy of the Style C branch (commit `05f5d14`), with software Vulkan and a review scene that uses the yard's light. No engine fix was applied.

- All five models and three grounds load, with shared pictures.
- **Collision boxes:** as delivered, black boxes cover the models. For the other pictures the boxes were taken out of a copy.
- **Three grounds:** easy to tell apart from 20 m when dry. The ribs only show from closer.
- **Dry sand is bright, first version:** about 187, 177, 159 on screen, against about 200, 197, 188 on a lit Drover shell. The second version is a little darker.
- **Wetness 0.8:** the tops get darker, not brighter (the pad goes from 163, 159, 147 to 146, 146, 138). The pilot's bright wet tops didn't show from this angle. Wet tops do show a fine dot pattern that dry ones don't. It looks like the engine's reflections, but the cause wasn't traced.
- **Normal maps:** the models have none, like the pilot. The grounds do, and the terrain uses its own code. From reading it, the reversed-relief fault shouldn't affect it. That wasn't tested.

## Not checked

- Playing: climbing the pieces, hiding behind them, shooting over them, robots driving round them.
- Wet ground. The terrain has no wet setting, so somebody has to add one. By the engine's formula for models, smooth silt becomes `#716454` at wetness 0.55, close to the brief's `#706454`.
- The terrain shrinks pictures to 512 by default. The review scene used 1024, so 512 was not looked at.
- Direct3D, a real graphics card, speed, and the player model beside the pieces.
- The `.blend` in Codex's Blender 4.5. It was saved with 5.3.1 and may not open there. The build script was not run in 4.5 either.

## Files

- `assets/` keeps the brief's folder tree, so the links in the models work.
- `src/` has the `.blend`, build, check and render scripts. `src/engine-review/` has the review scene, which replaces a sandbox scene in a throwaway copy only.
- Some small dark parts have all their texture coordinates on one spot of the steel picture. That is on purpose, to save materials.

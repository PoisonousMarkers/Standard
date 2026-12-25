# Rules for every batch

For Codex. Draft, 22 December 2026. These collect what the design files already say. Where they differ from `model-conventions-style-c.md`, `detailed-models-guide.md` or `environment-brief.md`, those files win. Tell Claude about it.

## The look in five lines

- Sealed, clean machines: off-white ceramic shells over graphite frames, thin panel gaps, detail only at joints.
- Buildings by the same maker, but six years drowned: heavy concrete, weed, silt, stains, no windows except in the Keelyard's control cabin.
- Wet silt, low sun, grey sky, haze.
- The player carries the only strong colours, and is covered from head to foot, face included.
- **Never:** radiation signs or props, rival players, camouflage or army markings, faces, skulls, neon, hazard stripes.

## Colours that carry a rule

| Colour | Means | Use it |
|---|---|---|
| Amber `#FFAE3B` | A weak point, hit it now | Only on `weak_` parts |
| Red `#E5412F` | A hostile machine, or an attack coming | Never in scenery or props, lit or bright |
| Blue `#4DA3FF` | The player | The player, and the ways out |
| Pulsing white | A calm machine | Only on machines. Other white lamps are steady |

The grey stand-ins in the test break some of these. Don't copy their colours.

## Files

- `.glb`, metres, +Y up, front facing -Z, triangles, scale applied, one set of texture coordinates.
- `_L` is -X and `_R` is +X. Turn a model, never mirror it.
- Origin on the ground at the middle. Pieces that snap in a row have it at the left end, held or worn things where they attach.
- Names match exactly, capitals included. Files are lower case.
- PNG or JPG pictures. No Draco, no KTX2, no morph targets.
- **Clips:** none needed. The game moves everything.

## Parts

- Anything that moves, breaks, glows or is swapped is its own closed mesh, with its origin at the hinge or centre.
- **Robots and guns:** each mesh sits on one bone. The player's `body` is one skinned mesh, with at most 4 bones for each point.
- **Bones that move:** at rest their axes line up with the model (X right, Y up, Z back), with the pivot at the head of the bone.
- **Markers** such as `muzzle` and `eye` must be bones, because today's engine drops empty objects.
- Props without bones: list any extra points in a small `<name>.json` beside the file, in metres from the origin.
- Anything that glows gets its own mesh and material, with a dark base colour of about 15% of the glow. Export every lamp switched on, never with a black glow, because the game can only dim it.
- Put something behind every piece that can come off.

## Pictures

- Robots, guns, player and loose items: packed in the file.
- Environment: the GLB lies in `assets/models/env/` and the shared pictures in `assets/textures/env/`. The link in the GLB is `../../textures/env/<name>.png`. Blender packs pictures on export, so relink after exporting, as you did for the pilot.
- `_albedo` is sRGB, the rest is linear. `_mr` has roughness in green and metal in blue. `_normal` has green pointing up. `_ao` is in red.
- The engine shows normal maps reversed today. Claude fixes that, so don't flip them.
- The engine ignores texture scale and offset. Put any tiling into the texture coordinates.
- No cut-out or see-through pictures on models, and no clearcoat. Weed, rope and mesh are real shapes.
- Export dry. The game adds wet surfaces.

## Collision

- Needed on everything you can bump into that the list marks with `col_` boxes. Robots, guns, gear and loot get theirs from the game.
- Plain boxes named `col_<piece>_<n>` in the same file. Edges you climb are straight and level.
- Heights: low cover 1.2 m, high cover 2.5 m. Avoid 0.4 to 0.6 and 2.2 to 2.4 m.
- Concrete at least 0.4 m thick stops the rail gun. Anything thinner must look thin.

## Handing back

Follow the README in the handoff folder: files into `to-claude/`, named `YYYYMMDD-HHMM-codex-topic-vNN`, with the `.handoff.md` note last. In the note, add for each model:

- size, triangles, materials and picture sizes
- mesh, bone and marker names
- what changed since the last version, and what you did not check

A delivery is for review. It replaces nothing in the game until Mark-Ryan agrees.

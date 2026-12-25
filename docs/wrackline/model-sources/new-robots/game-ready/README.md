# Game-ready versions of the nine new robots

Made on 23 and 24 December 2026 from the same Blender scripts as the designs. No Tripo, no paid tool.

**State: files finished and seen in the engine one at a time. No robot moves, shoots or takes damage by itself yet. That code is the next job.**

| Robot | Triangles | Pieces | Joints | Hit shapes | Torn mounts (triangles) | Files |
|---|---|---|---|---|---|---|
| Skua | 27,216 | 26 | 36 | 17 | 3,226 | 8.4 MB |
| Rookery | 23,850 | 29 | 31 | 16 | 3,037 | 8.8 MB |
| Lurcher | 23,270 | 44 | 48 | 30 | 4,574 | 9.8 MB |
| Mantlet | 48,717 | 48 | 58 | 37 | 837 | 11.7 MB |
| Bailiff | 42,940 | 52 | 46 | 46 | 8,641 | 12.1 MB |
| Heron | 24,657 | 33 | 43 | 30 | 2,808 | 9.1 MB |
| Gannet | 26,852 | 53 | 44 | 51 | 5,729 | 9.5 MB |
| Urchin | 40,481 | 52 | 60 | 55 | 13,100 | 12.5 MB |
| Conger | 23,842 | 36 | 40 | 33 | 11,010 | 10.9 MB |

## What is in this folder

| Folder | What |
|---|---|
| `models/stage-03/` | Three files a robot: `<robot>.glb` (the robot), `<robot>_damage.glb` (torn mounts that show once a piece is off) and `<robot>.json` (everything the code needs). Copy them to `games/wrackline/assets/models/stage-03/`. |
| `pictures/` | What each robot looks like in the game's engine. |
| `src/` | The scripts. `python ready.py <robot>` makes all three files again, in four to five minutes. |
| `model-viewer.bundle` | A branch from common base 12 with the nine robots and a small viewer in the game (below). Not merged. |

## Rules they follow

The same as for the robots of today: metres, +Y up, front to -Z, `root` first, every joint in the skin and lined up with the model, each piece a mesh of its own name, no animation clips.

- `body_*` stays on. `plate_*` is armour that comes off. `part_*` breaks off. `weak_*` is an amber weak point. `eye_lamp` is the white lamp.
- `scar_<piece>` in the damage file shows once that piece is gone.
- One 2048 picture set a robot: colour, normal, and occlusion with roughness and metal. In memory that is as much as a robot of today takes (about 67 MB with its smaller sizes, because the engine keeps pictures unpacked).
- The engine makes the simpler versions for distance itself, at 40 and 110 metres. All nine hold up at 50 metres (`pictures/all-nine-at-50-metres.jpg`). At 120 metres I looked at Lurcher only.

## What the `.json` holds

- `joints`, `meshes`, `hits`: hit shapes are boxes, discs (standing along y), wheels and balls. `at` is from the joint, `size` is the full size, `turn` is degrees about y, then x, then z. `part` says what a hit there counts for.
- `aim`: pairs of ram halves that must point at each other after every pose. `ModelScene::aimRams` does it.
- `poses`: named poses as turns and moves.
- Groups such as `legs`, `wings`, `arms`: the pieces that fall together as one, and what stays.

## What is special to each robot

- **Skua**: `torn_*` joints mark where smoke and sparks come from. The missile boxes are 1.4 times the size in the first design, so that they read at a distance.
- **Rookery**: each drone hangs on a joint of its own, with its front the way it was docked, so it can be let go and flown.
- **Lurcher**: a leg comes off above the knee. Five pieces fall as one (`legs`).
- **Mantlet**: the tracks really run. `tracks` says how: straight runs slide and bends turn by less than one plate, then jump back unseen. `ModelScene::runBelts` does it. The wings turn about `wing_axis`.
- **Bailiff**: `slides` gives the recoil of the cannon (0.16 m) and the blow of the pile driver (0.26 m). `poses.kneels_on_R` is the broken knee.
- **Heron**: wings fold about a slanted axis (`folds`). `charge` lights the rail: call `glow()` on `part_coil_1` to `_9`, one after another. They are dark in the file.
- **Gannet**: `doors`, `rack` (one step of 60 degrees a bomb), `surfaces` and `fans` carry their own axes. `glow_bomb_N` is the red ring of a bomb.
- **Urchin**: the file rests shut. `poses.open` and `opening` give the pose and the timing (0.98 s). While it is shut, ignore hits on `weak_core`.
- **Conger**: `splits` lists what comes away behind each amber joint. `sink` says how deep it lies in the mud. First map only, or others with mud, sand or snow.

## The viewer

`wrackline --model stage-03/skua --lift 1.5` shows any robot file in the game's own light, before there is code that plays it.

| Option | Does |
|---|---|
| `--turn "gun=x:10,wing_L=-0.4/0.84/0.36:96"` | turns joints about x, y, z or any axis |
| `--spin "fan_FL=y:900"` | the same, a second |
| `--pose NAME` | a pose from the `.json` |
| `--drive 1.5` | runs tracks and wheels |
| `--glow "part_coil_1=3"` | lights a piece |
| `--break "part_gun,part_a+part_b" --scars stage-03/skua_damage` | breaks pieces off; `+` keeps them together |
| `--outlines` | draws the hit shapes |
| `--beside stage-03/drover` | another robot next to it |

## Second pass after a critique

A fresh critic looked at all nine and gave 18 findings. Fixed since: soft or smeared lines and slots on every robot, hidden parts showing through the pictures, the front plate and brow of Mantlet, the slots and most of the break lines on Urchin, stray rails under Rookery's arms, plates and mud guards of Conger that cut into the hull and the screws, and the coarse rings of Rookery, Skua and Gannet.

## Still weak

- **Urchin**: very close up, a few hair-thin lines show where a blade can break, and its grooves look slightly rough. Broken blades show dark metal inside.
- **Bailiff** and **Mantlet** have the coarsest pictures for their size, about 3 dots a centimetre. It shows only within arm's reach.
- **Gannet** has a paler underside than its top. That was in the design, but where the two meet at the tail it looks like two different paints.
- **Broken-off parts come away clean.** The torn mount has soot, bent metal and cables, but nothing blackens the paint around it. That needs marks in the engine.
- When a plate comes loose it can pass through the part next to it for a moment. The game's own code for loose pieces does that; I left it alone.
- The torn mounts of Urchin and Conger are heavy (see the table). They cost nothing until something breaks.
- No separate wreck models.

## Checked

Every file against the rules above, faces that could flicker, every robot whole and broken in the engine, and the 34 tests of the game about models, wrecks and loose pieces (all pass). The other tests of the game were not run.

## Not checked

- Windows, a real graphics card, and the frame rate. All engine pictures were made here without a graphics card.
- Play: no robot has behaviour, sound or damage values yet, and nothing has been balanced.
- Many of these robots at once. Nine kinds of robot are nine picture sets, about 600 MB of graphics memory if all nine are loaded together, so a map should use three or four kinds.

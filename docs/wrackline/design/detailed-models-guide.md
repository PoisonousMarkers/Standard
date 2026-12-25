# Detailed models made of separate parts

For Codex and Mark-Ryan, 22 December 2026. It describes what the engine does in [PR 67](https://github.com/PoisonousMarkers/Standard/pull/67), which is not merged yet. Until it is merged and the game uses it, the pass 02 way of building still applies. Bone names, sizes and health stay in `robots-style-c.md`.

_Corrected at 14:04 UTC after Codex's review: when to split the gun, dark base colours, the triangle target, Blender 4.5.9 and where `model_check` is._

## Splitting and naming

Make every thing that moves, breaks, glows or is swapped its own object. The first word of the name says which piece it belongs to; what follows a dot is more of that piece.

| Name | Meaning |
|---|---|
| `body_...` | Core that never comes off |
| `plate_hull_F` | Armour that can break off |
| `plate_hull_F.bolts` | More of that plate. Moves and breaks off with it |
| `plate_hull_F.detail_wires` | The same, but only drawn up close and without a shadow |
| `plate_hull_F.lod1`, `.lod2` | Replaces the whole plate when the robot is small on screen |
| `scar_plate_hull_F` | Hidden until the plate has broken off: torn mounts, cables, a hole |
| `weak_...`, `eye_lamp`, `part_...` | As in pass 02 |
| `eye_lamp.light` | Real light that goes with the lamp |
| `slot_barrel` | Empty where another model fits |

- **Put each object on one bone** (parent it to the bone). Skinned to several bones also works, but then every robot costs an extra draw for it.
- **Close every piece on all sides**, because the player sees its back when it flies off.
- **Copies:** use linked duplicates (Alt+D) for wheels, bolts and fans. They share one mesh, but only when parented to a bone, not when skinned.
- **Sub-parts:** give them the same material as their piece where you can. Then they join into one draw, so fifty bolts are free.
- **Side letters:** both `wheel_L` and `wheel.L` work.

## Lights and what they mean

| Light | Colour | Meaning |
|---|---|---|
| `eye_lamp` | white, slow pulse | working |
| `eye_lamp` | white, sweeping | searching |
| `eye_lamp`, emitters | steady red | attack coming |
| `weak_...` | amber | hit this now. Nothing else is amber |

- The game sets colour and brightness while playing. In Blender, give each glowing part its own object and an emissive material, with a **dark base colour** (about 15% of the glow colour). A pale one washes out to white. Once the game sets a glow, it replaces the base colour as well, so older files don't have to be exported again just for this.
- Add a real light only where it should light the ground or the robot. Name it `<piece>.light` and keep it about 0.4 m in front of the glowing surface.
- The game switches off a weak point's light while a plate covers it.

**Export:** glTF Binary, +Y Up, tick **Punctual Lights** (off by default), Lighting Mode **Unitless**. Then 12.6 W is a brightness of 1 at one metre. Lamps of 10 to 60 W are a good start. Blender 4.5.9 LTS and 5.3.1 give the same lights, empties and parts.

## Limits

| Limit | Why |
|---|---|
| 1 or 2 real lights per robot | The engine draws 32 in a frame, for robots, guns and the level together. This one is fixed |
| Robot lights cast no shadows | Only 8 lights in a frame can, and the level needs them |
| About 40,000 triangles for a big robot up close, 60 draws | A target, not a limit of the engine, and not yet measured on a real graphics card. Shadows draw each robot again, up to four times. Make `.lod1` and `.lod2` before cutting any shape |
| `.lod1` at about a quarter, `.lod2` at about a twentieth | `.lod1` starts below 22% of the screen height, `.lod2` below 8% |
| One texture set per robot | Each extra material is an extra draw per piece. Normal and roughness maps work; pass 02 has only colour |

More robots of one kind cost few draws. In the test scene, 100 machines instead of 1 went from 149 to 160 draws.

`model_check` is only on the branch of PR 67 (`tools/model_check`). Run `model_check drover.glb` to list pieces, triangles, draws and lights, and what is wrong.

## Worked example: the Drover

Pass 02 has 29 pieces, 35 draws and 30,432 triangles. All its names stay valid.

| Part | What to do |
|---|---|
| `body_hull`, `body_frame` | Add `.bolts`, `.panels` and `.detail_pipes`. Add `.lod1` and `.lod2` |
| `body_ring` (new) | Dark ring of about 0.40 m under the turret, so there is no gap when it turns |
| `body_turret` | Add a mount hole where the gun sits |
| `part_gun` | Now skinned to two bones. Split it: `part_gun` on `gun`, `part_gun.barrels` on `barrel`. They still break off together. **Only in the detailed Drover:** today's game looks for exact names and would leave the barrels hanging in the air |
| `scar_part_gun` (new) | Torn bracket and cables |
| `plate_hull_F`, `_L`, `_R`, `plate_turret_L`, `_R` | Thicker, larger, and a different shade from the hull. Give each `.bolts` and a `scar_` |
| `plate_hull_B` | The louvres, on the `louvre` bone. At least 0.32 x 0.14 m |
| `weak_vent` | Radiator behind them. Add `weak_vent.light` |
| `part_mast` | Add `.detail_aerials` |
| `eye_lamp` | Add `eye_lamp.light`, a spot of about 50 degrees |
| `part_wheel_FL` and the other three | 3,116 triangles each, 40% of the robot. Make one wheel, link the other three, and give it `.lod1`. Put the hub in `.hub` |
| `body_arm_..`, `body_shin_..` | Link where the shape is the same. Add `.detail_hoses` |

## Guns

- The gun model has an empty for each slot: `slot_barrel`, `slot_magazine`, `slot_sight`, `slot_stock`. Its standard parts are called `barrel`, `magazine`, `sight` and `stock`; a fitted part takes their place.
- Each other part is its own file, with its origin where it sits on the slot, pointing the same way as the gun.
- Every barrel has an empty `muzzle` at its tip, and every sight an empty `eye` where the player looks through.
- Which parts exist and what they change is in `gun-mods.json`, still a proposal.

## Order

1. **Drover**, the full example. Stop there and look at it in the game before doing more.
2. **One gun with two barrels**, to prove the slots.
3. **Lark**: small, needs `muzzle_L` and `muzzle_R`.
4. **Bulwark**: reuses the Drover's wheel, arms and turret.
5. **Picker**: split `part_gun` into `part_emitter_L` and `part_emitter_R`.
6. **Locker and Gantry**, when their steps come up.

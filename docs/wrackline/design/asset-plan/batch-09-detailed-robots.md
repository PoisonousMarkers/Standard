# Batch 9: Detailed robots

Torn mounts, wrecks and simpler far versions. Read `00-rules.md` first. Draft of 22 December 2026, updated 23 December, 05:50 UTC. A plan, not a request to start.

**Build step:** 4. **Lines:** 5. **Delivered, handed over or started:** 5. **Taken by nobody and waiting for nothing:** none.

## Before you start

The robots in the game are good enough to play with. This batch makes them hold up close, when damaged and from far away. Mark-Ryan gave the go on 23 December. Scars, wrecks and far versions need engine pull request 67.

**Changed on 23 December:** Codex has delivered a finer Locker and a finer Drover, and **Mark-Ryan said yes to both and to the other four.** All six are delivered and passed the check. **Later that day Mark-Ryan decided that Tripo makes the base models,** so these six are the fallback until Tripo's have replaced them, and nothing below starts before that. The note for them: [the note](handoff-robots/20261223-0526-claude-concrete-and-finer-robots-v01-part-2-robots.md). They keep today's names, joints and shapes, so they work without pull request 67. Scars and wrecks come as a second file. [Locker](handoff-night/20261223-0440-claude-long-night-v01-part-7-locker.md), [Drover](handoff-night/20261223-0440-claude-long-night-v01-part-8-drover.md). Where they differ from the text below, they win.

## The Drover first, then stop

| Part | What to add |
|---|---|
| `body_hull`, `body_frame` | `.bolts`, `.panels`, `.detail_pipes`, `.lod1`, `.lod2` |
| `body_ring` | Dark ring of about 0.40 m under the turret |
| `body_turret` | Mount hole where the gun sits |
| `part_gun` | Name the barrels `part_gun.barrels` instead of `part_gun_barrels`. Only in the detailed file: the game looks for the old name until Claude changes it together with pull request 67 |
| `scar_part_gun` | Torn bracket and cables |
| `plate_hull_B` | The louvres, at least 0.32 x 0.14 m |
| Plates | Thicker, a slightly different shade from the hull, each with `.bolts` and a `scar_` |
| `weak_vent`, `eye_lamp` | Add `weak_vent.light`, and `eye_lamp.light` as a spot of about 50 degrees |
| `body_arm_`, `body_shin_` | Link the ones with the same shape. Add `.detail_hoses` |
| `part_mast` | `.detail_aerials` |
| Wheels | Make one, link the other three, add `.hub` and `.lod1` |
| `wreck_hull` | Burnt and bent hull with the same outline |

After Claude has shown it in the game, do the Lark, Bulwark, Picker and Locker the same way.

## For every robot

- **Make `.lod1` and `.lod2` before cutting any shape.** Wheels are the first place to save: each has 3,116 triangles at any size.
- **Copies** of wheels and bolts are linked duplicates, parented to one bone and not skinned. Then they share one mesh.
- **Lights** are only exported with Punctual Lights ticked and Lighting Mode on Unitless. 10 to 60 W is a good start.
- **Triangle targets** come from the model list in Figma. They are aims, not limits.
- **Untextured parts.** Only the soft shell uses a picture. The Picker's hull, emitters and battery, the Locker's pods, case, turret and core, and the Lark's gun are flat colours.
- **Pictures.** One set per robot: colour, normal, and roughness with metal. Today there is only colour.
- **Far versions.** `.lod1` at about a quarter of the triangles, `.lod2` at about a twentieth.
- **Glow.** Dark base colour, about 15% of the glow colour.
- One or two real lights per robot at most.

## Done when

- `model_check` prints no line that starts with FIX. `codex-review-detailed-models.md` says how to get it.
- With every plate and part removed, no hole or flat patch shows.

**Look at:** `detailed-models-guide.md`, `art/wrackline/codex-review-detailed-models.md`, `movement-test/model-conventions-style-c.md`.

## The list

Sizes are width x depth x height. Depth is along the barrel or the way the thing faces.

| File | What it is for | Size, m | Parts the game moves, hides or reads | State | Waits for |
|---|---|---|---|---|---|
| `drover.glb`, detailed | The full example. Stop after it. 37,360 triangles, passed the check. Scars and wreck are a second file and need pull request 67. Tripo makes a new base model from the reference picture. This version stays until that one has replaced it | As now | See the list below | Codex, delivered | nothing |
| `lark.glb`, detailed | Second robot. 12,196 triangles, passed the check. Scars and wreck are a second file and need pull request 67. Tripo makes a new base model from the reference picture. This version stays until that one has replaced it | As now | `scar_part_fan_L`, `_R`, LODs | Codex, delivered | nothing |
| `bulwark.glb`, detailed | Third, reuses the Drover's wheel and arms. 45,988 triangles, passed the check. Scars and wreck are a second file and need pull request 67. Tripo makes a new base model from the reference picture. This version stays until that one has replaced it | As now | `scar_` for gun, sight, mast, wheels and tiles, `wreck_hull`, LODs | Codex, delivered | nothing |
| `picker.glb`, detailed | Fourth. 15,340 triangles, passed the check. Scars and wreck are a second file and need pull request 67. Tripo makes a new base model from the reference picture. This version stays until that one has replaced it | As now | `scar_part_emitter_L`, `_R`, wheels, LODs | Codex, delivered | nothing |
| `locker.glb`, detailed | Fifth. 26,232 triangles, passed the check. Scars and wreck are a second file and need pull request 67. Tripo makes a new base model from the reference picture. This version stays until that one has replaced it | As now | `scar_part_pod_L`, `_R`, wheels, `wreck_hull`, LODs | Codex, delivered | nothing |

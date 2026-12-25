# Batch 13: Gantry

The boss, its missiles and its beam. Read `00-rules.md` first. Draft of 22 December 2026, updated 23 December, 05:50 UTC. A plan, not a request to start.

**Build step:** 5. **Lines:** 3. **Delivered, handed over or started:** 3. **Taken by nobody and waiting for nothing:** none.

## Order

1. Codex has delivered the missile and the beam pictures.
2. The Gantry's detail comes last of the six robots, with everything learned in batch 9.

- **Wheels.** Eight of 3,116 triangles each are 49% of the model. Simplify those first.
- **Textures.** Bridge, turret and core are flat colours. At 14 m high, the player stands right under them.
- **Kneeling.** The game bends the legs. A clip is optional.
- **Scars.** One for each of the four leg drives, which break one at a time.
- **Triangle target.** Two design files disagree: 120,000 and about 40,000. Claude measures it in the game before you start.

## The list

Sizes are width x depth x height, or pixels for pictures. Depth is along the barrel or the way the thing faces.

| File | What it is for | Size, m | Parts the game moves, hides or reads | State | Waits for |
|---|---|---|---|---|---|
| `gantry.glb`, detailed | The boss. 63,924 triangles, passed the check. Scars and wreck are a second file and need pull request 67. Tripo makes a new base model from the reference picture. This version stays until that one has replaced it | 11.7 x 10.7 x 14.0 | `scar_part_leg_` for four legs, `wreck_hull`, LODs | Codex, delivered | nothing |
| `shot_missile.glb` | Gantry missile, 18 at a time. Hurts within 1.5 m of where it lands | About 0.12 across, 0.7 long (proposed) | None | Codex, delivered | nothing |
| `fx_beam.png`, `fx_beam_ground.png` | Beam straight down, and the scorched ground under it. The ring is 5 m across. Pale grey, so the game can tint it. No orange or amber. The game draws the red marks | 512 x 1024 and 512 x 512 | None | Codex, delivered | nothing |

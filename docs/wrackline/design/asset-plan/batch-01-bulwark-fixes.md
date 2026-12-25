# Batch 1: Bulwark fixes

The flicker Mark-Ryan saw on the Bulwark. Read `00-rules.md` first. Draft of 22 December 2026, updated 23 December, 05:50 UTC. A plan, not a request to start.

**Build step:** 1. **Lines:** 1. **Taken by nobody and waiting for nothing:** none.

## State

Astra has made a candidate with these fixes, version 03. It is on hold, so nothing here is new work. The scope below is for reference.

## The two fixes

1. **Turret side tiles.** `plate_turret_L_1` and `plate_turret_R_1` lie less than 2 mm in front of `body_turret` over 183 cm² a side, and the skin comes through over another 102 cm², by up to 7.5 mm. The area is about z -0.46 to 0.26, y 1.74 to 1.92 m. Move each tile about 1 cm outward, or sink the skin behind it.
2. **Hull side tiles.** The hull's shoulder comes up to 3 cm through the upper part of each tile, over about 500 cm². If you meant that overlap, say so and keep it, but leave no two faces within 2 mm of each other.

Change nothing else. The front tiles, barrel, louvres and seat were accepted in fit v02.

## Done when

- **Turret tiles:** at least 5 mm clear of the skin everywhere.
- **Hull tiles:** no two parallel faces within 2 mm. An overlap you meant may stay, if you say so.
- Bones, pivots and mesh names are the same as in fit v02.

**Look at:** `art/wrackline/stage-03/in-engine/flicker-turret-side.png`, and `model-fixes.md` items 1 and 7.

## The list

Sizes are width x depth x height. Depth is along the barrel or the way the thing faces.

| File | What it is for | Size, m | Parts the game moves, hides or reads | State | Waits for |
|---|---|---|---|---|---|
| `bulwark.glb` | Bulwark, breaks your cover from far away. Two overlaps to fix, below | 2.50 x 4.30 x 2.63 | Keep all 48 meshes, 39 bones and every pivot | Needs a fix | Astra's candidate, on hold |

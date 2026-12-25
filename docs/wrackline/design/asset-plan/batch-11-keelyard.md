# Batch 11: Keelyard

Everything only this site needs. Read `00-rules.md` first. Draft of 22 December 2026, updated 23 December, 05:50 UTC. A plan, not a request to start.

**Build step:** 4. **Lines:** 16. **Delivered, handed over or started:** 16. **Taken by nobody and waiting for nothing:** none.

**Claude is building this now, so Codex doesn't start it.** Mark-Ryan asked for the real places on 23 December, before anyone walked the layouts. Where the text below says that nothing starts before Ryan has walked a layout, that no longer counts. The list records the pieces and sizes as they were planned. The building work may change them.

## Before you start

The layout is the base for planning by default 1, but nobody has walked it, so these sizes can still move. Nothing here should be built before Ryan has walked it (A).

## Order

1. Dock wall, steps and gate, then the barge outside. Stop there and look at it in the game.
2. Keel blocks, barge inside, planks and the control cabin.
3. Repair bays, piers, bench and crane.
4. Scrap rows, crates and parapets.

- Up to 5,000 triangles a piece, 15,000 for the barge. Split the barge into pieces so the game draws only what it sees.
- This is where the machines repair each other, so the bays show parts from batch 9: wheels, plates, a Drover hull.
- The Gantry's 16 m lane and its 40 x 40 m ground stay clear.
- Cover, canopies and steps come from batch 3.

## Claude fixes first, in the layout

- The crane rail runs 14 m past its only post, so the dock end needs a support.
- One cabinet spot in the repair bays touches a rack.
- The covered route floods only 19 seconds after the low one. The target is at least 50 seconds.
- The underside of the barge stays 1.4 m high until somebody has played it.

**Look at:** in `wrackline-design/environment/layouts/out/`: `layout_keelyard.glb` for exact shapes, openings and places, `plan_keelyard.png`, and the pictures that start with `keelyard_`.

## The list

Sizes are width x depth x height. Depth is along the barrel or the way the thing faces.

| File | What it is for | Size, m | Parts the game moves, hides or reads | State | Waits for |
|---|---|---|---|---|---|
| `keel_dock_wall.glb` | Side of the dry dock. Two runs of 66 m | 4 x 4 x 3 | `col_` boxes | Claude makes it | nothing |
| `keel_dock_head.glb` | Closed end of the dock. The control cabin stands on it | 24 x 10 x 3 | `col_` boxes | Claude makes it | nothing |
| `keel_dock_step.glb` | Steps down the dock's sides. The quick way out when the water comes. Follow the layout, not the painted picture | 4 long, tread 0.8, rise 1.0, four steps | `col_` boxes | Claude makes it | nothing |
| `keel_dock_gate.glb` | Dock gate, stuck open | 10 x 1 x 5 and 8 x 1 x 5, gap 6 | `col_` boxes | Claude makes it | nothing |
| `keel_parapet.glb` | Low wall on the dock's edge. About 64 m | 4 x 0.2 x 1.0 | `col_` boxes | Claude makes it | nothing |
| `env_keel_block.glb` | Block under the barge. 30 used. You crawl between them | 1.2 x 1.6 x 1.4 | `col_` boxes | Claude makes it | nothing |
| `keel_barge.glb` | The grounded barge, the site's landmark. Openings, bulkheads and decks as in the layout. Any red stays dull | 12 x 40 x 7.9, walls 0.4 | `col_` boxes | Claude makes it | nothing |
| `keel_barge_deck.glb`, `keel_plank.glb` | Decks and planks inside and into the barge | Decks 3.2 and 6 wide, planks 3.8 x 3, 0.2 thick | `col_` boxes | Claude makes it | nothing |
| `keel_hold_crate.glb` | Crate in the hold, thin cover. 2 used | 2 x 2 x 2.4 | `col_` boxes | Claude makes it | nothing |
| `keel_scrap_row.glb` | Row of scrapped machine parts, thin cover. 2 used. Reuse pieces of the robots | 8 x 2 x 2.4 | `col_` boxes | Claude makes it | nothing |
| `keel_cabin.glb` | Control cabin. Two doors, one window of 2.4 x 1.0. Desk 3 x 1 x 1.2 | 10.4 x 7, 3 high inside, standing 3 up | `col_` boxes | Claude makes it | nothing |
| `keel_bay.glb` | Repair bay, open at the front. 3 used. Doorways of 1.6 x 2.4 in the two walls between bays, and two of 1.2 x 2.2 in the back wall. The brief said 14 deep, the layout has 16 | 16 x 16 x 8 inside, walls 0.6 | `col_` boxes | Claude makes it | nothing |
| `keel_bay_pier.glb` | Pier between the bays. 4 used, solid cover | 1.2 x 1.6 x 8.5 | `col_` boxes | Claude makes it | nothing |
| `keel_bench.glb` | Workbench where machines are repaired | 4 x 1.2 x 1.2 | `col_` boxes | Claude makes it | nothing |
| `keel_crane_rail.glb`, `keel_crane_post.glb` | Overhead crane from the bays to the dock. The dock end has no support yet | 32 x 1.2 x 0.9, underside 7.6. Post 1.2 x 1.2 x 7.6 | `col_` boxes | Claude makes it | nothing |
| `keel_ramp.glb` | Ramp from the dock to the sea side | 8 wide, 10 long, rises 2 | `col_` boxes | Claude makes it | nothing |

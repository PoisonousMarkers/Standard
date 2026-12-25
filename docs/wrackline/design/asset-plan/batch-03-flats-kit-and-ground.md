# Batch 3: Flats kit and ground

Pieces every site uses, and the ground itself. Read `00-rules.md` first. Draft of 22 December 2026, updated 23 December, 05:50 UTC. A plan, not a request to start.

**Build step:** 2, 3, 4. **Lines:** 37. **Delivered, handed over or started:** 37. **Taken by nobody and waiting for nothing:** none.

**Open questions this batch depends on**

- **B.** Do the creeks fill first and cut off the straight way home?

**Ryan's own choices for this batch**

- "That's fine, allow". More environment pieces that don't depend on the layouts may be made.

**Claude is building this now, so Codex doesn't start it.** Mark-Ryan asked for the real places on 23 December, before anyone walked the layouts. Where the text below says that nothing starts before Ryan has walked a layout, that no longer counts. The list records the pieces and sizes as they were planned. The building work may change them.

## Before you start

Ryan has allowed more environment pieces: "That's fine, allow". That covers pieces that don't depend on the grey layouts. **Claude's own environment track makes those, so Codex should not start them** unless the two have agreed who takes which. Pieces whose size only comes from the grey layouts still wait for A, and the creek pieces and wrack line for B.

**Codex has delivered 26 props sunk in the seabed and 11 traces of people, and after them 12 more props and 5 old machine pieces.** All passed the check. They depend on no layout. The first scoring round gave the places 1.5 out of 10 and asked for 20 to 40 different props. The note is in `handoff-props/`.

Many sizes in the list were read off the grey layouts. The pieces are useful at any site, so they can be made, but Ryan has not walked those layouts yet. The 5 x 4 and 6 x 4 pads fit only the layouts, so leave them. The 2.4 m step is in the height range the brief says to avoid, so leave it too.

## 1. Settle the six pilot pieces

1. **Wet tops are too bright.** The low block's top goes from about `#999A97` to `#DEE0E2`, close to the robots' shells. Lower the shine on level surfaces and judge it beside a Drover.
2. **Relief.** The salt crust exists only in Blender. Export one shared normal map if it matters.
3. **Shared pictures.** Keep them beside the GLBs in `textures/env/`, not inside each file.
4. **Hull rib.** Its cross-plates look like a ladder. Turn, cover or space them unevenly.
5. **Weed.** About 1.5 m on loose pieces is good. Large walls need about 3 m.
6. **Fewer materials.** Now 4 or 5 a piece, plus the collision one. Merge the small dark parts into one.

## 2. New pieces, in this order

Long high cover, long low cover, pad, shelter, steps, ramp, trench corner and end, rail, hull side, tide gauge. Then the ground pictures and the two shared building pictures. After Ryan has walked the layouts: duct mouth, trench slab, wide walkways, bridge post, deckhouse and the far view of the Barrage.

- 500 to 5,000 triangles each. Everything on the 2 m grid, tops flat and clear, cover down to the ground.
- **Ground pictures work differently from the pieces.** The engine's terrain reads height from the clear channel (alpha) of `_albedo`, and roughness from the clear channel of `_normal`. It can blend up to 8 grounds. It shrinks each picture to 512 today, and Claude raises that. Export dry, the game adds the wet.
- The three grounds must be easy to tell apart from 20 m, dry and wet.

## Done when

- Every size is exact, and every walkable top is one level surface.
- A row of ten 4 m blocks shows no obvious repeat.

**Look at:** `environment-brief.md` sections 3 to 7, `pilot-review.md`, and the pictures in `environment/visuals-sealed/`.

## The list

Sizes are width x depth x height, or pixels for pictures. Depth is along the barrel or the way the thing faces.

| File | What it is for | Size, m | Parts the game moves, hides or reads | State | Waits for |
|---|---|---|---|---|---|
| `env_block_low.glb` | Flats pilot piece. 48 used on the two sites | 2 x 0.6 x 1.2 | `col_` boxes as now | Claude makes it | nothing |
| `env_block_high.glb` | Flats pilot piece. 5 used | 2 x 0.8 x 2.5 | `col_` boxes as now | Claude makes it | nothing |
| `env_trench_wall.glb` | Flats pilot piece. About 284 m of trench edge to line | 4 x 0.4 x 1.6 | `col_` boxes as now | Claude makes it | nothing |
| `env_duct.glb` | Flats pilot piece. The layout's hole is 1.6 wide, so Claude widens the hole | 2 x 2 x 1.5 outside, 1.6 x 1.3 clear | `col_` boxes as now | Claude makes it | nothing |
| `env_walkway.glb` | Flats pilot piece. Bridges | 4 x 2.4 x 0.2 | `col_` boxes as now | Claude makes it | nothing |
| `env_hull_rib.glb` | Flats pilot piece. Cross-plates look like ladder rungs | 4.2 x 0.8 x 6.0 | `col_` boxes as now | Claude makes it | nothing |
| `env_block_low_4.glb` | Low cover, long. 36 used: 8 at Keelyard, 28 along the roads | 4 x 0.6 x 1.2 | `col_` boxes | Claude, started | nothing |
| `env_block_high_4.glb` | High cover, long. 74 used. The most useful new piece | 4 x 0.8 x 2.5 | `col_` boxes | Claude, started | nothing |
| `env_pad.glb` | Plinth, safe from wheels. 7 used. Only the 4 x 4 is started | 4 x 4 x 1.0. Also 5 x 4 and 6 x 4 | `col_` boxes | Claude, started | nothing |
| `env_canopy_wall.glb`, `env_canopy_slab.glb` | Shelter from the Lark and from shells. 18 shelters of two walls and a slab | Wall 6 x 0.8 x 3 and 5 x 0.8 x 3. Slab 6.8 x 5 x 0.5 and 5.8 x 5 x 0.5 | `col_` boxes | Claude makes it | nothing |
| `env_step_08.glb`, `_12`, `_24` | Steps to climb. 32 used, in 13 sizes. Make 3 wide and 2 wide, the layouts follow. Only 0.8 and 1.2 high are started | About 2 x 1.6, at 0.8, 1.2 and 2.4 high | `col_` boxes | Claude, started | nothing |
| `env_ramp.glb` | Way out of a trench. 3 used | 4 long, 3 wide, rises 1.0 | `col_` boxes | Claude makes it | nothing |
| `env_trench_corner.glb`, `env_trench_end.glb` | Trench lining | 0.4 thick, 1.6 deep | `col_` boxes | Claude makes it | nothing |
| `env_duct_mouth.glb` | Where a crawl duct opens. 3 openings in Cable Halls | 3 x 3 opening, 1.6 deep | `col_` boxes | Claude makes it | nothing |
| `env_trench_slab.glb` | Crossing over a trench. 7 used in 6 sizes. The long ones cross the trench and the gutter together. Claude trims the layout to these widths | 4 long and 5.2 long, each 3.6 and 2.4 wide, 0.3 thick | `col_` boxes | Claude makes it | nothing |
| `env_walkway_30.glb`, `env_walkway_34.glb` | Wide galleries | 4 x 3.0 x 0.2 and 4 x 3.4 x 0.2 | `col_` boxes | Claude makes it | nothing |
| `env_walkway_post.glb` | Bridge post. 2 used | 1.2 x 1.2 x 3.4 | `col_` boxes | Claude makes it | nothing |
| `env_rail.glb` | Waist-high rail. About 158 m in Cable Halls. Thin, does not stop the rail gun | 4 x 0.1 x 1.0 | `col_` boxes | Claude makes it | nothing |
| `env_hull_side.glb` | Side of a grounded ship. With the ribs, builds five wrecks of 45 to 90 m | 4 m bay, 5.6 to 9.9 high | `col_` boxes | Claude makes it | nothing |
| `env_ship_house.glb` | Deckhouse on a grounded ship. 5 used, all different. Bays of 2 m should do. No window openings | 5.4 to 9.6 wide, 7.2 to 14.4 long, 7 high | `col_` boxes | Claude makes it | nothing |
| `env_tide_gauge.glb` | Post that shows how high the water stands. A red and white post with an amber mark in the test. Use pale and dark bands instead | 0.6 x 0.6, in 1 m sections, 9 m in all | `col_` boxes | Claude makes it | nothing |
| `hall_concrete_albedo.png`, `_normal`, `_mr` | Shared picture for tall walls: weed to 3 m, then barnacles and streaks. The brief wants shared materials, not one set for each piece. Make this before batches 10 and 11 | 2048 x 2048 | None | Claude makes it | nothing |
| `hull_steel_albedo.png`, `_normal`, `_mr` | Shared picture for ships and the barge. Painted steel gone dull, rust, weed low down. Any red stays dull | 2048 x 2048 | None | Claude makes it | nothing |
| `env_wrack_strip.glb` | The wrack line: weed, rope and wreckage at the top of the tide. Real shapes, no cut-out pictures. Your lost pack lies here. Nothing marks the line in the game yet | 4 x 1.5 x 0.3, three versions | `col_` boxes | Claude makes it | B |
| `env_creek_bank.glb`, `env_creek_crossing.glb` | Edge of a creek, and a way over it. Depth, course and crossings depend on the creek decision | Creek 6 flat, 22 across, 1.7 deep | `col_` boxes | Claude makes it | B |
| `env_barrage_far.glb` | The Morrow Barrage as seen from the Flats. Closes every view to the south. Far view only, the close parts are in batch 14 | 940 x 16, 24 high, with 23 piers 9 x 12 x 27 | `col_` boxes | Claude makes it | nothing |
| `flats_sand_ribbed_albedo.png`, `_normal.png` | Ribbed sand, safe ground. Lightest of the three | 1024 x 1024, repeats every 4 m | None | Claude, started | nothing |
| `flats_silt_smooth_albedo.png`, `_normal.png` | Smooth silt, slower ground. About `#706454` when wet | 1024 x 1024, repeats every 4 m | None | Claude, started | nothing |
| `flats_silt_deep_albedo.png`, `_normal.png` | Dark glossy silt, deep and slow. Also the bed of the creeks | 1024 x 1024, repeats every 4 m | None | Claude, started | nothing |
| `flats_road_albedo.png`, `_normal.png` | Raised road of rubble and concrete | 1024 x 1024, repeats every 4 m | None | Claude makes it | nothing |
| `prop_*.glb`, 26 models | Props that stand and lie sunk in the seabed: mooring blocks, pipes, valve, pump, container, skiff, wreck, buoy, anchor, chain, posts, drums, nets. All share one picture set, `props_shore` | 0.6 to 6.1 long, up to 3.2 above the silt | `col_` boxes | Codex, delivered | nothing |
| `trace_*.glb`, 11 models | Traces of people: tool cart, bench, dead lamp, waders, a meal, stakes, ladder, three painted plates, a pile of stones. Nothing here can be picked up, and there are no words on the plates | 0.5 to 4.0 long | `col_` boxes on four | Codex, delivered | nothing |
| `cable-halls-landmark-ideas-v01.png` | Three ideas for a landmark of Cable Halls, as one picture. Claude picked the third, the shore drum | 1920 x 1080 | None | Codex, delivered | nothing |
| `prop_*.glb`, 12 more, and old_*.glb, 5 models | More seabed props, and old machine pieces that nobody takes for live ones. Four of them got better collision boxes | 1.0 to 6.1 long | `col_` boxes | Codex, delivered | nothing |
| `prop_concrete_*.glb`, 6 models | Broken concrete with bare bars, instead of the plain blocks of today. Solid cover. The thread for the places needs them most | 2.0 to 4.0 long, 1.2 or 2.5 high | `col_` boxes | Codex, delivered | nothing |
| `prop_roof_fall.glb` | Pile of fallen roof slabs you can walk over | 6 x 4 x 1.0, one slab up to 2.15 | `col_` boxes | Codex, delivered | nothing |
| `prop_stone_*.glb`, `prop_stones_*.glb`, `prop_ropes_*.glb`, 10 models | Stones, groups of stones, old rope and net | 0.7 to 3.2 long | `col_` boxes | Codex, delivered | nothing |

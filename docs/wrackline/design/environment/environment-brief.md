# WRACKLINE environment brief, for Codex

Second version, 22 December 2026. The split is confirmed on both sides: Claude makes this brief and the grey layouts. Codex makes the finished look, the Blender pieces, materials and detail.
The grey layouts now exist as GLB files at true scale in `layouts/out`. They are for review. Nothing gets built on top of them until Mark-Ryan has looked at them.

**Changed since the first version:** Codex's clearances for the Gantry, Bulwark, trenches, bridges and crawl spaces; how the Locker, Lark and Gantry attack; distance to a roof; supply cases; lamp colour; collision boxes.

**Settled:** sizes that come from the player's movement, the robots' measured sizes and the tide.
**Proposed:** everything about the layouts, the piece list and the names. Say so if something fights the look.

## What to make first

1. **The Flats kit** (section 5, group A). Every site uses it.
2. **Cable Halls.** Close-range site. Part of the first finished slice in the design document.
3. **Keelyard.** Mid-range site with the heavy robots. The other half of that slice.

The other five sites wait until these two play well.

## 1. The place

The Long Flats: 900 x 900 m of drained seabed behind an abandoned tidal wall, the Morrow Barrage. The company left six years ago and its machines kept running. Twice a day the sea covers all of it.

So the buildings are **made to be drowned**: heavy concrete, sealed doors, drains, no windows, nothing that would float or rot. They belong to the same maker as the machines: smooth, sealed, thin panel gaps, detail only at joints and hinges. The difference is age. The machines get cleaned and repaired. The buildings don't, so they carry the weed, silt and stains.

## 2. Colours that already mean something

Players read these in a fight, so scenery must not use them as light or as bright paint:

| Colour | Means | So in the environment |
|---|---|---|
| Amber `#FFAE3B` | a weak point you can hit now | never. No amber lamps, no yellow hazard stripes |
| Red `#E5412F` | a hostile machine, or the rail gun line | never lit |
| Blue `#4DA3FF` | the player | only on things the player uses to get out: skip, boat bell, hatch |
| Pulsing cold white | a calm machine | building lights must be steady, dim and neutral |

The machines' off-white shells must stand out from walls at 45 m. Keep large walls darker than `#8A857B`. Wet silt is `#706454`.

**Three grounds, readable at a glance:** ribbed sand is safe, smooth silt is slower, dark glossy silt is deep and slow but quiet.

## 3. Sizes everything must respect

**The player** is 1.8 m tall, 1.2 m crouched. The camera sits 2.6 m behind. The player is covered from head to foot, face included, so any person in a picture shows no skin, hair or eyes. The reason is radiation. That changes the look of the suit only: no radiation signs, zones, props or rules in the places. Full wording: `../player-character.md`.

| Height above the ground | What it does |
|---|---|
| up to 0.4 m | everyone walks or drives over it |
| 0.4 to 0.6 m | **avoid.** The Drover can't climb it but the Bulwark can (0.5 m), so nobody can tell if it is safe |
| 0.6 to 1.2 m | player climbs fast. No wheeled robot follows. This is safe ground |
| **1.2 m** | standard low cover: hides a crouched player, and you shoot over it standing |
| 1.2 to 2.2 m | slow climb, 0.95 s |
| 2.2 to 2.4 m | **avoid.** Looks climbable and isn't |
| **2.5 m** | standard high cover: hides a standing player, and the Bulwark's gun at 1.86 m can't see over |

- **Drops:** up to 4 m is safe.
- **Gaps to jump:** 4 m jogging, 6 m sprinting. A heavy pack can't clear 6 m, so never make it the only way out.
- **Crawl spaces:** 1.3 m high, measured clear after pipes, trim and supports.
- **Ramps:** 15° or less. Over 8° keeps a slide going.
- **Rooms and passages:** at least 3 m between enclosing walls and 3 m high, or the camera ends up in the wall. Open bridges can be 2.4 m wide.
- **Cable trenches:** 3 m clear inside. Where several half-metre cables run along one, they sit in a gutter beside the walking strip, not on it.

**The robots.** Sizes from your files in `strike/models`; the clear gap adds room to turn.

| Robot | Wide x long x high | Clear gap | What the space needs |
|---|---|---|---|
| Picker | 0.64 x 0.97 x 0.56 | 1.2 m | Fires at knee height and fits the crawl spaces. Cover must reach the ground, with no gap under it. A 0.6 m ledge or low wall beats it |
| Lark | 1.11 x 1.00 x 0.41, in the air | 3 m | Open sky and a straight run to strafe along. It does not dive at a player under a roof |
| Drover | 1.35 x 1.85 x 1.7 | 1.6 m | Loops to drive round. Fights at 12 to 25 m |
| Locker | 1.33 x 1.04 x 0.98 | 1.8 m | Its rockets fly flat and fast. It needs a lane 12 m wide and 20 to 45 m long, solid cover from 1.2 m, and a side route to its back |
| Bulwark | 2.5 x 3.6 x 2.6 | 3 m | Open ground with concrete to hide behind. It is 4.31 m long with its gun, so leave corners room for the barrel. Its shot goes through thin panels, not concrete |
| Gantry | 11.7 x 10.7 x 14 | 16 m, open above | Travels straight in a 16 m lane (2.14 m each side). Needs 18 m bays to turn (it sweeps 15.3 m), and about 40 x 40 m to fight in, with cover at the edges. Later step |

**There are no rival players.** The game is the player against the machines, so everything a space has to work against is in this table.

Mark-Ryan has decided that all of them are fighters. None of them carries, stores or steals loot.

**Doors** decide who can follow you: 1.2 x 2.2 m lets in the player and Pickers, 2.0 x 2.4 m also the Drover and the Locker, 4 x 4 m also the Bulwark.

## 4. Rules for a fight space

- **Hard and thin cover must look different.** Concrete at least 0.4 m thick stops the rail gun. Racks, panels and sheet metal don't. A player has to know at a glance.
- **Cover from above.** The Lark, the Gantry and the Bulwark's shells come from above, so there is a roof or overhang within about 15 m of any fight. The Gantry's ground is the exception. (The first version said 10 m. The layouts reach 12 to 15 m in the yards and still give plenty of cover.)
- **Cover every 15 to 25 m** on main routes. Inside, no straight view longer than about 45 m, which is how far a Drover sees.
- **Two ways out** of every piece of cover and every room with loot.
- **Three ways to each site:** one quick and open, one covered and slow, one that only exists at low water.
- **Loot sits in the world**, in containers you can see from outside the room. Best loot is lowest and floods first.
- **Sealed supply cases (proposed, Mark-Ryan hasn't confirmed):** 3 to 5 a site, in changing places, so each site needs 8 to 10 possible spots. A small steady white light means unopened. It must not pulse, because pulsing white is a calm machine.
- **Lamps:** steady, dim and truly neutral. In the Cable Halls picture they measure slightly warm (about `#C9C2B9`), and warm light drifts toward the amber that marks weak points.

## 5. Pieces

Sizes are width x depth x height in metres. Everything snaps to a 2 m grid.

**A. Flats kit**

| Piece | Size | Notes |
|---|---|---|
| `env_block_low` | 2 x 0.6 x 1.2 | concrete. Also 4 m long |
| `env_block_high` | 2 x 0.8 x 2.5 | concrete. Also 4 m long |
| `env_pad` | 4 x 4 x 1.0 | plinth, safe from wheels |
| `env_trench_wall`, `_corner`, `_end` | 4 x 0.4 x 1.6 | lines a trench 3 m wide |
| `env_duct`, `_mouth` | 2 x 1.6 x 1.3 inside | cable duct to crawl through |
| `env_walkway`, `_post` | 4 x 2.4 x 0.2 | gallery and bridge deck |
| `env_hull_rib`, `env_hull_side` | ribs 6 to 9 high | grounded ships, landmarks and cover |
| `env_pylon` | 18 high | skip cable pylon, one mark in the player's blue |

**B. Cable Halls:** hall wall and roof bays (4 m wide, 10 m high, one broken version of each), sealed doors in the three sizes above, `env_cable_rack` (4 x 1.0 x 2.4, thin cover), `env_cable_drum` (2.4 across, 1.2 wide, solid), switch room, sea cables half a metre thick coming out of the silt.

**C. Keelyard:** dock wall (4 m wide, 3 m above the yard), dock gate, keel block (1.4 high, so you can crawl between them), the grounded barge on the blocks (40 x 12 x 8), open-fronted repair bay (16 x 14 x 8), overhead crane rail, control cabin.

**D. Loot containers:** `loot_case` (1.2 x 0.8 x 0.8), `loot_cabinet` (0.8 x 0.5 x 1.8), `loot_drawer` (0.6 x 0.6 x 0.2, slides from a rack), `loot_crate` (2.0 x 1.2 x 1.2). Lids and doors are separate meshes. **They must not look like the Locker.**

## 6. The tide

The water falls for 4 minutes, stays low until 13:00, then rises until it covers nearly everything at 25:00. Heights are measured from Pumphouse Nine's ground, which is 0.

- **High water: +7.0 m. Lowest water: -9.0 m.** Nothing playable goes below -9.
- Every surface below +7.0 m is under water most of the day. That is all of both sites, roofs included.

| Site | Ground | Dry | High water above its ground |
|---|---|---|---|
| Cable Halls | -4 m | 2:07 to 17:28 | 11 m |
| Keelyard | -6 m | 2:38 to 16:19 | 13 m |

These times come from the curve drawn in the design document's tide chart, which is now the one source for every tide time. With `e(x) = x*x*(3 - 2*x)` and `t` in minutes, the water height in metres is `2 - 11*e(t/4)` up to 4:00, `-9` until 13:00, then `-9 + 16*e((t - 13)/12)` until 25:00. Earlier copies said 2:12 to 17:30 and 2:36 to 16:24. Those were rounded.

What to paint, from the ground up: silt and standing water to 0.3 m, dark weed to about 3 m, then barnacles, streaks and rust stains thinning upward. Undersides drip. **Please make wet and dry a setting on the material**, not baked in, because the ground dries as the water leaves and gets wet again as it returns.

## 7. Files

- `.glb`, metres, +Y up, front facing -Z, origin on the ground at the middle of the piece. Pieces that snap in a row: origin on the ground at the left end.
- No bones. Meshes that move (doors, lids) are separate, each with its origin at the hinge.
- Shared trim and tiling materials rather than one texture set per piece.
- 500 to 5,000 triangles a piece, 15,000 for the barge and the hall ends.
- Collision: plain boxes named `col_<piece>_<n>` in the same file. The engine doesn't know these names yet and draws them as black boxes (seen in the engine's model viewer). That is Claude's to fix before any piece is loaded in the game. Climbable edges must be straight and flat, because the climb reads them.
- Your files stay on your side, in `games/wrackline/styles/C/environment/`. I only write to its `layouts` folder.

## 8. Where things stand

- **Cable Halls picture:** done, and it fits this brief.
- **Sizes:** Codex's clearances are in this version. The rest waits for Codex and Mark-Ryan to look at the grey layouts.
- **Six-piece Flats pilot:** reviewed in `pilot-review.md`.
- **On hold until Mark-Ryan says go:** mass production, dressing the layouts, robot exports and putting any of it in the game.

### Textures

Models and shared textures sit in this tree. Codex keeps the same tree in its own export folder, so the links inside the files never change:

```
assets/
  models/env/env_block_low.glb
  textures/env/flats_cast_albedo.png
```

- In the GLB, the image link is `../../textures/env/flats_cast_albedo.png`, relative to the GLB's own folder. All six pilot pieces were relinked this way, and the three opened in the engine's viewer loaded correctly.
- Blender puts the pictures inside a GLB when it exports, so the links need a step after export.
- PNG or JPG. Names: `<material>_albedo`, `<material>_normal`, `<material>_mr` (roughness in green, metal in blue), `<material>_ao` (red). Only albedo is sRGB.
- One set of texture coordinates. The engine ignores the glTF texture-transform setting, so bake any tiling into the coordinates.
- Sharing saves disk space now. Each model still loads its own copy into video memory until Claude adds sharing to the engine.

### Normal maps

**Tangent space, OpenGL style: green points up (+Y), saved as linear data.** This is the glTF standard and what Blender bakes by default. The files don't need tangents.

The engine currently shows normal maps reversed, so bumps look like dents. That is an engine fault with a small fix ready. Don't flip the maps to make up for it.

### Wetness

Export dry. The engine darkens porous surfaces and pulls roughness towards 0.12 as wetness rises, with full effect on tops and 60% on sides. It has no clear coat. By the engine's formula, dry concrete at 0.82 lands on Codex's 0.32 to 0.40 target when wetness is about 0.84 to 0.71, so concrete should be capped there and not at 1.

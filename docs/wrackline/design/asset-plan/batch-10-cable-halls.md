# Batch 10: Cable Halls

Everything only this site needs. Read `00-rules.md` first. Draft of 22 December 2026, updated 23 December, 05:50 UTC. A plan, not a request to start.

**Build step:** 4. **Lines:** 24. **Delivered, handed over or started:** 24. **Taken by nobody and waiting for nothing:** none.

**Defaults for this batch.** Claude's recommendations, used on Ryan's word "Just go with the recommendation". Ryan did not pick them one by one and may change them. None is tested.

- **Default 2.** The bridge at Cable Halls gets a solid roof over its whole 36 m, underside 3.0 m above the deck.

**Claude is building this now, so Codex doesn't start it.** Mark-Ryan asked for the real places on 23 December, before anyone walked the layouts. Where the text below says that nothing starts before Ryan has walked a layout, that no longer counts. The list records the pieces and sizes as they were planned. The building work may change them.

## Before you start

The layout is the base for planning by default 1, but nobody has walked it, so these sizes can still move. Nothing here should be built before Ryan has walked it (A).

## Order

1. Walls, doors, roof and lamps, to close one corner of Hall A. Stop there and look at it in the game.
2. Racks, drums, piers, fire wall and galleries: Hall A complete.
3. Portal frames and fallen roof: Hall B.
4. Switch room, vault, gutter, sea cables and alcove.

- Up to 5,000 triangles a piece, 15,000 for the hall ends.
- Walls are dark, below `#8A857B`, with weed to about 3 m, then barnacles and streaks.
- Racks must look thin and piers must look solid, because the rail gun goes through one and not the other.
- Where the painted picture and the layout differ, follow the layout: `visual-review.md` lists them.

## Claude fixes first, in the layout

- 10 of the 14 openings in the hall walls cross a joint between 4 m bays, so doors or bays must move.
- The way out half way along the long duct is mostly covered by the duct's own lid.
- Hall B's south wall crosses a 3 m trench with nothing under it.
- One supply case spot on Hall B's gallery cuts into a portal leg.
- The bridge's rails move outward, so that 2.4 m stays clear, and the bridge gets its roof (default 2).

**Look at:** in `wrackline-design/environment/layouts/out/`: `layout_cable-halls.glb` for exact shapes and places, `plan_cable-halls.png`, and the pictures that start with `cable-halls_`.

## The list

Sizes are width x depth x height. Depth is along the barrel or the way the thing faces.

| File | What it is for | Size, m | Parts the game moves, hides or reads | State | Waits for |
|---|---|---|---|---|---|
| `cable_wall.glb` | Outside wall of the halls. 336 m of wall, 84 bays with the openings | 4 x 0.6 x 10 | `col_` boxes | Claude makes it | nothing |
| `cable_wall_door_s.glb`, `_m`, `_l` | Wall bays with a doorway. 11 used at ground level. Wait for the new door places, see below | Openings 1.2 x 2.2, 2.0 x 2.4 and 4 x 4 | `col_` boxes | Claude makes it | nothing |
| `cable_wall_alcove.glb` | Wall bay with the opening to the loot alcove. 1 used, in Hall B's east wall | Opening 3.0 x 2.6 | `col_` boxes | Claude makes it | nothing |
| `cable_wall_gallery.glb` | Wall bay with an opening at gallery height. 2 used | 2.4 x 2.6, 3.6 up | `col_` boxes | Claude makes it | nothing |
| `cable_wall_broken.glb` | Broken wall bay. In the brief, but no layout uses it yet | 4 x 0.6 x 10 | `col_` boxes | Claude makes it | nothing |
| `env_door_s.glb`, `_m`, `_l` | Sealed doors. Leaf is its own mesh, origin at the hinge or rail. The layouts have no leaves, only openings | To fit the three openings | `leaf`. Also `col_` boxes | Claude makes it | nothing |
| `cable_roof.glb`, `cable_roof_broken.glb` | Hall roof, and the edge of the fallen part. The gap over Hall B is 24.6 x 20 | 4 m bay, 24.6 wide, 0.5 thick, underside at 10 | `col_` boxes | Claude makes it | nothing |
| `cable_roof_fallen_a.glb`, `_b`, `_c` | Fallen roof to climb. Flat tops | 6 x 4 x 1.0, 3 x 2 x 2.2, 3 x 2 x 1.2 | `col_` boxes | Claude makes it | nothing |
| `cable_fire_wall.glb` | Wall that splits Hall A. And one opening on the gallery | 23.4 x 0.5 x 10, two doors of 2.0 x 2.4 | `col_` boxes | Claude makes it | nothing |
| `cable_pier.glb` | Pier in Hall A. 11 used, solid cover | 1.2 x 1.2 x 10 | `col_` boxes | Claude makes it | nothing |
| `cable_portal.glb` | Frame across Hall B. 5 used | Legs 1.2 x 0.8 x 10 and 0.8 x 0.8 x 6.4, beam 23.4 x 0.8 x 1.0 with its underside at 9 | `col_` boxes | Claude makes it | nothing |
| `env_cable_rack.glb` | Cable rack, thin cover. 36 used on both sites. Must look thin | 4 x 1.0 x 2.4, ends of 5 and 2 | `col_` boxes | Claude makes it | nothing |
| `env_cable_drum.glb` | Cable drum, solid cover. 7 used | 2.4 across, 1.2 wide | `col_` boxes | Claude makes it | nothing |
| `cable_sea_cable.glb`, `_end` | Seabed cable coming ashore. Three runs of 36 m | 0.5 across, 4 m pieces | `col_` boxes | Claude makes it | nothing |
| `cable_gutter.glb` | Lining for the cable gutter. About 38 m | 4 x 0.4 x 2.1 | `col_` boxes | Claude makes it | nothing |
| `cable_vault.glb` | Splice vault, the best loot. Floods first | 6 x 9, 1.6 deep. Roof 6.8 x 5.8 x 0.3 | `col_` boxes | Claude makes it | nothing |
| `cable_switch_room.glb` | Switch room and its cabinets. Roof you can stand on | 11.7 x 10.7, 3.2 high inside, walls 0.4 | `col_` boxes | Claude makes it | nothing |
| `cable_alcove.glb` | Loot alcove outside Hall B | 2.7 x 4.2 x 3.6 | `col_` boxes | Claude makes it | nothing |
| `cable_bridge_roof.glb` | Solid roof over the whole bridge between the halls, one separate piece. Sides stay open above the 1.0 m walls. Keeps the Lark from diving at you there. New since the first draft | 36 long, covers a deck 2.4 clear. Underside 3.0 above the deck, 6.6 above the ground | `col_` boxes | Claude makes it | nothing |
| `cable_screen.glb` | Screen on the gallery. 2 used | 2 x 0.4 x 2.4 | `col_` boxes | Claude makes it | nothing |
| `cable_lintel.glb` | Beam where Hall B's wall crosses the trench. The wall stands on nothing there today | About 4 x 0.6 x 0.6, spans a 3.0 wide trench. Its top is level with the ground | `col_` boxes | Claude makes it | nothing |
| `env_lamp_wall.glb`, `env_lamp_post.glb` | Building lamps. Steady, dim, truly neutral. No layout has lamps yet, and the engine draws 32 lights at once in all | Codex proposes | `lamp`. Also `col_` boxes | Claude makes it | nothing |
| `landmark_shore_drum.glb` | Landmark of Cable Halls: a sea cable drum on its own stand, with a far version. You can walk through under its core. 24,236 triangles, the far version 1,456 | 23.5 x 15.7 x 23 | `col_` boxes | Codex, delivered | nothing |
| `hall_*.glb`, 16 models | Pieces for the halls: winch, cable engine, switch cabinets, splice bench, test desk, pump, cable coil, lamps. The full list is in the note | 0.4 to 4.0 long | `glow` on the two lamps. Also `col_` boxes | Codex, delivered | nothing |

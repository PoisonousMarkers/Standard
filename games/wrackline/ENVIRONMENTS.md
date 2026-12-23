# The places of WRACKLINE

The Long Flats are one 900 x 900 m map with seven sites on it. Each site is laid out in Python as boxes, checked, dressed
by rules, and written as data that the game loads. Nothing is placed by hand in the game, so a layout can still change:
edit the numbers, run the build again, and the shapes, the collision and the looks follow.

    tools/env/<site>.py  -->  assets/sites/<site>.json          collision, robots, loot, lamps, exits
                              assets/models/env/site_<site>.glb what you see, in chunks of about 24 m
    tools/env/textures.py --> assets/textures/env/*              shared by everything

## Axes and heights

Metres. +X east, +Y up, +Z toward the Barrage. In a site's file x = z = 0 is its middle and y = 0 its own ground. The map's
corner is (0, 0) in the plan and (-450, -450) in the world. The bank with the Causeway is at z = 0 of the plan, the Barrage
at z = 900. World y = 0 is Pumphouse Nine's ground, the zero of the tide.

| Site | File | Plan x, z | Ground |
|---|---|---|---|
| Causeway | causeway | 450, 75 | 5 |
| Marigold lightship | marigold | 690, 215 | 3 |
| Pumphouse Nine | pumphouse | 215, 290 | 0 |
| Settling Ponds | ponds | 520, 385 | -2 |
| Cable Halls | cable-halls | 280, 520 | -4 |
| Keelyard | keelyard | 660, 590 | -6 |
| Outfall | outfall | 430, 775 | -8 |
| Things between the sites, and the Barrage | flats | 450, 450 | 0 |

## A site's file

All places are in the site's own coordinates. Everything but `name`, `ground`, `bounds` and `solids` may be missing.

```json
{
  "name": "Cable Halls",
  "ground": -4,
  "bounds": [-60, 60, -48, 48],
  "own_ground": true,
  "solids": [{"kind": "concrete", "lo": [0, 0, 0], "hi": [2, 1.2, 0.6]}],
  "ramps": [{"kind": "ramp", "lo": [-11, -2, 41], "hi": [-8, 0, 48], "axis": "z", "from": -1.6, "to": 0}],
  "turned": [{"kind": "concrete", "at": [0, 0.6, 0], "size": [2, 1.2, 0.6], "yaw": 30}],
  "models": ["models/env/site_cable-halls.glb"],
  "props": [{"model": "models/env/env_drum.glb", "at": [25, 0, -10], "yaw": 90}],
  "lamps": [{"at": [0, 5, 0], "color": [1, 1, 1], "intensity": 6, "radius": 14, "down": true}],
  "rooms": [{"name": "Hall A", "lo": [-44, 0, -32], "hi": [-20, 10, 32]}],
  "posts": [{"id": "cable halls drover", "kind": "Drover", "at": [5, 0, -15.5], "yaw": -60, "route": [[5, 0, -15.5]]}],
  "loot": [{"piece": "loot_case", "at": [0, 0, 0], "yaw": 0, "tier": 2, "label": "optics"}],
  "things": [{"item": "bandage", "count": 2, "at": [0, 0, 0]}],
  "exits": [{"kind": "Hatch", "name": "Service hatch", "at": [-42, 0, -30], "board": [-42, 0, -30]}],
  "shots": [{"name": "yard", "eye": [6, 2.2, 40], "look": [0, 2, -10], "fov": 60, "minute": 8}]
}
```

- `own_ground`: the site brings its own ground as solids of kind `ground`, with holes for trenches. The terrain has to be
  lowered under it, from 2 m inside `bounds`. Without it the terrain is the ground.
- `kind`: `ground`, `concrete`, `roof`, `walk`, `hull`, `small` and `ramp` stop everything. `thin` (racks, rails, sheet)
  stops bodies and ordinary rounds but not the rail gun.
- `ramps`: the top runs from height `from` at the low end of `axis` to `to` at its high end. `lo[1]` is the underside.
- `yaw` is in degrees, counterclockwise from above, 0 facing -Z. A post without a route stands still. A Lark's `at` is in the air.
- A model's parts are placed as they are at the site's origin. Its material names say what they are: see `kit.py`.
- `lamps` are steady, dim, neutral white. The engine lights 32 at once, so the nearest ones count. `down` makes it a spot.
- `rooms` have a roof. They are for darkness, sound and tests.

## The look

Weathered, drowned concrete by the maker of the machines: heavy, sealed, chamfered 45 degree corners, thin panel gaps, no
windows. From the ground up: silt to 0.3 m, dark weed to about 3 m on big walls and 1.5 m on loose pieces, barnacles, then
stains that thin out. Walls stay darker than `#8A857B`, so that the off-white machines stand out. Never amber, red or blue
(they mean weak point, enemy and player), no hazard stripes, no radiation signs, no people or army marks. Solid cover has
to look thick and thin cover thin.

Heights: up to 0.4 m is walked over; not 0.4 to 0.6; low cover 1.2; 1.2 to 2.2 is a slow climb; not 2.2 to 2.4; high cover 2.5.
Decoration that has no collision must not look climbable and must not stick out more than 0.15 m below 2.5 m.

Still stand-ins, on hold: the ways out, hanging cables, tip-over crates and exit signs.

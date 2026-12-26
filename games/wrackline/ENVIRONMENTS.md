# The places of WRACKLINE

The Long Flats are one 900 x 900 m map with seven sites on it. Each site is laid out in Python as boxes, checked, dressed
by rules, and written as data that the game loads. Nothing is placed by hand in the game, so a layout can still change:
edit the numbers, run the build again, and the shapes, the collision and the looks follow.

    tools/env/<site>.py  -->  assets/sites/<site>.json          collision, robots, loot, lamps, exits
                              assets/models/env/site_<site>.glb what you see, in chunks of about 24 m
    tools/env/textures.py --> assets/textures/env/*              shared by everything

The open ground has two pictures per layer: `<layer>_t.png` is colour with height in the alpha, `<layer>_tn.png` the normal
with roughness in the alpha. Where layers meet, the height decides, so water fills the hollows of the ripples first.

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
  "loot": [{"piece": "sealed_case", "at": [0, 0, 0], "yaw": 0, "tier": 2, "label": "optics", "supply": true}],
  "things": [{"item": "bandage", "count": 2, "at": [0, 0, 0]}],
  "exits": [{"kind": "Hatch", "name": "Service hatch", "at": [-42, 0, -30], "board": [-42, 0, -30]}],
  "shots": [{"name": "yard", "eye": [6, 2.2, 40], "look": [0, 2, -10], "fov": 60, "minute": 8}]
}
```

- `own_ground`: the site brings its own ground as solids of kind `ground`, with holes for trenches. The terrain has to be
  lowered under it, from 2 m inside `bounds`. Without it the terrain is the ground.
- `holds_places` (only in `flats.json`): `flats.height` and `flats.layers.png` already have every site in them, so the game
  lowers nothing. `tools/env/seams.py` writes them that way: the flats run on through a site, sand lies over the rims of its
  floors in uneven lines, and the land is out of the way under trenches and covered ducts. A site then draws only its cast
  floors and roads, no silt or sand of its own; low heaps on open ground are left out, and drifts end in a `rim`, a strip
  whose picture thins out in grains. After a site's floors or cuts have changed, build that site and then `flats`.
- `kind`: `ground`, `concrete`, `roof`, `walk`, `hull`, `small` and `ramp` stop everything. `thin` (racks, rails, sheet)
  stops bodies and ordinary rounds but not the rail gun.
- `ramps`: the top runs from height `from` at the low end of `axis` to `to` at its high end. `lo[1]` is the underside.
- `yaw` is in degrees, counterclockwise from above, 0 facing -Z. A post without a route stands still. A Lark's `at` is in the air.
- `loot`: `piece` is a kind of `assets/data/containers.json`, at any `yaw`. `at` is on the floor, also under one that hangs on
  a wall. `supply`: only some of these are there in a raid; the others always are. The dice go by the order, so keep it.
- A model's parts are placed as they are at the site's origin. Its material names say what they are: see `kit.py`.
- `start` (`{"at", "yaw"}`, the Causeway has it) is where a raid begins. A skip exit also has `winch`, where its winch stands.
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

Still on hold: hanging cables, tip-over crates and exit signs.

## The tools

Run with a Python that has NumPy, Pillow and SciPy; `preview.py` also needs `bpy`.

    python tools/env/build.py cable-halls        writes the site's file and its model
    python tools/env/check.py cable-halls        route times, where each machine fits, sight lines, traps, reachable loot
    python tools/env/containers_check.py         does every container stand right: wall behind it, room before it (all sites; exit 0)
    python tools/env/containers_put.py ponds     writes only the containers of a layout into its file, when nothing else has changed
    python tools/env/containers_plan.py ponds    one picture of a site's containers from above, each with what is round it
    python tools/env/preview.py cable-halls      quick pictures of the file's `shots`, in build/env-preview

The real pictures come from the game, many in one run. That is much faster than one run each, and one run needs up to
3 GB, so don't start several at once:

    SD_GPU_DRIVER=vulkan xvfb-run -a -s "-screen 0 1600x1000x24" build/render/bin/wrackline --hidden \
        --site-shot "cable-halls:drum,flats:road to the dam" --screenshot out/

- Names are separated by commas and may have spaces. `cable-halls` is all of that site's pictures, `all` every one there
  is. A wrong name lists them. They are taken in the order of their `minute`.
- With several, or a folder with `/` at its end, they are called `cable-halls_drum.png`, `flats_road-to-the-dam.png`. One
  alone can also go to a file: `--screenshot drum.png`. `--size 1280 720` makes them smaller.
- The log has the draw calls and triangles of each.

- `place.py`: `Site`, the layout as data. A site is a module with `layout()`, and `extras(site, mesh)` for what it alone has.
- `kit.py`: `Mesh`, the shapes (chamfered box, prism, tube, lathe, panelled wall, weed, drift, rubble) and the GLB.
- `dress.py`: `LOOKS`, how each named piece is drawn. A site adds its own with `@look("name")` in its own module.
- `props.py`: `put(site, "prop_valve", x, z, yaw)` stands a ready-made model and turns its `col_` boxes into solids. `SOLID`
  lists the models that stop the rail gun.
- `pieces.py`: cover with a history (broken, sunk, stacked), shelters, chains, and `stand`, a ready-made model in a drift.
- `cable_halls.py` is the example to follow.

Parts are named `c<x>_<z>_<material>` by 24 m chunk; those that begin with `n` are small things, hidden beyond 60 m. A site
stays under about 150 000 triangles, near ones included.

What the game does with a model on the way in (`src/SiteMesh.h`), so that the files can stay as they are:

- Every part would be a draw call in every pass. Parts of the same material and look are joined into pieces of 60 m, 48 m
  for the small things (`n`) and 100 m for the land between the sites. So a part's place in the name does not matter, its
  material does: a new material costs a call for each piece it is in.
- Shadow maps know no materials, so they get one plain mesh of all that casts a shadow for each 24 m (land: 50 m).
- Props are not joined with one another. Give a big one a coarse `<name>_far.glb` next to it, and it is drawn in its place
  beyond 150 m, by its name alone. The game makes coarser versions of its own: for props from 35 and 100 m, for the sites'
  pieces from 70 m, for machines from 40 and 110 m. Loot furniture is hidden beyond 110 m. Ordinary props switch as a whole, including the shadow.
  The versions share their combined bounds. A metre of leeway keeps a step back from immediately undoing the switch.
  With a 60 degree vertical field of view, props with a distant model disappear beyond about 125 times the box diagonal,
  others beyond about 83 times, with a minimum reach of 60 m. Buildings and backdrops switch by part.
- In the coarse meshes for sites and props, a triangle covering at least four grid squares keeps all its corners,
  including copies at texture seams. This keeps thin beams from collapsing into lines. A smaller fitting may still disappear.

### The machines' ways

Finding where machines can walk on the whole map takes about 10 s. The result comes with the game, in
`assets/sites/ways` (three files, 12 MB): one for each size of machine, called by a sum over all that they depend on
(`flats.height`, and the `solids`, `ramps`, `turned` and `loot` of every site). After a change of those they are of no use,
the game says so in its log and bakes its own at the first start, into the player's folder. So before a release, and
whenever the map has settled, build the game and then

    build/render/bin/wrackline --bake-ways games/wrackline/assets/sites/ways

which needs no screen and takes the old ones away. The tests warn when that has been forgotten.

### Playing it through

    SD_GPU_DRIVER=vulkan xvfb-run -a build/render/bin/wrackline --flats --selftest --hidden --size 480 270 [--screenshot out/]

walks from the causeway to Cable Halls, opens a case, is seen by a machine, saves and goes on, walks to the nearest skip and
leaves with it; then it uses every other way out in `exits` once, from some steps away. It says where it got stuck. The
tests (`wrackline_tests -tc="flats:*"`) put somebody down every 2.5 m on every floor of every site, and walk to every site
and way out.

## The land between the sites

`tools/env/flats.py` writes `assets/sites/flats.json` like a site (its middle is the map's middle, ground 0) and also:

- `assets/sites/flats.height`: 1025 x 1025 little-endian uint16, z rows from the bank to the Barrage, x from left to right,
  over the full 900 m. Height in metres = -16 + value / 65535 * 32. Under a site with `own_ground` it is NOT lowered
  unless `flats.json` says `holds_places`: otherwise the game does that, from 2 m inside `bounds`.
- `assets/sites/flats.layers.png`: 1025 x 1025 RGBA, how much there is of sand, silt, deep and road (the textures' names).
- `assets/sites/flats.hard.png`: 3600 x 3600, one bit, white where the ground is concrete, steel or road. `tools/env/ground.py`
  reads it out of the sites' models: run it again after a site or the land has changed. Marks, dust and footsteps go by it.

## The ways out

The real models are being made elsewhere and come as separate files; until then the game shows plain stand-ins of the same
size. A site only says where they are, in `exits`; keep these spaces clear.

| Kind | Size, x by z by y | |
|---|---|---|
| Gate | 5.4 x 1.0 x 5.0 | opening 4.0 x 4.2, the arch only |
| Skip | floor 2.2 x 2.2, roof 2.3 x 2.3 with its top at 2.46 | hangs on a cable 15 m over the ground you board from. The cable runs along the car's z. Call post 0.35 x 0.35 x 1.5, winch 1.6 x 1.0 x 1.2. The pylon (18 m, one blue band), its foot, the cable and the clip are ours |
| Bell buoy | 1.2 across, 2.55 above and 0.2 below the water | |
| Boat | 2.32 x 5.12, sides 0.6, mast 3.2 | |
| Hatch | plate 2.4 x 2.4 x 0.12, lid 1.5, post 3 m high at x +1.6 | on level concrete |

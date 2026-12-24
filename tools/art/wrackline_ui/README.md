# Pictures of WRACKLINE's menus

Everything in `games/wrackline/assets/ui` comes from here. No picture is drawn by hand, so all of it can be made again.

| Script | Makes | Needs |
| --- | --- | --- |
| `signs.py --out ../../../games/wrackline/assets/ui` | the white signs and the fades | Pillow |
| `fittings.py --out ../../../games/wrackline/assets/ui` | plates, panels, frames, slots, bolts, hoses, lamps, and what lies on them: wear, cracks, salt, mist, a sea chart | numpy, Pillow |
| `paper.py --out ../../../games/wrackline/assets/ui/paper` | what lies on the sheets of the Ledger page: grain, creases, a ring from a mug, a torn edge | numpy, Pillow |
| `items.py --out <ui>/items --astra <folder> --parts <folder>` | `icon_<item id>.png`, 256 px, one for each item of `items.json` | `pip install bpy` (5.1) |
| `scenes.py --out <ui>/scenes --astra <folder>` | the Flats, High Staithe, the pack under water (`sunk`), traders and workshops, and `figure.png`, the player cut out | the same |
| `endings.py --out <ui>/scenes --astra <folder>` | the three endings of the story, `end_nil`, `end_town` and `end_owner`, with the models of `scenes.py` and the people of the town | the same |
| `hud.py --out <ui>/hud` | what all of the display in a raid is made of: graphite plates and beds, ceramic, the shells, key caps, the wedge | numpy, Pillow |
| `hud_top.py --out <ui>/hud` | the top: the clock, the compass, the mount for a map's own instrument and the Flats' tide board | the same |
| `hud_body.py --out <ui>/hud` | lower left: the eight-sided shell for health and breath, the vest's plates | the same |
| `hud_gear.py --out <ui>/hud` | lower right: the rounds in a magazine, the gadget tiles | the same |
| `hud_gear.py --out <ui>/hud --guns [gaff,sprat]` | the guns seen flat from their left, all of them or those named, from the pieces in `games/wrackline/tools/guns` | `pip install bpy` (5.1) |
| `hud_aim.py --out <ui>` | around the aim: a sign for each machine (`signs/robot_*`), the wedge for where you were hurt from, the dark that closes in | numpy, Pillow |
| `hud_hint.py --out <ui>/hud` | the mouse on a key cap, whole or with one button filled | the same |

`--astra` is the unpacked `First-Set-v01` (ten finished icons are copied from it, and its models stand in the scenes).
`sunk` also needs `loot_lost_pack.glb`, from the folder `PLAYER` in `scenes.py`.
`<ui>` is `games/wrackline/assets/ui`. The `hud*.py` scripts, but for `hud_hint.py`, take `--only a,b` for single pictures; all they make is twice as large as the game
draws it at 1080 lines. What moves is drawn by the game (`Hud*.cpp`), which has the same sizes: a change here needs one there.
Look at the result with `wrackline --hud N` (the list is at the top of `HudStage.cpp`).
`--parts` is a folder with a model for each gun part, `<id>.glb`. `--only a,b` makes just those, `scenes.py --quick` a rough
version. All scenes take about twenty minutes on four processor cores.

The parts of `fittings.py` are lit from the upper left, all by the same lamp. The comment at each one says how wide its border is
when it is stretched; the same number is in `ItemUi.cpp` or `Fittings.cpp`.

What has no finished model is built from simple shapes in `items.py` and is a stand-in. When a finished picture comes, put it
in `assets/ui/items` under the same name; when a finished model comes, load it in `items.py` as the Halyard is.

Colours: amber only for weak points, red for what is hostile, blue for the player and the ways out. No faces, no
camouflage, no hazard stripes. High Staithe has no amber lamps.

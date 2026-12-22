# Pictures of WRACKLINE's menus

Everything in `games/wrackline/assets/ui` comes from here. No picture is drawn by hand, so all of it can be made again.

| Script | Makes | Needs |
| --- | --- | --- |
| `plates.py --out ../../../games/wrackline/assets/ui` | plates, panels, slots and the white signs | Pillow |
| `items.py --out <ui>/items --astra <folder> --parts <folder>` | `icon_<item id>.png`, 256 px, one for each item of `items.json` | `pip install bpy` (5.1) |
| `scenes.py --out <ui>/scenes --astra <folder>` | the Flats, High Staithe, traders and workshops | the same |

`--astra` is the unpacked `First-Set-v01` (ten finished icons are copied from it, and its models stand in the scenes).
`--parts` is a folder with a model for each gun part, `<id>.glb`. `--only a,b` makes just those, `scenes.py --quick` a rough
version. All scenes take about twenty minutes on four processor cores.

What has no finished model is built from simple shapes in `items.py` and is a stand-in. When a finished picture comes, put it
in `assets/ui/items` under the same name; when a finished model comes, load it in `items.py` as the Halyard is.

Colours: amber only for weak points, red for what is hostile, blue for the player and the ways out. No faces, no
camouflage, no hazard stripes. High Staithe has no amber lamps.

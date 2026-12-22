# Hollow Orchard model generator

Every 3D model for Hollow Orchard is built from code with Blender's Python module (`bpy`), in the
Painted storybook style chosen in the GDD: soft painted textures baked into one base-colour atlas per
model, warm golden-hour previews. Made things are painted a little too evenly; real things (Burr,
the crooked seedling) keep loose, visible strokes.

## Run

```sh
python3 -m venv venv && venv/bin/pip install bpy pillow numpy   # bpy 5.x needs Python 3.13
venv/bin/python build.py --list                                  # every model, by group
venv/bin/python build.py --only apple_tree_spring,glove_can --out out --samples 48 --res 800
venv/bin/python rig_burr.py --out out                            # Burr's armature and clips (needs burr_stand)
venv/bin/python sheet.py sheet.png out/previews/*.png            # contact sheet for review
```

`build.py` writes `out/models/<name>.glb`, `out/previews/<name>.png`, `out/textures/` and
`out/manifest.json` (size in metres, triangle count, materials, note). `--no-render` skips previews.

## Conventions

- Metres, glTF Y up, the front faces +Z, origin at the base centre. Textures are embedded in the GLB.
- Base colour only (plus emission for the lantern); the engine's loader reads no vertex colours, so
  all colour lives in the baked atlas. Leaves and blossoms are two-sided geometry, because the
  renderer culls back faces.
- Gloves: origin at the wrist, fingers toward -Z. Both grips close round a handle whose axis runs
  along +Y through (-0.032, 0, -0.100).

## Files

| File | What it builds |
|------|----------------|
| `common.py` | scene, primitives, joins, export, the golden-hour preview stage |
| `paint.py` | painted material recipes and the atlas bake |
| `flora.py` | apple trees per season, the tell tree, Old Grove apple, pear, sapling, crooked seedling, and game pieces (trunk, leaf clusters, blossom, apple, pear) |
| `fauna.py` | deer, hare, fox, rook, songbird, bees, each with tell and reveal variants; Burr sitting, standing and lying |
| `rig_burr.py` | Burr's 26-joint rig with walk, trot, sit, lie and idle clips |
| `tools.py` | shears, watering can, saw, spade, grafting knife, wheelbarrow, ladder, lantern, bird net |
| `props.py` | keeper's house, walls, gates, bee wall, rail cart, crates, cider press, sluice, Mabry's grave |
| `hands.py` | the first-person olive work glove, can and shears grips |
| `manifest.json` | the manifest of the current set of 59 models |

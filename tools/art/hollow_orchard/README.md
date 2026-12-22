# Hollow Orchard model generator

Every 3D model for Hollow Orchard is built from code with Blender's Python module (`bpy`), in the
Painted storybook style chosen in the GDD: soft painted textures baked into one base-colour atlas per
model, warm golden-hour previews. Made things are painted a little too evenly; real things (Burr,
the crooked seedling) keep loose, visible strokes.

## Run

```sh
python3 -m venv venv && venv/bin/pip install bpy pillow numpy scikit-image meshoptimizer   # bpy 5.x needs Python 3.13
venv/bin/python build.py --list                                  # every model, by group
venv/bin/python build.py --only apple_tree_spring,glove_can --out out --samples 48 --res 800
venv/bin/python rig_burr.py --out out                            # Burr's armature and clips (needs burr_stand)
venv/bin/python sheet.py sheet.png out/previews/*.png            # contact sheet for review

# distance models: draw the plants again with simpler leaves and flowers, then reduce the rest
venv/bin/python build.py --only pear_tree --out out/detail1 --detail 1 --no-render
venv/bin/python build.py --only pear_tree --out out/detail2 --detail 2 --no-render
venv/bin/python lods.py out pear_tree                            # out/models/lod/<name>_lod1.glb, _lod2.glb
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
- `glove_shears` is modelled with its wrist bent back 38 degrees, so its cuff leaves along
  (0, -0.616, 0.788); `glove_can`'s cuff leaves along +Z. `arm_sleeve` starts at the wrist and runs
  0.65 m along +Z, inside the cuff. The game lines the three up by these directions.
- Leaf clusters have their origin on the branch tip they hang from.

## Files

| File | What it builds |
|------|----------------|
| `common.py` | scene, primitives, joins, export, the golden-hour preview stage |
| `paint.py` | painted material recipes and the atlas bake |
| `bloom.py` | blossom: cupped five-petal flowers, buds, leaves and the shared petal atlas |
| `flora.py` | apple trees per season, the tell tree, Old Grove apple, pear, sapling, crooked seedling, and game pieces (trunk, leaf clusters, blossom, apple, pear) |
| `fauna.py` | deer, hare, fox, rook, songbird, bees, each with tell and reveal variants; Burr sitting, standing and lying |
| `rig_burr.py` | Burr's 26-joint rig with walk, trot, sit, lie and idle clips |
| `tools.py` | shears, watering can, saw, spade, grafting knife, wheelbarrow, ladder, lantern, bird net |
| `props.py` | keeper's house, walls, gates, bee wall, rail cart, crates, cider press, sluice, Mabry's grave |
| `hands.py` | the first-person olive work glove in its can and shears grips, and the forearm with a rolled sleeve |
| `lods.py` | distance models from the detail builds |
| `manifest.json` | the manifest of the current set of 60 models |

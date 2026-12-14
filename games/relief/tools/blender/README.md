# RELIEF art pipeline (Blender 5.x, scripted)

`python build.py [names] [--preview --preview-dir DIR] [--samples N]` with the `bpy` wheel
(`pip install bpy`, Python 3.13), or `blender -b -P build.py -- names`.

Each asset is modelled in Python (props.py, kit.py, keepers.py), given procedural aged
PBR materials (materials.py: wood, brass, iron, plaster, stone, wool, linen, skin, wax...),
baked into one atlas per asset (base color, roughness, metallic, normal, AO) and exported
to `games/relief/assets/models/<name>.glb` with embedded JPEG textures.
Conventions follow the handoff contract: metres, +Y up, front glTF -Z, same names and origins.

Status (paused 2026-12-14): rebuilt and committed: lantern, oil_can, bed, mattress, chair,
chair_clean, desk. The other props, the room kit (kit.py) and the keepers (keepers.py) are
written but not yet baked; their old blocky .glb files are still in place.
Known to-do: keeper sleeves too puffy and wrist gaps; preview framing; keepers decimate to 9k tris.

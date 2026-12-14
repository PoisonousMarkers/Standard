# RELIEF art pipeline (Blender 5.x, scripted)

`python build.py [names] [--preview --preview-dir DIR] [--samples N]` with the `bpy` wheel
(`pip install bpy`, Python 3.13), or `blender -b -P build.py -- names`.

Each asset is modelled in Python (props.py, kit.py, keepers.py), given procedural aged
PBR materials (materials.py: wood, brass, iron, plaster, stone, wool, linen, skin, wax...),
baked into one atlas per asset (base color, roughness, metallic, normal, AO) and exported
to `games/relief/assets/models/<name>.glb` with embedded JPEG textures.
Conventions follow the handoff contract: metres, +Y up, front glTF -Z, same names and origins.

Status (2026-12-14): all 27 original models rebuilt, plus a room kit:
wall_plank, wall_plaster (2 x 3), wall_stone (2 x 2.2), floor_boards, ceiling_boards (2 x 2), beam,
post, door_frame, door (hinge origin), window (+ glass node), stair, row_shelf, peg_rail, causeway,
post_lamp. Docstrings in kit.py give each piece's origin and size.
Keepers are ~8.8k tris (decimated); props stay under ~6k.

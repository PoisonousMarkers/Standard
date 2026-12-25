# Newest source of the guns and attachments (24 December 2026, 03:25 UTC)

Use this folder, not `../src` or `../attachments/src`. Files ending in `_pass2` and `_base12` are older copies.

- Guns: `guns_c.py`, all twelve, `GUNS[name][0]()` builds one. Halyard, Scupper and Bodkin are in here too.
- Attachments: `parts_halyard.py`, `parts_halyard_b.py`, `parts_scupper.py`, `parts_scupper_b.py`, `parts_bodkin.py`, with `parts_kit.py`. `PARTS[name]()` builds one, its origin at its slot. `SLOT` holds the slots on the gun.
- `kit.py` (shapes, `S.parts`), `style_c.py` and `real.py` (materials, screws, render). Materials are procedural, so they need baking.
- `sizes.json`: the game's bounds of each attachment. `BRIEF.md`: axes, tiers, limits.

Build one without rendering (needs `pip install bpy`, 5.3.1):

    import bpy, real as R, guns_c as G        # bpy first
    R.begin(); G.GUNS["gaff"][0]()
    R.S.parts    # {"body": {"objs": [...], "pivot": ..., "parent": ...}, "bolt": ...}

Blender y = game Z (muzzle at -y), z = game Y, right side = -x. Metres.

Pictures: `python render_guns.py gaff --mid|--final`, `python render_parts.py scupper_barrel_choke_3 --quick|--final [--on]`, `python render_glb.py game.glb gaff out.png` (a finished game model with the same camera and light).
`G.stencil` puts the words on; set it to a do-nothing function to leave them out.

# Gantry build scripts
Same method as `../../../tool/picker-example/README.md`, with two paint sheets. Order: `light.py`, `dense.py`, `bake.py B 2048`, `bake.py A 2048`, `fix_dark_slots.py`, `write_out.py`, `check.py gantry.glb`.
Only the pieces that differ are built: one half of the bridge, one plain leg, the leg with the ladder, one foot, one wheel. `write_out.py` mirrors or turns the rest into place.
Sheet A: left front thigh and shin, ladder shin, foot, wheel. Sheet B: ladder thigh, body, turret, lamp, core, head.
`light.py` was run again from this copy and gave the same 88,386 triangles. The dense model and the paint were not run again from the copy.

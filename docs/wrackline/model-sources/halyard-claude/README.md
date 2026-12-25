# Claude's own Halyard: stopped as a draft, 23 December 2026

Mark-Ryan stopped this work: Tripo makes the models from now on. There is no finished GLB here.

- `draft/shape.py`: the picture's Halyard rebuilt in five pieces (`body`, `bolt`, `barrel`, `sight`, `magazine`), sight raised above the gun. About 17,100 triangles. It builds.
- `draft/d_ref.png`, `draft/d_rear.png`: renders of an earlier state of that shape, with the reference's unbaked materials. shape.py changed a little afterwards and was not rendered again.
- `draft/build.py`: meant to bake the paint and write the GLB. It stops with an error while measuring the texture sheet. Baking and export have never run.
- `draft/draft.py`: the script behind the two renders. Its paths are for the cloud machine.
- `from-gun-mods/`: the 19 gun parts and `positions.md`, the places the game uses, from the gun mods thread.

Not done: baked textures, a GLB, fitting the 19 parts, anything in the game.
The reference source is `../styles/src/style_c.py`, `rifle()`. It is 0.80 m long and faces -Y with Z up.

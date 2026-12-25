# The player's other armour

`look_shapes.py` draws the approved helmet with its new back, four other helmets, and a light and a heavy set for the arms and the legs, with the kit the approved
player was drawn with. That kit is not in this repository: it is in the project's files, `art/wrackline/player-armour/src`.
Point `WRACKLINE_FIGURE` at a copy of it, and `pip install bpy numpy scipy numba pillow xatlas`.

| | |
|---|---|
| `python look_view.py helmet_runner out.png` | a quick picture of the drawing on the grey body |
| `python look_make.py helmet_runner ../../assets/models/looks` | makes `helmet_runner.glb` and its mask; some five minutes |
| `python look_make.py helmet_regular DIR`, then `python look_into_player.py DIR/helmet_regular.glb` | the regular helmet, put into the player's own model (`stage-03/wracker.glb`); its mask goes to `assets/models/looks` |
| `python look_masks.py ../../assets/models/looks` | the masks of the suit, the packs, the vests and the boots, from their own sheets |
| `python look_show.py out.png all helmet_runner arms_heavy legs_heavy` | the finished files on the player |

A mask says what the game may dye: red for plates, green for cloth, straps and soles, blue for painted marks. Make the
masks again when a sheet in `assets/models/stage-03` changes, because they are laid over it pixel by pixel.

The player is seen from behind for nearly the whole game, so every helmet needs a back that reads from there: `behind`,
`inner`, `rim`, `fins`, `tile` and `strip` in `look_shapes.py` open the shell, fill it, and lay plates and lights on it.

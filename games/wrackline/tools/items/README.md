# Loot in the look of the guns and robots

`models.py` builds twelve of the things you find (`assets/models/props/item_<id>.glb`), `icons.py` takes their pictures
(`assets/ui/items/icon_<id>.png`). Both need a Python with `bpy` 5, numpy, scipy and Pillow:

    python tools/items/models.py assets/models/props
    python tools/items/icons.py assets/models/props assets/ui/items

About a minute for each model. Baking and paint are those of `tools/containers`. White ceramic with cut corners, graphite
under it, thin black seams, small sunk screws, one engraved mark. Lit marks are pale green-white: violet is for cores,
amber for weak points, blue for the player.

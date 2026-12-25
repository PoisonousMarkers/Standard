# How the Picker's game model was made from its approved picture

The approved picture was rendered from a 3D script (`../../../reference-match/style_c_picker.py`). The same script is run twice, once at full detail and once with cheaper building blocks. The full one is only used to paint the light one, so shape and paint match the picture without any modelling by hand.

Needs Python with `bpy` 4.5 or 5 and `numpy`, `Pillow`. No graphics card is needed (Cycles on the processor). All files land beside the scripts.

1. `python3 light.py` makes `lo.blend`: the light version, split by joint, 22,048 triangles. `lowkit.py` holds the cheaper blocks (fewer sides, bevels only where they show, bolts and seams left to the paint) and removes faces nobody can see.
2. `python3 dense.py` makes `hi.blend`: the full mockup, split by the same joints.
3. `python3 bake.py 1024` for a test, `python3 bake.py 2048` for the real one (about 14 minutes on 4 cores). It lays out one paint sheet, gives most room to what is seen most, paints at double size and halves it, then calls `write_out.py`, which writes `picker.glb` with the joints of today's game model.
   Then `python3 clean_slots.py` takes specks off the slot floors behind the red tubes, where the paint ray had caught the tube's collar. This one is only for the Picker.
4. `python3 check.py picker.glb` reads the file again: joints, pieces, normals, size, movement. `python3 movement_range.py picker.glb` lists how far parts can move before they touch.

For another robot, change these: the module name and the list of parts in `light.py` and `dense.py`, and the pieces, joints and glows in `write_out.py`. In `check.py` change the name and the movement tests.

## Things that went wrong first, so you can skip them

- Wheel lugs and spokes are painted once and copied round the axle. Without that a wheel uses half the sheet and half the triangles.
- Two walls in the same place (hub inside a rim) make black nicks in the paint. Join them or delete one.
- Paint pieces apart from each other along Y, not X, because the glow depends on X.
- Faces that nobody can see are removed by shooting rays. Too few rays also remove slivers behind a gap, and those show as black nicks. The second, closer look in `cull2` prevents that.
- Hoses twist when their cross-sections are lined up with a direction the hose runs along. `square_to` picks a safe one.
- Mirror pieces, but never wheels: turn them, or the tread points the wrong way on one side.
- Fine ribs on a round drum: draw the light drum halfway between rib top and rib floor and let the paint carry the ribs (used on the Gantry).
- Give real six-sided heads only to bolts that stand out of the outline on dark parts. Painted ones look like dents there. On the pale shell painted ones are fine.
- Glowing parts: the sheet holds only their light and dark. The colour and strength are in the glow material. Amber (1, .29, .012) at 1.3, red (1, .01, .004) at .55.

## Movement

The head can turn all the way round when the `gun` joint first rises 3 cm. Without the rise the emitters touch the rear deck and the battery after about 2 degrees. Today's game model cuts into its body there too.

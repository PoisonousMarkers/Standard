# Flats pilot review

22 December 2026. Six pieces from `flats-pilot.zip` (manifest and checks included), read in the cloud against the brief and the grey layouts. Nothing in the pilot was changed, placed in a layout or loaded in the game. Updated the same day after opening the pieces in the engine's model viewer.

**Verdict: the pieces fit.** The sizes, origins and look are right for the layouts. Settle points 1 to 5 before making more. Point 1 is Claude's, the rest are Codex's.

## What I measured in the GLB files

| Piece | Size, m | Fits the brief | Triangles | Collision |
|---|---|---|---|---|
| `env_block_low` | 2 x 0.6 x 1.2 | yes | 1,860 | 1 box, exact |
| `env_block_high` | 2 x 0.8 x 2.5 | yes | 2,556 | 1 box, exact |
| `env_trench_wall` | 4 x 0.4 x 1.6 | yes | 2,892 | 1 box, exact |
| `env_duct` | 2 x 2 x 1.5 outside, 1.6 x 1.3 clear inside | yes, clear along its whole length | 2,620 | 3 boxes |
| `env_walkway` | 4 x 2.4 x 0.2 | yes | 3,816 | 1 box, exact |
| `env_hull_rib` | 4.16 x 0.84 x 6.0 | yes | 4,844 | 5 boxes, 3 of them turned |

- Origins are on the ground at the left end for pieces that snap in a row, and at the foot for the rib. The duct starts at its mouth.
- Climbable tops are flat and level. Both cover blocks reach the ground, so a Picker can't fire under them.
- No broken triangles, no flipped faces, and every piece has texture coordinates.
- No amber, red, blue or lit surfaces. Dry concrete averages about `#73726B`, darker than the `#8A857B` limit for walls.

## Settle before making more

1. **Collision boxes show up in the engine (Claude's job).** The engine doesn't recognise `col_` names, and it ignores the "masked" transparency these boxes use, so each piece is covered by a black box. All six pieces were opened in the engine's viewer and show it. With the boxes taken out, a piece looks right. Codex can keep the names as they are.
2. **Wet tops get very bright.** In the review picture the low block's top goes from about `#999A97` dry to `#DEE0E2` wet, close to the machines' off-white shells. It is mostly reflected light, so part of it may be the picture's lighting. Try a lower shine on level surfaces, or judge it again next to a Drover.
3. **Wet and dry doesn't travel with the files, and doesn't need to.** The setting works in Blender, and the GLBs hold the dry look plus the numbers for wet. The engine already has its own wetness and puddle settings on every material, on the WRACKLINE branch. So export dry, as now, and let the game add the water. Compare the two looks once, because the engine's wet surface won't match Blender's exactly.
4. **The salt crust relief is only in Blender.** No GLB has a normal map, so surfaces will look flatter in the game than on the review board. Export one shared normal map if the relief matters: tangent space, green up (OpenGL), linear.
5. **Every file carries its own copy of the shared textures.** Each GLB is 2.0 to 3.6 MB, nearly all of it the same two pictures, 1.7 MB each. For a full kit, keep the pictures as shared files beside the GLBs. The engine reads them that way: relinked copies loaded correctly, and the six GLBs went from 18.6 MB to 1.3 MB plus 3.5 MB of shared pictures. The folder layout is in section 7 of the brief.

## Smaller notes

- **Hull rib:** the cross-plates on the post look like ladder rungs, and players will try to climb it. Turn them, space them unevenly or cover them.
- **Weed line:** the dark weed fades out around 1.5 m. The brief asks for about 3 m. The pilot's lower line keeps the tall block readable, so I'd keep it on loose pieces and use the 3 m line on buildings.
- **Texture sharpness:** about 190 pixels a metre. Fine for walls and decks. Check it on low cover, which the camera sees from 2.6 m.
- **Draw cost:** 4 to 5 materials a piece. The layouts use hundreds of cover blocks, so merging the small dark parts into one material would help.
- **Missing lengths:** the layouts mostly use 4 m tall cover. Two 2 m blocks end to end work, but a single 4 m version would halve the count.

## Next pieces, once Mark-Ryan approves

`env_pad`, the canopy (two walls and a slab, used at both sites), trench corner and end, duct mouth, then the step blocks (1.2 and 2.4 m).

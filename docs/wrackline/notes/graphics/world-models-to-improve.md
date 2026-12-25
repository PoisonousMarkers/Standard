# World models that fall short beside the robots

From pictures of robots in Keelyard, Marigold, Outfall, Cable Halls and on the open sand (25 December, newest `main` plus the unmerged graphics work), and from measuring the model files.

| | Triangles for each square metre | Picture sharpness (pixels for each metre, middle value) |
|---|---|---|
| Drover, Picker | about 2,500 | 520 to 580 |
| Bulwark | 715 | 176 |
| Gantry (13 m tall) | 51 | 58 |
| Loose props | 21 to 123 | 96 to 232 |
| Site buildings (Keelyard) | 0.4 to 19 | 128 to 280 |

The large robots are not sharper than the world. They look better because their shapes are designed: panels, gaps, joints, bevelled edges. So shape comes before sharper pictures.

## Worst first

1. **Cover blocks and small bunkers** in Keelyard, Cable Halls, Outfall and on the flats (built into the `site_*` models). Plain boxes with razor-sharp edges, standing right where robots walk. They need chipped and rounded edges, broken corners with bars showing, seams, lifting eyes, and a reason to be there.
2. **Ship hull pieces and wreck walls at Marigold and Keelyard.** Red plates are flat slabs with a blurry, lumpy surface picture; ends are cut off square with no plate thickness or ribs. They need plate overlaps, frames, torn edges and a sharper picture.
3. **Pipes: `prop_pipe_straight` (41 placed), `prop_pipe_broken` (15), `prop_pipe_bend` (11).** The round shape shows corners, flanges have about 12 sides and no bolts, and rust is a blotchy print. They need more sides, bolts, wall thickness at open ends.
4. **Stacked and loose concrete: `prop_slab` (22), `prop_sinker_a` to `c` (36), `site_causeway_barrier` (11), `prop_wave_breaker` (43).** Flat faces with one picture. They need worn edges, chips, casting seams, holes, and two or three shapes of each so that copies don't show.
5. **Sheds, containers and plate stacks at Marigold, `prop_container`, `prop_container_open`.** Dark boxes without corrugation, hinges, locks or dents. The container has the blurriest picture of the props measured (96 pixels a metre).
6. **Large walls at Outfall, Cable Halls and Keelyard.** Good concrete picture, but nothing sticks out or goes in at the size of a person: no door frames, cable trays, vents, brackets, lamps or pipes at the foot.
7. **Machinery: `prop_junction_box` (7), `prop_boiler` (7), `prop_pump` (4), `prop_ship_engine` (4), `prop_valve` (7).** 1,100 to 2,900 triangles each. Listed from the files; I have not seen these close up beside a robot, except the valve.
8. **Old robot parts: `old_drover_hull` (7, 708 triangles), `old_picker` (6, 1,208), `old_gantry_wheel` (5).** The living Drover has 44,904, so the wreck does not look like the same machine. Reuse the real robots' models with rust and holes. Listed from the files, not seen close up.

## Good enough already

`relic_hauler`, `relic_pod`, chains, rippled sand, boulders (from the files), weed and barnacles.

## Not checked

Pumphouse, Ponds and Causeway beside robots, and nothing on the Windows PC. The bevel and shading work in the graphics thread will soften sharp edges in the picture, but it cannot add missing shapes.

# Long Flats inland sites

Source and existing Windows captures reviewed against `ce937f7`. Coordinates below are local metres
in X, Y, Z order. Capture names are relative to the local `build/checks` directory.

## Findings and reproduction

| Site | Evidence | Generator changes |
|---|---|---|
| Cable Halls | In `demo4/cable-halls_hall-a.png` look along the aisle at the upper ends on the right. The cables end in crescents. The old open tubes could stop 25 cm inside the rack, missing crossbars centred 8 cm inside. The five-sided cross sections floated up to 23 mm above the bars. Only the bars used the near mesh. | Close both cut ends, rest each cable on its bottom face, constrain length and drift to the frame, omit stock that would clip a post and keep the bars with the cables. Inspect Hall A and the racks along the east wall of Hall B. |
| Causeway | `demo4/refuge/shot.00136.png` shows an unsupported wall fixture below the deck at (-30, 2.7, 6.2). Its top ended at 2.94 under the 3.10 soffit. In `demo4/causeway_inside-the-refuge.png` the blankets appear suspended. Both ends of the drying line fell 5 cm short of concrete. | Seat the fixture on a steel back and bracket, add wall fastenings and peg the folds to the line. Inspect from beneath and inside the refuge. |
| Pumphouse Nine | Look up from the hall at the north gallery, Z = -10.4. Posts at X = -1.4, 6.4 and 13.2 stopped at 3.30, below the steel edge at 3.32 and the deck at 3.52. `WorldAfter/pumphouse_hall.png` shows the gallery on the right. | Add steel bearings spanning the open joint. Check from floor level looking toward (6.4, 3.4, -10.4). |
| Settling Ponds | `WorldAfter/ponds_hut.png` shows the ladder on the control hut roof. Below the projecting rim, its lower ties stopped at Z = 1.75 while the shaft ended at 1.40. | Fit longer steel feet at (50, 4.8, 1.4), clear of the projecting rim. Look from the side of the ladder. |
| All three industrial halls | In the Pumphouse hall view the bars hang at 8.4 beneath a 10 m ceiling. Other unsupported strips include the Ponds filter hall and Cable Halls galleries. Hall A's five existing hangers stopped at 9.9 below the 10 m roof. | Cap suspended light housings and attach them by paired rods to the closest spanning slab. Leave roof openings clear. Light settings are unchanged. |

## Access and remaining checks

Inspected the authored solids, openings and props around these routes. The fittings above affect visible meshes only.
The separate apron and ramp pass below changes collision and ground queries.

- Cable Halls has offset doors in the fire wall, galleries linking the halls over the yard,
  a collapsed roof over Hall B and a switch room under a standable roof. Check the view down both aisles
  and traversal from the gallery to the leaning slab, then inspect the splice vault as the tide rises.
- At the Causeway refuge, pairs of steps lead to the two opposite doors. Check both approaches,
  the gap between the bunk and stove, the roof rail silhouette and clearance under the lamp.
- At Pumphouse, check the galleries and upper control room, valve room beneath, open roof hatch
  and stairs from the cellar to the hall during the flood.
- At Ponds, check the filter hall roof break, backwash gallery stairs, basin bridges and control hut
  partition doors. The rooftop ladder is scenery.

Sampled frames 00000, 00068 and 00136 of both `demo4/halls` and `demo4/refuge`.
These show the yard approach and refuge exterior. They do not cover the rack interiors or high water.
Also reviewed `demo4/causeway_refuge.png`. The existing `demo4/fps.log` measured town.
No new frame rate, continuous motion, gameplay or regenerated mesh result is claimed here.

The combined Windows pass owns regeneration of `cable-halls`, `causeway`, `ponds` and `pumphouse`,
the geometry regressions in `games/wrackline/tools/env/test_inland.py`, site checks, captures and FPS.
Compare the same views after regeneration. Only the apron boxes below should change the site JSON.

## Trench aprons and sloping ground

At the outer ends of six trenches the art extended 1.7 m past the site. The ramp collider ended at the
boundary and the ground query switched straight to the lowered terrain. At world Z = -119.53125 outside
Pumphouse, samples X = 251 and 252 in row 376 of `flats.height` read 0x6000 (about -4 m), under a visible floor
at zero. Similar depressions occur at Settling Ponds (rows 381 and 495), Cable Halls (646) and Keelyard (614).
The old height query also returned the bottom of the trench partway up the slope.

The apron boxes now share their shape with the visible slabs, including a single merged slab over the two
neighbouring Cable Halls channels. The ground lookup covers those boxes without changing the named areas.
It interpolates ramps up to site level and leaves raised structures out.

At low water cross these site-local X/Z points in both directions, from the slope onto the sand.
Use (6.5, 40) at Pumphouse, (-3.3, ±50) at Ponds, (-10, 48) and (21, 48) at Cable Halls and
(-25.5, -50) at Keelyard. Check the shipped physics with the trench cases in `test_flats.cpp`.
Rebuild those four sites, all three navigation meshes and the chart together.

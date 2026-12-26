# Long Flats harbor review

Source baseline `ce937f7`. Positions are in local metres. The stills below are existing
`build/checks/WorldAfter` PNGs. They establish the earlier appearance. They do not show the fixes.

## Outfall

The west approach and the sightline past the two valve risers are visible in `outfall_west` and
`outfall_chamber`. Reviewed the five mouths, rear chamber and its side ramps, valve house passage,
basin training walls, roof mass, hoist walkway and covered east drain in `tools/env/outfall.py`.
The eastern drain has 1.4 m of clearance under the lids. At the cross passage into tunnel five the
pier aperture ends at local y = 0.5, matching the lid. Check this route crouched at low water and
back out through the open section at z = 9 as water rises.

| Location | Evidence from the original generator | Change |
| --- | --- | --- |
| Middle tunnel, x = -3.4, z = 15.8 | The 5 cm board had its bottom at y = 0.025. The cast ramp at this point is -0.9 × 5.8 / 7 + 0.012 = -0.734 m. The gap was about 76 cm. A nearby log started inside the west wall and extended over the same slope. | Tilted the debris to the plate, moved the log clear of the wall and lowered the other loose boards to their supports. |
| Tunnels three and five, z = 11.2 | The first wall ribs started at zero while the cast floor was already 14 cm below them. | Extended the ribs down to the sunk floor. |
| Basin exit, x = 0, z = 1 | Ten chunks and five crumbs used y = -0.3 across a 3.4 m radius. At z = -2 the ramp is at -0.6 and beyond z = 2 the apron is level at zero. | Sample the ground for each chunk and crumb and account for the cast plates. Fixed the exact z = -21 seam where the former height function returned -3.45 instead of -0.9. |

The changes affect scenery and two review cameras. There are no changes to solids, routes or tide.
From `games/wrackline`, the combined generation owner should run `python tools/env/test_outfall.py`
and `python tools/env/build.py outfall`. Check `site_outfall.glb` and the two new shots in
`assets/sites/outfall.json`. Capture `--site-shot "outfall:ramp debris"` and
`--site-shot "outfall:basin lip"`. At low water walk from the basin lip into the middle tunnel
and turn back to check floor contact and the distance at which the small pieces disappear.

## Keelyard

Reviewed `keelyard_dock` and `keelyard_gantry-ground`. The dock view shows the plank crossing, keel
blocks and upper rail against the open gate approach. The gantry wheels remain distinct against the
distant hulls. In `keelyard.py`, traced the four hold planks to the side cutouts, the bulkhead doors,
middle deck, upper bridges, hatch, roof slabs, control cabin, repair bays and gate ramp. The hold steps
leave a 1.8 m climb to the middle deck, within the default 2.2 m mantle limit. The keel crawlspace
is 1.4 m high. Still to play through both routes and check overhead clearance against the hull and
the effects of rising water. Review shots include `keelyard:keel`, `keelyard:forehold`,
`keelyard:wall top`, `keelyard:cabin` and `keelyard:bays`.

## Marigold

Reviewed `marigold_shed`. The centre post breaks the line to the back wall but the door to the plate
yard is visible. The pale line where wall caps meet the roof needs a second angle to distinguish
edge lighting from a gap. The wall and roof solids meet at y = 3.2. In `marigold.py`, traced the
scour pool, torn hold floor, stair well, bulkheads, deck house and locker climb. The locker leaves
1.9 m up to the house roof. The upper wheelhouse is a closed solid. Check the pool route below the
ship as the tide rises, both house doors, the climb past the decorative rail and the view back across
the shed roof. Review shots include `marigold:under`, `marigold:hold`, `marigold:house`,
`marigold:deck aft` and `marigold:over`.

No verified layout faults in Keelyard or Marigold from this review. All five images are static.
No gameplay, new captures, generation, tests, motion or FPS measurements in this source pass while
the shared Windows build queue was reserved.

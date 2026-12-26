# Long Flats inspection · Windows audit branch

26 December 2026. Base `ce937f7`. The three linked source reviews predate the rebuild.
This log supersedes their pending test lists. Unless qualified, evidence is local under
`build/checks/audit` in the Windows audit worktree. All jobs ran through the serial guard.
The test build included the unmodified `Footwork.cpp` from `39e63a2` via a local CMake override.
The two renderer files match Demo 7. No character code is part of this branch.

## Coverage and evidence

- [Causeway, Cable Halls, Pumphouse Nine and Settling Ponds](flats-inland.md) covers roof access,
  interior fittings, the broken roof and sightlines. The clearest existing example is the hanging
  lamp below the Causeway deck in `demo4/refuge/shot.00136.png`.
- [Marigold, Keelyard and Outfall](flats-harbor.md) records dock and ship access, the covered drain,
  walkways and the loose board 76 cm above the Outfall ramp. Keelyard also gained a walkable apron.
- [Water and access](flats-water.md) describes the Ponds door, the provisional 0.4 s delay before
  ducking under a lintel, regression cases and the original flooded camera risk.
- Across the flats, `WorldAfter/flats_walk-3.png` shows the exposed ribs of a wreck and the wet sand
  beside the channel. The horizon loses detail in the mist. Recheck the distant silhouettes against
  the sky in motion. No changes to fog, focus or terrain shading.
- Sampled `polish/approachWorldAfter` frames 25 and 135 around the shelter west of the Causeway,
  `polish/grassAfter` frames 20 and 120 along the cable at (188, -0.47, 18) and `demo4/tracks` frames
  25 and 135 at the Causeway. These stills show ground contact and approach sightlines. They do
  not establish continuous stability. The grass view has a pale hard skyline behind the ship.
- Existing local `demo4/tugfps.log` reports 127.7 FPS average and 94.5 FPS 1% low at 1080p.
  `polish/fpsgrassFinal.log` reports 100.1 and 72.0 at 1080p. These are earlier, different routes.
  The town benchmark in `demo4/fps.log` does not measure this map.

## Motion on the open shore

Use `--site-shot "flats:growth cobbles"` near world (-188, -7.28, 380). Start farther back at
(-155, -4.3, 365), FOV 60, minute 9 and travel toward the patch. The old thinning multiplier
reached 1.175 at 56 m for a surviving 80 m cluster. A pebble 80 cm off centre could slide 14 cm
outward before sliding back as the whole mesh shrank. Zoom changed that distance too.
The fix preserves cluster scale for cobbles, shells and mussels and lowers the patch vertically
as it disappears. The new regression checks an off-centre point on tilted ground at full, half
and zero visibility. This does not address individual pebbles spanning irregular ground.
Grass keeps the existing blade transitions. Check separate boulder props on approach and retreat.

## Ground and collision

- The old alternating diagonals could move an open terrain cell centre by 24.9 cm at
  (361.67, −389.79). The survey found 109,741 centres with over 1 cm of potential error outside
  the seven site rectangles plus 2 m. This is a geometric bound, not a measurement of either sole.
  The original player's coordinates are unknown. See `survey.log`.
- Regular raster and ray tracing triangles now follow Jolt. Height queries interpolate those
  triangles and respect raised sand. A fresh independent review found the modeller still using
  bilinear placement. Fixed that too, tested a twisted cell and regenerated the open flats.
  In `delta.log` 318 prop heights moved by at most 31 mm, without horizontal movement.
  Bell buoy C height dropped 2 mm and the boarding point dropped 6 mm through the shared sampler.
  Flag for extraction verification. No vehicle or trigger code changed.
- Compared transformed visible mesh vertices with terrain and ground slabs before and after.
  None of 624 open placements had all vertices more than 25 mm clear or a highest point
  below 30 mm above terrain. This screen cannot judge partial burial or every support.
  Upper-storey furnishings, the covered Cable Halls picker and the Outfall ramp require their
  own support surfaces. See `after.log`. The generator also skips two optional relic pylons.
- At Pumphouse Nine, both ends of the Ponds trench, two Cable Halls mouths and north Keelyard,
  the visible concrete continued past the walkable surface. Added six 1.7 m ground strips.
  Rebuilt five site models, the paper chart and all three navigation files.
- `geometry.log` passed 15 tests. `focused.log` passed eight game tests and `suite.log` passed 42
  selected cases with 6,426 assertions after baking. Among 231,165 gentle and 332 steep exposed
  samples the worst draw-to-collider errors were 6.77 and 2.45 mm. 13,641 covered hits excluded.
  This checks near terrain. Stitched boundaries at distance can still differ from collision.
- All 21 planned routes in the seven `check-*.log` files had empty broken and off-route lists.
  No disconnected robot start was reported. `terrain.log` found no isolated points among 245,956
  open samples at low water. All sites, skips and bells were reachable. Median cover distance was
  6 m and the 95th percentile 17 m. The return estimate for Outfall was minute 15:14 light
  and 15:13 carrying 30 kg. These are route calculations, not full-length player runs.

## Gameplay and lighting

- At minute 9 run `--flats --raid-shot` with 203 (Pumphouse), 204 (bank walk) or 205 (rotating
  jog). See `ramp.mp4`, `bank.mp4`, `jog.mp4` and matching logs. At tick 110 the body reached
  the apron at −0.001 m and at tick 360 stood at −1.619 m over a −1.627 m ramp. No fall through.
  In `bank/shot.00180.png` the body base was 10 mm above the sampled cell. In `jog` ticks 100
  and 110 it was 32 and 17 mm above. The capsule spans adjoining slopes. No repeated lower-shin
  burial seen. Grass, motion blur and frame edges limit individual sole checks. See also
  `rocksS/shot.00132.png` and `rocksW/shot.00146.png` on the approaches to (159, 30).
- For Causeway 170 the audit base needed a temporary copy of the guide staging plus a diagnostic
  log of rejected lights. The old 33rd light had zero intensity and zero weight. No powered light
  was dropped. Hidden cargo lights now release their slots. No limit warning or obvious lighting
  loss in `fixed.mp4`. The 79 paired frames were not pixel identical. `guidefps.log` measured
  122.3 FPS average and 110.9 FPS 1% low at 1080p High over 369 frames. This comparison preceded
  the site model rebuild. Diagnostic code was removed. Other scenes can still exceed 32 lights,
  including hidden ride lights that remain enabled at zero intensity in RaidProps.

## Seven-site image review

Inspected the contact sheets for 164 named views (78 between sites) and 28 elevated views
at minutes 0, 9, 18 and 24. The named views include the Cable Halls broken roof and aisle,
Causeway refuge and strong room, Keelyard keel and holds, Marigold engine room and deck,
Outfall drain and ramp debris, Ponds gallery and bridge, and Pumphouse cellar and gallery.
See sheet_sites_0.jpg through sheet_sites_8.jpg and sheet_roofs_0.jpg through sheet_roofs_1.jpg.
The broader sweep still logged a 34-light frame. The 170 diagnosis applies only to that route.
The local audit build omitted licensed audio. The missing sound warnings are expected.

Cobbles, grass and the Outfall ramp each have a separate approach clip. Frame 84 shows
the stones beside the wall, the grass under the cable and the board on the tunnel floor.
These samples cover selected sightlines and detail distances. Fog obscures some distant
silhouettes. The pictures and route checks do not establish collision at every perch, continuous
LOD behaviour at every zoom, or every possible swim out of the other flooded buildings.

## Final Windows checks

With code through `4b7610a`, both [store replays](flats-water.md) cleared the opening.
See `ebb/shot.00320.png` and `high/shot.00317.png`. At tick 450 on the ebb, the swimmer was
at z −57.65 and y 0.68 under a 1.968 m sea. The camera had risen to 2.55 m outside.
The focused engine executable ran test_terrain.cpp with the normal test main and passed
all 24 cases and 396,478 assertions. See `engine.log`.

The final `--bench-flats` measured 125.83 FPS overall across 1,680 frames at 1920 × 1080
High on an RTX 4060 with Direct3D 12. Of the seven sites, Outfall had the highest mean
frame time at 10.01 ms. Cable Halls had the slowest site frame at 15.15 ms. The fight
recorded one hitch, with a worst frame of 15.48 ms. See `bench.txt` for the ten stops.
This is the audit build without the licensed audio or the rest of the demo integration.

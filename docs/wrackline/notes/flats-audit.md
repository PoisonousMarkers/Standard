# Long Flats inspection · Windows audit branch

Base `ce937f7`. This is a source review with older captures. The shared machine is reserved through
the Demo 5 launch. No new builds, tests, captures, speed checks, asset generation or bakes have run.
The five site models still show the old geometry. Keep this branch out of the demo pending verification.

## Coverage and evidence

- [Causeway, Cable Halls, Pumphouse Nine and Settling Ponds](flats-inland.md) covers roof access,
  interior fittings, the broken roof and sightlines. The clearest existing example is the hanging
  lamp below the Causeway deck in `demo4/refuge/shot.00136.png`.
- [Marigold, Keelyard and Outfall](flats-harbor.md) records dock and ship access, the covered drain,
  walkways and the loose board 76 cm above the Outfall ramp. No changes to the first two sites.
- [Water and access](flats-water.md) describes the Ponds door, the provisional 0.4 s delay before
  ducking under a lintel, regression cases and the unresolved flooded camera risk.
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

## After queue release

Use the audit worktree and its local `build/flats-check.ps1` through the shared serial guard.
It runs geometry tests and `flats.py check` for elevations, roads, cover and routes, then regenerates
Cable Halls, Causeway, Ponds, Pumphouse and Outfall in separate Python processes. Confirm that only
the five site GLBs and two Outfall camera entries change. No changes to collision boxes, ramps,
loot or height samples are expected. If solids change, inspect the cause before baking ways and
regenerating the paper chart. The cameras do not enter the navigation fingerprint.

The script configures Windows, builds the game and tests, runs the WRACKLINE unit suite, takes
the named site views and seven elevated views at minutes 0, 9, 18 and 24, then captures three
approaches and measures the ten benchmark stops. Inspect the outputs under `build/checks/audit`.
Also replay the flooded Ponds exit, the roof and interior routes in the linked notes and the
return traversal at low and rising water. Record results and any remaining failures here.
Extraction objects, vehicles and animations are owned separately.

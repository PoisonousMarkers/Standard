# Containers instead of chests: paused 23 December, 15:05 UTC

Paused because only five jobs run at a time now. Third in the line of waiting jobs. No helpers are running.

**Branch** `wrackline-containers`, commit `51cff31c`, in `containers.bundle` (needs common base 12, `cc55ed55`). Not pushed.
This is a rough version: every container is still drawn as plain boxes. Don't put it in a common base yet.

## What works
- Twelve kinds in `containers.json`: sealed case, wooden crate, stores box, cargo box, crew locker, switch cabinet,
  tool drawers, chart drawers, steel drum, wall box, medicine cabinet, ship's safe. Each opens its own way
  (lid, door, drawer, lever) with one press and about a second. What turns up lies in it.
- All 132 places in the seven sites and the open flats have a kind that fits (`plan_<site>.jpg`). What they give is unchanged.
- The only sign that something can be searched is a small pale tag, which is gone once it is opened. No glowing chest.
- `Opening.h` is what the movement thread reads for the hands. Three `stand` distances went up since the first version:
  cargo box 1.1, wall box 0.80, medicine cabinet 0.78.

## Checked
- Whole suite at `9cb2d2d5`: 943 of 943 passed, 9 skipped. After the new machine paths (`51cff31c`): 56 of 56 for flats, sites, containers, cases.
- Self-tests loot, raid, game, home, storage at `9cb2d2d5`, flats at `51cff31c`: passed.
- `tools/env/containers_check.py`: 132 places, none wrong.

## Next
1. The models. Plan: `tools/containers/` on top of `tools/guns/{kit,real,export_guns}.py`: hollow inside, worn paint, wood, rust,
   baked colour, normal and roughness pictures; meshes named "body", the parts, "seal" (and "lamp" on the sealed case); a shelf or bed
   of packing at the lower edge of `inside`. The sealed case dark graphite, not white, so it isn't taken for a robot. References are here.
2. One sheet of all twelve for Mark-Ryan.
3. Look at them in the game by day, at night and in dark halls; the tag's glint; next to the Locker robot (wheels, white shell, amber core).
4. Opening sounds for wood, sheet steel, drawer, drum and safe (the hook is there; today all use the case's sounds).
5. A fresh critic, a second pass, final pictures, whole suite, hand it to the demo thread.
- Known: the two places in the ponds' hopper lie under a layer of mud of the site's model.

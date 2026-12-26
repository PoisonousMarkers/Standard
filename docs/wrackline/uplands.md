# Uplands design and review notes

This page contains puzzle solutions. Keep the route and solution details off the player HUD.

## Design references

- Julien Hantz describes building alternate paths through Deus Ex levels in [Making Games](https://s3-eu-west-1.amazonaws.com/editor.production.pressmatrix.com/emags/211203/pdfs/original/fe919d53-2941-4a70-a8bc-a7e87800ab68.pdf#page=23).
  The lab has a service entrance and a return path between levels. The mill's crossover connects the
  stairs to the existing ramps. Both buildings keep a short route to the main raid hardware.
- The Outer Wilds developers discuss guiding exploration through curiosity in
  [Sparking Curiosity](https://www.gdcvault.com/play/1027368/Independent-Games-Summit-Sparking-Curiosity).
  We repeat shapes at the clue and the machine, so an observation in one room gives meaning to another.
  Players can change their minds without spending keys, ammunition or a limited number of tries.
- Embark discusses loot in locked rooms in [ARC Raiders patch 1.22.0](https://arcraiders.com/news/patch-notes-1-22-0).
  Here each solved circuit always gives one defined tier-three part. Time, noise and the space needed
  to get a bulky barrel home are the costs of the detour.

## Solo checks

At Field Lab, compare the two banks of jars beside the drawer with the marks on the two selectors.
The single stripe corresponds to two jars and the double stripe to three. The dial and slider each
cycle through three stops. Either order works. Try wrapping past the desired setting and recovering.
The drawer light should come on only for the matching pair and go dark once the magnified rifle sight
is released. Leave the item on the ground and reload before collecting it.

At Rolling Mill, follow the marked intake pipe to the return wheel on the upper level. Opening the
return under incoming pressure charges the press. Opening it first leaves a vent path. With the intake
open, close and reopen the return to recover. Try interrupting the press, then complete the stroke.
Listen for the impact and check the long rifle barrel on the floor. It cannot fit in the dry pouch.

Both circuits lock after dispensing. The main archive and relay still operate independently. Try each of the five exits
before visiting either terminal. Repeat after operating the relay and archive in either order.
Check a fresh raid and a Long Flats return. The new controls should have no effect on the tide.

## Reproduction

Use the [game README](../../games/wrackline/README.md) for the rebuild order and both camera passes.
The focused doctest filter is `--test-case=uplands:*,work:*`. For each motion inspect acquisition,
contact under load, release, and the parked state. Check that gun hands release before taking a grip,
that the wheel rims stay between the palms, and that the cartridge slides clear before rising.

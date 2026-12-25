# Make every raid play differently: where this stands

23 December 2026. Paused on Mark-Ryan's word (fewer jobs at once) before any game code was written. There is no branch to
hand over yet. Start: common base 12, cc55ed55. Nothing below is built or tested; it is a plan, and the choices in it are Claude's.

## What base 12 does now (read in the code, not played)
- The real game's raids are on the real Flats (`RaidScene::makeSim`), no longer on the grey strip. The gap list was written before that.
- The machines are the `posts` in `assets/sites/*.json`: the same ones, on the same rounds, in every raid.
- The Ponds hatch key always lies in the same place, and the Cable Halls key too (`FlatsLand::things`). So do all loose things.
- Always the same nine ways out: gate, skips A to C, buoys A to C, two hatches.
- What does change with the seed: which supply cases stand there (3 to 5 a site) and what is in them. The weather changes with the raid's number.
- No events. Weather is for the eye only: machines see and hear the same in it.
- `Campaign::raidSeed()` already gives one seed for each raid of a game, and it stays the same when you load.

## Plan
1. `RaidDeal` (new file): everything that differs, dealt once from the seed, as plain data, and kept whole in the checkpoint, so
   that a saved raid goes on as it was even after a data file changes. A checkpoint without one is the fixed raid of today.
2. A pool of hand-placed candidates for the Flats in one data file: more rounds for each kind of machine, places for the keys and
   loose things, more buoys and hatches, roads for a convoy. The deal picks from them; nothing stands at a random point.
3. Each raid has a busy site (more machines, better loot) and quiet ones, within a fixed total of danger. A line on the radio says
   which at the start. Nothing on the ground near where you start.
4. Ways out: often one skip is out of order, three of about six buoys, one or two of about four hatches. What is shut is shown as
   shut from the first second. The key's site is named in the list of ways out.
5. Two or three events a raid, announced beforehand: squall (machines see and hear less), fog bank (they see less), convoy with
   cargo, a load fallen from the ropeway, a search flight of Larks, a test car at a skip.
6. Go-out page and Radio room read the same deal, so the forecast is never wrong.

## Hooks it needs in other people's files
- `RaidGame` and `Sim`: other posts, exits and things than the ground's own. The branch of the first raids (`wrackline-first-raids.bundle`)
  has `RaidGame::plan`, `Sim::plan` and `Loot::putCase` for the same; use those names. With a teaching raid the deal is off.
- `Robot`: one call to drive in a column, one to be given another home and round. Nothing about how a machine thinks or fights.
- `Raid`: a way out can be shut, and a car can come without a call. `SkyClock`: how much storm or fog there is.
- New case places must stay off the machines' ways, or the ways have to be baked again (`--bake-ways`).

## Tests to write
Same seed, same raid; save and go on in the middle of each event; thousands of seeds for fairness (total danger, start is safe, a way out
in reach of every site, the key can be reached before the water, rounds lie on the navmesh); two raids in a row differ.

## References looked at
- ARC Raiders' map conditions: more danger comes with more loot, or with fewer ways out. https://allthings.how/arc-raiders/map/map-conditions/
- Valve on Left 4 Dead: people place many candidates, the game picks a few; warn before a big threat; many possible events, few in one go.
  https://cdn.fastly.steamstatic.com/apps/valve/2009/GDC2009_ReplayableCooperativeGameDesign_Left4Dead.pdf

## To go on
Fetch, in this order: `wrackline-stage-03`, `wrackline-stage-03-v3` (art/wrackline/movement-test/build), base 11, base 12. On a fresh Linux
container install the X11 and Wayland dev packages first (libxcursor-dev and the rest), else SDL does not configure.
`map-of-base-12.png` shows the sites, today's rounds and ways out; the script beside it draws it, run in `games/wrackline`.

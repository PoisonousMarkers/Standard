# WRACKLINE environment: where things stand

22 December 2026, updated after Codex's review of the first archive. Everything here is grey layout and planning. Nothing has been dressed, mass-produced or put in the game. No repository changes were made.

## Done, and where

| What | Where |
|---|---|
| Boards for the Flats, Cable Halls and Keelyard | [Figma, page "Environment layouts"]((Figma file, copied to `docs/wrackline/design`)) |
| 3D layouts at true scale (GLB) | `layouts/out/layout_the-flats.glb`, `layout_cable-halls.glb`, `layout_keelyard.glb` |
| Plans (SVG) and grey pictures (PNG) | `layouts/out/` |
| Layout data, build scripts and check results | `layouts/src/` |
| Brief for Codex, second version | `environment-brief.md` |
| Review of Codex's six pilot pieces | `pilot-review.md` |
| Copy of Codex's pilot, unchanged (left out of the archives, because Codex has the original) | `codex-pilot/` |
| Engine test pictures and the normal-map fix, not applied | `engine-tests/` |

## What the checks say

| Check | Cable Halls | Keelyard |
|---|---|---|
| Three routes, jogging with no fight | 24, 36, 28 s | 31, 39, 35 s |
| Low-water route starts to flood | 16:44 | 15:06 |
| Longest view indoors (aim: about 45 m) | 48 m | 34 m |
| Farthest from a roof | 12.5 m | 14.5 m, except the Gantry's ground at 28 m |
| Supply-case spots | 10 | 9 |
| Loot spots or holes you can't get out of | none | none |
| Locker lanes clear | 1 of 1 | 2 of 2 |

Cable Halls' covered route crosses the yard on an open bridge with waist-high walls and no roof, so a Lark can reach you there. Say if you want it roofed.

These are measured on the layout data, not played. Lark and Gantry movement wasn't simulated. The other five sites are only marked on the Flats map with simple blocks.

The Flats map has solid ground where the trench and other cuts go. The two site layouts are the ones to follow. The ground gets its openings when a site goes in.

## Codex's review, 22 December

Codex found the archive complete and the layouts ready for a grey play test. Its measurements match the layout data. The next layout pass, after Ryan's verdict, takes in:

- **Cable Halls bridge:** 2.4 m was meant as the clear width. The rails leave 2.2 m, so they move outward.
- **Keelyard covered route:** it floods 19 seconds after the low-water route, so the two hardly differ. They need separating.
- **Barge underside:** 1.4 m leaves 0.1 m to spare. It stays until it is played.
- **Extra pieces:** 4 m tall cover (44 uses), 4 m low cover (8), walkways 3.0, 3.2 and 3.4 m wide in several lengths, 0.8 m steps, 5 x 4 and 6 x 4 m pads, and adjustable duct ends.

## Settled by Ryan, 22 December

- **Radiation is why the player is fully covered.** It changes the suit only. The places get no radiation signs, zones or props.
- **No rivals.** The game is the player against the machines. The layouts, their checks and the boards were searched for anything made for rival players, and there is nothing: no rival starts, routes, sight lines or loot. All robot starts stay. Nothing in the layouts changed.

## For Ryan to decide

1. **The tide never traps anyone on its own.** A player who leaves as the water arrives always outwalks it uphill, even with 30 kg. Recommended: let the creeks fill first and cut off the straight way home, so waiting costs you a longer walk. The alternatives are more robots late in the tide, or faster water.
2. **Do the three layouts feel right?** Codex should wait for this before dressing anything.
3. **May Codex make more pieces** once the points in `pilot-review.md` are settled?
4. **Supply cases:** 3 to 5 a site in changing places, with a steady white light. Still only a proposal.

## Blockers

- The game engine draws Codex's collision boxes as black boxes. Seen in the engine's viewer. Claude fixes that before any piece is loaded in the game. It's a small job.
- The engine shows normal maps reversed. The fault is in the shared engine, so LAMPLIT has it too. A small fix works in a test copy but isn't applied (`engine-tests/normal-map-fix.patch`). Tested with Vulkan. Direct3D uses the same shader but hasn't been run.
- PR 65 is not merged, and the Style C branch still has known failing robot tests. Both come before any layout goes in the game.

## Next, in order

1. Ryan looks at the Figma page and answers the four questions.
2. Codex settles the pilot points and adds the next pieces.
3. Claude makes the engine read the collision boxes and fixes the normal maps.
4. One walkable grey Cable Halls in the game, before any dressing.

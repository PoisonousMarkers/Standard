# Robots' looks and round 2: where things stand

23 December 2026, paused at 06:00 UTC until the joined version 4 is ready.

## For the demo: wrackline-robot-looks.bundle
Branch `wrackline-robot-looks`, commit ff205075, needs base 7 (9de83617). No rule, damage, timing or data changes.
- Lamps that show the mood from 50 m, burnt wrecks with smoke, torn mounts, tyre tracks, wheel dust: new files RobotSigns, RobotTraces, RobotMotes, RobotWounds.
- Worn surfaces for the Picker, Lark, Gantry and Bulwark (`tools/robot_surface.py`).
- `shaders/mesh.frag.hlsl`: normal maps were lit inside out in the whole game (dents as bumps). One factor in `perturbNormal()`.

Conflicts with base 8 and the movement round: only `drover.glb` and `locker.glb`. Take base 8's (Codex's finer ones).
Don't take the four other models without the shader change: their maps need it.

## Checked
- 769 of 769 unit tests passed at 50bbfe4c on base 7, Linux. The one commit after it (ff205075: weaker red light, finer soot, smaller
  bolts on the Gantry) has only been through the compiler. It has not been tested or looked at in the game.
- Three blind judges preferred the new robots to base 7 in all 10 pairs, before that last commit. Pairs, key and reasons: `pairs/`, `judges/`.
- Not checked: Codex's Locker and Drover with the burnt look, a Windows build, frame rate on a real graphics card.
  Cost: one light for each living robot within 55 m, 8 at most.

## Places against robot loot: reference-join.bundle
Branch `reference-join`, commit ffa20a8c: base 8, movement f1975653, places 7efdde43 and the robots. Six changed files were checked by the compiler;
the whole was never built, tested or run. How the clashes were solved:
- `loot.json`, `Items.h`: keep both, `labels` of the places and the new `machines` with cores.
- `Loot.h`: `piece` next to `machine` and `body`; one line of entities.
- `Loot.cpp`: `halfOf()` returns the machine's size, else `pieceKind(c.piece).half`, and is used everywhere. In `step()` the robot-loot way of
  opening stays, and the light is on only within 60 m, for wrecks with a core too. `save()` writes both sets of fields, `load()` reads both.
- One line added in `furnish()`: `if (!c.sealed) skipEmpty(c);`, so that a cabinet's empty first place isn't searched.
- `main.cpp`: only the list of options in the comment.

## Round 2, when the joined version is there
`views.txt` has 57 views (13 in the real places; those need `sysctl -w vm.max_map_count=1000000`), `judge-brief.md` the judges' brief.
Then: capture, clips, three fresh judges, tally. `sound-measured.txt` is of sound commit 98193846.

## Paused again, 23 December 2026, 10:58 UTC
Waiting for the coordinator's word: the guns and the Gantry fight, the whole map, the water, and effects and lighting come first.
The robot looks are in the demo since base 10 (bb34bc24); the bundles above are history now. Nothing has been scored since round 1.

For round 2, changed since the plan above:
- Pictures of the real places: `--site-shot all --screenshot FOLDER/` in one run (87 pictures). With `--capture` it never ends, so views 43 to 55
  in `views.txt` and `tools/capture.sh` have to be taken that way.
- Self-tests are quick with `--hidden --size 320 180`.
- Mark-Ryan's newer standard (23 December, 06:40 UTC): someone who does this for a living would be impressed. So before round 2, the scorecard gets:
  references of the real thing looked at next to the game's pictures, picky judging of zoomed-in details (a single tree, the water in the background),
  frames one after another checked for flicker and strange motion, the game played and not only staged, and a final look at the finished
  version that says what is still weak and what couldn't be checked.

## Paused a third time, 23 December 2026, 13:50 UTC
Last in the line of waiting jobs, on Mark-Ryan's word to do half as much at once. Base 12 (cc55ed55) was being built and nothing was pictured or scored.
Everything up to the pictures is ready now and doesn't depend on the version:
1. `scorecard.md` (version 2), `judge-brief.md` for three judges who score, `specialist-brief.md` for five who look for faults (places with light and water; body
   with guns; robots with effects; screens; motion), `refs/`.
2. When the turn comes: fetch the newest joined version, build it, `sysctl -w vm.max_map_count=1000000`, then `tools/round.sh <bin folder> <out folder>` with
   `views.txt` in the out folder. It takes the 57 views, all places, every effect, a raid on foot (`--flats --selftest`, alone, it needs much memory) and the
   clips. This script has not been run yet.
3. Then motion: pictures one after another with `--capture-from M --capture x.png`, on the real map, small size. Not tried yet.
4. Sheets, `sound.py` and `coverage.py` for the version's own sounds, judges, tally, faults to their threads.
The views on grey ground no longer show where the game is played; the brief says so. Round 1's environment score came from that ground.

Waiting to be looked at in round 2 (24 December): movement round 3, 4bb7a5f4 on base 12, `movement-feel/wrackline-movement-round-3.bundle`, with `report.md`.
Compare its run and reload clips blind with round 1's. Its author ran the full suite before the last sprint changes only, so run all tests on the joined version.

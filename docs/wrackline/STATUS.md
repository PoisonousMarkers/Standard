# WRACKLINE: where it stands

25 December 2026. Keep this page true: whoever finishes or starts something changes it in the same pull request.

`main` has demo version 8 plus the newest map fixes: the start page, the town High Staithe with traders and workshops, raids on
the whole Long Flats with seven sites, fifteen kinds of robot, guns with levels and parts, loot, containers, skills, contracts, the story's
pages, the tide, weather, nine ways out, saving, and settings. It is a whole game loop you can play from start to end.

## What to do next

In this order. The first three are Mark-Ryan's own words from playing version 8, on 25 December.

1. **Loot of a dead robot only shows after searching it.** *"when a bot dies seeing the loot there is weird"*, *"have it not show you have
   to loot the actual bot then you get it"*. Today a robot's core lies on top of its wreck with a violet light (`Loot.cpp`,
   `kCoreShine`, `kGlows`; `ItemUi`). Take both away. What drops stays the same. Check that every wreck can be reached and
   searched, the flying robots' too. Nothing is written yet.
2. **Animations for the exits.** *"add animations to activating the things that trigger the exits, animations for the exits happening leading up to
   it and of the chracter entering and the thing leaving"*. For every way out (gate, skip, boat, hatch): the hand on
   the trigger, what happens while you wait, getting in, and the thing leaving. The rules are in `Raid`, the picture in `RaidScene` and its
   props; `--raid-shot 90` to `93` with `--flats` show the four. Nothing is written yet.
3. **Look at the map in motion.** Stones and small things changed while you walked past them, and a pillar floated. Both are fixed in
   `main`, but the fix was only checked in still pictures. Walk the Flats and look.
4. **Make it faster.** On an RTX 4060 at 1080p, High, version 8 runs at 62 to 98 frames a second, version 7 ran at 76 to 138. Shadows grew most, then
   light. `wip/graphics-speed` has faster fog, clouds and light. Finish its tests, join it, and measure on the PC with `--bench-flats`.
5. **Loot, containers, bugs, balance:** the branches below.

**Done on 25 December, not yet played:** robots have no health bars, aim lines, landing marks or marks on the compass, and nothing on them lights
up before a shot (*"no indicators when in combat with them"*, *"remove the indicators that show here the robots are aiming or where the attacks are
going to land"*). What warns you is their movement and sound; the times and damage are as before. If fights feel unfair now, change those numbers, not the display.

**On hold, by Mark-Ryan's word:** making new sounds; the Bulwark's new version (`archive/bulwark-v03`).
**Wanted, not started:** a much faster CI. Windows takes 45 to 90 minutes and its Debug job three hours. There is no compiler cache, and
every job builds the editor and every game. PR 22 is an older try that runs fewer checks.

## Branches

None of these is in `main`, none has been joined with another, and the whole test suite has run only where it says so. Each merges
with its commits as they are. "Conflicts" is against `main` on 25 December.

| Branch | What it holds | How far | Conflicts |
|---|---|---|---|
| `claude/project-thread-kaoow0` | The work of `wip/graphics-speed` put on the newest `main`, then unfinished: worn edges, shade under robots, motion blur, depth of field | Never built as a whole, no tests run: [`notes/graphics`](notes/graphics/HANDOVER.md) | none with `main` of 25 December |
| `wip/graphics-speed` | Fog, clouds and light in less time (fog 342 to 143 ms, clouds 210 to 177 ms on the software renderer), darker machines, muddy tracks | All 1,918 tests passed. The 18 reference pictures were not finished: `ctest -R "render: \|render native"`. Never run on Windows | one prebuilt shader: build it anew |
| `wip/containers` | New models for the containers, after the guns' look | 11 of 12 made, six with rough textures, the drum not begun. 13 of 14 container tests passed. See `games/wrackline/tools/containers/wip/NOTE.md` there | none |
| `wip/loot-uses` | Every thing says what it is still needed for; pin a goal in town; a question before you sell what is needed | Written, 627 chosen tests passed | 17 files, mostly screens. Its rules are in new files (`Uses`, `Goals`) and can be taken as they are |
| `wip/loot-theme` | Twelve things in the look of the guns, new names for seven | 355 chosen tests passed. Not seen in the game | 3 files |
| `wip/loot-sources` | More ways to get scarce things, recipes, own wrecks for the newer robots | Compiles. **No test result on record** | 7 files |
| `wip/loot-field` | Make bandages and gadgets during a raid, throw found things | **Unfinished.** One test failed and was not run again: "hearing: saved with everything that still sounds" | 15 files |
| `wip/balance-raid` | A simulation of raids on the real map, for prices and loot | Only its walked and pretend raid tests ran after the last change | README |
| `wip/balance-fight` | A pretend player against the real robots | The last commit was **never built** | `CMakeLists.txt` |
| `wip/bugs-items` | Two guns of one kind: only the first can be used | Compiled. The random player still finds lost rounds | 7 files |
| `wip/bugs-ground` | A swimmer in a flooded room can't get out | **Never compiled** | `CMakeLists.txt` |
| `wip/bugs-input` | Short key presses lost, a lost window lets go of keys, double clicks go through, a raid's gains lost when saving fails | **Untested** | 3 files |

More on each: loot in [`notes/loot-matters`](notes/loot-matters/NOTE.md), balance in [`notes/balance`](notes/balance/PAUSED.md) (no number of the game has been
changed for balance yet), bugs in [`notes/bug-hunt`](notes/bug-hunt/where-we-are.md), speed in
[`notes/immersive`](notes/immersive/HANDOVER.md) and [`notes/performance`](notes/performance/NOTE.md).

`archive/…` is only for looking things up; newer work replaced it: `movement-body`, `movement-arms`, `movement-chest`, `new-player`,
`guns-against-body`, `player-colours`, `model-viewer`. Don't merge those.

### Older pull requests

| | |
|---|---|
| [66](https://github.com/PoisonousMarkers/Standard/pull/66), [68](https://github.com/PoisonousMarkers/Standard/pull/68) | Hollow Orchard, another game here: models and light nearer to its painted mockup. Finished, waiting for Mark-Ryan. 66 has conflicts |
| [67](https://github.com/PoisonousMarkers/Standard/pull/67) | Engine: models made of many parts. Not without Mark-Ryan's go-ahead. Compare it with what `main` has first |
| [65](https://github.com/PoisonousMarkers/Standard/pull/65) | The first movement test. Version 8 replaced it |
| [22](https://github.com/PoisonousMarkers/Standard/pull/22) | Fewer CI checks. On hold |

## Not checked, or known to be weak

- Nobody has played a whole raid by hand on the newest state. The scripted runs pass.
- The newest map fixes (after version 8) were never run on Windows or a real graphics card. The ray-traced path was not looked at.
- Frame rate at the start page, in town and on slower cards than an RTX 4060 is unknown.
- Keys can't be changed by the player.
- Every number marked `// PLACEHOLDER`, or called a proposal in the notes, is a guess that nobody has decided.
- Other maps are wanted (*"the tide is only the first map"*), but which ones is open.

## What is not in this repository

- **WRACKLINE's 1,091 sound recordings.** They were made with ElevenLabs, whose terms don't allow publishing them as loose files, and this
  repository is public. Without them the game is silent and the tests that listen are skipped. `assets/audio/sounds.json` and
  `tools/audio_list.json` say what belongs where. Mark-Ryan has the files. To hear them in your own build, copy the `.ogg` files into
  `games/wrackline/assets/audio`; Git ignores them there.
- The raw pictures and models the assets were made from, about 4 GB.
- The design document's pictures. Its words are in [`design/`](design).

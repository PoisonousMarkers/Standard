# Loot work, saved on 24 December 2026, 17:05 UTC. Paused, and not in version 7

`loot-matters.bundle` needs common base 14, commit 15ac705b79cc2f02a7f95b935b35b0565ad26a37 (demo-everything/START-HERE.md).
It holds four separate branches on that commit. They are **not joined with each other** and not with version 7. Nothing was pushed.

    git fetch loot-matters.bundle 'refs/heads/loot-*:refs/heads/loot-*'

| Branch | Commit | State |
|---|---|---|
| `loot-uses` | 2d640022861e9a56e0d39ad73e9f56a20b3959e9 | written and tested in part |
| `loot-theme` | 44e012a49e1cd047512aed0125e09c21f4dc500e | written and tested in part, not seen in the game |
| `loot-sources` | 3f52256a7a46d320b3c131992cac1566d712ee07 | written, it compiles, **its tests have no result on record** |
| `loot-field` | 08301e1bc6cdd22178252f3a2ceb10b6eb4505bd | **unfinished**, two commits marked WIP |

The whole test suite was not run on any of them.

## loot-uses: what a thing is for
Pack, pickup prompt and storage say what a thing is still needed for. One goal can be pinned in town (P, or X on a gamepad): its things carry a
cream mark, and the pages before and after a raid name it. The town asks before you sell something still needed.
- Last large test run: 627 of 627 chosen cases passed (16:55). Key-driven runs of town, storage and raid passed. The run of the whole game failed once
  ("Enter sells one", because of the new question), and passed after LoopTest.cpp was changed.
- Touches PackScreen, HomeScreen, StorageScreen, ItemUi, PackScene (LootHud), RaidHud and RaidScene. Version 7 has new ones of these, so expect conflicts. The rules are in new
  files, Uses.* and Goals.*, and can be taken as they are. In version 7 the line belongs in prompt.need, ItemPlate's need and SlotBox::wanted.

## loot-theme: the futuristic look
New models and pictures for twelve things (bolts, wiring, copper cable, pump valve, battery, gun barrels, power cell, data slates, tool kit, ration packs, two schematics),
new names for seven. Ids and file names are the same. The helper that made it reports 355 passed cases in the affected files. Not seen in the game itself.
Lines that need the story's author: market.json `fetch_ames` ("his last tin"), story.json 238 and 496. Generator: games/wrackline/tools/items/.

## loot-sources: dead ends
Own wreck entries for the nine newer robots, more sources of ceramic plate, five recipes that turn plentiful parts into scarce ones, better luck after wrecks without a core, better gun
parts at better places, stale texts. By the counting script sim.py (a model, not played): ceramic plate for all goals takes 55 raids instead of 119, gun barrels 62 instead of 69, income a raid
goes from 266 to 279 chits (+5 %). `wrackline_market_sim` was not run before and after. The fix for grey boxes over fliers' wrecks was not looked at in the game.

## loot-field: use found things in a raid
Make a bandage, decoy bell or fog pot in the pack (4 s); throw rocket motors, pulse emitters and tins from quick slots.
- It compiled at 16:59. In the last large run 133 of 134 chosen cases passed and one failed (see below); the small runs before it passed (94 cases). Later changes are untested.
- Not checked by eye after the last change to the staged pictures (`--raid-shot 80` to `86`).

The failed case: "hearing: saved with everything that still sounds" (tests/test_robot_save.cpp:544: 8 damaged saves were accepted, 0 expected).
One line of that test was changed afterwards and compiled, but not run again.

All numbers are placeholders. Research and audits are in `research/`, pictures in `pictures/`. PLAN.md there is the work plan.

## Next, when it goes on
1. Finish loot-field, run the tests of loot-sources. 2. Join the four onto the newest common version. 3. All tests and key-driven runs, market simulation. 4. Look at it in the game.

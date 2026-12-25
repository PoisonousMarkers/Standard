# High Staithe: talking people and the futuristic look (24 December, evening)

**Bundles, in this order, on `15ac705b`:**
1. `talking-people.bundle` (`town-talk-2`, `b49cac44`): people say a line from the story when you come near, Cass and Mr Ames have figures, four people fit their story, better faces and hands.
2. `futuristic-town.bundle` (`town-future`, `9bfa2f04`): the whole town in the look of the guns, robots and suit. The look is described in `futuristic-look.md`.

**Decided by Mark-Ryan:** walking stays; people talk in lines of text; you go out by the ramp and by the menu; the town is more futuristic.

**How to see it:** `--home-shot 20` and `21` the hall in a new game and later, `30` and on each place, `200` and on each person, `260` and on their words.

**Weak or not checked**
- Only pictures and tests in the cloud (software rendering). Nobody has played it, and it has not been on a real graphics card.
- Still old: the skiff, pots and buoy outside the bow, the wrecks at the breaker's (they are robots), and some goods on shelves.
- The breaker's figure has 28,600 triangles, a little more than planned. All people together are 29 MB.
- The big rear walls still look a little like concrete from close by; the mirror shows no reflection of you.
- Mags still stands by "the stove", which is now a sealed heater. Names of places have not changed, because the story uses them.
- Distances and times for talking are by feel and marked as placeholders.

---

# A living High Staithe

The town is a place now: the car deck of the beached ferry, which you walk around in. Nothing was pushed or merged.

## 1. What works, and how to try it

`wrackline --home` for the test town, or New game / Continue in the game.

| | Keyboard and mouse | Gamepad |
|---|---|---|
| Walk, look, hurry | W A S D, mouse, Shift | sticks, left stick pressed |
| Open what is in front of you | E | A |
| The menus from anywhere | Tab or Esc | View |
| Close, and walk on | Esc | B |
| Main menu, from an open menu | M, or click | Menu |

- Three market stalls with their traders, five workshops, your stores, the board with what the town asks for, the mess, a fitting stand, and the ramp to the Flats.
- At a place the camera glides in and the **same menu as before** opens beside it, with the trader or workshop still in view. Turning to another trader or workshop takes the view there.
- What you build in a workshop is there afterwards. With morale come more people, flags, plants and lamps (at 5, 10, 25 and 50).
- 18 people: traders, workshop hands, two who talk, two who walk about and make way for you, people at the tables.
- You see yourself in the pack, vest, boots and looks you have on.
- After a raid you come up the ramp.
- Without `assets/town/staithe.json` the town is its menus alone, as before.

**The choice I made:** walking by default, with every menu one key away. A set of fixed views would have been quicker to build but less of a place; walking alone would have made selling a chore.

## 2. Tests

**Automatic, all on Linux:**
- All 1,017 unit tests pass on the final state (12 more are skipped by default). Eleven are new: what stands where, that every place can be reached on foot, that you can't leave the deck or get stuck, and the menus beside a place.
- The self-tests of the town and of the whole game (new game, town, map, three raids, stop and go on) pass on the same state.
- Not run: the engine's own tests and the self-tests of the raid and the Flats on their own.

**Seen in the engine:** every place, walking and with its menu open, at 1600x900 or 1280x720; single ones at 1024x768, 1280x720 and 1920x1080. All with software graphics on Linux.

**Not tested:** Windows, a real graphics card, frame rate on a real computer, a gamepad in the hand, sound by ear. Nobody has played it yet.

**Cost:** a frame of the town is about 1,400 to 2,000 draws and 3 to 4.4 million triangles over all passes, with everything built. A raid was 1,280 draws and 2.1 million in a quiet spot. It should be measured on the PC.

## 3. Merging

**`living-town-2.bundle` is the one to take:** branch `town-live`, f0fe009, with the finished base 13 (7d5586c0), the raid map and the player looks (d045a938) merged in. It needs 7d5586c0. `living-town.bundle` is the state before that (dd3d7d3a, needs 3ce83c9f).

Pictures: `--home-shot` 16 and 17 are the raid map, 18 and 19 the looks, 20 and 21 the town, 30 to 45 in front of each place, 50 to 65 its page.

**Added later:** `fitting-stand.bundle`, branch `town-fitting`, 03befaa0, on top of base 14 (6f5d7d65). The dummies at the fitting stand are finished models now and wear the real looks parts and vests. Only the town's files changed. The 71 tests of the town, its menus and the looks pass, and so does the town's self-test.

**To take the town out again:** delete `assets/town/staithe.json`. The game then has the full-width menus as before. The tests that read that file fail without it.

- **New:** `Staithe`, `StaitheView`, `tests/test_staithe.cpp`, `tools/town/`, `assets/town/`, `assets/models/town/`, `assets/textures/town/`, and Codex's `town_*` models and `home_upgrade_table.glb`, unchanged.
- **HomeScreen:** `Actions::back`, `free()`, `about()`, `turnTo()`, `has()`, the layout beside a place, M for the main menu.
- **HomeScene:** starts on foot; `dress()` runs on every save; Esc before a raid leads back to where you opened it from.
- **PlayerModel:** a figure without any gun crashed it. It no longer does. I did not check whether a real raid could reach that.
- **SiteMesh:** `town()`, with fewer shadows. **tools/env/kit.py:** `look()` can be replaced; its output is the same.
- **LoopTest** and the town's self-test press Tab first now, and let keys go after one frame.
- A page added with `addPage` gets a place by its name. "Skills" (round the stove) and "Ledger" (a table in your stores) have one waiting; "Looks" is there already. Without the page a place is scenery and offers nothing.
- The people are made from MakeHuman's bodies, which are CC0 (free for any use).

The whole-game self-test needs `vm.max_map_count` above 65530 on Linux with software graphics; that is the test machine's limit, not the game's.

## 4. Placeholders and open questions

Placeholders: the people (faces, clothes, that they have no names here and say nothing; the story thread is writing names and lines), the prices board, walking speeds, the size of the menus beside a place, when morale brings what.

1. **Question H of the design document: walk in the town, or screens? Do townspeople show?** This is one answer to look at, not a decision. Options: keep it; fixed views without walking; menus only.
2. **Should people talk?** Options: silent as now; a line of text when you come near; voices.
3. **Does walking to the ramp replace "Go out"?** Now both work.

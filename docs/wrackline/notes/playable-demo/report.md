# The playable demo: a whole raid, with everything in it

Commit `d1d2dff0b1a9bed70d8769a0456a77e31bdcd904`, branch `wrackline-demo`, in `wrackline-demo-3.bundle`. It builds on `4329fd5` (the v3 demo). Nothing was pushed or merged, nothing was opened on the PC, and `--pass-02` is still there. Keys and rules for a player are in `guide.md`.

**Nobody has played it yet.** Everything below comes from automatic checks and still pictures.

## 1. What works, and how to try it

Build the target `wrackline` as usual, start it, and press **Raid** on the first page. `wrackline --raid` goes straight there.

- **One raid from start to end.** 25 minutes on a grey test ground with the seven sites, while the sea goes out and comes back over it.
- **Real robots.** Two Drovers, three Pickers, two Larks, a Bulwark and the Locker. They see, hear, fight and break as in the yard, and drive to high ground before the water. A long fight draws the Bulwark.
- **Loot.** Sealed supply cases, things lying about, and the parts of broken machines go into the pack. Weight slows you down.
- **Guns and parts.** You shoot with the guns you brought and the rounds in your pack. G fits the parts you carry.
- **Gadgets.** Decoy bell, fog pot and limpet charge come out of the pack too. Crates and cables can be broken.
- **Four ways out**, and what you carry home is there for the next raid.
- **Going down is final.** Neither F5, F10 nor a restart undoes it. On Fair Tide the pack lies on the shore in the next raid.
- **Quit and go on.** The raid goes on where you were, with the same robots in the same state.
- **The new movement**, also in the yard. All eight yard areas are still there, on the first page.

The stand-in tide, pack and machines of the raid report are gone from the game. They are used only by the older tests of the rules.

## 2. What was checked

**Tested automatically, on Linux**
- 579 test cases of the game pass. Another 3 only print tables and are skipped. 19 of them play whole raids with the real parts.
- The engine's 560 test cases passed on this version of the engine.
- A run with real key presses goes through whole raids: all four ways out, quitting and going on, a supply case, shooting, gun parts, going down, fetching the pack, a save that fails and one that can't be read. It puts the player beside each exit instead of walking there.
- The runs for the yard, the gadgets, supply cases, storage and tide passed on `1029a7b`. The only game code changed since is the reading of random numbers from a save.

**Seen in the engine:** still pictures of the pages, the ways out, the Locker's fight, a supply case and swimming, on a software renderer.

**On Windows** (built from the bundle in its own folder; the game was not opened and its key-press runs were not run there)

| Version | Release build | Engine tests | Game tests |
|---|---|---|---|
| `1029a7b` | compiles cleanly | 560 of 560 pass | 577 pass, 2 fail |
| `d1d2dff`, this one | compiles | 560 of 560 pass | 579 pass, 0 fail |

The two failures, both fixed in this version:
- A save with damaged random numbers made the game throw an error instead of refusing the save with a reason. This was a real fault, only on Windows.
- One test compared a data file byte by byte, and git had written it with Windows line ends. The game itself read the file correctly.

The staged game, ready to start and not opened yet:

- `%USERPROFILE%\Documents\Projects\Standard\build\wrackline_playable_demo\build\windows\bin\Release\wrackline.exe`
- 11294208 bytes, SHA-256 `A968617C18CF946FC6A459B5C1FBFB2BEEB1D84A9E94B74F65C623DCD23B6E86`

**Not tested**
- Playing it: whether it is fun, too hard, too long or too empty.
- Starting the game on Windows, a real graphics card, and the frame rate.
- A gamepad and real mouse movement in a raid.
- A raid played for 25 minutes without a break.

**Faults this work found and fixed**
- A full lost pack did not fit when you fetched it with the free kit. Now the bigger pack goes on your back.
- The figure showed all three guns, also the ones you didn't have.
- A swimmer was completely under water.

## 3. What is missing or a placeholder

**Not in it**
- Choosing what you take. A raid takes your guns and gear by itself, as much as fits, and the rest stays at home. The storage page exists apart from this (`--storage`).
- The market and upgrades, new sounds and music, other scavengers, a real map, and Bulwark v03.

**Placeholders**
- The ground, the ways out, the cases, and all items are plain boxes. Some sounds are borrowed.
- What you own the first time: pack, Halyard, Scupper, 180 and 48 rounds, 5 bandages, 3 of each gadget, a long magazine and a magnified sight.
- Which robots stand where, what lies about, and what is in the cases.
- T and K, which are only for trying things out.
- The placeholders in each mechanic's own report still hold.

**Known limits**
- Shots, rockets, thrown gadgets, smoke and loose wreck pieces are not in a saved raid.
- The slider panel and changes to the number files have no effect during a raid.
- The raid stands still while the page with the gun parts is open.
- A gun in the bag has to be put in your hands on the pack page before you can shoot with it.
- The pack can be over its limit after you take it off (from the review of the storage).

## 4. Changes outside the game's own folder

All come from the tide work: large water surfaces (`fluid`, `render`, `shaders`), a navmesh that floods (`navigation`), their tests and a benchmark. Nothing else in the engine changed.

## 5. Questions for Ryan

The first option is how it works now. None of them stops you from playing.

New from joining:

1. **Does looking at your gun parts stop the raid?** a) Yes. b) No, as with the pack.
2. **What do you put on when you find a bigger pack among your lost things?** a) The bigger one, by itself. b) You choose.
3. **Should robots leave earlier than the water?** Now they start when it reaches their ground, and slow ones can be caught. a) As now. b) A minute earlier.
4. **Do robots that are stranded still shoot from under water?** a) Yes. b) No, they shut down.
5. **Should there be a robot at the Causeway?** a) No, the start is quiet. b) Yes, one Picker.
6. **Is the hatch key always in the same place?** a) Yes, in the hut at the ponds. b) In a different place each raid.

The most important ones that were already open:

7. **Is going down on Fair Tide right?** a) Your pack waits for one raid. b) It waits for longer.
8. **Do supply cases stay in the game?** a) Yes, as built. b) With changes. c) No.
9. **Should creeks fill first and cut off the way home?** a) No. b) Yes.
10. **Does one shot bring every robot in earshot?** a) Yes. b) Only the nearest one or two.

All others are in the reports on tide, loot, raid, gun parts, gadgets and the Locker, and work as the first option there.

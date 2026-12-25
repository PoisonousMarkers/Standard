# Bug hunt in raids: paused halfway

23 December 2026, 15:20 UTC. Paused because Mark-Ryan wants three jobs at a time. All helpers and builds are stopped.

`bug-hunt-wip-1.bundle` (needs only common base 12, cc55ed55) has three branches, each straight from base 12, not joined with each other:

| Branch | Commit | In it |
|---|---|---|
| wl-items | 3767a154797d9cd5d290d6dff83a47c3032cd47c | two guns of one kind; tests that damage saves and count everything |
| wl-ground | eb86ddee7df16429b72c70b35a34441d6319f340 | swimming out of flooded rooms; `wrackline_ground_hunt` |
| wl-input | 8f9f64cff018497151c5818640a7f2df2e050c55 | short key presses, lost window, double clicks, games that could not be saved; `--game --hunt` |

**Don't join any of it yet.** The whole test suite was not run on any branch, nor the self-tests. No part was reviewed.

## Faults, and how far their fixes are
| Fault | Fix | Tested |
|---|---|---|
| Two of the same gun: only the first can be used | written (4c663cc on wl-items), old saves should still open | It compiled. It has five tests of its own, but I have no record of their result. The random player below fails with it |
| A room fills with the sea to over its door, and a swimmer inside can't get out | written, in PlayerMotor | **Untested**: the last change was never compiled |
| A key or gamepad button that goes down and up within one frame can be lost | written, in the engine's Input | **Untested**: compiled into the game, no result |
| Losing the window counts as letting go of every key: a held X or D-pad down would reload or use a bandage | written, same place | **Untested**, same |
| The second click of a double click hits what the first one brought up | written, in UiContext | **Untested**, same |
| With only keys or a gamepad, the main menu and the report don't show what has the focus | written, in Application and UiContext | The fault was seen in runs; the fix is **untested** |
| What a raid brought home could not be saved: you get to the main menu without a word, and it is lost | written, in Campaign and HomeScene | The fault was seen in a run; the fix is **untested** |

## Seen, cause not known yet
- **Random player, seed 1** (wl-items): after stopping and going on, a gun with 6 rounds in it has 0. The run stopped at the first failure, so
  there may be more. Either a real loss of the loaded state, or the new two-gun code. Look here first (`logs/items-last-failure.txt`).
- **Ground**: about 28 hits at 3 places at the Marigold, and many at Pumphouse Nine, the Ponds and the Cable Halls, all with deep water in rooms: "no way
  out within 8 s". Most look like the flooded rooms above, but the tool itself may be wrong in some. Places and replay lines: `logs/ground-*.txt`.
  These runs are from before the fix.
- **Gamepad round** (from before the fixes): in "going out" a press goes through the page and you jump; the key that pauses doesn't go on again; the file differs from the
  game after raising a gun; some pages were not reached. Several of these may be faults of the test script. `logs/input-pad-failures.txt`.
- **Mouse round**: mostly the script failing on the settings page, so it says little.
- **Keys can't be changed** by the player at all: they are fixed in the code of each scene. That is a missing feature, not a fault.

Nothing seen so far is a confirmed crash of the demo. The flooded rooms and the lost raid when saving fails are the worst ones.

## Not started, or without a result
The monkey, ASan, the settings run (killed), whole raids to all nine exits, going on in odd states of the body, long sessions, files from older builds.

## To go on
1. As in `performance/NOTE.md`: packages, commit 05f5d148, stage-03, stage-03-v3, base 11, base 12, this bundle. If there is a newer base by then, start there.
2. `brief.md` has the rules for the helpers; the three branches are their three parts.
3. Build each branch, run its `hunt:` tests, find the cause of the lost rounds, then repeat the ground and gamepad runs with the fixes in.
4. Whole suite and self-tests, a fresh critic, a second pass, then to the demo thread (cmsg_01FXtvvaEBuYARpvpHgWVqJ7K6bsEDqTw87cmWbPF5wAHj).

# HUD, part 3: calm marks and ultrawide

Bundle `hud-3.bundle`, branch `wrackline-hud-calm`, commit dc57411c5c3a0bba3218ca51da36a65f8d91d7d0, stands on `714fbf26` (version 8, base 16).

## Machines
- No plates over the view any more. At most two thin red marks lie on one ring about the aim, for machines that hunt you, are within 70 m or about to fire, and that you have not seen for 0.4 s. About to fire: thicker and longer. No flashing, icons or distances.
- All others are small triangles on the compass: red hunts, white looks for you or notices something. What the Tech skill hears is there too: strokes for a machine, a square for a container, violet for a core. With "Known by ear" the one you look towards is named beside the clock.
- `HudState::Watcher` is unchanged. `EarsView`, `onRing` and `besideFigure` are gone; `RaidHudState::heard` is new. `tellBody` now fills `RaidHudState::dangers`.

## Ultrawide
- The interface is scaled by the height of a screen wider than 16:9 (`uiScale` in Hud.h, a third value in the engine's `setReferenceResolution`). 16:9 and narrower are as before.
- The pack stays at the right edge. The parts of a gun open under the clock. A mark's distance keeps clear of the cards on the left and right.
- The test "nothing of the display lies under its panels" checks the pack with and without a wreck at ten sizes. It fails with the old scale.

Room for a row of three buttons on the pack page: directly under the line with the weight, above the item card, up to 44 units high.

## Look at it
`wrackline --hud 59` (eight machines while you look about), `--raid-shot 21` and `36` with `--size 3440 1378`.

## Checked
1,264 unit tests of the game and 75 of the engine's interface: 0 failed. Self-tests raid, home, loot, yard, storage: exit 0. Not run again: flats and game self-tests. Not checked: Windows, a real graphics card, a person playing. `tellBody` now adds to `dangers`, so it must be called once for each new `RaidHudState`.

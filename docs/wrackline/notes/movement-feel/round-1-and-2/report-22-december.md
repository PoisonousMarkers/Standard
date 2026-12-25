# WRACKLINE: a more fluid way to move

22 December 2026. Ryan played Stage 03 v3 and said it feels "rather blocky, almost like Roblox", and asked for something more fluid and dynamic, like ARC Raiders. That is used here as a feeling to aim for, not as something to copy: nothing was taken from that game.

**Nobody has played this yet.** Everything below was measured by tests or seen in pictures from the engine on Linux. Whether it *feels* right only a person with a mouse can say.

## In short

- The blockiness had several causes, and most were in how the player is drawn, not in the movement rules. The largest: the feet slid over the floor whenever you started, stopped or turned.
- Those are fixed in the drawn figure and the camera. **Running speeds, jump heights, slide and roll distances are untouched**, and a test checks that the body ends in the same place with old and new in every move.
- **F4 switches between the old and the new movement while you play**, so Ryan can compare on the spot.
- It sits on top of demo revision v4. The demo and the six mechanics tasks were not touched.

## 1. What works, and how to try it

Code: `movement-feel.bundle` in this folder, branch `claude/project-thread-epy1zv`, commit `9906cc8`. It needs demo v4 (`77ebcb1`, `art/wrackline/movement-test/build/wrackline-stage-03-v4.bundle`) first.

Videos, old on the left, new on the right, the same key presses: `reel-side.mp4` (from beside the player) and `reel-game.mp4` (what you see when you play).

What is different when you play:

| Move | Before | Now |
|---|---|---|
| Start, stop, change direction | feet glide, body stays upright | each foot stays put until it steps; the body leans into it |
| Turn on the spot | the whole figure turns like a statue on a turntable | upper body first, then the feet step round; small looks move no foot |
| Slopes | boots up to 10 cm inside a ramp | boots lie on it, steps stay lower uphill |
| Low steps and the 0.5 m hurdle | the figure pops up in one picture | hips ease up over a few pictures |
| Jump | one frozen pose, weak landing | a stride through the air, gun lags behind, knees take the landing |
| Slide | one frozen pose | drops back, leans in turns, shakes a little while fast, sits up as it slows |
| Roll | gets up gliding on a knee | gets up sooner, front foot first |
| Camera | hard starts and stops on shoulder swap, sprint, slide, landing, climb | all ease in and out; the view drops back a little in a sprint and tips slightly in turns |

F1 has a new section **Motion** with seven settings: how far you turn before the feet follow, step time, bounce, lean, how far the view drops back, how much it tips, and `Fluid` (the same as F4).

## 2. How it was tested

### Measured

A new test harness plays each move through the real game code and checks every drawn picture, at 30, 60 and 144 pictures a second. "Before" is the old movement in the same build. Numbers at 144:

| | Before | Now |
|---|---|---|
| Feet gliding, starting a jog (average) | 0.56 m/s | 0.05 m/s |
| Feet gliding, starting a sprint | 2.37 m/s | 0.05 m/s |
| Feet gliding, jogging in a zigzag | 1.29 m/s | 0.05 m/s |
| Feet gliding, reversing | 1.08 m/s | 0.05 m/s |
| Feet gliding, turning 90° on the spot | 0.61 m in total | 0.09 m |
| Boots inside a 15° ramp | 10 cm | under 1 cm |
| Hardest jerk of a leg, steady jog | 1841 m/s² | 599 m/s² |
| Hardest jerk of a leg, steady sprint | 2660 m/s² | 719 m/s² |
| Hips, most in one picture over the 0.5 m hurdle (at 60) | 34 cm | 11 cm |
| Lean into a start, 60 against 144 pictures a second | differs by about a third | the same |
| Camera, hardest edge: shoulder swap | 461 m/s² | 165 m/s² |
| Camera, landing | 542 m/s² | 162 m/s² |
| Camera, climb | 708 m/s² | 144 m/s² |
| Zoom, starting a slide | 5393 °/s² | 341 °/s² |

"Before" depends a little on which foot is ahead when a move starts: the same start measured between 0.6 and 1.5 m/s in different runs.

- All **131 automatic tests pass** on Linux. Ten of them are new for this; all ten were run against the old movement and seven fail there, so they do catch what was wrong. The other three check that restarts, F4 and where the body ends up are right in both.
- **Windows, on the PC:** commit `9906cc8` builds cleanly (Release, no compiler errors) and the same 131 of 131 tests pass, with 50,817 checks. This was built and run by another thread in its own folder, and reported to me; I did not run it myself. The game is at `%USERPROFILE%\Documents\Projects\Standard\build\wrackline_movement_feel\build\windows\bin\Release\wrackline.exe`. It has not been opened.
- **The 2 skipped cases** are "feel table" and "camera table". They are measuring tools, not checks: they print the tables of numbers used in this report and are only run when asked for. They are skipped on Linux too, so nothing is left untested because of them.
- With F4 on the old movement, the figure measured **the same as v4's own code** in all 74 comparisons made.
- The game's own self-test passes on Linux; it has not been run on Windows. It now presses F4 as well.
- A helper reviewed the code and pictures with fresh eyes and found ten defects, such as legs stretched across the map after a restart, and feet left behind when you push a stick only slightly. All ten are fixed.
- Cost: about 4 millionths of a second more per picture.

### Seen in pictures from the engine

From about 100 stills of the two side films, laid old above new:

- Good: starting, jogging, reversing, zigzag, turning on the spot, the landing. They look like a person running, and the boots hold their place on the tiles.
- Better, but not there yet:
  - **Slide:** the way in and out is softer. The middle is still close to one pose.
  - **Jump:** the legs now move all the way through, but gently. The gun no longer snaps up at take-off.
  - **Uphill:** boots no longer sink in, but the knees still come up high, a little like marching.
  - **Roll:** the way up is better. The roll itself is as before.
- The game's-own-camera film shows the same moves from behind.

### Not tested

- Nobody has played it, on any machine.
- The Windows game has been built but never opened, so nothing here has been seen on Windows or at full speed on a real graphics card. The videos were made one picture at a time.
- With a gamepad only a barely pushed stick was simulated.

### Only a person can judge

- Does it feel fluid, or now too loose? Is the lean too much?
- Shoulder swap takes longer because it eases. Does that get in the way of shooting?
- Does the tipping view in turns bother anyone? *View Tips In Turns* at 0 turns it off.
- After a stop the camera still drifts 0.16 m, as before. Jumps move the camera up to 0.15 m later than the body.

## 3. Files changed, and what this depends on

New: `Footwork.h/.cpp` (where feet stand and step), `ReelScene.h/.cpp` and `tools/reel.sh` (the comparison film), `tests/Feel.h`, `tests/test_feel.cpp`, `tests/test_camera.cpp`.

Changed outside those, all in `games/wrackline/`:

| File | What |
|---|---|
| `src/PlayerModel.h/.cpp` | the new way to pose, beside the old one. **The demo thread also works in this file**, so later changes there need care when merging |
| `src/Camera.h/.cpp` | the new camera beside the old one |
| `src/Sim.h/.cpp`, `src/PlayerMotor.h/.cpp` | small read-only hooks; no rule changed |
| `src/Tuning.h/.cpp`, `assets/data/movement.json` | the Motion section |
| `src/YardScene.h/.cpp`, `src/Menu.cpp`, `src/main.cpp` | F4, its line in the controls, `--reel`, F4 in the self-test |
| `src/FitScene.cpp` | poses for the weapon fitting pictures keep the old way, so they stay comparable |
| `README.md` | F4, Motion, how to measure |

It depends on demo v4 and on nothing from the six mechanics tasks. The Tide, Loot and other branches start from v3 and will meet this one when everything is put together.

## 4. Placeholders and questions for Ryan

The seven Motion values are first guesses and easy to change with F1.

1. **Which movement should be the default?** (a) The new one, with F4 back to the old: that is how it is now. (b) The old one until he has played both.
2. **The yard itself looks blocky.** Large grey boxes with one repeating tile, almost one colour and flat light, with no small things that show scale or speed. The detailed player looks placed into it. This is separate from movement and I changed nothing. (a) Leave it, since it is a test yard. (b) Give one strip real surfaces and small props, to judge movement in. (c) Wait for the first real area. I suggest (b).
3. **Aiming in and out is still abrupt.** Its speed belongs to each gun in the design, so I left it. (a) Keep it. (b) Same time, softer start and end. (c) Slower for heavy guns.
4. **The body still climbs a 0.5 m step in an instant** in the rules; only the picture is softened. (a) Keep it, quick and forgiving. (b) Make it a short vault.
5. **Real animation later?** Everything is posed by code, which reacts at once but will never have the small details of an animator's or a recorded movement. (a) Stay with code for now. (b) Plan recorded moves for roll, climb and getting up, the three where code is weakest.

Known and left: the player creeps slowly down a 25° ramp while standing still (it did before; the feet now take a small step for it), the gun on the back still swings through the floor in a roll, and a climb is only smoother, not redone.

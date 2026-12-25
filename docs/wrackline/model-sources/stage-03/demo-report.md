# WRACKLINE Stage 03 demo: what is in it

22 December 2026. Branch `wrackline-stage-03`, version 4, commit `77ebcb1`, in
`/mnt/project-files/art/wrackline/movement-test/build/wrackline-stage-03-v4.bundle`.
Nothing was pushed or merged, and pull request 65 was not touched. The pass 02 model files are unchanged.
**Ryan has played version 3 (`4329fd5`) on Windows. Nobody has played version 4 yet.**

## What Ryan said after playing version 3, and what became of it

| Said | Found | Now |
|---|---|---|
| "Models look pretty good, actually" | | |
| Clipping while aiming the Scupper; the exact contact point was not clear | The rear of the gun went about 12 cm into the chest and right shoulder (1,080 cm² of its surface was inside them), and fingers of the front hand came through its shell. The Halyard did the same | The body stands more side on and further back, and the guns sit 3 cm further ahead: 39 cm² is left on the Scupper. The new gloves close round the grip |
| Possible Z-fighting on the side of the Bulwark's turret | Real, and in the model: the side tile lies within 2 mm of the turret's skin over 183 cm² a side, and the skin comes through it over another 102 cm² | Less of it from a distance, because the camera tells close surfaces apart better. The fix itself is in the model, on Astra's list |
| Some weapons look weird | See "Guns" in `model-fixes.md` and `in-engine/guns-sheet.png`. Most noticeable: the Halyard is 1.08 m long where the notes say 0.80, the sight sits beside the helmet, and the Scupper's sight is nearly filled by a solid post | For Astra |
| The player model looks a little different from the weapons and the robots | Measured: 21% of the player is flat-shaded, against 82 to 94% of guns and robots; its texture is three to four times finer and the only one with wear | For Astra, a style choice |

**The floating turret** (Mark-Ryan, seen briefly): reproduced in 4 of 6 simulated Bulwark kills. The turret came to rest
on the wreck, the physics put it to sleep, and it stayed 1.1 m up when the wreck was taken away 10 seconds later. Loose
parts now stay awake and fall. A test covers the Bulwark and the Drover.

Ryan's words about the feel ("rather blocky") are being worked on in the movement thread, not here.

## Every new model

| Model | Visible | Moves | Fights or works | Missing or weak |
|---|---|---|---|---|
| Drover | Drover pen, firing lane, mixed arena, model show | Driving, suspension, turret, gun, louvres, breaking, dying | **Fights** | Nothing new found. The barrels turn while it fires and come off with the gun or the turret |
| Lark | Mixed arena, model show | Flying, rotors, camera, breaking, dying | **Fights** | Nothing found |
| Picker | Mixed arena (two), model show | Driving, arms, emitters, breaking, dying | **Fights** | Nothing found |
| Bulwark | Bulwark ground, model show | Driving on six wheels, turret, rail gun, louvres, breaking, dying | **Fights** | The side tiles of the turret flicker, see above. The new front tiles share the 150 health of their own side, as the robot sheet says, and fall one by one |
| Locker | Model show | Nothing | **Display only** | Fight and all movement: pod pitch, wheels, breaking |
| Gantry | Model show | Nothing | **Display only** | Fight and all movement: legs, steering, turret, muzzle banks, breaking |
| Sealed player (Wracker v02) | You, everywhere, and model show | Every move the game has, posed by code | **Works in the game** | See the list for Astra |
| Halyard (strike) | In your hands, on your back, model show | Bolt, magazine | **Usable**, key 1 | The drawn barrel is 16 cm longer than the game counts |
| Scupper (strike) | In your hands, on your back, model show | Bolt, drum | **Usable**, key 2 | The same 16 cm. The game holds 5 shots; the model's cassette was drawn for 6 |
| Bodkin (strike) | In your hands, at your hip, model show | Slide, magazine | **Usable**, key 3 | The drawn barrel is 3 cm longer |

Left out on purpose: the older `stage-03-extra-wracker-runtime.glb`, because its face and eyes show, and the runtime
Halyard and Scupper, because the three strike guns belong together. The yard itself is still grey boxes.

**Guns, and what did not change.** The bones inside the strike files are read directly. Measured from grip to muzzle:
Halyard 0.703 m, Scupper 0.635 m, Bodkin 0.223 m, as Astra reported. The shot, aim, damage and cover rules are the ones
from before. The game still starts a shot 0.85, 0.75 and 0.45 m ahead of the shoulder, while the drawn muzzles are at
1.01, 0.91 and 0.48 m. Close to a wall, a long gun can be drawn up to 16 cm into it while the shot still counts as clear.
The guns' own fire and reload clips are not played: the game moves the bolt and the magazine itself, so they match the
reload times.

## What was checked, and how

**Automatic, on Linux, at this commit**
- 113 of 113 game tests (18,606 assertions). New since version 3: loose parts fall when their wreck goes; the turret's
  front tiles take the shots from the front, share their side's health and fall one by one; the Drover's barrels turn while
  the shots still leave from their middle; nothing of a lost gun or turret stays behind; changing guns and shoulders with
  the real player and gun bones, which no test did before.
- The self-test, which presses real keys in the real game, passes.

**Automatic, on Windows**
- Version 3 (`4329fd5`): Release build without compiler errors, 107 of 107 tests. Those tests do not cover the fit v02 files.
- Version 4 (`77ebcb1`): clean Release build without compiler errors, 113 of 113 tests (18,606 assertions), the same as on
  Linux. Reported by the thread that builds on the PC. The program has not been opened there. It is at
  `%USERPROFILE%\Documents\Projects\Standard\build\wrackline_stage03_v4\build\windows\bin\Release\wrackline.exe`.

**Looked at in the engine, as pictures, not by playing** (`in-engine/`: `scupper-before-after.png`, `player-details.png`,
`player-poses.png`, `fit-drover-bulwark.png`)
- Gloves: aiming, reloading and shoulder changes with all three guns, crouched, creeping, running, sprinting, slide, roll,
  climb, swim, bandage. The guns no longer pass through the neck in a shoulder change, through the helmet in a slide, or
  through hips and legs in the middle of a roll.
- The Drover's barrels, whole and shot off; the Bulwark's front tiles, whole and shot off; both robots dying.
- A fresh reviewer read the code and found two sudden jumps when changing guns. Both are fixed and now have a test.

- `game-player-and-guns.png`, `model-show.png`, `game-arena.png`, `game-bulwark-aims.png` and the Lark and Picker pictures
  in the same folder are from before version 4.

**Human play**
- Version 3, by Ryan on Windows: the table above.
- Version 4: none.
- Older baseline (`3a02994`, Windows, Movement course): Ryan said movement was better/improved. What it was compared
  with was unclear.

## Weak or untested

- Version 4 builds and passes its tests on Windows, but nobody has opened it there: how it looks and plays is untested.
- **Hands are still approximate.** There are no finger bones, so nothing touches the triggers, and the Halyard's magazine
  goes up to 4 cm into the right forearm. On the Scupper the front hand has little room between trigger guard and drum.
- Crouched and aiming, the front hand stands a little below the Halyard's rail.
- Looking steeply down, the Halyard still goes into the chest and hip. At the start and end of a roll it still passes
  through a leg for a moment.
- In a slide the gun is drawn 15 cm below the line of the shot, so that it doesn't cover the helmet.
- In a roll, a slide or lying dead, the guns on the back and hip pass through the ground.
- With your back to a wall the player turns see-through, and you can see inside the helmet and the gun.
- While you aim, the gun on the back fills part of the lower left of the screen.
- The tests don't contain the show models as solid objects; only the self-test walks there.

## For the model makers

One list, in `model-fixes.md` beside this file.

## References to rivals or people as targets (listed only, nothing changed)

- `games/wrackline/README.md`, "Not in this test: … rival scavengers …".
- `games/wrackline/tests/test_guns.cpp`, about line 85: a kill-time row called `"player"`, the time to kill a person with
  100 health.
- There is no head-hit rule in the code. The firing lane has boards, plates and a Drover, no people.

## Running it

`wrackline.exe` opens the menu; area 7 is the model show. Options: `--pass-02` for the robots before Stage 03 with the
boxed player and guns, `--grey-player` for the boxed player with the new guns.

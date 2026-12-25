# WRACKLINE Stage 03 demo: what is in it

22 December 2026. Branch `wrackline-stage-03`, commit `4329fd5`, in
`/mnt/project-files/art/wrackline/movement-test/build/wrackline-stage-03-v3.bundle`.
Nothing was pushed or merged, and pull request 65 was not touched. The pass 02 model files are unchanged.
**No human has played any Stage 03 version yet.**

## Every new model

| Model | Visible | Moves | Fights or works | Missing or weak |
|---|---|---|---|---|
| Drover | Drover pen, firing lane, mixed arena, model show | Driving, suspension, turret, gun, louvres, breaking, dying | **Fights** | Its rotary gun is one solid barrel in the file, so it doesn't spin |
| Lark | Mixed arena, model show | Flying, rotors, camera, breaking, dying | **Fights** | Nothing found |
| Picker | Mixed arena (two), model show | Driving, arms, emitters, breaking, dying | **Fights** | Nothing found |
| Bulwark | Bulwark ground, model show | Driving on six wheels, turret, rail gun, louvres, breaking, dying | **Fights** | The front of its turret has no armour tiles in the file |
| Locker | Model show | Nothing | **Display only** | Fight and all movement: pod pitch, wheels, breaking |
| Gantry | Model show | Nothing | **Display only** | Fight and all movement: legs, steering, turret, muzzle banks, breaking |
| Sealed player (Wracker v01) | You, everywhere, and model show | Every move the game has, posed by code | **Works in the game** | See the list for Astra |
| Halyard (strike) | In your hands, on your back, model show | Bolt, magazine | **Usable**, key 1 | The drawn barrel is 13 cm longer than the game counts |
| Scupper (strike) | In your hands, on your back, model show | Bolt, drum | **Usable**, key 2 | The same 13 cm. The game holds 5 shots; the model's cassette was drawn for 6 |
| Bodkin (strike) | In your hands, at your hip, model show | Slide, magazine | **Usable**, key 3 | The drawn barrel is 3 cm longer |

Left out on purpose: the older `stage-03-extra-wracker-runtime.glb`, because its face and eyes show, and the runtime
Halyard and Scupper, because the three strike guns belong together. The yard itself is still grey boxes.

**Guns, and what did not change.** The bones inside the strike files are read directly. Measured from grip to muzzle:
Halyard 0.703 m, Scupper 0.635 m, Bodkin 0.223 m, as Astra reported. The shot, aim, damage and cover rules are the ones
from before. The game still starts a shot 0.85, 0.75 and 0.45 m ahead of the shoulder, while the drawn muzzles are at
0.98, 0.88 and 0.48 m. Close to a wall, a long gun can be drawn up to 13 cm into it while the shot still counts as clear.
The guns' own fire and reload clips are not played: the game moves the bolt and the magazine itself, so they match the
reload times.

## What was checked, and how

**Automatic, on Linux, at this commit**
- 107 of 107 game tests (18,219 assertions). These include: the bones of the four fighting robots within 1.2 cm of the
  file, their hit boxes against the visible meshes, their muzzles, and the bones and barrel lengths of the three guns.
- The self-test, which presses real keys in the real game, passes. It includes walking up to the models.
- Every mesh of the six robots is closed.

**Automatic, on Windows**
- Version 1 (`87167ee`, six robots, before the guns and the player): Release build without errors, 106 of 106 tests.
  Not launched.
- This version (`4329fd5`, every new model): Release build without compiler errors, 107 of 107 tests (18,219 assertions).
  Not launched, so nobody has seen it on Windows. Folder:
  `%USERPROFILE%\Documents\Projects\Standard\build\wrackline_stage03`.

**Looked at in the engine, as pictures and clips, not by playing**
- The robots: fit, hit-box outlines, losing parts, dying.
- The player with the guns: aiming level, up and down, both shoulders, carrying, reloading, swapping, creeping, running,
  sprinting, crouched, sliding, rolling, climbing, swimming, bandaging, dead. No skin and no gap at the neck or wrists.
- A fresh reviewer read the code of the robots, and another that of the guns, the player and the show area. What they
  found was fixed or is listed here.

**Human play**
- Stage 03: none.
- Older baseline only (`3a02994`, Windows, Movement course): Ryan said movement was better/improved. What it was compared
  with was unclear. This says nothing about Stage 03.

## Weak or untested

- Nobody has seen Stage 03 on Windows. Frame rate on a real graphics card and sound are untested.
- Breaking and dying with the real meshes was checked by eye and by a reviewer's 96 simulated kills, not by a standing test.
- Hit-box cover of the Bulwark's body is 93%; the other three are at 97% or more.
- With your back to a wall the player turns see-through, and you can see inside the helmet and the gun.
- In a roll, a slide or lying dead, the guns on the back and hip pass through the ground.
- While you aim, the gun on the back fills part of the lower left of the screen.
- The tests don't contain the show models as solid objects; only the self-test walks there.

## For Astra: sealed Wracker v01

File `wracker.glb`, SHA-256 `92efb420…a9876ce`. It is viable and is the player in this demo. Pictures:
`in-engine/player-poses.png` and `in-engine/player-details.png`. None of this blocks the demo.

1. **Knee panels lift off** (`body`, bones `thigh_L/R` and `shin_L/R`). Crouched with the knee at about 90 degrees, the
   panel stands off the leg with a visible gap along its side. In a slide its lower edge sticks out past the shin as a
   sharp corner. Details picture, top left and top middle.
2. **Open gloves don't hold** (`hand_R`, `hand_L`). There are no finger bones and the palm is open, so the right hand lies
   beside the grip instead of round it, and fingertips of the left hand come through the Halyard's lower rail. A closed
   grip pose built into the glove would fix most of it. Details picture, top left, top right and bottom left.
3. **Moiré on the shield** (`body`, bone `head`). Looking down, a fine striped pattern shows on the lower shield. Either
   two surfaces lie very close together or it is the game's own shadow on the curve; I haven't settled which. Details picture, bottom middle.
4. **Thigh pouch** (`body`, bone `thigh_R`) sits where the Bodkin hung. I moved the pistol 9 cm back in the game, so nothing
   is needed unless the pouch should be the holster.
5. **Bending is fine** at the neck bellows, shoulders, elbows and wrists in every pose tried, including the tucked roll.

The model's shin is 0.416 m and the grey figure's was 0.455 m. The game now lowers the hips by about 3 cm for it.

## For Codex: robots

1. `bulwark.glb`: `plate_turret_L_1` and `plate_turret_R_1` are only side cheeks, 0.72 x 0.19 m. The robot sheet wants
   tiles on the front and sides of the turret.
2. `drover.glb`: `part_gun` is one finned barrel without a separate turning barrel mesh or bone. The sheet asks for a
   rotary gun that spins up.

Neither blocks the demo. Files: `/mnt/project-files/art/wrackline/stage-03/`.

## References to rivals or people as targets (listed only, nothing changed)

- `games/wrackline/README.md`, "Not in this test: … rival scavengers …".
- `games/wrackline/tests/test_guns.cpp`, about line 85: a kill-time row called `"player"`, the time to kill a person with
  100 health.
- There is no head-hit rule in the code. The firing lane has boards, plates and a Drover, no people.

## Running it

`wrackline.exe` opens the menu; area 7 is the model show. Options: `--pass-02` for the robots before Stage 03 with the
boxed player and guns, `--grey-player` for the boxed player with the new guns.

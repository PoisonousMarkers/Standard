# The new robots in the game

24 December 2026. Built on base 12 (commit `cc55ed55`). Local commit, not pushed: the repository is public.

**To take it over:** `git fetch new-robots.bundle new-robots` and merge it, or cherry-pick its nine commits in order: the four robots (`f68693c`), their torn parts and wrecks (`fa78be0`), a small one for wrecks and test poses (`0a54d86`), the Locker (`9e9d4a5`), the Bulwark (`f9c2a2f`), the Bulwark's cold radiator (`3683af3`), better wrecks for the Locker (`994317a`), the Bulwark (`da795e3`) and the Lark (`158d18d`). The bundle needs `cc55ed55`.

## The Locker and the Bulwark 

**Mark-Ryan has not approved their looks yet.** To go back to an old model:
- Locker: `git revert 994317a 9e9d4a5`
- Bulwark: `git revert da795e3 3683af3 f9c2a2f`

Each stands by itself. I tried each one alone on the version before the last four commits: it builds, and the tests that concern these robots pass. On the final version both go back without a conflict and give the same Locker and Bulwark code; I did not build that again.
The old files are also in `old-models/`, but do not just copy them over the new ones: what bullets hit is fitted to the model.

| | what is new |
|---|---|
| both | The `.glb` files from `art/wrackline/tripo-models/<name>/game`, byte for byte, and damage files that began as Codex's v03 and were improved by the thread "Plan all assets for Codex" (`art/wrackline/claude-repaint-1224/models`): torn, curled armour instead of spikes, and no bolts in the air. What bullets hit is fitted to the new shapes. |
| Locker | The launcher mount rises up to 8 cm with the highest wheel, because the mudguards would otherwise push into the rocket boxes. It stays down once both boxes are off. |
| Bulwark | The roof louvre opens to 60 degrees. It closes while the gun points back over it (from 130 to 150 degrees) and stays shut there, because there is no room for it under the turret. |

- So the Bulwark's roof radiator cannot be shot while its gun points straight back. The rear one still opens.
- The blended rams on the Bulwark's legs look joined and clean up close, and there is no change to see between 39 and 41 m.
- The Bulwark's roof radiator used to glow through its own wreck. It goes with the hull now.
- No flicker at the torn openings when the camera moves a few millimetres at a time.
- How much of the shape can be hit is 100 % for the Locker; for the Bulwark's body 97 %, its front 84 % and its gun 87 %.

## The four from before

The four `.glb` files are the ones in `art/wrackline/tripo-models/<name>/game`, byte for byte. No joint, piece, shape or paint was changed. The Halyard is not in this work; "Put the improved guns in-game" does the guns.

| | what is new |
|---|---|
| all four | What bullets hit follows the new shapes: 95 to 99 % of what you see is hit, and in the right piece 81 to 99 % of the time |
| Drover | The gun draws back 10 cm while its mouth and the ground in front light up red, then it fires and kicks. This replaces the barrels that spun up. |
| Lark | Bigger fans, narrower body, two gun barrels. The amber ring goes with the camera. |
| Picker | The head rises 3 cm and only then turns to where it last saw you. It looks ahead again and comes down before it fires. |
| Gantry | The head follows you up to 12 degrees either way, at no more than 20 degrees a second. It stays still while the ring or the beam is lit. The claws glow faintly, brighter when it has seen you and brightest in the beam. |

Saves from before still load.

## Torn parts and wrecks (second commit)

Codex's files, byte for byte, now show in the game:

| | file | when you see it |
|---|---|---|
| Drover, Lark, Picker, Gantry | `<name>_damage.glb`, `scar_*` | the torn mount under each piece, once the piece is shot off. The game's general splinters and soot spot stay away there. |
| Drover | `wreck_hull`, `wreck_turret` | once the turret has blown off: the gutted hull, and the turret that lies beside it |
| Picker, Gantry | `wreck_hull` | after a kill through the battery or the core |
| Lark | `wreck_lark.glb` (v04) | the wreck you search in a raid |

- The files are read when a robot first loses a piece, not when a raid starts.
- Soot is put on the wrecks as well. Without it they looked like clean grey steel beside the burnt legs.
- Legs and wheels stay the robot's own, in the pose it fell in.

## What was checked

- Locker and Bulwark, on commit `f9c2a2f`: all 73 test files (932 cases) pass, and the game played a raid on the grey ground by itself. After the last four commits I ran the six test files that concern them again (102 cases, all pass), not the rest and not the raid. The Long Flats and the full game were not run again. By picture: standing, aiming all round, firing, parts shot off, both kinds of wreck, and the change to a wreck frame by frame.
- One old test was loosened: a piece may now also lie on another loose piece (a tile lay on the thrown turret).
- The four from before: the game's own tests, all 73 files, 930 cases, pass. New ones cover each damage file fitting its robot's bones and showing at the right time, the Drover drawing its gun back, the Picker's head, the Gantry's turret and saves from before.
- The game playing itself with real key presses: the yard, a raid on the grey ground, and the whole game with its raids all pass. A whole raid on the real Long Flats, with every way out, passes too. The raid on the grey ground passes on the second commit too; the Long Flats and the full game ran on the first.
- The yard and the grey raid ran before the last small fixes (lights and splinters), and so were some of the pictures (Lark, Drover wreck, model show). The rest is from the finished commit.

- By picture: standing, moving frame by frame, warning and firing, parts shot off, wrecks, from 39 and 41 m (where the simpler version takes over; no difference to see), the Gantry's walk, ring and beam.
- A second pair of eyes went over the pictures. Fixed after that: splinters that hung in the air round the Picker's wreck, gun lights too dim on the Picker, claws unlit on the Gantry, the glow of the eye beside its lens, the Picker's red eye shining through its own hull onto the ground. The mouth of the Gantry's beam was also too wide for the new claws.

## Weak, or not checked

- **Not tried on a PC with a real graphics card.** All pictures are from a slow software renderer, so nothing is known about frame rate. `gantry.glb` is 21 MB (was 9.5), `picker.glb` 7.5 MB (was 5.1); Drover and Lark got smaller. The damage files add 22 MB (Drover), 7.6 (Lark), 8.3 (Picker) and 18 (Gantry).
- **Balance has shifted a little** and nobody has played it: the Lark's body is a smaller target and its fans are bigger ones.
- The Gantry's knee rams reach their end at about 18 degrees of bend, so on its knees they do not quite follow, and some rods stick out when a leg folds in the wreck.
- `bulwark.glb` is 11.5 MB (was 8.8), `locker.glb` 9.4 MB (was 10.7). Their damage files add 8.0 and 5.9 MB.
- The Locker and the Bulwark were not seen losing a piece in a real raid, only on the test floor.
- No robot lost a piece in the raid the game played by itself on the second commit, so the torn parts were seen on the test floor and in the Gantry fight, and in a raid only the Lark's wreck. The code is the same in all of them.
- The Gantry's torn opening is small for a machine that size. From one side its wreck looks whole.
- Bigger files have to be read in the middle of a fight, when a robot first loses a piece. For that moment you see the general splinters. How long that takes on a real PC is not known.
- The clip shows the Drover on the test floor, where shots have no muzzle flash. In a raid they do.
- The charging sound of the Drover is the old one; it fits.

## For whoever merges
- The software renderer used here (lavapipe) keeps one memory map per 4 KB block, and the number grows with every raid. Past 65,530 it crashes in the driver. Base 12 passes that number as well (159,000 in the full game run, 226,000 with the new robots), so it is not new. `sysctl -w vm.max_map_count=1048576` gets round it. Whether a real graphics card also keeps more memory with every raid is worth a look by the performance thread.

- Changed in the second commit: `RobotModel.*`, `Breakup.cpp`, `RobotSigns.cpp`, `RobotWounds.*`, `GantryScene.cpp` (where a test picture is taken from) and `test_fit.cpp`. A `<name>_damage.glb` beside a robot is picked up by its name.
- Changed for the Locker and the Bulwark: `RobotModel.cpp`, `Breakup.cpp`, `FitScene.*`, `main.cpp` (a comment), `Locker.*`, `Bulwark.cpp`, `Drover.cpp` (the Bulwark's thrown turret), `RobotSave.cpp`, `Robots.h` (a tile can have more than one box), and tests. Save key `raised` is new and may be missing.
- `--fit 64` to `66` show the Locker broken and as wrecks, `67` and `68` the Bulwark aiming at you.
- Changed in the first: `Drover.cpp`, `Lark.cpp`, `Picker.cpp`, `Gantry.*`, `GantryView.cpp`, `GantryScene.*`, `GantryTuning.cpp`, `Robots.*`, `RobotSigns.*`, `RobotWounds.cpp`, `RobotSave.cpp`, `SaveFields.h`, `FitScene.*`, and the tests of these.
- Save keys: `barrelSpin` and `barrelTurn` are gone; `headUp`, `headYaw` and the Gantry's `look` are new and may be missing.
- `--fit 61`, `62` and `63` show the Drover firing, the Picker looking round and the Lark flying. `--steps N` stops them there.
- `--pass-02` still shows the older models. Bullets hit the new shapes there too.

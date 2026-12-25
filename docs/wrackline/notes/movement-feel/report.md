# WRACKLINE: movement, round 3

24 December 2026. Guns and body solid to each other, containers opened by hand, the approved armoured player, and the third pass over the movement. This replaces the report of 22 December.

**Addition 3b, later the same morning: the new gear and the final guns.** See section 5.

**Nobody has played this yet.** What follows was measured by tests or seen in pictures from the engine on Linux. Whether it *feels* right only a person with a mouse can say.

## In short

- **Guns no longer pass through the player.** The game reads the real shapes of the body, the gear and all twelve guns from their model files. A gun is pushed out of the body, the arms go round the gun, and the ground pushes both. A new gun or a new body brings its own shape along, so nothing has to be tuned again.
- **The approved armoured player is in**, with its small pack, and holds, carries, aims and reloads all twelve guns.
- **Containers are opened by hand.** The player puts the gun away, steps up, opens each of the twelve kinds its own way, reaches in and takes things out. Wrecks and lost bags too.
- **Roll, jump, landing, slide and stops were rebuilt.** Two fresh reviewers marked the movement 4.5 of 10 at the start of this round and 6 of 10 near its end. The faults the second one put first (roll, jump, stops, getting up from a slide) were reworked after that mark, and nobody new has marked it since.
- Running speeds, jump heights, slide and roll distances are untouched. **F4** still switches to the old way of moving.

## 1. What works, and how to try it

Code: `wrackline-movement-round-3.bundle` in this folder, branch `claude/project-thread-epy1zv`. It needs common base 12 (`cc55ed55`) and holds the loot thread's container commits as their own. Nothing is pushed or merged.

| Commit | What |
|---|---|
| `0400378f` | everything but the new player |
| `4bb7a5f4` | only the approved armoured player and its small pack: three files. Leave it out and the old player is back |

Films: `film-movement.mp4` (beside the player and the player's own camera), `film-containers.mp4` (six kinds). Picture: `guns-on-the-player.jpg`, the eight long guns.

To try it: `wrackline` for the test yard, `--loot` for containers, `--game` for the whole game. `F4` compares old and new movement, F1 has the Motion numbers.

## 2. How it was tested

### Measured

- **All 974 game tests were run once with the new player, before the last changes to the sprint: 972 passed.** The two that failed were real (a held shotgun dipped 5.5 cm into the floor in a roll, a palm slipped 2 cm off the pistol in a jog). Both are fixed. After the last changes (below) the 97 tests that look at the player's movement, guns, reloads, camera and containers were run again and pass, some with wider limits; the others were not run a second time. A part of them (contact, guns, arms, reloads, moves, fit) was also run with the old player's files in place; one limit had to go 3 degrees higher for it.
- **The game played itself in five modes without a fault:** test yard, grey raid, looting, the whole game from menu to report, and a whole raid on the big map on foot. Repeated on the final code.
- **A long sprint had a fault that only the last measurement showed:** after about three seconds the right forearm sank 3 cm into the stock of the Halyard, the gun the player starts with, and of the Keelson, and stayed there. Both have their magazine behind the hand. They now have a sprint pose of their own, and a gun that is caught looks for a place with room for the arm. After a jump it can still take about a second to come free.
- In a run every knee gave the long guns a hard little knock. The hands now soften it: the hardest one between two pictures went from 30 to 80 mm down to about 10 to 17.
- New permanent checks: no gun stays in the forearm in a long sprint, no rattling gun in a run, no gun deep in the body in the hardest moves, no gun in the ground in a roll, a drum's lid goes over the rim and not through it, hands reach the place they open, planted feet stay put.
- How much of a gun is still inside the body, as a mean over all twelve (millimetres past the 12 that cloth hides, lower is better): stand 0.4, jog 1.8, strafe 2.0, sprint 1.6, aim 0.2, aim up 1.9, aim down 2.4, left shoulder 0.4, fire 0.5, crouch 0.2, crouch walk 0.8, slide 1.4, jump 1.6, reload 0.5, change guns 2.9, **roll 10.1**. Before this round standing alone was 4.3. The roll stays the worst: for a moment the body lies on the gun.
- The stride is the same at 30, 60, 90, 120 and 144 pictures a second.
- Cost: about 1 ms more for each picture on this Linux machine, which has no graphics card. **Not measured on the PC.**

**Limits I changed for the new body.** It is bulkier, so some checks set for the old one were loosened: how straight an arm may be (17 to 11 degrees of bend, 4 mm of reach), how high an elbow may come in a sprint (13.5 to 17 cm), where the elbow hangs when aiming (up to 5 cm above the grip), how fast a hand or magazine may move when a reload is broken off (about a tenth faster, a third with a bandage), how high the muzzle may point in a sprint (6 to 21 degrees; it stays at shoulder height), and how fast a hand may be when it is called off a container (12.5 to 14.5 m/s).

### Seen in pictures

I went through the whole movement run and all 26 container scenes from two cameras, 20 pictures a second.

- Good: sprint, steady jog, walking while aiming, looking round, changing shoulder, running uphill, the final stance.
- Better than before, now convincing to me: roll, take-off, stopping, getting up from a slide.
- Containers: all twelve kinds read well. One fault turned up and is fixed: the drum's lid hung in the air.

### Still weak

- **Landing:** the leg that catches the fall comes through quickly, and the feet glide a little in the lunge after it.
- **Stopping on a ramp:** the rear boot hovers for about 0.4 s before it settles.
- **Starting to jog:** the body sinks about 15 cm in one step.
- **Raising the gun to aim:** the stock comes up 8 cm too high for a moment, then settles.
- **Changing guns:** for a moment an arm can still be up to 5 cm inside a gun on its way to the back.
- **The rifle is mostly hidden behind the player** from the game's own camera, however it is held. That is a question for the camera, not for the pose.
- **A hand called off a bag** early is very quick for one picture (14 m/s).
- The slide holds nearly one pose in its middle.

### Not tested

- Nobody has played it, on any machine. It has not been built or run on Windows.
- A gamepad.

## 3. Files changed, and what this depends on

It depends on common base 12 and has the containers of the loot thread in it (`51cff31c`).

New in `games/wrackline/src`: `Contact` (solid shapes), `Searching` and `SearchView` (opening and searching), `StepUp`, `Roll`, `ReloadBody`, `OpeningReel` (films the containers).

Changed outside my own part:

| File | What |
|---|---|
| `Opening`, `Containers`, `assets/data/containers.json` | a loose lid can now fall and lean (`falls`); used by the steel drum |
| `PlayerModel`, `Arms`, `Trunk`, `Footwork`, `Rig`, `Reload` | the poses. **Other threads work in `PlayerModel.cpp` too**, so joining needs care |
| `Yard` | loads the solid shapes and the plates of the new player |
| `Sim`, `Loot`, `LootScene`, `RaidScene`, `PackScene` | tell the player which container is being opened, and how far |
| `README.md` | the new parts and how to measure |

## 4. Placeholders and what comes next

- Containers are plain boxes until their models arrive; the hands follow the numbers in `containers.json`.
- Everything is posed by code. The recorded-movement pack ($149.99) would mostly help the landing, climbing and getting up. Buying it is Mark-Ryan's decision.
- Question for Ryan: should the camera move a little so that the rifle shows? I suggest trying 10 cm further to the side first.

## 5. Addition 3b: gear and final guns

Code: `wrackline-movement-round-3b.bundle`, commit `85af6212` on the same branch. It is joined with the early base 13 and needs that (`3ce83c9f`). Picture: `new-gear-on-the-player.jpg`.

**New in it**

- Both vests, quiet boots, standard pack, big pack (repainted) and holster for the armoured player. A vest takes the place of the breast armour.
- A rifle on the back lies against whatever is worn there. Behind the small pack it hung about 15 cm away in the air.
- A pistol and its holster are kept clear of the leg as one. Before, the pistol gave way and the holster did not, so the pistol stood half outside it. The left holster is mirrored. The Sprat is too thick for the holster and hangs without one.
- Two pieces of the holster file were inside out, so the game did not draw its light plate. Corrected, and painted again by the asset thread.
- All twelve finished guns and 45 attachments.
- The Donkey's front hand carries the drum from below. It used to hang beside it.

**Measured**

- All 981 game tests pass on the joined version, some limits widened (below). The game played itself in five modes without a fault. After that only the holster's paint was exchanged; three of the five modes ran with it. The engine's own tests were run on base 13 by the demo thread, not again here; I changed nothing in the engine.
- Guns against the body, same measure as above, with the final guns: stand 0.9, jog 3.0, strafe 2.8, sprint 2.0, aim 0.1, aim up 1.7, aim down 3.0, slide 1.4, jump 1.5, reload 0.5, change guns 2.9, **roll 11.7**. With other packs and vests (measured with the old guns) nearly the same.
- New check: a gun on the back lies within 3 cm of whatever is worn, for every pack, with and without the heavy vest.

**Limits widened for the new shapes:** the head may move up to 0.02 s before the chest in a shot (the new Halyard: one picture earlier); magazine against hand 95 to 100 mm; a broken-off drawer search 690 to 720; a bandage begun in a reload 11 to 11.5 m/s and 1050 to 1080 degrees a second; switching between old and new movement (F4) in the middle of a reload 8 to 10.5 m/s; a rifle at the side in a slide 3 to 2 cm from the middle of the pack.

**Still weak:** the roll, as before. Aiming far down with the Donkey, about 16 mm (worst place). In a slide the rifle's upper end swings a hand's width off the pack.

**Memory:** by the guns thread's own count the guns and attachments need about 680 MB of picture memory uncompressed, before about 336. Base 13 now compresses pictures; how much that saves for these I have not measured.

## 6. Round 4: calm head, running arms, hands on the ledge (24 December)

Bundle `wrackline-movement-round-4.bundle`, commit f2eb56ef, on ac2ed8dd (demo 6). Films: `running-arms.mp4`, `hands-on-the-ledge.mp4` (each move at full speed, then at half speed; the side view is on the left, the game's camera on the right).

**What changed**
- Aiming with a long scope: the head used to be pushed aside in single jumps of up to 11 cm (Halyard and Longshore). It now takes one place beside the sight and moves there gently. A gun that is up also stays in front of the face.
- Running with nothing: the arms were still posed as if they held a gun. They now swing from the shoulder with bent elbows, and the chest faces forward.
- Sprinting with a pistol: the gun arm swings close to the ribs with the muzzle ahead and down; the free arm swings fully.
- Climbing and vaulting: the hands go onto the real edge and stay while the body comes over. One hand over a low wall, both on a high one; a rifle or pistol is held close. On steps lower than about 0.6 m no hand goes down.
- Jumping at speed: a free arm goes out for balance.
- No speed, climb time, jump height or camera changed. F4 still switches to the old way to move.

**Measured**: all 1,136 game tests pass, three of them new (`test_feel_hands.cpp`). Largest jolt of the head while aiming, walking and looking about, in the trial settings: Halyard 99 mm before and about 4 after, Longshore 107 before and about 8 after. The new test allows 12 mm at most for both. The other ten guns were measured before the change (3 to 18 mm while aiming), but only the Scupper and the Donkey again after it.

**Seen in pictures**: the films above, the vault with rifle and pistol, and the jump with a rifle.

**Only a person can judge**: whether it feels right in the hands, and how the head looks while aiming.

**Not done or known**: the game's own self-runs were not run on this round. The scope can still touch the helmet, by up to about 2 cm when looking about quickly with the Longshore. Other sights than each gun's own, and the four new helmets, were not checked. In the climb onto two metres the fingers hover a little over the edge for a moment. The gun held further out to the right was dropped for now.

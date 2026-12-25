# Movement and shooting: the first test

> Copied on 25 December 2026 from the design document in Figma, words only. The game has moved on since: where they differ, the code, `../STATUS.md` and the data files are right.

*BUILD FIRST · 1 OF 6*

## What to build and in what order

This page is everything needed to build the first playable test of movement and shooting. Nothing here depends on the raid, the loot or the town.

Every number on this page is a starting value to tune by playing. Put them all in data files that reload while the game runs (data/movement.json, data/weapons.json and data/robots.json), so tuning never needs a rebuild.

### The test answers three questions

**1: Is it good to move?.** 

Running, sliding and climbing around an empty yard should be enjoyable for five minutes with no enemies in it.

**2: Is it good to shoot?.** 

One rifle, one shotgun and one pistol should feel different from each other with your eyes closed.

**3: Are robots good targets?.** 

Shooting a panel off, or catching a machine while its radiator is open, should be satisfying each time.

### Build order

| STEP | BUILD | WHAT IT INCLUDES | DONE WHEN |
|---|---|---|---|
| 1 | Body and camera | Jog, sprint, crouch, jump, third-person camera with wall collision | You can cross the yard without the camera clipping or jittering |
| 2 | Full movement | Slide, mantle, roll, stamina, landing damage | The course on board 6 can be run without stopping |
| 3 | The rifle | Aiming, bullets, spread, recoil, reload, hit feedback, on static targets | A new player hits a 25 m target with the first magazine |
| 4 | Drover | Four driven wheels, a turret, plates, louvres that open, wheels and gun that break, sight and hearing | The kill times on board 5 are within 20% in play |
| 5 | Shotgun and pistol | The other two guns, weapon swapping | Each gun is the best pick for at least one target |
| 6 | Lark, Picker and water | A flying attacker, a close-range rusher, wading and swimming | A mixed fight stays readable |
| 7 | Bulwark | A rail gun with a red warning line, lobbed shells, radiators on the back and the roof | You win with cover and timing, not by trading shots |
| 8 | Line gun (stretch) | Fire a line into a plate and winch it off | Pulling a plate off is quicker than shooting it |

### Not in this test

Inventory (apart from a bandage), extraction, the first map and its tide, progression and final art. Grey boxes and placeholder capsules are fine until the models arrive.

*BUILD FIRST · 2 OF 6*

## Movement

Weighty but quick to respond. You are a person in sealed future armour, covered from head to foot, so speed comes from planning a route and using slopes, not from bouncing.

### Speeds and actions

| ACTION | SPEED | STAMINA | HEARD FROM | RULES |
|---|---|---|---|---|
| Jog (default) | 4.4 m/s | none | 18 m | Full speed in every direction except backwards, which is 3.6 m/s. |
| Sprint | 6.6 m/s | 10 per second | 30 m | Forward only, within 50° of where you look. Firing or aiming ends it. The gun is ready 0.20 s after it ends. |
| Aimed walk | 2.4 m/s | none | 8 m | Speed while aiming down sights. |
| Crouch | 2.0 m/s | none | 4 m | Body height goes from 1.8 m to 1.2 m in 0.18 s. You cannot stand up under a low ceiling. |
| Slide | 8.0 to 3.0 m/s | 12 | 22 m | Crouch while sprinting. Lasts 0.9 s on flat ground. Slopes over 8° downhill keep it going, uphill cuts it short. You can shoot from the hip and jump out of it. |
| Jump | 5.0 m/s up | 8 | 18 m | Rises 1.27 m and lasts 1.02 s. Covers 4.5 m from a jog and 6.7 m from a sprint. |
| Low mantle | 0.45 s | none | 10 m | Ledges from 0.5 to 1.2 m. Hold jump while moving at the ledge. Keeps 70% of your speed. |
| High mantle | 0.95 s | 10 | 14 m | Ledges from 1.2 to 2.2 m. The gun is lowered during the climb. |
| Roll | 4.0 m in 0.60 s | 25 | 20 m | A roll in the direction you are moving, or backwards from standing still. The body drops to 1.2 m, so it fits through the crawl space. No aiming or firing, and the gun is ready 0.20 s after it ends. No invulnerability. It works because robot attacks are aimed at where you were. |

### Input forgiveness

Jump still works for 0.10 s after leaving a ledge. Jump, slide and roll pressed up to 0.12 s early are remembered and happen on landing. Ground acceleration sharpness is 12, the engine's default. Air control is 25%.

### Limits on the body

**Stamina: 100 points.** 

Refills at 20 per second after 0.8 s without using any. If it hits zero, sprinting is blocked until it is back to 20. It never affects aiming.

**Weight: What you carry slows you.** 

Up to 15 kg: no effect. 15 to 30 kg: speed falls steadily to 88%. 30 to 45 kg: no slide, sprint tops out at 5.4 m/s. Over 45 kg: walking only.

**Falling: Safe up to 4 m.** 

Past 4 m you lose 12 health for each extra metre, so about 12 m kills from full health. Landing in 1.5 m of water or more halves the damage.

### Water and mud

| DEPTH | SPEED | HEARD FROM | RULES |
|---|---|---|---|
| Up to 0.3 m | 100% | +6 m | Splashes only. You can sprint and slide. |
| 0.3 to 0.7 m | 75% | 28 m | No sprint and no slide. |
| 0.7 to 1.2 m | 50% | 28 m | No sprint, slide or roll. You can still aim and fire. |
| Over 1.2 m | 1.8 m/s swim | 12 m | Gun put away. Each 10 kg carried above 15 kg takes 0.2 m/s off. |
| Deep silt | 70% | 8 m | Marked by a darker, glossy surface. No sprint. Quiet, so it is a stealth route. |

*BUILD FIRST · 3 OF 6*

## Camera and controls

Third person, over the shoulder. The camera shows your body, your cover and the robot at the same time, and moves in close when you aim.

### Camera

| SETTING | NORMAL | AIMING | NOTES |
|---|---|---|---|
| Distance behind | 2.6 m | 1.3 m | Blend over the gun's aim time, 0.16 to 0.24 s for the first three guns. |
| Shoulder offset | 0.45 m | 0.38 m | Right by default. Swapping shoulders takes 0.18 s. |
| Pivot height | 1.55 m | 1.55 m | 0.95 m when crouched, sliding or rolling, blended over 0.18 s. |
| Vertical field of view | 55° | 40° | Adds 5° while sprinting. Player setting from 50° to 70°. |
| Mouse sensitivity | 1.0 | 0.75 | Two separate settings. Raw input, no smoothing, no acceleration. |
| Looking up and down | −70° to +75° | same | Enough to look up at Lark and down a mantle. |

**Collision: Never inside a wall.** 

Sweep a 0.2 m sphere from the pivot to the camera. Move in at once when blocked, and ease back out over 0.25 s. Fade the player out when the camera is closer than 0.6 m.

**Shake: Small and short.** 

Firing moves the camera only through recoil. Explosions and heavy machines close by add up to 0.6° for 0.3 s. A setting turns all of it off.

**Aiming truth: The dot is honest.** 

Bullets leave the muzzle but fly to what the dot is on. If something close blocks the muzzle, a small cross shows where the bullet will really land.

### Controls

| ACTION | KEYBOARD AND MOUSE | GAMEPAD | TYPE |
|---|---|---|---|
| Move and look | W A S D and mouse | Left and right stick | Hold |
| Sprint | Left Shift | Left stick click | Hold, with a toggle setting |
| Crouch, or slide when sprinting | Left Ctrl or C | B | Toggle, with a hold setting |
| Jump and mantle | Space | A | Press, or hold to mantle |
| Roll | Left Alt | Right bumper | Press |
| Aim | Right mouse | Left trigger | Hold, with a toggle setting |
| Fire | Left mouse | Right trigger | Hold or press, depending on the gun |
| Reload | R | X | Press |
| Swap gun | 1, 2, 3 or mouse wheel | Y | Press |
| Line gun | G | Left bumper | Press |
| Swap shoulder | Q | D-pad up | Press |
| Use and pick up | E | Hold X | Press or hold |
| Use a bandage | H | D-pad down | Press |

*BUILD FIRST · 4 OF 6*

## Shooting

Guns are loud, heavy and sealed. Each shot matters, the gun settles quickly, and the sound tells every machine within earshot.

### What happens when you fire

**1: Find the aim point.** 

Cast a ray from the camera through the dot, up to 300 m. Add the current spread before casting.

**2: Leave the muzzle.** 

Aim from the muzzle to that point. If the muzzle is blocked, the bullet hits the blocker.

**3: Fly.** 

The bullet has speed and drop. Each 60 Hz step, cast a ray from its old position to its new one.

**4: Hit.** 

Read the body part from what was hit: plate, weak point, part or core. Apply damage, then play the feedback.

### The first three guns

*Halyard rifle*

*Scupper shotgun*

*Bodkin pistol*

|  | HALYARD, automatic rifle | SCUPPER, cassette shotgun | BODKIN, pistol |
|---|---|---|---|
| Best at | Weak points at 10 to 50 m | Stripping plates under 12 m | Fast, quiet finish. In every free kit |
| Damage | 18 | 81 (9 pellets of 9) | 20 |
| Time between shots | 7 steps, 514 a minute | 54 steps, 67 a minute | 12 steps, 300 a minute |
| Fire type | Automatic | Press per shot | Press per shot |
| Magazine | 28 | 6 | 12 |
| Reload | 2.2 s, or 2.7 s from empty | 2.4 s, swaps the whole cassette | 1.5 s |
| Bullet speed | 420 m/s | 300 m/s | 340 m/s |
| Damage over distance | 100% to 40 m, 70% from 80 m | 100% to 10 m, 30% from 22 m | 100% to 25 m, 60% from 50 m |
| Damage to plates | 60% | 140% | 50% |
| Time to aim | 0.22 s | 0.24 s | 0.16 s |
| Spread from the hip | 2.4° | 3.0° | 1.8° |
| Spread when aiming | 0.15°, plus 0.22° a shot, up to 1.6° | 2.4° | 0.25°, plus 0.5° a shot, up to 2.0° |
| Recoil per shot | 0.55° up, 0.25° either side | 3.2° up, 0.6° either side | 1.1° up, 0.3° either side |
| Heard from | 180 m | 150 m | 110 m |

One step is 1/60 s, the engine's fixed update. Fire rates are whole steps so that every gun fires at an exact, even rhythm.

### Handling rules

**Recoil: You control most of it.** 

Recoil moves the real aim. When you stop firing, 60% of it returns by itself over 0.25 s. The first four rifle shots always climb the same way, so bursts can be learned.

**Spread: Moving costs accuracy.** 

Jogging adds 0.8° from the hip and 0.3° when aiming. Being in the air adds 3°. Crouching takes away 25%. Spread settles at 6° per second.

**Swapping: Fast enough to matter.** 

0.45 s to swap guns, 0.30 s to the pistol. A reload that is interrupted after the magazine is out resumes from there.

### Feedback on every shot

| EVENT | WHAT YOU SEE AND HEAR |
|---|---|
| Fire | Muzzle flash, light and sound start on the same step as the input. The gun kicks back 4 cm and settles in 0.12 s. |
| Hit on a plate | Dull ceramic knock, white chips, a dark scratch. Small hollow hit marker. |
| Plate breaks off | Loud crack. The panel flies off as a real object and lands with a clatter. Breaking a louvre panel leaves the radiator bare and glowing. |
| Hit on a weak point | Glassy crack, amber sparks. Solid hit marker with a higher sound. |
| Part destroyed | The part stops working in view: the gun droops, the wheel drags. |
| Kill | All lamps go out over 0.4 s, the motors wind down, the wheels lock and the legs fold. No score text. |

*BUILD FIRST · 5 OF 6*

## Targets and damage

A robot is a set of parts, not a health bar. Where you hit it decides how long it takes and what it can still do.

### How damage works

**Core: The health that kills.** 

Damage to any bare body part comes off the core. At zero the robot shuts down.

**Plate: Stops everything behind it.** 

A plate has its own health and takes the whole hit, including the hit that breaks it. Then that area is bare for good.

**Weak point: 2.5 times damage.** 

Glows amber when it can be hurt. On a Drover or a Bulwark it is a radiator behind louvres that open when it runs hot. Closed louvres count as a plate.

**Part: Break it to change the fight.** 

Guns, wheels, fans and sensors have their own health. Damage to a part also counts at 50% against the core.

### The first four targets

*Drover*

*Bulwark*

*Lark*

*Picker*

| ROBOT | CORE | PLATES AND WEAK POINT | PARTS | BEHAVIOUR IN THE TEST |
|---|---|---|---|---|
| Drover, 1.5 m | 240 | Nose 90. Two turret plates of 60. Two side plates of 60. Louvres 60. Weak point: radiator behind the louvres, on the back of the hull | Gun 110: stops shooting and starts ramming. Sensor 40: sees 20 m and cannot hear. Four wheels of 70: one lost 70% speed, two lost 40% | Patrols at 2.0 m/s, fights at 4.5 m/s. Keeps 12 to 25 m away. Its rotary gun fires bursts of 12. After two bursts it dashes to a new spot with its louvres open for 3 s. Cannot climb above 0.4 m |
| Bulwark, 2.5 m | 700 | Nose 200. Sides 150 each. Turret 150 each side. Louvres 120 each. Weak points: radiators on the back and on the roof | Rail gun 220: starts ramming. Sight head 60: its aim freezes earlier. Six wheels of 120: each lost costs 15% speed | Charges for 1.5 s along a red line, then hits for 70. Cools for 3.5 s with its louvres open. Lobs three shells if you hide for 4 s. Fights at 3.0 m/s |
| Lark, 1.1 m wide | 45 | No plates. Weak point: camera underneath, always amber | Two fans of 30: lose one and it spins to the ground within 2 s. The guns cannot be shot off | Circles 9 m up, 20 to 30 m away. Dips its nose for 0.8 s, then dives over you at 9 m/s, firing 12 pairs of shots at 4 damage along a 12 m line. Climbs to 12 m and waits 6 s before the next dive |
| Picker, 0.55 m | 60 | No plates. Weak point: battery hatch on the back, always amber | Two emitter stacks of 30: each lost takes three pulses, and with none left it rams for 10. Four wheels of 25: one lost and it crawls at 1.2 m/s, still firing | Weaves toward you at 6.0 m/s and stops 5 m away. Charges for 0.6 s, then fires six pulses of 4 damage at knee height, out to 8 m. Drives off for 2 s with its battery toward you, then comes back |

### How long a kill takes

Calculated from the gun table, with every shot hitting at close range. Reloads are included. Real fights will take about twice as long.

| TARGET | HALYARD | SCUPPER | BODKIN |
|---|---|---|---|
| Drover from the front, through the nose plate | 2.6 s, 23 shots | 2.7 s, 4 shots | 5.3 s, 21 shots |
| Drover from behind, louvres open | 0.6 s, 6 shots | 0.9 s, 2 shots | 0.8 s, 5 shots |
| Drover from behind, louvres closed | 1.3 s, 12 shots | 1.8 s, 3 shots | 2.0 s, 11 shots |
| Lark, on the body | 0.2 s, 3 shots | 1 shot | 0.4 s, 3 shots |
| Picker, on the body | 0.4 s, 4 shots | 1 shot | 0.4 s, 3 shots |
| Bulwark from the front, through the nose plate | 11.8 s, 58 shots | 10.5 s, 11 shots | 16.0 s, 55 shots |
| Bulwark on a radiator, louvres open | 1.8 s, 16 shots | 2.7 s, 4 shots | 3.9 s, 14 shots |

The vest takes damage before health does. Health never comes back by itself, only from healing items such as a bandage.

### How a Drover notices and fights you

| STATE | STATUS LAMP | WHAT IT DOES | CHANGES WHEN |
|---|---|---|---|
| Working | White, slow pulse | Drives its route. Stops at points along it for 4 s with its louvres open | It sees or hears something |
| Curious | White, slow sweep | Stops, turns the turret, then drives to the last sound or sighting | Notice meter fills, or 8 s pass |
| Hostile | Red, steady | Bursts of 12 shots at 3 damage each, 1.6 s apart. Two bursts, then it moves and cools | Out of sight for 6 s |
| Searching | White, fast sweep | Checks the last known spot and two nearby hiding places | Sees you, or 20 s pass |

**Sight: 90° cone, 45 m.** 

The notice meter fills in 0.4 s at 5 m and 2.5 s at 45 m. Crouching doubles that time. Half cover adds another half. Within 8 m it notices you in any direction unless you are crouched.

**Hearing: Uses the movement table.** 

A sound heard within its range sends the Drover to Curious. Gunfire sends it straight to Searching.

**Fair warning: 0.6 s before each burst.** 

The hull settles lower and the barrels spin up. The burst is aimed where you were 0.25 s ago, so a roll or a slide beats it. The turret turns at 70° a second, so up close you can outrun it.

*BUILD FIRST · 6 OF 6*

## Engine work and the test yard

Checked against the engine code on the main branch. Most of the base is there. The gaps are the third-person body, layered animation and a gun system.

### What exists and what is missing

| NEED | ALREADY IN THE ENGINE | TO ADD |
|---|---|---|
| Walking body | CharacterController: slopes, 0.4 m steps, jumping at 5 m/s, pushing objects | Change capsule height while running (settings are fixed once it is created). Slide, mantle and roll on top |
| Third-person camera | Camera, and sphere casts for collision | The camera itself. The only player controller today is first person and has no gravity |
| Animation | Skinned models, clips, cross-fades, joint positions, a function that blends whole poses | Upper and lower body playing different clips, and bending the spine to aim |
| Bullets | Fast raycasts with layers, contact events, particles, 3D sound with muffling through walls | Gun system, spread, recoil, bullet list, hit markers |
| Robot parts | Rigid bodies, joints that break under force, joint positions on animated models | Hit shapes that follow the moving parts, plates that detach, louvres that open and close, part health |
| Robot thinking | Navigation mesh, crowd steering, line-of-sight rays, Luau scripts | Sight and hearing, the four states, attack choice, and four and six-wheel driving with a turret that aims separately |
| Water | Water volumes with waves, depth lookups and floating objects | Wading and swimming for the player body |
| Tuning | JSON files and hot reload for assets and scripts | Reloading the movement, weapon and robot files while playing |

### The test yard

A grey-box yard of 120 by 80 m called The Slip, with the Bulwark ground beside it. One scene, opened from the main menu, with a restart key.

| AREA | WHAT IT HOLDS |
|---|---|
| Movement course | Walls of 0.5, 1.0, 1.2, 2.0 and 2.4 m (the last one cannot be climbed). Ramps of 8°, 15° and 25°. Gaps of 4 and 6 m. A 1.3 m crawl space. Drops of 3, 5 and 8 m. |
| Water tank | Steps down to 0.3, 0.7, 1.2 and 2.0 m of water, plus a strip of deep silt. |
| Firing lane | Targets at 10, 25, 50 and 80 m. A plate rack. A board that shows damage, time to kill and hit rate. |
| Drover pen | 30 by 30 m with low and high cover, ledges the Drover cannot climb, two ways to get behind, one patrolling Drover. |
| Bulwark ground | 60 by 40 m of open silt with concrete blocks 1.2 and 2.5 m high, and a 3 m platform to drop onto its roof from. |
| Mixed arena | 40 by 40 m with one ruined building, one roofed corner and a few 0.6 m ledges. One Drover, one Lark and two Pickers. Resets when cleared. |

### Ready to move on when

**Response: No felt delay.** 

Input to first visible change takes no more than two frames at 60 frames a second. The yard holds 60 on the target PC with the mixed arena running.

**Control: The course flows.** 

Three clean runs in a row with no snagging on edges, no camera inside walls and no mantle at the wrong moment.

**Choice: Every gun earns its slot.** 

In the mixed arena, players use at least two guns without being told to, and go for the radiator once they have seen it open.

# WRACKLINE robots for Style C

**Changed on 22 December, 06:30 UTC.** Mark-Ryan decided that all six robots are pure fighters. Nothing calls, steals, hides,
stores loot or carries containers any more. Weapons, sizes and weak points follow Codex's combat drone board in Figma.

**Changed at 07:35 UTC,** after the test was built: Picker pulses now have a width, and the Picker and Bulwark have the values the sheet was missing.
These are still proposals. Nothing about the models changed.

**Changed at 06:36 UTC,** after Codex checked its models: the Lark is about 1 m long instead of 0.75, and the Picker's pulses
start at its emitters and level out at 0.35 m. No damage, health or timing changed.

- **New behaviour:** Lark and Picker, both now armed. Both are in the test yard.
- **New gun, same damage:** the Drover's burst is 12 shots at 3 instead of 4 at 9.
- **Unchanged:** the Bulwark, all part health on the Drover and Bulwark, and the three player guns.
- **New sections, not needed for the test yard:** Locker (step 3) and Gantry (step 5).

For the movement and shooting test and for Codex's models. Every number is a starting value that nobody has played yet.
Sizes and positions are measured from the Style C scripts (`art/wrackline/styles/src/style_c.py`), turned to the game's axes:
metres, +Y up, front is -Z, +X is the robot's right. The Picker, Locker and Gantry sizes come from Codex's notes instead.

Kept as they were: the three guns' damage, the roll, healing only from items, total burst damage (36), the 0.25 s aim delay,
notice times, hearing ranges, and the rule that every attack has a warning of at least 0.6 s.

Part names here match `art/wrackline/movement-test/model-conventions-style-c.md`, which stays the reference for bones, sockets and meshes.

## The new rule: sealed until they run hot

This is for the Drover and the Bulwark. They are sealed, so they can only shed heat by opening up. Firing builds heat. Then the louvres over the radiator
open and the radiator glows amber.

- **Closed:** the louvres are a plate. They have their own health and take the whole hit.
- **Open:** the radiator behind is the weak point and takes 2.5 times damage.
- **Shot off:** if the louvres are destroyed while closed, the radiator stays bare for good.
- Amber glow always means "hit this now". Nothing else glows amber. The status lamp is white: slow pulse when working, sweeping when curious or searching, and steady red when hostile. This replaces amber for working and cold white for hostile.

The other four have one weak point that is always bare and always glows amber: the Lark's camera, the Picker's battery, and the core on the back of the Locker and the Gantry.

**Red means an attack is coming:** hostile lamps, emitters about to fire, and every mark on the ground.

In code: a weak part behind a plate that the robot can switch on and off. The louvres need their own bone, hinged along their top edge, so the code can swing them open: `louvre` on the Drover, `louvre_rear` and `louvre_roof` on the Bulwark, all children of `hull`.

## The six fighters

| Robot | Weapon | Role in a fight | In the test yard |
|---|---|---|---|
| **Drover** | rotary gun | holds you at medium range | yes |
| **Lark** | two forward guns | strafes from the air | yes |
| **Bulwark** | rail gun, shell pods | breaks your cover from far away | yes |
| **Picker** | two stacks of pulse emitters | rushes at close range | yes |
| **Locker** | two pods of nine rockets | closes a lane | no, step 3 |
| **Gantry** | beam straight down, 18 missiles | turns the ground under it into a trap | no, step 5 |

**Fighting together (proposal).** No more than two robots start an attack in the same second. The others keep moving and wait their turn.

Robots still react to sound themselves. One shot brings a Drover or a Lark, a long fight brings a Bulwark. No robot tells another where you are.

## Drover, the fighter

| | |
|---|---|
| Size | 1.5 m to the top of the sensor (1.7 with aerials), 1.35 wide, 1.85 long over the wheels |
| Hull | 0.53 wide, 1.3 long, from 0.70 to 1.03 m up. You can shoot under it |
| Wheels | radius 0.25, centres 0.60 to each side and 0.67 to front and back |
| Turret | turns about (0, 1.06, 0.02), gun pitches about (0, 1.17, -0.10), from 15° down to 25° up |
| Muzzle | (0, 1.17, -1.06) with the turret forward |
| Eye | the sensor drum on top of the turret, (0, 1.42, 0.13) |

**Moving.** All four wheels are driven. It steers by driving its sides at different speeds, so it can turn on the spot and the wheels need no steering joint.
Patrol 2.0 m/s. Fighting 4.5 m/s. Repositioning dash 5.5 m/s. Hull turns at 60° a second, the turret at 70° a second in the world, so a sprint around it
within about 5 m outruns the gun. It climbs steps up to 0.4 m and nothing higher, so any ledge from 0.5 m up is safe ground. Keep navigation clear of gaps under 1.6 m.
Suspension is for looks and is moved by code: each wheel follows the ground, and the hull dips when braking and firing.

**Fighting.** Keeps 12 to 25 m away. It drives slowly (up to 2 m/s) while it fires: bursts of 12 at 3 damage, the same 36 in total as before, fired over the same time as the old burst of 4, 1.6 s apart, 0.6 s warning. The warning is the hull settling lower, the barrels spinning up and the lamp turning red.
After two bursts it dashes to a new spot and opens its louvres for 3 s. On that dash its back often faces you. That is the moment to shoot.
On patrol it stops at route points for 4 s with its louvres open, so sneaking up is rewarded.

**Seeing.** As now: a 90° cone, 45 m, but following the turret, which sweeps 60° each way on patrol. New: the drum also notices you within 8 m in any direction unless you are crouched.

**Gun shot off.** It rams: 0.6 s warning, hull low, then a straight run at 6.0 m/s for 25 damage, then 1.2 s stopped with the louvres open. You beat it by rolling aside or stepping onto a ledge.

| Part | Health | What happens |
|---|---|---|
| core (`body`) | 240 | shuts down: wheels lock, legs fold, louvres fall open, lamp goes out |
| `plate_hull_F` | 90 | front of the hull |
| `plate_turret_L`, `plate_turret_R` | 60 each | front and side of the turret, either side of the gun |
| `plate_hull_L`, `plate_hull_R` | 60 each | flanks of the hull |
| `plate_hull_B` | 60 | the louvres on the back of the hull, on the `louvre` bone |
| `weak_vent` | takes 2.5x | radiator behind the louvres |
| `part_gun` | 110 | stops shooting, starts ramming |
| `part_mast` | 40 | sight drops to 20 m, no all-round sense, can't hear |
| `part_wheel_FL`, `FR`, `RL`, `RR` | 70 each | one lost: 70% speed and a lean. Two or more: 40% speed, no dash, no ram |

**For Codex:** the back grille in the picture is only about 0.20 x 0.03 m, too small to aim at. Please make the louvres and radiator fill the back of the hull, at least 0.32 x 0.14 m.

## Lark, the strafer

| | |
|---|---|
| Size | 1.1 m wide, about 1.0 long, 0.4 high with the landing feet. The hit shape follows Codex's model |
| Fans | radius 0.21, centres 0.29 to each side |
| Guns | two, fixed, pointing forward. They are aimed by turning and tilting the whole body |
| Weak point | camera dome under the belly, 0.11 m ahead of the middle, always bare, always amber. About 0.16 m across |

**Between dives.** Circles you 9 m up and 20 to 30 m away, at 6 m/s, banking up to 25 degrees. 6 s from the end of one dive to the start of the next.

**The dive.**
1. Warning, 0.8 s: the nose dips, the fan whine climbs and the lamp turns red. The line is fixed at the end of the warning, through where you were 0.25 s before.
2. Flies along that line at 9 m/s, coming down to 5 m. The guns fire 12 pairs of shots at 4 damage each, walking along 12 m of ground, a pair for each metre. Standing still costs about two pairs, 16 damage.
3. Climbs to 12 m. Its camera faces the ground the whole way up. That is the moment to shoot.

A roll or a few steps to the side beats it. So does a roof: it does not dive when something solid is above you, and circles instead.
It no longer calls other robots.

| Part | Health | What happens |
|---|---|---|
| core | 45 | drops |
| `weak_camera` | takes 2.5x | faces down, so you hit it from the ground |
| `part_fan_L`, `part_fan_R` | 30 each | loses that side, spins and hits the ground within 2 s |

The guns belong to the body and cannot be shot off. **For Codex:** two socket bones, `muzzle_L` and `muzzle_R`, children of `body`, at the tips of the guns. The Lark in fit pass 02 has no gun parts or muzzle bones by those names. Until then the game can fire from 0.12 m either side of the middle.

## Bulwark, the heavy

| | |
|---|---|
| Size | 2.45 m to the top of the sensor (2.6 with aerials), 2.5 wide, 3.6 long over the wheels |
| Hull | 1.2 wide, 3.2 long, from 0.86 to 1.6 m up. The turret top is at 2.1 |
| Wheels | radius 0.44, centres 1.10 to each side, at -1.32, 0.16 and 1.36 along the body |
| Turret | turns about (0, 1.65, -0.10), gun pitches about (0, 1.86, -0.40), from 8° down to 25° up |
| Muzzle | (0, 1.86, -2.50) with the turret forward |
| Eye | the sight head, (0.27, 2.18, -0.34). The lamp is the sensor drum, (-0.10, 2.37, 0.42) |

**Moving.** Patrol 1.5 m/s, fighting 3.0 m/s. Hull turns at 30° a second, turret at 35°. Steers like the Drover. Climbs 0.5 m. Needs gaps of 3 m. Keeps 15 to 40 m away and sees 60 m.

**Rail gun.** Stops and charges for 1.5 s. A thin red line shows where the shot will go. The line follows you, then freezes for the last 0.4 s. It hits for 70 at up to 150 m and goes through thin cover, not concrete. 6 s between shots. After each shot both sets of louvres open for 3.5 s.

**Launcher tubes.** If you stay out of sight within 40 m for 4 s, it lobs three shells over your cover: 1.2 s in the air, landing circles marked, 40 damage within 3 m. The shells land about 3.3 m apart around where it last saw you. Once every 12 s. It keeps doing this after its gun is gone.

**Gun shot off.** From within 18 m it rams at 7 m/s for 55 damage after a 1.0 s warning. If it hits something solid it stands still for 3 s with the louvres open.

| Part | Health | What happens |
|---|---|---|
| core (`body`) | 700 | shuts down |
| `plate_front_1` and on | 200 for the group | ceramic tiles on the front |
| `plate_side_L_1`, `plate_side_R_1` and on | 150 for each side | ceramic tiles on the flanks |
| `plate_turret_L_1`, `plate_turret_R_1` and on | 150 for each side | front and sides of the turret |
| `plate_louvre_rear` | 120 | louvres on the back |
| `plate_louvre_roof` | 120 | louvres on the roof behind the turret. Reached from high ground |
| `weak_radiator_rear`, `weak_radiator_roof` | take 2.5x | radiators |
| `part_gun` | 220 | no more rail gun, starts ramming |
| `part_sight` | 60 | the red line freezes 0.8 s before the shot instead of 0.4 s |
| `part_wheel_FL`, `FR`, `ML`, `MR`, `RL`, `RR` | 120 each | each one lost costs 15% speed. All three on one side: it can't drive |

Tiles in a group share one health number. They fall off one by one as it drops, and the last one goes at zero.

## Picker, the rusher

| | |
|---|---|
| Size | 0.64 m wide, 0.97 long, 0.56 high, as measured from Codex's file in the environment brief |
| Weapon | two stacks of three pulse emitters, left and right, firing forward at knee height |
| Weak point | `weak_battery` on the back, always bare, always amber |

**The rush.**
1. Sees you from 25 m. Weaves toward you at 6.0 m/s, a turn every 1 to 2 s. You can outrun it by sprinting, not by jogging.
2. Stops 5 m away. Warning, 0.6 s: the emitters brighten and a chirp rises.
3. Fires six pulses at 4 damage in a 40 degree fan, out to 8 m. They leave the emitters at the height Codex modelled, drop to 0.35 m above the ground within the first metre, then fly level at 20 m/s. Each pulse is 0.4 m wide, or they would pass either side of someone standing still. Standing still at 5 m costs two pulses, 8 damage. All six, 24 damage, only hit at point-blank range. A jump, a ledge of 0.6 m or cover of 0.6 m beats them.
4. Turns and drives off at 6.0 m/s for 2 s with its battery toward you, then comes back.

It climbs steps up to 0.2 m.

| Part | Health | What happens |
|---|---|---|
| core | 60 | shuts down |
| `weak_battery` | takes 2.5x | on the back |
| `part_emitter_L`, `part_emitter_R` | 30 each | each one lost takes three pulses. With none left it rams for 10 |
| `part_wheel_FL`, `FR`, `RL`, `RR` | 25 each | one lost: crawls at 1.2 m/s, still firing |

It no longer takes, carries or drops items. **For Codex:** leave the emitters where they are. Socket bones `muzzle_L` and `muzzle_R` go at the true middle of each stack. The game bends the pulses down, so the model doesn't need to tilt.

## Locker, the rocket launcher (step 3)

1.33 m wide, 1.04 long, 0.98 high. Core 180. `weak_core` on the back, behind the pods, always amber.

- **Moving.** 2.5 m/s, keeps 20 to 45 m away. Hull turns at 45 degrees a second. The pods sweep 60 degrees to each side without turning the wheels.
- **Firing.** Warning, 1.0 s: the pods lift with a clank and red marks appear on the ground. One pod fires nine rockets over 1.0 s, flat and fast, across a strip 12 m wide. Marks are 1.5 m apart, 14 damage within 1.2 m, so at most two hit you. The other pod fires 2.5 s later.
- **Reloading.** 6 s standing still with the pods level. That is the time to go round it.
- **Weakness.** Solid cover from 1.2 m high stops the rockets. It cannot aim at anything closer than 8 m, so it backs away.
- **Parts.** `part_pod_L` and `part_pod_R`, 70 each: each one lost takes nine rockets. With none left it rams for 20. `part_wheel_*`, 40 each.

It no longer looks like a supply case and holds nothing.

## Gantry, the boss (step 5)

14 m high. Core 1,500. `weak_core` on the back, always amber. These numbers are a first guess and nobody has tried them.

- **Moving.** 2.0 m/s on its own route, turns at 15 degrees a second. It cannot turn while the beam is on.
- **Beam.** A red ring 5 m wide lights up under it for 1.5 s. Then the beam burns inside the ring for 3 s at 50 damage a second, and the ring creeps after you at 2 m/s.
- **Missiles.** When the ring lights up, two banks of nine mark a circle 8 to 12 m out, with two gaps left open. They land 1.5 s later, 20 damage within 1.5 m. If you are more than 15 m away it only fires missiles, four at a time.
- **Legs.** Four leg drives, `part_leg_FL`, `FR`, `RL`, `RR`, 900 each. Break one and it kneels for 8 s, which brings the core down to where you can hit it well. After that it moves at half speed.

It no longer has a hook, a container or a control deck to climb to.

## Kill times, every shot hitting

| Target | Halyard | Scupper | Bodkin |
|---|---|---|---|
| Drover, front, through the nose plate | 2.6 s, 23 shots | 2.7 s, 4 | 5.3 s, 21 |
| Drover, back, louvres open | 0.6 s, 6 | 0.9 s, 2 | 0.8 s, 5 |
| Drover, back, louvres closed | 1.3 s, 12 | 1.8 s, 3 | 2.0 s, 11 |
| Lark, on the body | 0.2 s, 3 | 1 shot | 0.4 s, 3 |
| Lark, on the camera | 1 shot | 1 shot | 1 shot |
| Bulwark, front, through the nose plate | 11.8 s, 58 | 10.5 s, 11 | 16.0 s, 55 |
| Bulwark, radiator, louvres open | 1.8 s, 16 | 2.7 s, 4 | 3.9 s, 14 |
| Picker, on the body | 0.4 s, 4 | 1 shot | 0.4 s, 3 |
| Picker, on the battery | 0.1 s, 2 | 1 shot | 0.2 s, 2 |
| Locker, on the body | 1.1 s, 10 | 1.8 s, 3 | 1.6 s, 9 |
| Locker, on the core | 0.4 s, 4 | 1 shot | 0.6 s, 4 |
| Gantry, on the core | 6.4 s, 34 | 7.8 s, 8 | 8.4 s, 30 |

## Guns

- **Halyard:** no numbers change. Bullpup, 0.80 m, built-in sight, magazine behind the grip.
- **Scupper:** the picture has a six-shot rotary cassette and no pump. So: magazine 6 instead of 5, and one 2.4 s reload that swaps the cassette instead of loading shell by shell. Damage and rate of fire stay.
- **Bodkin:** no numbers change.

## In the test yard

1. Rebuild the Drover and Lark first. Both use the areas they have now.
2. Then add the Bulwark in open ground of about 60 x 40 m, with concrete blocks 1.2 and 2.5 m high and a 3 m platform to drop onto its roof from.
3. The mixed arena is one Drover, one Lark and two Pickers. It was two Larks, but every robot shoots now.
4. Add one roofed corner to the mixed arena, so there is somewhere to hide from the Lark, and a few ledges of 0.6 m against the Pickers.

## Loot, now that robots hold none (proposals)

- **Supply cases.** Three to five sealed company cases at each site, in places that change each raid. A white light means unopened. Opening takes 3 s and is heard from 15 m. Size 1.2 x 0.8 x 0.8 m, the `loot_case` in the environment brief.
- **Rooms and workshops** stay as in the design document. Ledger pages move from the Gantry's control deck to offices at Keelyard and Outfall.
- **Wrecks.** You can still take parts of a robot you broke: plates, motors, cells. That is the robot itself, not cargo.
- **Your lost pack** is marked on the map in the next raid, for one raid. On the Long Flats, the first map, the tide leaves it on the wrack line above the place you fell.
- **Exits** do not change. None of them used a robot.

## What each robot asks of a layout

| Robot | Needs |
|---|---|
| Drover | gaps of 1.6 m or more. Ledges from 0.5 m are safe from it. A way round behind it |
| Lark | open sky to dive through, and some roofs that stop it |
| Bulwark | gaps of 3 m, long sight lines, concrete from 1.2 m high, and one high spot that looks down on its roof |
| Picker | flat ground to rush over, and ledges or low cover of 0.6 m |
| Locker | a lane 12 m wide and 20 to 45 m long, solid cover from 1.2 m along it, and a flank route to its back. Its rockets fly flat, so walls matter and roofs don't |
| Gantry | an open space of about 40 x 40 m, with cover at the edges |

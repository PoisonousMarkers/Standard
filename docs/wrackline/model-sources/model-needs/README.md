# What the game needs from each gun, robot and the player

For whoever makes the models, Tripo first. Written by Claude on 23 December 2026, from the models that are in the game or waiting for it and from the game's code.
The look comes from the reference picture. This page only says what the game needs under that look.

- `<name>.json` in this folder: every joint with its parent and place, every separate piece with the joint it follows, its box, triangles and material. These lists are read from today's files and are exact.
- `../reference-views/`: the references from the side, front, back, top and below, without words and on plain grey.
- `../reference-match/match.py`: puts a finished model next to its reference with the same camera and light.

## For every model

1. **File:** `.glb` in metres, +Y up, front -Z, robot's right +X. Robots and the player stand on Y 0, the Lark's origin is given by its joints. Scale applied, no Draco, no KTX2, PNG or JPG pictures inside.
2. **Pieces:** a piece that moves, falls off, is swapped or glows is a separate mesh with exactly the name in the list. Every piece is closed on all sides, because players see the cut once it is off.
3. **Joints:** names, parents and places as in the list. Each piece follows one joint completely. Only the player's body bends across joints. The joints must be in the skin: an empty node is dropped when the game loads the file.
4. **Triangles:** see the table. One picture set of 2048 x 2048 with colour, normal, and roughness with metal. The Gantry gets two.
5. **No light or shadow painted into the colour picture.** The game lights the model itself.
6. **Glow** is a material of its own on its own piece. Amber only on weak points, red only on the Picker's emitters and under the Gantry. The status lamp `eye_lamp` is white. Blue only on the player.
7. **No words or numbers** that can be read.
8. Under every plate, wheel, gun and mast is a dark mount or socket, so nothing looks hollow when it is gone.

| Model | Size today, X x Y x Z in m | Triangles today | Up to (proposal) | Reference |
|---|---|---:|---:|---|
| Halyard | 0.14 x 0.37 x 1.08 | 7,954 | 15,000 | `reference-views/halyard` |
| Scupper | 0.16 x 0.41 x 0.94 | 10,116 | 15,000 | `reference-views/scupper` |
| Bodkin | 0.05 x 0.21 x 0.27 | 3,386 | 8,000 | none, see below |
| Lark | 1.11 x 0.42 x 1.00 | 12,196 | 16,000 | `reference-views/lark` |
| Picker | 0.64 x 0.56 x 0.98 | 15,340 | 20,000 | none, see below |
| Locker | 1.36 x 0.99 x 1.03 | 26,232 | 30,000 | none, see below |
| Drover | 1.36 x 1.70 x 1.98 | 37,360 | 45,000 | `reference-views/drover` |
| Bulwark | 2.50 x 2.63 x 4.30 | 45,488 | 60,000 | `reference-views/bulwark` |
| Gantry | 11.72 x 13.96 x 10.65 | 51,212 | 90,000 | none, see below |
| Player | 1.80 tall | 39,600 | 45,000 | `wrackline-design/environment/visuals-sealed/04-Player-Sealed.png` |

The Drover, Lark and Bulwark references have the game's width and height already. They need no scaling. The gun references are shorter than the game's guns.

## Guns

**Halyard:** the closed thread "Make my own Halyard model" has worked it out. See `../halyard-claude/from-gun-mods/positions.md`. In short: pieces `body`, `bolt`, `barrel`, `sight`, `magazine`; 1.08 m long; the sight above the gun and open along Y 0.156; a straight copy of the picture puts the grip about 7 cm and the magazine about 5 cm too far forward and is too narrow for the magazines.

**Scupper**, 0.94 m. The reference is 0.71 m, so 1.31 times larger.

- Pieces: `body`, `stock`, `bolt`, `barrel`, `magazine` (the six-shot drum). The small sight belongs to `body`.
- The stock is swapped too, so the picture's frame has to be cut into `body` and `stock` behind the grip.
- Slots: barrel (0, 0.052, -0.150), drum (0, 0, -0.145), stock (0, 0, 0.441).
- Room for the 16 parts that go on it, measured from the parts: they reach 3 cm back from the barrel slot and are up to 11.2 cm wide; the drums start 1.2 cm above their slot and are up to 14.8 cm wide; the stocks reach 17.6 cm forward from their slot. The parts are `scupper_barrel_`, `scupper_magazine_` and `scupper_stock_` in the game's `gun-parts` folder. Put them on before calling the gun done.

**Bodkin**, 0.27 m.

- Pieces: `body`, `slide`, `barrel`, `magazine`. The slide moves back, and the sight sits on it.
- Slots: barrel (0, 0.036, -0.154), magazine (0, -0.115, 0.030).
- No reference picture in the near-future style exists. See the end of this page.

The game reads `muzzle`, `grip`, `support`, `magazine` and `bolt` (`slide` on the Bodkin) from the file. The slots are numbers in the game's data. Moving one means changing the data too.

## Robots

Turned by the game, so they need the right pivot and clean room to move: wheels, arms, shins, turret, gun, barrel, fans, pods, louvres. No animation clips.

**Drover**
- Weak point `weak_vent`: a glowing amber radiator that fills the back of the hull, at least 0.32 x 0.14 m, hidden behind the louvres `plate_hull_B`. The louvres swing open at the top edge, joint `louvre`. **The reference has only a thin grille there. That is not enough to aim at.**
- Shot off one by one: `plate_hull_F`, `_L`, `_R`, `plate_turret_L`, `_R`, `part_gun`, `part_mast`, four `part_wheel_`. The reference's smooth shell has to be cut into these plates, with a dark frame under them.
- **Gun:** the reference has one square barrel, today's model has a rotary one. The code takes both. A square barrel belongs to `part_gun` and there must be no piece called `part_gun_barrels`, because the game spins that one. What is lost: the spinning up that warns the player before a burst.
- Gun from 15 degrees down to 25 up. Turret all the way round without touching the hull.

**Lark**
- Two guns under the nose, fixed to the body, piece `body_gun`, muzzles at (-0.090, ...) and (0.090, ...) as in the list. **The reference has no guns.** They are needed: the robot shoots.
- `weak_camera`: a dome below the belly, about 0.16 m across, with an amber ring, seen from the ground. The reference's dome is smaller and has no ring.
- `part_fan_L`, `_R`: only the blades, turning in the open rings. Player shoots them from below, so they must be seen from there. In the reference dark slats cover part of them from below: leave most of those out.
- The shell comes apart when it dies: `body_core`, `body_duct_L`, `body_duct_R`, `body_tail`, `body_skid_L`, `_R`. The seams in the reference are in good places for the cuts.
- The body is 1.00 m long today with its guns, the reference's shell 0.67. The guns may stick out in front.

**Bulwark**
- `weak_radiator_rear` and `weak_radiator_roof`, each about 0.79 x 0.38 m, glowing amber, behind the louvres `plate_louvre_rear` and `plate_louvre_roof`, joints of the same names without `plate_`. Closed, nothing of the glow shows.
- Twelve single tiles: `plate_front_1`, `_2`, `plate_side_L_1` to `_3`, `plate_side_R_1` to `_3`, `plate_turret_L_1`, `_2`, `_R_1`, `_R_2`. The reference has more. Join some, but keep these names and about these places, because the hit boxes are there. At least 5 mm air to the shell below.
- `part_gun` moves on `gun` and slides back 0.28 m on `barrel`. From 8 degrees down to 25 up. `part_sight` is the sight head with its own joint, `part_mast` is one connected piece that stands on the turret, `body_launcher` the shell tubes.
- Six wheels, arms, shins and steering pieces.

**Picker**
- Two stacks of three red emitters, `part_emitter_L` and `_R`, on their own joints. The red is a material of its own.
- `weak_battery` at the back, bare and amber, about 0.27 x 0.11 m.
- Four `part_wheel_`, four `body_arm_`, `body_mount_hull`, `body_emitter_mount`.

**Locker**
- `part_pod_L` and `_R` with nine open tubes each, on the joints `salvo_L` and `_R` that tilt them. Nine `muzzle_` joints per pod.
- `weak_core` at the back, bare and amber, about 0.25 x 0.27 m. `body_mount_turret` turns 60 degrees to each side.
- Four `part_wheel_`, four `body_fold_`, `body_mount_case`.

**Gantry**
- Break one leg and only its two wheels go. The leg then stands on `body_steer_`, which needs a torn axle there.
- When it dies, one shin tears off at the knee: `part_leg_` with `body_steer_` and its wheels. So the lower end of each `body_strut_` and the top of each `part_leg_` have to be closed and good to look at. Nothing breaks at the hip.
- `weak_core` at the back of the turret, bare, amber, seen from the ground. The beam comes out at the bottom, `muzzle`, red. Nine rocket tubes on each side of the bridge with their `muzzle_` joints.
- Eight wheels.

**Broken parts:** each robot has a second file with torn mounts (`scar_...`) and burnt wrecks (`wreck_hull`, on Drover and Bulwark also `wreck_turret`), or gets one from Codex. They are made to fit today's shapes. If a robot changes shape, its second file has to be made again. That is a job for after the new shape is final.

## Player

- 1.80 m tall, covered from head to foot, no skin, hair or eyes. Look as in the picture. Mark-Ryan decided that the player's look stays.
- 51 joints as in the list, with fingers, collar bones and twist joints. At most 4 joints per vertex.
- **Without the pack.** Small, normal and big pack, two vests, quiet boots and the lost pack are files of their own that fit today's body. So the chest, shoulders, hips and shins must keep today's shape within about 1 cm, or all seven have to be fitted again.
- Pieces: `body_helmet`, `body_torso`, `body_arms`, `body_hands`, `body_legs`, `body_boots`, `body_harness`, `shoulder_light`. The boots are swapped, so `body_boots` ends in a clean seam at the shin.
- Today's player is already close to its picture. I would do it last.

## Models without a reference in the near-future style

Bodkin, Picker, Locker and Gantry never got one. The pictures in `wrackline-design/old-look-pictures/` show the look that Mark-Ryan replaced, so don't use them.

Proposal: first make a new picture of each, with today's model for shape and the finished Halyard or Drover for material and surface, and let Mark-Ryan look at the four pictures before a model is made from them.

## Not checked

- The triangle limits are proposals. Frame times with the finer models have not been measured.
- Nobody has put a Tripo model into the game yet, so the order of work after Tripo (cut, close, lighten, joints) is not known in detail.

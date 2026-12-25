# Models made with Tripo

Updated 24 December 2026. Mark-Ryan asked for Tripo to make the models. Halyard, Drover, Lark, Picker and Gantry are finished and wait for Mark-Ryan's look. For the Picker and Gantry Mark-Ryan chose the approved picture's own 3D shape instead of Tripo's. The Locker and Bulwark were finished the same way on 24 December; joints, limits and weak spots are in `locker/game/README.md` and `bulwark/game/README.md`. **None of them is in the game yet.**

## The finished files
Each `<name>/game/` holds `<name>.glb` (game's size and place, metres, +Y up, front -Z), `<name>_reference_above_game_below.jpg`, `<name>_sides.jpg`, `<name>_closeups.jpg` and `scripts/`.

| | triangles | pictures | pieces |
|---|---|---|---|
| Halyard | 10,680 (limit 15,000) | 2048, colour, roughness/metal/shadow, relief | body, bolt, barrel, sight, magazine |
| Drover | 44,904 (limit 45,000) | 2048 | hull, turret, gun, mast, plates, louvre, radiator, 4 legs of 3 pieces, 4 wheels |
| Lark | 15,896 (limit 16,000) | 2048 | core, tail, two ducts, two fans, guns, skids, camera, weak ring, winglets |
| Picker | 22,048 (earlier target 20,000) | 2048 | hull, head, two emitters, lamp, battery, 4 arms, 4 wheels |
| Gantry | 88,386 (earlier target 80,000) | two sets of 2048 | bridge, turret, lamp, core, 4 thighs, 4 shins, 4 feet, 8 wheels |
| Locker | 38,269 (limit 40,000) | 2048 | case, turret, lamp, core, two boxes, 4 folds, 4 wheels |
| Bulwark | 61,888 (limit 75,000) | 2048 | 48: hull, frame, turret, gun, mast, sight, tiles, louvres, radiators, 6 legs of 3 pieces, 6 wheels |

## What Tripo's files still needed (true for every robot and gun)
1. One closed lump of 0.5 to 2 million triangles, no pieces, no joints. It has to be cut, and every cut needs an inside.
2. The size and angle are off by some percent. Lay it over the game's model first.
3. Holes are painted, not open: vents, sight bore, muzzle.
4. Long straight edges and round parts are soft or lumpy, and light is baked into the colour. For the Halyard (shell, magazine, sight), the Drover's wheels and leg ends, and the Lark's guns, camera and fan rings, clean shapes were drawn on Tripo's measurements. The rest is Tripo's own surface.
5. Paint is laid on again in the house colours (#B4B3AA shell, #2E3032 graphite).

## Things the game needs to know
- **Drover joints moved** to fit the new legs (metres, game space, x and z mirrored): arm (0.290, 0.8692, 0.419), was (0.3569, 0.8428, 0.3649). Shin (0.430, 0.7222, 0.7985), was (0.5885, 0.7044, 0.5999). Louvre (0, 0.9575, 0.6725). Vent (0, 0.856, 0.640). Gun (0, 1.168, -0.100), barrel (0, 1.168, -0.2248), muzzle (0, 1.168, -1.060). Eye and lamp (0, 1.427, 0.130).
- Drover: hide `eye_lamp` when the mast is shot off, else it floats. No `part_gun_barrels`, because the barrel is square and must not spin. The gun may go from -15 to +25 degrees, but at -15 it touches the hull when the turret looks straight back (170 to 190 degrees). The wheels clear the legs up to 15 degrees of steering both ways; at 20 degrees one way the tyre touches.
- Lark: fan joints moved 2 mm to (0.292, 0, 0) left and right.
- **Picker:** no joint moved. The head turns all the way round only if the `gun` joint first rises 3 cm. Without that the emitters touch the deck and battery from about 3 degrees on (today's game model cuts into itself there too). Emitters may tilt from -8 to +2 degrees at rest, -14 to +10 when the head is raised and looks ahead, and 0 to +2 at every angle of the head. The wheel centres sit 14 mm further out than the wheel joints, along the axle, which does not show when they turn.
- **Gantry joints moved** (metres): thighs to height 11.200 (was 11.222). Wheels to (+-5.262, 0.836, +-2.545 and +-4.435), was (+-5.272, 0.878, +-2.552 and +-4.428). The turret can turn about 15 degrees each way before the amber box reaches the arms of the bridge; the beam head hangs on the same joint. The rams between thigh and shin stay in their barrels up to about 18 degrees of knee bend each way. Beyond that the rod comes out at the side, because the game has no joints of its own for the rams. Feet steer all the way round.
- Halyard: all 19 parts were tried on. The sight line is at y 0.156 with the open sight.

## Still weak or not checked
- Nothing was tried inside the game itself.
- Drover: paint is about 0.6 pixel to the millimetre, so it goes soft with the camera very close. The inner frame under the plates is rough. Hoses have visible corners.
- Lark: the line where the shell meets the fan rings is wavy, as in the reference. The outline of the shell is made of flat facets.
- Picker: wheel spokes have hard bends, the tow loops have visible corners, and the small screws on the pale shell are painted. The rear wheels touch the hull if their arms swing up more than about 3 degrees.
- Gantry: about 0.13 pixel to the millimetre or less, so feet and shins go soft when the player stands right beside them. The ribs on the hip and knee drums are painted, not real. The dome and the round parts of the head have visible corners against the sky. A dark sill was added under the amber box that the reference does not have, to close a ragged join.
- Halyard: magazine and grip sit about 5 cm further back than in the reference, because the game's slots are there. The housing over the magazine is larger for the same reason.

## Fresh from Tripo, not game-ready
`picker/`, `locker/`, `bulwark/` and `gantry/`: Tripo's own file in `source/` and a picture `<name>_tripo_raw.jpg`. Each is one solid lump of about 5 million triangles without joints, longest side 0.98 m, so it has to be scaled. Bulwark's antennas came out short, and it has no amber weak point yet. 55 credits each by the price page (40 + 15 for the detailed shape).

## Tripo facts
- "Left" means the model's own left side.
- Price page: H3.5 with 2K pictures 40 credits, 4K 50, detailed shape +15, four views from one picture 10. These three cost 260 by that list, with retries. The real charge shows only in Tripo's Usage History.

## Folders
- `<name>/source/`, `<name>/tripo-input/`: what Tripo got and gave.
- `tool/2026-12-23/`: `gk.py` (cutting, unwrapping, baking, joints), `sides.py`, and the Drover's scripts as an example.
- `tool/picker-example/`: how a game model is made from an approved picture's own 3D script, with steps. This is the fastest and sharpest way so far.
- `tool/work-finished/`: the scripts and Blender files of the finished three (unpack in `/root/work`).
- `unfinished/`: older versions, no longer needed.

## Can Tripo split a model into parts? (tested 24 December 2026 on its Halyard)
- `split-test/`: `halyard_split_compare.jpg`, `halyard_tripo_split.glb`, `halyard_tripo_split_filled.glb`.
- Yes. "Detailed" splitting gave 34 parts in under a minute. Magazine (part 5), muzzle and barrel (4 and 14), sight (8, 9 and its two knobs 31, 32) and bolt handle (16 left, 24 right) come apart in the right places. The bolt handles take the strip of their slot along.
- The cuts are ragged and open. Parts are named by number, with no pivots or slots, and all 34 together are about 480,000 triangles.
- Filling the holes took about 4 minutes and closed nearly all of them, but it redraws every part: the magazine got grooves that were not there, the barrel's base and the front of the shell came out messy, and the magazine has no neck that goes into the gun. The sight came out well.
- Price page: 40 credits for a split, 50 for filling. The real charge shows only in Tripo's Usage History.
- Mark-Ryan asked to hold all other Tripo work until they have seen this.

# Art direction and model list

> Copied on 25 December 2026 from the design document in Figma, words only. The game has moved on since: where they differ, the code, `../STATUS.md` and the data files are right.

*ART DIRECTION*

## Sealed, clean and still running

Near-future machines with ceramic shells over graphite frames. Realistic and quiet. The first map is wet silt under a grey sky. The looks of other maps are open.

*Drover*

*Lark*

*Bulwark*

*Picker*

*Locker*

*Gantry*

*Halyard rifle*

*Scupper shotgun*

*Bodkin pistol*

**The signature: Sealed until they run hot.** 

Closed shells with thin panel gaps and no exposed engine. When a Drover or a Bulwark overheats, its louvres open and the radiator glows amber. The other four show one amber spot. It is the one warm light in view.

**Shape: The weapon sets the outline.** 

You can tell each machine by its weapon from far away. Wheels, turrets and fans that could be built in the next few decades. Smooth shells, with detail only at joints, tyres and panel gaps. No faces.

**Player: Future armour.** 

Armour in the same near-future style as the guns and machines. Mark-Ryan picks one of five designs, so shape and colours are open until then. Covered from head to foot, face included, because the area is radiated: no skin, hair or eyes show. No amber and no hostile red.

### Colours

Shell off-white

*#BDB8AD*

Machine and gun shells

Graphite

*#2E3032*

Joints, frames, lower half of guns

Sensor glass

*#0E1012*

Camera bands and sensor drums

Coil copper

*#4E3528*

Gun coils and rails

Tyre mud

*#4D3E30*

Tyres and splashes

Wrecker blue

*#4DA3FF*

The player's shoulder light

Amber

*#FFAE3B*

Weak points, and nothing else

Cold white

*#EAF4FF*

Lamps on calm machines

Signal red

*#E5412F*

Lamps on hostile machines, and every attack warning

Wet silt

*#706454*

Most of the ground on the first map

### The first map

**Light: Low sun, high cloud.** 

Silver light that comes from the ground as much as the sky. Slack water is flat and bright. The flood brings a dark sky, and lamps show from further away.

**Ground: Wet has three looks.** 

Ribbed sand is safe. Smooth silt is slower. Dark, glossy silt is deep. Players learn to read it like a map.

**Space: Far things matter.** 

The Barrage closes every view to the south. Haze separates near, middle and far, so machines read as shapes first.

### Keep away from

Army camouflage and markings, glossy showroom white, neon strips, faces, skulls and spikes, human and animal shapes, and the 1970s retro-future look and machine shapes of ARC Raiders.

*MODEL LIST*

## What to make, and in what order

Sizes come from the Style C models. The triangle counts are targets.

### Sizes, to scale

Picker

*0.55 m*

Lark

*1.1 m wide*

Locker

*1.0 m*

Wracker

*1.8 m*

Drover

*1.5 m*

Bulwark

*2.5 m*

Gantry

*14 m*

| MODEL | NEEDED FOR | TRIANGLES | SEPARATE PARTS | CLIPS |
|---|---|---|---|---|
| Wracker (the player) | Step 1 | 40,000 | Future armour, to be picked from five designs. Face fully covered, gloves, boots, pack, vest, shoulder light, sidearm | None needed to start. Later: roll, two mantles, bandage |
| Halyard, Scupper, Bodkin | Step 1 | 12,000 each | Magazine or cassette, bolt, sight | None. Moving parts are animated in code |
| Drover | Step 1 | 35,000 | Nose, turret, side and louvre plates. Radiator, gun, sensor, lamp, four wheels | Shut down, optional. Wheels, suspension, turret and louvres are moved in code |
| Lark | Step 1 | 12,000 | Two ducts, two fans, two guns, camera, lamp | None. Fans and banking are moved in code |
| Picker | Step 1 | 15,000 | Two emitter stacks, battery, sensor, lamp, four wheels | None. Moved in code |
| Bulwark | Step 1 | 45,000 | Nose, side, turret and louvre plates. Two radiators, rail gun, sight head, sensor, lamp, six wheels | Shut down, optional. The rest is moved in code |
| Locker | Step 3 | 18,000 | Two nine-cell pods, targeting head, core, lamp, four wheels | None. Moved in code |
| Gantry | Step 5 | 120,000 | Four legs with wheels, beam emitter, two missile banks, core, lamps | Kneel, optional. The rest is moved in code |
| Flats kit, first map | Step 2 | 500 to 5,000 | Concrete blocks, trench walls, hull ribs, walkways, tanks, cable racks | None |
| Exits and supply case | Step 3 | 2,000 to 15,000 | Skip and pylon, bell buoy, boat, service hatch, causeway gate, supply case with a lid and a white light | Moved in code |

### File rules

**Format: GLB, in metres.** 

+Y up, the ground at the origin, facing −Z. One file for each model.

**Names: Parts the game can find.** 

plate_hull_F, weak_vent, part_gun. On robots, the eye and muzzle markers must be bones, because the engine drops empty objects.

**Plates: Separate meshes.** 

Each plate is its own mesh fixed to one bone, so it can come off and fall as an object.

*NEW MODELS · WAITING FOR APPROVAL*

## Five new models

Mark-Ryan has not approved these yet, and none of them is in the game. If they are approved, they replace the older pictures in this document. The first three come from Tripo. The Picker and Gantry are made from the approved pictures' own 3D shapes, as Mark-Ryan chose.

**10,680 triangles: Halyard rifle.** 

Weak spot: the magazine and grip sit about 5 cm further back than in the reference, because the game's slots are there.

**44,904 triangles: Drover.** 

Its gun has one square barrel. Board 03 still describes a rotary gun, whose spin-up warns you before a burst. Weak spots: the paint goes soft very close up, and the frame under the plates is rough.

**15,896 triangles: Lark.** 

Weak spot: the line where the shell meets the fan rings is wavy, as in the reference.

**22,048 triangles: Picker.** 

To turn all the way round, its head has to rise 3 cm first. Weak spots: the wheel spokes have hard bends, and the small screws on the pale shell are painted.

**88,386 triangles: Gantry.** 

The turret and the beam under it turn about 15 degrees each way. Past about 18 degrees of knee bend, the leg pistons slide out of line. Weak spot: the paint goes soft right beside the feet.

### Halyard rifle

*Reference*

*New model*

### Drover

*Reference*

*New model*

### Lark

*Reference*

*New model*

### Picker

*Reference*

*New model*

### Gantry

*Reference*

*New model*

### From all sides

*Halyard, new model*

*Drover, new model*

*Lark, new model*

*Picker, new model*

*Gantry, legs, feet and turret moved*

The Locker and Bulwark are not here yet. Codex makes those two.

*WEAPON MOCKUPS · WAITING FOR APPROVAL*

## Twelve guns

Designs. The game still has models made from the earlier draft, which Mark-Ryan approved. Mark-Ryan has not judged this final version. The tiers come from the weapon plan.

*1. Bodkin, pistol, tier 1, 0.27 m*

*2. Scupper, shotgun, tier 1, 0.94 m*

*3. Gaff, carbine, tier 1, 0.90 m*

*4. Halyard, assault rifle, tier 2, 1.08 m*

*5. Sprat, machine pistol, tier 2, 0.47 m*

*6. Fid, heavy pistol, tier 2, 0.33 m*

*7. Longshore, long rifle, tier 3, 1.30 m*

*8. Windlass, automatic shotgun, tier 3, 0.95 m*

*9. Donkey, belt gun, tier 3, 1.20 m*

*10. Keelson, heavy rifle, tier 4, 1.15 m*

*11. Bollard, heavy shotgun, tier 4, 1.00 m*

*12. Kedge, quiet pistol, tier 4, 0.38 m*

*WEAPON MOCKUPS · WAITING FOR APPROVAL*

## 45 attachments

Parts for the Halyard, Scupper and Bodkin. These are designs that are not in the game yet, and Mark-Ryan has not judged them. Only these three guns have parts so far.

**One band or bar: Tier 1, plain.** 

Bare machined metal.

**Two bands or bars: Tier 2, standard.** 

A white shell over dark grey.

**Three bands or bars: Tier 3, light.** 

The shell is cut open, with titanium parts.

### Halyard

*1. Long barrel, tier 1*

*2. Long barrel, tier 2*

*3. Long barrel, tier 3*

*4. Muffled barrel, tier 1*

*5. Muffled barrel, tier 2*

*6. Muffled barrel, tier 3*

*7. Brake, tier 1*

*8. Brake, tier 2*

*9. Brake, tier 3*

*10. Long magazine, tier 1*

*11. Long magazine, tier 2*

*12. Long magazine, tier 3*

*13. Magnified sight, tier 1*

*14. Magnified sight, tier 2*

*15. Magnified sight, tier 3*

*16. Open sight, tier 1*

*17. Open sight, tier 2*

*18. Open sight, tier 3*

### Scupper

*19. Choke barrel, tier 1*

*20. Choke barrel, tier 2*

*21. Choke barrel, tier 3*

*22. Short barrel, tier 1*

*23. Short barrel, tier 2*

*24. Short barrel, tier 3*

*25. Large magazine, tier 1*

*26. Large magazine, tier 2*

*27. Large magazine, tier 3*

*28. Heavy stock, tier 1*

*29. Heavy stock, tier 2*

*30. Heavy stock, tier 3*

*31. Folding stock, tier 1*

*32. Folding stock, tier 2*

*33. Folding stock, tier 3*

### Bodkin

*34. Long barrel, tier 1*

*35. Long barrel, tier 2*

*36. Long barrel, tier 3*

*37. Muffled barrel, tier 1*

*38. Muffled barrel, tier 2*

*39. Muffled barrel, tier 3*

*40. Long magazine, tier 1*

*41. Long magazine, tier 2*

*42. Long magazine, tier 3*

### Special magazines

*43. Halyard, heavy rounds*

*44. Scupper, slugs*

*45. Bodkin, breaker rounds*

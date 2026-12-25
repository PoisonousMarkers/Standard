# Halyard: which positions are fixed, and which come from the model

Read from the code at commit 0a5499f. Nothing here was tried in the game with moved positions.

All positions are in the gun file's space, in metres: +Y up, the barrel along -Z, so "forward" is a smaller Z.

## Read from the bones of the model

| Bone | Now | What the game takes from it |
|---|---|---|
| `grip` | 0, -0.087, 0.151 | The trigger hand goes there, all three axes |
| `magazine` | 0, -0.060, 0.226 | The magazine moves with it, and the hand goes there in a reload |
| `support` | 0, -0.023, -0.204 | **Only its height.** How far forward the front hand sits is a fixed number |
| `muzzle` | 0, 0.052, -0.552 | Its height puts the barrel on the line of the shot. Its Z is where the flash and the drawn shots start, plus the length a barrel part adds |
| `bolt` | 0, 0.052, 0.108 | The piece that jumps back. How far (0.051) is fixed |

`sight` is only read by a test. The `slot_...` bones and `eye` in Codex's files are not read by this version.

## Fixed numbers

| What | Value | Where |
|---|---|---|
| Slots | barrel 0, 0.052, -0.414; magazine 0, -0.045, 0.266; sight 0, 0.137, 0.05 | `gun_pieces.json`, `at` |
| Boxes that find the standard barrel, magazine and sight in the mesh | see the file | `gun_pieces.json`, `standard` |
| Eye points | standard 0, 0.138, 0.060; magnified 0, 0.180, 0.188 (tier 1: 0.163); open 0, 0.171, 0.127 | `gun_mods.json`, `eye`. The file counts from the shoulder: add 0, 0.052, 0.46 to get the values here. Nothing in the game looks from there yet |
| How far each barrel part moves the muzzle | 0.03 to 0.20 | `gun_mods.json`, `muzzle`. A test compares it with the tip of the standard barrel, to half a centimetre |
| Shoulder to the file's origin | 0.46 | `PlayerModel.cpp`, `kGunFits` |
| Front hand | Z -0.09 | the same line (-0.55 from the shoulder) |
| Shoulder to where the simulated shot starts | 0.85 | `Camera.cpp`, `gunLength`. It does not follow the model |
| Grip to muzzle along Z | 0.703, within 0.5 % | `test_fit.cpp`. The muzzle must also be the frontmost point of the mesh, within 1 % |
| Middle of the gun on the parts page | Z -0.11, 1.38 wide | `GunArt.cpp`, `kViews` |

## May the grip or the magazine move forward 4 to 7 cm?

**Both together, by the same amount: yes.** The room between them stays as it is. To change with it:

1. the bones `grip` and `magazine`;
2. the magazine slot in `gun_pieces.json`, and the box of the standard magazine there;
3. the number 0.703 in `test_fit.cpp` (0.663 at 4 cm, 0.633 at 7 cm).

Aim, damage and the start of a simulated shot do not change. The hands come closer together: 0.24 m along the gun now, 0.20 at 4 cm, 0.17 at 7 cm. If that looks cramped, move the front hand forward in `kGunFits`.

**The grip alone: yes**, with points 1 and 3. It makes more room for the magazines.

**The magazine alone: no.** The magazine sits behind the grip. The parts reach up to 0.051 ahead of their slot, so the Heavy one starts at Z 0.215, 6.4 cm behind the middle of the grip. Moved 4 to 7 cm it would be in the hand or in the grip.

**A magazine ahead of the grip** is another layout, not a shift. The code would take it from the bone and the slot, but the reload would have to be looked at, and the 4 long and heavy magazines would need room there.

The shape around each slot must stay as it is for the 19 parts to fit: the barrel collar, the magazine well and the top of the rail.

# New player model: what the movement code needs (v02, 23 December 2026)

Adds to `../player-skeleton-v01.md`. Everything there still holds: the 51 joints, space, skinning and mesh rules, test poses. Read out of the code and out of today's `wracker.glb`, not from memory. What is new here is marked **proposal**: the code does not do it yet, I will add it.

## Code
- `wrackline-movement-in-progress.bundle`, branch `claude/project-thread-epy1zv`, commit `1e45fef3`, on top of common base 12 (`cc55ed55`). Unfinished: 11 checks fail and it holds private test tools. Use it to try the model, do not build a demo from it.
- Model: `games/wrackline/assets/models/stage-03/wracker.glb` + `wracker.json`. New one: the same file name, so that nothing else has to change.
- Joints: `src/Rig.h`, `src/Rig.cpp` (names, twist, fingers), `src/PlayerModel.cpp` (`figure()` binds them, `pose()` moves them). Real shapes: `src/Contact.cpp`.

## Joints that must be there
All 51 of v01, spelled exactly so. If one is missing, the whole new way to move switches off. No hose or no pouches on the new design: keep the joint, give it no vertices.

Places today, metres, right side (left is the mirror):

| | x y z | | x y z |
|---|---|---|---|
| pelvis | 0 1.003 0 | arm | .206 1.414 0 |
| spine | 0 1.163 0 | arm_twist | .263 1.365 0 |
| spine2 | 0 1.243 0 | fore, elbow | .434 1.218 0 |
| chest | 0 1.324 0 | fore_twist | .591 1.083 0 |
| neck | 0 1.465 .010 | hand | .670 1.015 0 |
| head | 0 1.535 -.015 | thumb1 | .696 .984 -.031 |
| clav | .030 1.430 -.015 | thumb2 | .714 .954 -.055 |
| pack | 0 1.400 .130 | index1 | .741 .954 -.032 |
| back | 0 1.344 .283 | index2 | .770 .921 -.032 |
| hose | -.095 1.427 .230 | grip1 (middle finger) | .744 .951 -.010 |
| hip (right only) | .191 1.048 0 | grip2 | .776 .916 -.010 |
| pouch | .148 1.109 -.074 | thigh / thigh_twist | .105 .963 0 / .105 .849 0 |
| shin, knee | .105 .507 0 | foot / toe | .105 .090 0 / .105 .025 -.120 |

- **Fixed lengths in the code** (keep within 3 mm): shoulder to elbow 0.30, elbow to wrist 0.31, hip to knee 0.455, half shoulder width 0.205, half hip width 0.105. Shin to ankle is read from the file.
- **Palm**: the middle of the glove's palm skin must lie 0.070 from the wrist along the forearm's line and 0.026 to the palm side. All hands are laid on the guns by that place.
- Rest pose as today: arms 40 degrees below level out to the sides, palms down, thumbs ahead, fingers open. No joint is turned; only places matter. Scale 1, height 1.80, front -Z, right +X.

## Your extra joints: yes
- **Fingers (proposal).** Keep `thumb1/2`, `index1/2`, `grip1/2` where they are; `grip` becomes the middle finger. Add `thumb3`, `index3`, `grip3`, `ring1..3`, `little1..3`, each with `_L`/`_R`, children in a row, first ones under `hand`. Until I drive them singly, the code will bend ring and little like the middle finger and the last joints 0.7 of the one before.
- Collarbones, upper-arm and forearm twist, thigh twist and ball of the foot (`toe`) already exist and are driven. Do not add second ones.
- **Plate joints (proposal).** Name `plate_<what>_L/_R` or `plate_<what>`, parent = the limb it is strapped to. Rules go into `wracker.json`:

```
"plates": [ {"joint": "plate_shoulder_R", "follows": "arm_R", "against": "clav_R", "share": 0.5,
             "twist": false, "most": 60, "slide": [0, 0.012, 0], "slideAt": 90} ]
```
  `share` of the turn of `follows` seen from `against`; `twist` false: without its roll; `most` degrees; `slide` metres in the parent's space, reached at `slideAt` degrees. Send me numbers in that form and I build it.
- An elbow pad or knee cap that only needs half the bend: use `elbow_*` / `knee_*`, they do exactly that already.
- Fewer than 250 joints in all.

## Skinned or rigid
Up to 4 bones a vertex, a fifth is dropped without a word. Suit bends, plates 100% on one joint. As you propose.

## Real shapes: how the code reads them
- It takes **every mesh in the file** and works out what is outside by itself. No separate collision model, no special piece names. A shape belongs to the joint with the most weight.
- So each piece must be **closed and with its faces outwards**. Pieces may overlap and lie in each other. Open sheets without thickness count as nothing or as holes.
- Its grain is 10 mm for the body and 7 mm for guns: thinner fins and straps are not seen. Triangles cost only loading time.
- Pack, vests, holster and boots are files of their own (`small_pack`, `pack`, `big_pack`, `vest_50`, `vest_75`, `gear_holster`, `quiet_boots`), read the same way.
- Piece names the game does need: `body_torso`, `body_arms`, `body_hands`, `body_legs`, `body_boots`, `body_helmet`, and `body_harness` (hidden under a vest) and `body_boots` (hidden under quiet boots). More pieces are fine if their names begin with `body_`.
- 40,000 triangles is what runs today. 60,000 to 90,000 is my guess at a fair amount, not measured.

## Where armour gets in the way of guns
The first number is measured; the others are my estimates from today's body. Guns and arms already give way to each other and to the body, so thick armour pushes the gun away. What decides how good it looks, both sides because the shoulder can be changed:
1. **Butt pocket**: between x .12 and .21, y 1.30 to 1.43, nothing hard further ahead than z = -0.11 at rest. Today's chest is thicker there and holds the gun 8 to 15 cm too far out, so the front arm goes straight. The shoulder cap must stop outside x = .20 when the arm is level ahead.
2. **Cheek**: helmet no wider than .125 to the side below y 1.62, and chin no lower than 1.50.
3. **Arms**: upper arm no thicker than 6.5 cm radius, forearm 5.5, wrist 4.5, all plates included, and nothing hard on the inner side of either.
4. **Chest front** no further than z = -0.15 below the pocket, belly -0.13.
5. **Hips**: no hard plate further out than x = .22 between y .85 and 1.05, a holster and a swinging arm go there.
6. **Back**: guns hang at the pack. Without a pack the back should be flat to z = +0.14.

If the picture you have approval for does not allow one of these, keep the picture and tell me the number; the code can adapt, only the pose gets wider.

## What I need back
`wracker.glb`, `wracker.json` with pivots and plates, a picture of each test pose in v01, and a list of anything above that you could not keep.

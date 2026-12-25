# WRACKLINE player: skeleton, joints and skinning, v01

23 December 2026. For the Codex note about the player and worn gear. Basis: the engine and game code at `2045bf3`, measurements of today's `wracker.glb`, and what other games use. **Status:** the bone list, names and rules are ready to hand on. I am putting this skeleton into today's body as a trial; places marked "fit to mesh" may move a centimetre or two. I will say so if a rule changes.

## Why

Today's body has 19 joints and no neck, collarbones, toes, fingers or twist joints. So shoulders cannot rise, hands are fixed claws, the boot is one block, and elbows wring. The engine takes far more joints than this (limit 4096), so nothing here needs engine work.

## Space

- Metres, y up. **Front is -Z, the player's right is +X** (the game's own convention, as in `wracker.glb`). `root` at 0, 0, 0 between the soles.
- Height 1.80 with the helmet. Soles flat on y = 0.
- Every joint and the armature: scale exactly 1, transforms applied. Parents before children.
- Keep the old names exactly, with `_L` / `_R`; the game finds joints by name.
- Which way a bone's own axes point does not matter. The place does. Give no animation clips.

## The 51 joints

Right side given; left is the mirror (x negative). **Bold = new.** "Exact" means within 3 mm.

| Joint | Parent | Place x, y, z | | What it does |
|---|---|---|---|---|
| root | - | 0, 0, 0 | exact | no vertices |
| pelvis | root | 0, 1.003, 0 | exact | belt, seat |
| spine | pelvis | 0, 1.163, 0 | exact | waist |
| **spine2** | spine | 0, 1.243, 0 | exact | lower ribs |
| chest | spine2 | 0, 1.324, 0 | exact | ribcage, vest plates |
| **neck** | chest | 0, 1.465, 0.010 | fit to mesh | collar, bellows |
| head | neck | 0, 1.535, -0.015 | exact | helmet |
| **clav_R** | chest | 0.030, 1.430, -0.015 | fit to mesh | shoulder cap, vest strap over the shoulder |
| arm_R | clav_R | 0.206, 1.414, 0 | exact | upper arm |
| **arm_twist_R** | arm_R | a quarter of the way to the elbow | on the line | the upper third of the sleeve, does not roll with the arm |
| fore_R | arm_R | 0.434, 1.218, 0 | exact | forearm |
| **elbow_R** | arm_R | same place as fore_R | exact | half the bend; elbow pad and the outer crease |
| **fore_twist_R** | fore_R | two thirds of the way to the wrist | on the line | rolls with the hand; the cuff |
| hand_R | fore_R | 0.670, 1.015, 0 | exact | palm |
| **thumb1_R, thumb2_R** | hand_R, thumb1_R | at the thumb's root and its middle knuckle | fit to mesh | |
| **index1_R, index2_R** | hand_R, index1_R | at the knuckle and the middle joint | fit to mesh | trigger finger, on its own |
| **grip1_R, grip2_R** | hand_R, grip1_R | middle finger's knuckle and middle joint | fit to mesh | the other three fingers together |
| thigh_R | pelvis | 0.105, 0.963, 0 | exact | |
| **thigh_twist_R** | thigh_R | a quarter of the way to the knee | on the line | groin and upper thigh, does not roll |
| shin_R | thigh_R | 0.105, 0.507, 0 | exact | |
| **knee_R** | thigh_R | same place as shin_R | exact | half the bend; knee pad |
| foot_R | shin_R | 0.105, 0.090, 0 | exact | boot behind the ball |
| **toe_R** | foot_R | 0.105, 0.025, -0.120 | exact | boot ahead of the ball |
| **pack** | chest | 0, 1.400, 0.130 | fit to mesh | the whole pack; hangs from its top |
| back | pack | 0, 1.344, 0.283 | exact | carry point for a long gun, no vertices |
| **hose** | pack | where the hose leaves the pack | fit to mesh | middle of the hose; both ends stay with pack and helmet |
| hip_R | pelvis | 0.191, 1.048, 0 | exact | carry point for the pistol, no vertices |
| **pouch_L, pouch_R** | pelvis | top edge of each hip pouch | fit to mesh | loose pouches swing from here |

## What must bend, and how far

The mesh must hold its shape in these. They are also the test poses; please show a picture of each.

| Joint | Range |
|---|---|
| Neck and head together | 70° left and right, 45° up and down, 25° sideways |
| Spine, spine2, chest together | 45° forward, 20° back, 45° twist, 20° sideways |
| Collarbone | 25° up, 10° down, 25° forward, 15° back |
| Upper arm | hanging straight down, level in front, across the chest to the other shoulder, overhead |
| Elbow | 0 to 140°, bending on one hinge line only |
| Forearm roll | 80° each way, spread by the twist joint |
| Wrist | 50° up and down, 25° sideways |
| Fingers | open flat to a closed fist; index straight along the gun, and bent on a trigger |
| Hip | 110° forward, 30° back, 40° out |
| Knee | 0 to 140° |
| Ankle | 30° up, 50° down |
| Toe | 45° up, 15° down |

Whole-body checks: rifle at the shoulder, rifle low across the chest, sprint, deep crouch, sliding on the seat, arms overhead on a ledge.

## Skinning

- **At most 4 weights a vertex.** The engine drops a second set without a warning. Weights sum to 1; nothing below 0.02.
- Soft cloth blends over about one limb radius on each side of a joint. Middle loop half and half, with elbow and knee helpers taking the middle.
- Hard parts (plates, buckles, helmet, lamps): every vertex 100% on one joint. No gradient through a plate.
- No weight skips a joint: no hand weight above the elbow helper, no head weight below the collar.
- Left and right weights mirror.
- The glove must go at least 6 cm up inside the cuff, or the cuff over it, so the wrist opens no hole at 50°.
- `root`, `back` and `hip_R` carry no vertices.

## Mesh

- 35,000 to 60,000 triangles for body and helmet, without gear. Today's 38,000 is a fair amount; put it where things bend.
- Clean loops round every joint: 5 at shoulder, elbow, hip and knee; 4 at the neck; 3 at wrist, ankle, the ball of the boot and each knuckle; 6 rings along the forearm. Today's cloth is crumpled at random there and creases badly.
- **Folds follow the body**: a bunch behind the knee, inside the elbow and at the boot top, tension lines from the crotch and armpit. Not an even crumple all over.
- Rest pose as today: arms 40° below level, out to the sides, legs straight down. Palms down, thumbs forward, fingers open and slightly curled (about 15°). **Not a fist or a claw**; the game closes the hands.
- Wrist to middle fingertip 0.19, glove included. Sole 0.28 to 0.30.

## Worn gear

- Each pack, vest, pair of boots and helmet is its own file with the **same joint names and places**. It needs only the joints it uses and their parents, up to `root`.
- The bare body must be whole under all of it. Split it into named pieces so the game can hide what is covered: `body_torso`, `body_arms`, `body_hands`, `body_legs`, `body_boots`, `body_helmet`.
- Vest plates 100% on `chest`, lower edge may use `spine2`. Shoulder pads on `clav`. Nothing hard may reach further out than x = 0.17 at shoulder height, or the arm goes through it.
- Packs 100% on `pack`, loose parts on their own joint. Keep x -0.17 to 0.17 and stay behind z = 0.10, except the straps.
- Boots split at the ball: sole and upper bend there.

## What the game does, not the model

Elbow and knee helpers, twist joints, fingers, pack, hose and pouches are all driven by code. So is keeping the right forearm out of the Halyard's magazine, the left hand on the Scupper's hand stop, and the finger on the trigger. The guns keep their joints as agreed.

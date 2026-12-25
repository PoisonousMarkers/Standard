# Model fixes from the Stage 03 demo, version 4

From the game side, 22 December 2026. Demo branch `wrackline-stage-03`, commit `77ebcb1`, with Astra's fit v02 files as
delivered. Pictures are in `/mnt/project-files/art/wrackline/stage-03/in-engine/`. No model file was changed. None of this
blocks the demo. "Measured" means from the files or the posed figure; "judgement" is marked.

## Fit v02: accepted

- **Wracker.** Knees and closed gloves hold up in every pose tried. The right hand closes round all three grips.
- **Drover.** The barrels turn with separate recoil, and leave with the gun or the turret.
- **Bulwark.** The two front tiles sit clear of the turret, take shots from the front, and share their side's 150 health.

## Please fix

1. **Bulwark, turret side tiles** (`plate_turret_L_1`, `plate_turret_R_1` against `body_turret`). This is the flicker Ryan
   saw. Over 183 cm² a side the tile is less than 2 mm in front of the skin, and over 102 cm² the skin comes through it,
   by up to 7.5 mm for nearly all of that. Around z -0.46 to 0.26, y 1.74 to 1.92 m. Moving each tile about 1 cm outward,
   or sinking the skin behind it, would do. `flicker-turret-side.png`.
2. **Halyard, front of the handguard.** White shell and dark chin end in the same plane, z = -337 mm, and flicker from the
   front. `guns-sheet.png`, picture 7.
3. **Scupper, room for the front hand.** The support mark lies inside the drum. Only 18 cm lie between the two hands. The
   drum further ahead, or a grip behind it, would help. Picture 6.
4. **Halyard, magazine.** 13 mm behind the grip, so it goes up to 4 cm into the right forearm. Picture 5.
5. **Scupper, sight.** A solid 26 mm post fills 62% of the 42 mm window, and the frame leans 11 degrees. Picture 3.
6. **Halyard, muzzle.** A flat 48 mm disc without a bore.
7. **Bulwark, hull side tiles** (smaller). The hull's shoulder comes through the upper part of each tile over about
   500 cm², by up to 3 cm. It may be meant as an overlap; `body_hull` and tile faces lie within 2 mm over 60 to 90 cm² each.

## Style questions, not faults

- **Length.** Halyard 1.079 m, where `robots-style-c.md` says 0.80 m. Scupper 0.938 m. Shorter guns would also bring the
  drawn muzzle closer to where the shot starts (now 16 cm apart) and stick out less on the back.
- **Sight beside the face.** The helmet is wide: its centre is 14 to 16 cm left of the barrel line when aiming. A sight
  offset toward the helmet, or a thinner stock with a cheek cut-out, would look aimed.
- **Player against guns and robots.** Flat-shaded area 21% against 82 to 94%. Roughness 0.58 against 0.79 to 0.87. Texels
  per centimetre 14.7 against 2.5 to 5. Paint contrast 0.34 against 0.04. Only the player shows wear. Guns and robots match
  each other; the player is the odd one out. Which side should move is a design choice.

## Settled: the striped face shield

Not the model. The four captures you asked for, model and control, sun shadows on and off, show the same dots: 522, 520,
516 and 513 dotted pixels. They come from the game's reflection of the gun, which is grainy in a single frame and smoothed
over several. Our hidden test pictures draw only one frame. In a normal window with 120 frames, 23 are left. Short graininess
after a fast camera move is still possible and was not tested. The control model stayed out of the demo.
`shield-compare.png`.

## In the game, for information

- The stance changed so that the guns end at the shoulder; the guns' own origins are 0.46, 0.43 and 0.27 m ahead of it.
- The Bodkin still hangs 9 cm behind the thigh pouch, and the hips are lowered for the shorter shin, as before.

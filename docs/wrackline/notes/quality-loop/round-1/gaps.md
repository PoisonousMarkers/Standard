# Round 1: scores and the biggest gaps

Commit `8d47db0` (wrackline-everything-base-4). Three judges who made none of it, median of their scores. They were at most half a point apart.
Pictures: `jpg/`, clips as strips: `sheets/`. Every judge's full answer: `judges/all-answers.txt`.

| Field | Weight | Score | Goal | Points it could add to the total |
|---|---|---|---|---|
| Environments | 20 | 1.5 | 8 | 1.30 |
| Lighting and post effects | 15 | 3.0 | 8 | 0.75 |
| Effects | 10 | 3.0 | 8 | 0.50 |
| Robots | 13 | 5.0 | 8 | 0.39 |
| Character and animation | 13 | 5.0 | 8 | 0.39 |
| Guns and hands | 12 | 5.0 | 8 | 0.36 |
| Sound (not heard, from lists and measurements) | 7 | 4.5 | 8 | 0.24 |
| Screens | 10 | 7.0 | 8 | 0.10 |
| **Total** | | **4.0** | 8 | |

Frame rate isn't scored: it can't be measured on this renderer.

The aim all three judges named by themselves: **the picture behind the main menu (`26-menu`) is the look the raid should have.**

Left out on purpose, because Mark-Ryan has decided them: the suit's look, and the size and shape of the guns.

## Environments
1. The ground is one flat checker plane. Sculpted seabed: ripples, channels, banks, wet silt, standing pools, stones, weed. (02, 05, 07; about +1.8 for the field)
2. Sites are tinted boxes, told apart only by colour. One landmark finished first, each site with its own skyline shape. (02, 07, 08; +1.5)
3. The edge is a blank grid wall filling a third of the picture. Make it the Barrage: ribs, sluices, stains, tide marks. (01, 05, 06, 09; +0.8)
4. Cover is the same yellow block everywhere. 20 to 40 props, sunk into the silt, never two alike side by side. (02, 06, 08; +0.9)
5. No traces of people: names painted on, tracks, wrecks, litter. The cable ends in mid-air (05). (+0.4)

## Lighting and post effects
1. Sky, wall and floor share one mid grey. A plan of values: brighter band at the horizon, darker wet ground, a sun direction you can see, real darks. (05, 13, 14, 21; +1.3)
2. The sky is an empty gradient. Layered cloud with a break in it, fog and ambient colour taken from it. (02, 06, 11; +0.9)
3. Nothing answers light: no wet sheen, no reflection of the sky, no bounced colour. (01, 02, 03, 06; +1.0)
4. White specks along edges against the sky, and stair-stepped edges on figure, gun and machines. Seen enlarged in 12, 16, 17. (+0.5)
5. Shadow edges break into dots near the camera; no short contact shadow under feet, wheels and props. (16, 24, 10; +0.6)

## Effects
1. The explosion is a white petal shape. Flash, fire turning to dark smoke, thrown silt, dust ring, scorch. (23, 09; +1.3)
2. Water looks like marble with hard patches, pool blue in the tank and grey-brown in the raid. One look for the sea. (15, 04; +1.0)
3. Legs and gun turn plain white at the waterline; no rings, wake or drops. (15, 04; +0.6)
4. Rocket trails are rows of separate dots. (23, 25, 09; +0.5)
5. No mist, spray or dust in the air; hits don't tell materials apart. (13, 02, 05; +0.5 each)
6. Muzzle flash, shells and smoke hardly show (12, reload-side-2). Counts for guns, about +1.0 there: the biggest single gap of that field.

## Character and animation
1. The upper body hardly takes part in jog and sprint: no lean, no counter-turn of hips and shoulders. (11, move-side-1 and -2; +0.8)
2. The roll goes through a broken pose: on the helmet, both boots up, rifle upright like a post, then into the floor. (16, move-side-3; +0.6)
3. The two stowed guns hang away from the back, cross through each other and hide a swimmer completely. (17, 04, move-side-2; +0.5)
4. The jump is one held pose for 0.4 s, the landing hardly gives. (move-side-3; +0.5)
5. Bandaging and reloading can't be seen from the player's camera. (17, reload-game-0 to -3; +0.3 here, +0.7 for guns)
6. Aiming: helmet and stowed gun fill the left half and hide the held gun. (12, move-game-4; +0.5 for guns)

## Robots
1. Surfaces are clean flat boxes: no panel breaks, bolts, chips, salt or silt. Locker first. (24, 25, 22; +1.0)
2. Damage is a clean separation: spotless wreck, no torn mount, cables, scorch or lasting smoke. (24, 25; +0.8)
3. Calm, searching and fighting look the same but for a tiny lamp. (18, 13; +0.7)
4. No weight on the ground: no tracks, dust, spring travel or body roll. (18, 09; +0.6)
5. Small pale machines vanish against pale walls. (13, 14, 06; +0.4)

## Screens
1. The raid display is always fully open: eight exits, and up to four stacked messages that can contradict each other (06 says the sea is lowest and rising). Nearest one or two, the rest on a key; one message at a time. (04, 06, 09; +0.5)
2. After a raid: a plain list, half the panel empty. Worth, best find, found against brought, and a different mood for out and down. (28, 29; +0.4)
3. Test wording in players' screens. (01, 27, 32, 11; +0.3)
4. Two-line names cover the item's picture; the smallest grey text is hard to read. (33, 10, 30; +0.3)
5. The arcs for danger lie across the player's figure. (14, 03, 09; +0.3)

## Sound
1. 17 events without a recording, most of which already have a file (the unit tests fail on these too). (+1.0)
2. No middle and far version of the guns and big machines. (+0.8)
3. Takes of one sound differ by up to 8 dB: lark_shot 8.4, hit_core 8.2, line_fire 7.1. (+0.5)
4. Few takes of what repeats: shots 3 to 4, steps on silt, metal and water 3 to 4. (+0.5)
5. Peaks over full scale: lark_shot +1.0, part_break +0.5, drover_shot +0.2 dBFS. (+0.2)

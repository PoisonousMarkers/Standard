# Gun part models: plan for Codex

> **Changed on 23 December 2026: Codex makes no gun parts.** Mark-Ryan said: "The gun parts can be clean so current is fine." The models this page calls stand-ins are final and stay in the game, now in tiers ([the current page](../tiers/model-plan.md)). Of this page, the slots, markers, sizes and hand room still hold, and so does the section about the three guns in pieces. The order, and question E for the parts, no longer apply.

22 December 2026. For Mark-Ryan and Codex (Astra). **This is a plan, not a request to start.** Mark-Ryan asked for a physical model for every gun part and for parts that visibly swap out.

**In short:** 16 part models, plus the three guns delivered in separate pieces. Claude has made simple stand-ins for all 16, so the game can show every part and every swap now. A finished model takes a stand-in's place by having the same file name in `assets/models/gun-parts/`. No code changes.

- Every stand-in on its gun: `all-parts-side.jpg` and `all-parts-turned.jpg`. Close by: `close-up.jpg`.
- The stand-ins are made by `games/wrackline/tools/gun_parts.py`. Take the idea and the outline from them, not the detail.
- This adds to [batch 2](../../../wrackline-design/asset-plan/batch-02-guns-and-player.md), [batch 8](../../../wrackline-design/asset-plan/batch-08-gun-parts.md) and [the rules for every batch](../../../wrackline-design/asset-plan/00-rules.md). It doesn't edit them. What should change there is at the end.

## What stays as it is

- Ryan's choices: the Halyard is 1.08 m with its standard barrel. The red dot sits physically above the gun, with the aim in the middle. The established style stays exactly as it is.
- Defaults used on Ryan's word: all 16 parts stay, and the Scupper (0.94 m) and Bodkin (0.27 m) keep their lengths. The Scupper swaps its whole cassette of 6. The special rounds are normal ammunition, so they need no models of their own.

## What waits

| Waits for | Which models |
|---|---|
| **Question E:** which of Astra's comparison boards, if any, matches the established style. Nobody has checked | All of them: the three guns and all 16 parts |
| **The guns in separate pieces** (batch 2) | No longer needed before the parts. The game now cuts today's guns apart by itself, and the slots below fit today's guns |

So once E is answered, the parts may come before or after the guns, as long as the slots stay where they are.

## The slots

Every part's own origin (0, 0, 0) is its slot. These are the slots' places inside today's gun files, in metres: x to the right, y up, the barrel along -Z. The same numbers are in `assets/data/gun_pieces.json`.

| Gun | Barrel | Magazine | Sight | Stock |
|---|---|---|---|---|
| Halyard | 0, 0.052, -0.414 | 0, -0.045, 0.266 | 0, 0.137, 0.050 | none |
| Scupper | 0, 0.052, -0.150 | 0, 0, -0.145 | none | 0, 0, 0.441 |
| Bodkin | 0, 0.036, -0.154 | 0, -0.115, 0.030 | none | none |

## The three guns, in pieces

Batch 2 already asks for this. Each piece is closed on every side, also where it was hidden, because the player now sees it come off. "Slot" means the piece can be swapped.

| Gun | Body | Swappable pieces | Pieces the game moves |
|---|---|---|---|
| `halyard.glb` | Receiver, white collar in front with its dark ring, grip, trigger guard, cheek pad, shoulder end | **Barrel:** black tube with its brake and holes, and the thin tube that goes into the collar. **Magazine. Sight:** the whole red dot unit | `bolt`, `magazine` |
| `scupper.glb` | Receiver, top rail, frame sight, grip, trigger guard | **Barrel:** everything ahead of the receiver but the drum, so tube, vented white side shells and the block below. **Cassette:** the drum. **Stock:** shoulder plate, strut below, sling loop | `bolt`, `magazine` |
| `bodkin.glb` | Frame, dark front block, grip, trigger guard | **Barrel:** muzzle tube and the thin tube behind it. **Magazine:** also the part inside the grip | `slide`, `magazine` |

Where a piece comes off, put something behind it: a socket in the Halyard's collar, a bore in the front of the Scupper and the Bodkin, a magazine well, a rail under the sight, and a flat plate with a fitting where the Scupper's stock was.

## The 16 parts

Each file is **the whole part that goes on instead of the standard one**, not an add-on. Sizes are the stand-ins' real sizes: width x height x length along the barrel. Keep barrel lengths exact, because the shot flash is drawn at the tip. Other sizes may change by about a tenth.

### Halyard

| File | Size, m | What it looks like, and how a player knows it | Marker, from the slot |
|---|---|---|---|
| `halyard_barrel_long.glb` | 0.060 x 0.061 x 0.368 | **Thin, black and long.** White nut, slim ribbed tube, small slotted brake at the end | `muzzle` 0, 0, -0.318 |
| `halyard_barrel_muffled.glb` | 0.086 x 0.086 x 0.388 | **One fat white tube** with long dark grooves and dark end caps. Thicker than the collar | `muzzle` 0, 0, -0.338 |
| `halyard_magazine_long.glb` | 0.062 x 0.266 x 0.120 | **Tall and swept back**, nearly twice the standard depth, a row of small blue lamps down the side | none |
| `halyard_magazine_heavy.glb` | 0.099 x 0.152 x 0.114 | **Short, wide block** with three large rounds showing on each side | none |
| `halyard_sight_magnified.glb` | 0.074 x 0.086 x 0.287 | **Long scope** with a wide front glass, on two rings, with a white middle and a knob on top | `eye` 0, 0.043, 0.138 |
| `halyard_sight_open.glb` | 0.038 x 0.053 x 0.188 | **No tube at all:** a low rail, two ears and a thin post in front, a small ring behind | `eye` 0, 0.034, 0.078 |

### Scupper

| File | Size, m | What it looks like, and how a player knows it | Marker, from the slot |
|---|---|---|---|
| `scupper_barrel_choke.glb` | 0.112 x 0.131 x 0.424 | **The front narrows like a bottle.** Same tube and vented side shells as the standard one, then a white grip ring and a cone | `muzzle` 0, 0, -0.394 |
| `scupper_barrel_short.glb` | 0.110 x 0.110 x 0.164 | **A stub with a wide mouth.** White slotted ring right at the receiver, no side shells | `muzzle` 0, 0, -0.134 |
| `scupper_magazine_slug.glb` | 0.093 x 0.102 x 0.171 | **A flat box, not a drum.** Four large ports in a row on each side, one for each shot | none |
| `scupper_magazine_large.glb` | 0.148 x 0.180 x 0.270 | **Two drums in one case,** the smaller one ahead and lower. Five and four ports, nine shots | none |
| `scupper_stock_heavy.glb` | 0.114 x 0.234 x 0.181 | **Solid white block** below, white cheeks at the sides, thick ribbed shoulder pad | none |
| `scupper_stock_folding.glb` | 0.052 x 0.176 x 0.190 | **Only thin bars:** two rods from a hinge to an open frame. You see through it | none |

### Bodkin

| File | Size, m | What it looks like, and how a player knows it | Marker, from the slot |
|---|---|---|---|
| `bodkin_barrel_long.glb` | 0.037 x 0.041 x 0.172 | **Slim black tube with a white slotted tip** and a thin rib below | `muzzle` 0, 0, -0.146 |
| `bodkin_barrel_muffled.glb` | 0.053 x 0.053 x 0.222 | **Fat white tube**, a small brother of the Halyard's, just below the pistol's sight line | `muzzle` 0, 0, -0.196 |
| `bodkin_magazine_long.glb` | 0.044 x 0.166 x 0.096 | **A second grip below the grip,** white, with four lamps. Follows the grip's lean | none |
| `bodkin_magazine_breaker.glb` | 0.059 x 0.132 x 0.098 | **A fat foot** under the grip, with two large rounds showing on each side | none |

## For every part

- **Up to 3,000 triangles.** One mesh, or two when something is glass. Pictures packed in the file.
- **Tell them apart at a glance:** the outline alone must be enough, from 2.6 m behind the player and as a small picture on the parts page. Check in plain grey, without colours.
- **Colour:** off-white shell, graphite, a little of the player's blue. No amber, red, hazard stripes or camouflage. The red-brown lamps on today's Halyard magazine come close to red, so don't repeat them.
- **Nothing inside a part moves.** The game slides the whole part off and on: barrels forward, magazines down, sights up, stocks back. So a part needs a finished back end: a spigot on a barrel, a clean top on a magazine, a foot under a sight.
- **Markers** `muzzle` and `eye` are bones, as in the rules. Today the game reads both places from `gun_mods.json`, so tell Claude if one moves.
- **Picture for the parts page:** the game makes it from the model. No separate picture is needed.
- **Room for hands:** nothing of a Halyard magazine ahead of z -0.05 from its slot, or it meets the hand on the grip. Nothing of a Scupper cassette behind z 0.08 from its slot, where the front hand is.

## Order

1. Answer E.
2. **`halyard_barrel_long` and `halyard_barrel_muffled`.** Stop there. Claude puts them in the game, and Mark-Ryan looks at the size, the style and the swap.
3. The other four Halyard parts.
4. The Scupper's six: cassettes, then barrels, then stocks.
5. The Bodkin's four.
6. The three guns in pieces. This can also be step 2, if their other faults in batch 2 are fixed at the same time.

## Done when

- The file has the right name, the slot at its origin, metres, +Y up, -Z forward, and scale applied.
- The barrel's tip is within 1 mm of the marker above.
- On the gun it touches without a gap, and no two faces lie in one plane and flicker.
- It is closed on every side, with a real bore in a barrel's end.
- It can be told from the slot's other parts in a grey picture 100 pixels wide.
- Both gloves and the right forearm are clear of it in the game, standing, aiming and crouching. Claude checks this.
- Mark-Ryan has seen it on the gun and agrees. Until then the stand-in stays.

## What should change in the asset plan

For the thread that keeps it:

- **Batch 8, "waits for":** E, not batch 2.
- **Batch 8, sizes:** the ones above. The old ones were for boxes and tubes added to the gun. These replace the standard part, so they are longer.
- **Batch 8, `scupper_barrel_choke`:** now the whole front of the gun, not only a tip.
- **Batch 8, eye positions:** in the gun's space the stand-ins look through 0, 0.128, -0.272 (magnified) and 0, 0.119, -0.333 (open). The old value for the open sight lay inside the receiver. Nothing in the game uses them yet.
- **Batch 2, slots:** the table above. The Scupper's frame sight stays on the body, because the Scupper has no sight slot.

## Not sure yet

- **Forearm and magazine.** Batch 2 says the standard Halyard magazine already goes up to 4 cm into the right forearm. The long one probably has the same problem; it was not measured in the game. It needs a fix in the gun or the pose, not in the magazine.
- **The front of the receiver** is flat where a barrel was, so for a second you see a plain face. The sockets asked for above solve that.

Seen in the game with the stand-ins: all 16 parts on the parts page, and on the player the long barrel, long magazine and magnified sight of the Halyard, all three kinds of Scupper parts and the Bodkin's long barrel, long magazine and breaker rounds. The front hand is clear of the large cassette. Nobody has judged the shapes in play yet.

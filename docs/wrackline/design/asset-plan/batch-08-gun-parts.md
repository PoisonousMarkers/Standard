# Batch 8: Gun parts

The 17 parts that change how a gun behaves, 14 of them in three tiers. Read `00-rules.md` first. Draft of 22 December 2026, updated 23 December, 05:50 UTC. A plan, not a request to start.

**Build step:** 3. **Lines:** 17. **Claude model or picture stays:** 17. **Taken by nobody and waiting for nothing:** none.

**Ryan's own choices for this batch**

- "red dot", "the sight should be physically above the gun", "aim should be in the middle, obviously".

**Defaults for this batch.** Claude's recommendations, used on Ryan's word "Just go with the recommendation". Ryan did not pick them one by one and may change them. None is tested.

- **Default 6.** The Scupper holds 6 shots and swaps its whole cassette in 2.4 s.
- **Default 7.** Heavy rounds, slugs and Breaker rounds use the gun's normal ammunition.

## State

**There is nothing for Codex to make here.** Claude has made a simple, clean model for every part and tier. About those Mark-Ryan said on 23 December: "The gun parts can be clean so current is fine". Claude reads "current" as these models, so they stay, and nobody makes more detailed ones.

- This is only about the parts that fit on the guns. For the guns and the player, see batch 2.
- The models are at `assets/models/gun-parts/`. Their full plans are `wrackline-mechanics/gun-mods/models/plan.md` for the first 16 and `wrackline-mechanics/gun-mods/tiers/model-plan.md` for the tiers. Both were written before this answer, so their orders for Codex no longer count.
- The rest of this page records what the parts are, so new guns and later changes fit them.

## The tiers

There are 14 parts in three tiers and 3 specials, **45 files in all. That is 17 models and 28 variants of them:** tier 2 is the model, tier 3 is that model with other colours, and tier 1 is a copy with parts left out, mostly shorter.

| Tier | File name | Look |
|---|---|---|
| 1 | `<part>_1.glb` | Bare grey metal where the others are white. Mostly smaller or shorter. **One** blue mark |
| 2 | `<part>.glb` | White shell, graphite trim. **Two** blue marks |
| 3 | `<part>_3.glb` | The size of tier 2, white trim as well. **Three** blue marks |
| Special | `<part>.glb` | A shape of its own. A blue line, no marks to count |

The marks are rings on a barrel and short bars on both sides of anything else. No rarity colours. The tier 3 Brake is 4 mm higher than tier 2, for its white top plate.

## The slots

Every part's origin is its slot. These are the slots' places inside today's gun files, in metres: x to the right, y up, the barrel along -Z.

| Gun | Barrel | Magazine | Sight | Stock |
|---|---|---|---|---|
| Halyard | 0, 0.052, -0.414 | 0, -0.045, 0.266 | 0, 0.137, 0.050 | none |
| Scupper | 0, 0.052, -0.150 | 0, 0, -0.145 | none | 0, 0, 0.441 |
| Bodkin | 0, 0.036, -0.154 | 0, -0.115, 0.030 | none | none |

## New guns share these fittings

This comes from the tiered weapon plan, which Mark-Ryan has not reviewed. "Same" means the same shape and size where the part meets the gun.

| Fitting | Same as | On |
|---|---|---|
| Barrel collar, magazine well, sight rail for rifles | Halyard | Gaff, Longshore, Keelson. The Donkey only collar and rail |
| Barrel mouth, cassette mount, stock plate for shotguns | Scupper | Windlass, Bollard |
| Barrel mouth, magazine well for pistols | Bodkin | Fid, Kedge, Sprat |

## Rules for a later change

- **A whole part, not an add-on.** Each file goes on instead of the standard part. So it needs a finished back end: a spigot on a barrel, a clean top on a magazine, a foot under a sight.
- **Sizes** are the stand-ins' own. Keep barrel lengths exact, because the shot flash is drawn at the tip. Other sizes may change by about a tenth.
- **Markers** `muzzle` and `eye` are bones, at the places in the list, measured from the slot. The first 16 stand-ins don't have them. The game reads both places from `gun_mods.json`, so tell Claude if one moves.
- **Nothing inside a part moves.** The game slides the whole part: barrels forward, magazines down, sights up, stocks back.
- **Room for hands.** Nothing of a Halyard magazine ahead of z -0.05 from its slot. Nothing of a Scupper cassette behind z 0.08 from its slot.
- **Colour.** Off-white shell, grey at tier 1, graphite, a little of the player's blue. No amber, red, hazard stripes or camouflage. Today's Halyard magazine has red-brown lamps, so don't repeat those.
- Up to 3,000 triangles each. One mesh, or two when something is glass.

## Still to check, on Claude's side

- Both gloves and the right forearm must be clear of every part, standing, aiming and crouching. The Halyard's long magazine is the likely problem, and nobody has measured it in the game.
- Nobody has judged the parts in play yet.

**Look at:** in `wrackline-mechanics/gun-mods/models/`: `all-parts-side.jpg`, `all-parts-turned.jpg`, `close-up.jpg` and the 16 files in `stand-ins/`. In `wrackline-mechanics/gun-mods/tiers/`: `all-parts.png` with all 45 stand-ins. Also `gun-mods.md`.

## The list

Sizes are width x depth x height. Depth is along the barrel or the way the thing faces.

| File | What it is for | Size, m | Parts the game moves, hides or reads | State | Waits for |
|---|---|---|---|---|---|
| `halyard_barrel_long.glb`, `halyard_barrel_long_1.glb`, `halyard_barrel_long_3.glb` | Halyard: long barrel, tiers 2, 1 and 3. Thin, black and long: white nut, slim ribbed tube, small slotted brake. Tier 1: two ribs, not four | Tiers 2 and 3: 0.060 x 0.368 x 0.061. Tier 1: 0.062 x 0.278 x 0.062 | `muzzle` 0, 0, -0.318. Tier 1: -0.228 | Claude's model stays | nothing |
| `halyard_barrel_muffled.glb`, `halyard_barrel_muffled_1.glb`, `halyard_barrel_muffled_3.glb` | Halyard: muffled barrel, tiers 2, 1 and 3. One fat white tube, long dark grooves, dark end caps. Tier 1: 10 cm shorter | Tiers 2 and 3: 0.086 x 0.388 x 0.086. Tier 1: 0.087 x 0.288 x 0.087 | `muzzle` 0, 0, -0.338. Tier 1: -0.238 | Claude's model stays | nothing |
| `halyard_barrel_brake.glb`, `halyard_barrel_brake_1.glb`, `halyard_barrel_brake_3.glb` | Halyard: brake, tiers 2, 1 and 3. Short, square block with three ports on each side and three on top, a white ring behind. Nothing else on a barrel is square. Tier 1: no white side plates | Tiers 2 and 3: 0.070 x 0.248 x 0.062. Tier 1: 0.063 x 0.218 x 0.062 | `muzzle` 0, 0, -0.198. Tier 1: -0.168 | Claude's model stays | nothing |
| `halyard_magazine_long.glb`, `halyard_magazine_long_1.glb`, `halyard_magazine_long_3.glb` | Halyard: long magazine, tiers 2, 1 and 3. Tall and swept back, nearly twice the standard depth, six small blue lamps down the side. Tier 1: four lamps, not six | Tiers 2 and 3: 0.062 x 0.120 x 0.266. Tier 1: 0.062 x 0.120 x 0.211 | None | Claude's model stays | nothing |
| `halyard_magazine_heavy.glb` | Halyard: heavy rounds, special. Short, wide block, three large rounds showing on each side | 0.099 x 0.114 x 0.152 | None | Claude's model stays | nothing |
| `halyard_sight_magnified.glb`, `halyard_sight_magnified_1.glb`, `halyard_sight_magnified_3.glb` | Halyard: magnified sight, tiers 2, 1 and 3. Long scope, wide front glass, two rings, white middle, knob on top. Tier 1: 5.5 cm shorter | Tiers 2 and 3: 0.074 x 0.287 x 0.086. Tier 1: 0.074 x 0.232 x 0.086 | `eye` 0, 0.043, 0.138 | Claude's model stays | nothing |
| `halyard_sight_open.glb`, `halyard_sight_open_1.glb`, `halyard_sight_open_3.glb` | Halyard: open sight, tiers 2, 1 and 3. No tube: a low rail, two ears and a thin post in front, a small ring behind. Tier 1: smooth rail with two ribs | Tiers 2 and 3: 0.038 x 0.188 x 0.053. Tier 1: 0.038 x 0.188 x 0.053 | `eye` 0, 0.034, 0.078 | Claude's model stays | nothing |
| `scupper_barrel_choke.glb`, `scupper_barrel_choke_1.glb`, `scupper_barrel_choke_3.glb` | Scupper: choke, tiers 2, 1 and 3. The whole front of the gun, narrowing like a bottle: vented side shells, white grip ring, cone. Tier 1: shorter cone | Tiers 2 and 3: 0.112 x 0.424 x 0.131. Tier 1: 0.112 x 0.394 x 0.131 | `muzzle` 0, 0, -0.394. Tier 1: -0.364 | Claude's model stays | nothing |
| `scupper_barrel_short.glb`, `scupper_barrel_short_1.glb`, `scupper_barrel_short_3.glb` | Scupper: short barrel, tiers 2, 1 and 3. A stub with a wide mouth: white slotted ring at the receiver, no side shells. Tier 1: longer than tier 2, cut less short | Tiers 2 and 3: 0.110 x 0.164 x 0.110. Tier 1: 0.110 x 0.264 x 0.110 | `muzzle` 0, 0, -0.134. Tier 1: -0.234 | Claude's model stays | nothing |
| `scupper_magazine_slug.glb` | Scupper: slug cassette, special. A flat box, not a drum. Four large ports in a row on each side, one for each of its 4 shots | 0.093 x 0.171 x 0.102 | None | Claude's model stays | nothing |
| `scupper_magazine_large.glb`, `scupper_magazine_large_1.glb`, `scupper_magazine_large_3.glb` | Scupper: large cassette, tiers 2, 1 and 3. Two drums in one case, the smaller one ahead and lower. Five and four ports. Tier 1: smaller front drum with three ports | Tiers 2 and 3: 0.148 x 0.270 x 0.180. Tier 1: 0.148 x 0.225 x 0.157 | None | Claude's model stays | nothing |
| `scupper_stock_heavy.glb`, `scupper_stock_heavy_1.glb`, `scupper_stock_heavy_3.glb` | Scupper: heavy stock, tiers 2, 1 and 3. Solid white block below, white cheeks, thick ribbed shoulder pad. Tier 1: thinner pad, no side cheeks | Tiers 2 and 3: 0.114 x 0.181 x 0.234. Tier 1: 0.112 x 0.169 x 0.234 | None | Claude's model stays | nothing |
| `scupper_stock_folding.glb`, `scupper_stock_folding_1.glb`, `scupper_stock_folding_3.glb` | Scupper: folding stock, tiers 2, 1 and 3. Only thin bars: two rods from a hinge to an open frame. Tier 1: only the colours | Tiers 2 and 3: 0.052 x 0.190 x 0.176. Tier 1: 0.052 x 0.190 x 0.176 | None | Claude's model stays | nothing |
| `bodkin_barrel_long.glb`, `bodkin_barrel_long_1.glb`, `bodkin_barrel_long_3.glb` | Bodkin: long barrel, tiers 2, 1 and 3. Slim black tube, white slotted tip, thin rib below. Tier 1: 4.5 cm shorter | Tiers 2 and 3: 0.037 x 0.172 x 0.041. Tier 1: 0.037 x 0.127 x 0.041 | `muzzle` 0, 0, -0.146. Tier 1: -0.101 | Claude's model stays | nothing |
| `bodkin_barrel_muffled.glb`, `bodkin_barrel_muffled_1.glb`, `bodkin_barrel_muffled_3.glb` | Bodkin: muffled barrel, tiers 2, 1 and 3. Fat white tube, just below the pistol's sight line. Tier 1: 7 cm shorter | Tiers 2 and 3: 0.053 x 0.222 x 0.053. Tier 1: 0.053 x 0.152 x 0.053 | `muzzle` 0, 0, -0.196. Tier 1: -0.126 | Claude's model stays | nothing |
| `bodkin_magazine_long.glb`, `bodkin_magazine_long_1.glb`, `bodkin_magazine_long_3.glb` | Bodkin: long magazine, tiers 2, 1 and 3. A second, white grip below the grip, four lamps, follows the grip's lean. Tier 1: two lamps, not four | Tiers 2 and 3: 0.044 x 0.096 x 0.166. Tier 1: 0.044 x 0.096 x 0.144 | None | Claude's model stays | nothing |
| `bodkin_magazine_breaker.glb` | Bodkin: breaker rounds, special. A fat foot under the grip, two large rounds showing on each side | 0.059 x 0.098 x 0.132 | None | Claude's model stays | nothing |

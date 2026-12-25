# Gun part models in tiers

23 December 2026. **These models are final and stay in the game.** Mark-Ryan said about them: "The gun parts can be clean so current is fine." Codex has nothing to make here, and no gun part waits for question E.

This page describes the models, for whoever adds a part or makes a new gun. The slots and markers are in [the first page about the 16 parts](../models/plan.md), which are now tier 2 and the specials.

**In short:** 14 parts in three tiers and 3 specials, 45 files. They are in `assets/models/gun-parts/`. All 45 in one picture: `all-parts.png`. They are made by `games/wrackline/tools/gun_parts.py`.

## How a player sees the tier

The same three rules for every part, so nobody has to read a number:

| Tier | File name | Look |
|---|---|---|
| 1 | `<part>_1.glb` | Bare grey metal where the others are white. Smaller or shorter. **One** blue mark |
| 2 | `<part>.glb` | White shell, graphite trim. **Two** blue marks |
| 3 | `<part>_3.glb` | The size of tier 2. White trim as well. **Three** blue marks |
| Special | `<part>.glb` | A shape of its own. No blue marks to count, only a line |

The marks are rings on a barrel and short bars on both sides of anything else. No rarity colours, no amber, no red.

A new part follows the same rules: make tier 2 first, tier 3 is that model with other colours and one more mark, and tier 1 is a shorter copy with parts left out.

## The new part: the Halyard's Brake

`halyard_barrel_brake.glb`, 0.070 x 0.062 x 0.248 m, `muzzle` at 0, 0, -0.198 from the slot. A short, **square** block with three ports on each side and three on top, behind it a white ring. Nothing else on a barrel is square, so it reads at a glance.

## What differs at tier 1

Sizes in metres: width x height x length. Barrel tips must be exact.

| File | Size | Tip, from the slot | What is different |
|---|---|---|---|
| `halyard_barrel_long_1` | 0.062 x 0.062 x 0.278 | -0.228 | 9 cm shorter, two ribs, not four |
| `halyard_barrel_muffled_1` | 0.087 x 0.087 x 0.288 | -0.238 | 10 cm shorter |
| `halyard_barrel_brake_1` | 0.063 x 0.062 x 0.218 | -0.168 | 3 cm shorter, no white side plates |
| `halyard_magazine_long_1` | 0.062 x 0.211 x 0.120 | | 5.5 cm less deep, four lamps, not six |
| `halyard_sight_magnified_1` | 0.074 x 0.086 x 0.232 | | 5.5 cm shorter |
| `halyard_sight_open_1` | 0.038 x 0.053 x 0.188 | | Smooth rail with two ribs |
| `scupper_barrel_choke_1` | 0.112 x 0.131 x 0.394 | -0.364 | Shorter cone |
| `scupper_barrel_short_1` | 0.110 x 0.110 x 0.264 | -0.234 | **Longer** than tier 2: cut less short |
| `scupper_magazine_large_1` | 0.148 x 0.157 x 0.225 | | Smaller front drum with three ports |
| `scupper_stock_heavy_1` | 0.112 x 0.234 x 0.169 | | Thinner pad, no side cheeks |
| `scupper_stock_folding_1` | 0.052 x 0.176 x 0.190 | | Only the colours |
| `bodkin_barrel_long_1` | 0.037 x 0.041 x 0.127 | -0.101 | 4.5 cm shorter |
| `bodkin_barrel_muffled_1` | 0.053 x 0.053 x 0.152 | -0.126 | 7 cm shorter |
| `bodkin_magazine_long_1` | 0.044 x 0.144 x 0.096 | | 2 cm less deep, two lamps, not four |

Tier 3 has the sizes and tips of tier 2. Only `halyard_barrel_brake_3` is 4 mm higher, for its white top plate.

## New guns share these parts

The weapon plan gives parts to kinds of gun, so new guns need the same fittings, or every part would need another model:

| Fitting | Same as | On |
|---|---|---|
| Barrel collar, magazine well, sight rail for rifles | Halyard | Gaff, Longshore, Keelson. The Donkey only collar and rail |
| Barrel mouth, cassette mount, stock plate for shotguns | Scupper | Windlass, Bollard |
| Barrel mouth, magazine well for pistols | Bodkin | Fid, Kedge, Sprat |

"Same" means the same shape and size where the part meets the gun. The gun around it can look as different as it likes.

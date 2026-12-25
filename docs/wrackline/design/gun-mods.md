# WRACKLINE gun modifications, first set

**Proposal.** Mark-Ryan asked for guns whose parts can be swapped. The slots, mods and numbers are Claude's starting values, and nobody has played them.
The same list as data is in `gun-mods.json`. Stat names match `weapons.json`.

## Rules

- **Slots:** Halyard has barrel, magazine and sight. Scupper has barrel, magazine (its cassette) and stock. Bodkin has barrel and magazine.
- **One mod per slot,** and each mod fits one gun. An empty slot has the standard part, which is free and can't be lost.
- **Combining:** start from the gun's standard numbers, apply every `set`, then every `mul`, then every `add`, then the limits. Two fitted mods can't both `set` the same number, and none here do. The order the mods were fitted never matters.
- **Limits:** no single mod or combination here reaches one. They are a safety net for later mods.
- **Changing a magazine mod** empties the gun. The rounds go back to the pack.

## The mods

### Halyard

| Mod | Slot | Id | Changes (standard to fitted) |
|---|---|---|---|
| Long barrel | barrel | `halyard_barrel_long` | Full Damage To 40 to 60, Least Damage From 80 to 110, Aimed Spread 0.15 to 0.09, Time To Aim 0.22 to 0.3, Swap Time 0.45 to 0.55, Weight 4 to 4.6 |
| Muffled barrel | barrel | `halyard_barrel_muffled` | Heard From 180 to 108, Damage To Plates 0.6 to 0.45, Full Damage To 40 to 25, Least Damage From 80 to 60, Weight 4 to 4.4 |
| Long magazine | magazine | `halyard_magazine_long` | Magazine 28 to 40, Reload 2.2 to 2.9, Reload From Empty 2.7 to 3.4, Weight 4 to 4.7 |
| Heavy rounds | magazine | `halyard_magazine_heavy` | Damage 18 to 26, Steps Between Shots 7 to 12, Magazine 28 to 20, Recoil Up 0.55 to 0.88, Recoil Sideways 0.25 to 0.4, Weight 4 to 4.3 |
| Magnified sight | sight | `halyard_sight_magnified` | Aimed View 40 to 25, Time To Aim 0.22 to 0.3, Weight 4 to 4.4 |
| Open sight | sight | `halyard_sight_open` | Time To Aim 0.22 to 0.15, Aimed View 40 to 46, Aimed Spread 0.15 to 0.35, Weight 4 to 3.9 |

### Scupper

| Mod | Slot | Id | Changes (standard to fitted) |
|---|---|---|---|
| Choke | barrel | `scupper_barrel_choke` | Aimed Spread 2.4 to 1.56, Hip Spread 3 to 2.4, Full Damage To 10 to 14, Least Damage From 22 to 28, Damage To Plates 1.4 to 1.05, Weight 4 to 4.3 |
| Short barrel | barrel | `scupper_barrel_short` | Time To Aim 0.24 to 0.17, Aimed Spread 2.4 to 3.36, Hip Spread 3 to 3.9, Full Damage To 10 to 6, Least Damage From 22 to 15, Weight 4 to 3.5 |
| Slug cassette | magazine | `scupper_magazine_slug` | Pellets 9 to 1, Damage 9 to 70, Aimed Spread 2.4 to 0.4, Hip Spread 3 to 4, Most Aimed Spread 2.4 to 0.4, Full Damage To 10 to 30, Least Damage From 22 to 60, Least Damage 0.3 to 0.5, Damage To Plates 1.4 to 1, Magazine 6 to 4, Recoil Up 3.2 to 4.16 |
| Large cassette | magazine | `scupper_magazine_large` | Magazine 6 to 9, Reload 2.4 to 3.4, Reload From Empty 2.4 to 3.4, Weight 4 to 4.8 |
| Heavy stock | stock | `scupper_stock_heavy` | Recoil Up 3.2 to 1.92, Recoil Sideways 0.6 to 0.36, Swap Time 0.45 to 0.6, Weight 4 to 4.8 |
| Folding stock | stock | `scupper_stock_folding` | Swap Time 0.45 to 0.28, Recoil Up 3.2 to 4.48, Recoil Sideways 0.6 to 0.84, Weight 4 to 3.6 |

### Bodkin

| Mod | Slot | Id | Changes (standard to fitted) |
|---|---|---|---|
| Long barrel | barrel | `bodkin_barrel_long` | Full Damage To 25 to 40, Least Damage From 50 to 70, Aimed Spread 0.25 to 0.15, Time To Aim 0.16 to 0.22, Swap Time 0.3 to 0.38, Weight 1 to 1.2 |
| Muffled barrel | barrel | `bodkin_barrel_muffled` | Heard From 110 to 44, Full Damage To 25 to 15, Least Damage From 50 to 35, Bullet Speed 340 to 255, Weight 1 to 1.2 |
| Long magazine | magazine | `bodkin_magazine_long` | Magazine 12 to 18, Reload 1.5 to 2.1, Reload From Empty 1.5 to 2.1, Weight 1 to 1.3 |
| Breaker rounds | magazine | `bodkin_magazine_breaker` | Damage To Plates 0.5 to 1.1, Damage 20 to 17, Magazine 12 to 8 |

## Found, fitted and lost

- **Found:** in supply cases, about one case in three as a first guess. On the first map, plans from Keelyard and Outfall let you build a mod at home for good.
- **Fitted:** any mod at the gun bench in High Staithe, free. In a raid you can change a sight or a magazine while standing still for 4 s. Barrels and stocks need the bench.
- **Lost:** fitted mods stay on the gun. If you go down, they stay in your pack, which you can fetch for one raid. A loose sight or magazine can go in the dry pouch, which you always keep. The free Bodkin always has standard parts.

## For the engine and the game

- **Two numbers are new:** `Aimed View` is the vertical field of view while aiming, now one shared 40 degrees in `movement.json`. `Weight` is in kg and feeds the carried weight.
- **The muzzle belongs to the barrel.** A long barrel moves it, so the muzzle marker has to come from the fitted barrel. The sight sets where the eye goes when aiming.
- **Suggested slot markers on the gun:** `slot_barrel`, `slot_magazine`, `slot_sight`, `slot_stock`. The engine thread says plain empties work with its pull request 67, which isn't merged yet. Until then they must be bones. Naming is in `detailed-models-guide.md`. Each mod is its own model with its origin at the slot.
- **Scupper:** the numbers here start from the design, with 6 rounds and one 2.4 s reload. The game still has 5 rounds loaded one by one.
- **For Codex, later:** no models are needed yet. Simple shapes are enough to test this.

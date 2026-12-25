# Item audit of WRACKLINE (commit 15ac705)

Read from code and data; nothing was built or run except `sim.py` in this folder, a Python port of the dealing, container and wreck code.
**[I]** marks what I inferred or modelled rather than read. All other statements come from the files named.

## How to read the numbers

- **MAP**: average number that exists in one raid on the real Flats (8,000 simulated raids, raid 2 or later, ordinary difficulty). Every container open, every machine broken. Convoy machines and the Larks of a search flight are left out, so wreck parts are slightly low. The convoy's and the ropeway's load are counted.
- **USUAL [I]**: what a middling raider brings home in one raid. It uses the kill and container counts of `economy-baseline.md` (1.23 Larks, 2.27 Pickers, 0.84 Drovers, 0.32 Lockers, 0.06 Bulwarks, no Gantry, 2 supply cases, 2 other containers, 75% carried home). That baseline is from 23 December, before the newer robots, skills and story, and its fights are themselves modelled. Treat USUAL as good for ranking, not as a forecast. It does not know that a player looks for what they lack.
- **Goal**: all workshop levels + the 17 "something new" first builds + the upgrade table + story contracts, once each.
- **Later**: every tier 1 to 4 gun part once, and one of each gun raised from I to IV.
- Traders are not in USUAL. The Breaker adds on average 10 bolts, 5.5 wiring, 4 copper cable, 2.5 shell plate, 0.6 each of camera glass, fan motor and battery, 0.3 wheel motor, 0.25 gun coil and (from raid 5) 0.2 power cell per raid, for money (`market.json` "traders").

## Items (not mods)

Every item below except ledger page and small pack can also be sold; "sale" is only named where it is the main use.
Case kinds draw only items with `"cases": true`; labels draw what they name.

| Item | Sources | Sinks | MAP / USUAL | Goal + later | Verdict |
|---|---|---|---|---|---|
| shell_plate | scrap kind; labels scrap, salvage, chain locker, hopper, washed in/out; Drover-table wrecks (always); Breaker | Scupper, Gaff, tier 1-4 parts, table, gun levels, deck repairs | 34.4 / 1.78 | 8 + 96 | rich |
| copper_cable | scrap kind; 6 labels; loose (Marigold); Breaker | Net loft 1, Winch 1-2, packs, line gun, bells, rifle and long rounds, lamps, better_ear | 36.8 / 1.51 | 40 + 0 | rich (16 of the 40 go to Winch 1-2) |
| bolts | scrap kind; 8 labels; Breaker | rounds, Gun bench 2, Net loft 1, cheap guns, tier 1-3 parts, levels, deck repairs | 63.6 / 2.71 | 31 + 119 | rich |
| ceramic_plate | **no `cases` flag**; label "scrap", used by one crate at the Keelyard; Bulwark-table wrecks | Net loft 2-3, vests, all 18 tier 3 parts, Breaker rounds, tier 4 gun levels | 6.5 / 0.075 | 9 + 28 | **bottleneck, the worst** |
| wiring | no `cases` flag; labels copper, instruments, valve controls; Locker-table wrecks; Breaker | Radio 1-2, quiet boots, pistol and shell rounds, lamps, stern ramp | 17.0 / 0.56 | 18 + 0 | thin in the field, eased by the Breaker |
| wheel_motor | part kind; labels motors, gate motor, pump parts; Drover-table wrecks; Breaker 30% | Gun bench 2, Winch 1-3, Boathouse 3, 4 guns, parts, levels, pumps | 20.8 / 1.07 | 20 + 15 | fair (8 of the 20 go to the Winch room) |
| camera_glass | part kind; labels optics, splice optics, instruments, strongbox; Larks; Breaker | Radio 1-2, 5 guns, sights, better_ear | 35.9 / 2.11 | 16 + 12 | rich |
| gun_coil | part kind; labels gun coils, gun parts, turbine; Bulwark-table wrecks; loose (Outfall); Breaker 25% | Gun bench 2-3, 11 guns, line gun, parts, gun levels | 28.4 / 0.88 | 42 + 75 | **bottleneck by volume** |
| pump_valve | part kind; 7 labels | Winch 2 (dead level), Boathouse 2, contract pumps | 22.6 / 1.13 | 5 + 0 | **rich source, almost no sink** |
| fan_motor | no `cases` flag; labels motors, turbine spares, engine spares; Larks; Breaker | Net loft 2, Boathouse 2, Kedge, muffled barrels | 10.1 / 0.62 | 5 + 8 | fair |
| pulse_emitter | no `cases` flag; label splice optics; Picker-table wrecks; loose (Outfall) | Radio 2-3, all tier 3 parts | 28.6 / 2.33 | 5 + 18 | rich, but no use between Radio 3 and Gun bench 3 |
| battery | no `cases` flag; label power cells; Picker-table wrecks; Breaker | Radio 1, bells, fog pots, limpets, lamps | 14.3 / 1.06 | 1 + 0 | rich; only small repeat sinks |
| gun_barrels | no `cases` flag; label gun parts, used by two supply places at the Keelyard; Drover-table wrecks 50% | Gun bench 3, 9 guns, barrel parts, gun levels | 5.5 / 0.31 | 22 + 42 | **bottleneck** |
| rocket_motor | Locker-table wrecks only | **limpet charge only** | 12.0 / 0.43 | 0 + 0 | thin sink |
| beam_emitter | Gantry only (always) | teaches the three tier 4 parts; then sale (100) | 1.0 / 0 | 0 + 3 | dead after three |
| lark_core | Larks 25% | Radio 3, tier 1 guns to III, level_lamp | 3.2 / 0.23 | 2 + 3 | fair |
| picker_core | Picker-table wrecks 25% | Net loft 3, Kedge, Breaker rounds, levels III-IV | 5.1 / 0.42 | 4 + 8 | fair |
| drover_core | Drover-table wrecks 40% | Winch 3 (dead level), levels III-IV, stern_ramp | 4.3 / 0.25 | 1 + 6 | fair; its only build use does nothing |
| locker_core | Locker-table wrecks 60% | Gun bench 3, Bollard, slugs, levels III-IV | 3.9 / 0.15 | 2 + 7 | thin; gates every heavy gun |
| bulwark_core | Bulwark-table wrecks, always | Boathouse 3, Keelson, heavy rounds, tier 4 guns to IV | 4.2 / 0.045 | 2 + 4 | **bottleneck by danger** |
| master_cell | Gantry only, always | Keelson, contract seal (needed to finish the story) | 1.0 / 0 | 2 + 0 | **bottleneck by danger**; dead after two |
| power_cell | power kind; labels power cells, turbine control, sump, sealed store; Bulwark-table wrecks; Breaker | Winch 1, Boathouse 2, Halyard, Longshore, tier 3 guns to IV, ward_power | 9.5 / 0.29 | 4 + 3 | fair |
| capacitor_bank | power kind (Cable Halls, Keelyard); label power cells; loose at the Outfall in every raid | 4 heavy guns, tier 4 guns to IV, contract seal | 5.4 / 0.21 | 5 + 3 | fair, late |
| medicine | goods kind; 5 labels; loose (Ponds) | bandages, stims, fog pots, infirmary, ward_power, feast | 14.3 / 0.71 | 0 + 0 | rich |
| books | goods kind; labels washed in/out, crew's things, cargo; loose (Marigold) | **contracts school and library only** | 9.8 / 0.42 | 0 + 0 | thin sink |
| tools | goods kind; labels tools, salvage tools, sump, cargo; loose ×2; Chandler | Net loft 1-2, packs, vests, boots, table, carpenter, library | 13.6 / 0.60 | 12 + 0 | fair |
| tinned_food | goods kind; 6 labels; loose | **contracts only**: winter_stores, feast, fetch_ames | 19.8 / 1.14 | 4 + 0 | rich source, thin sink |
| weapon_drawing | plan kind (Keelyard, Outfall); label weapon plans (Keelyard) | teaches 18 tier 2 parts, one each | 4.1 / 0.16 | 0 + 18 | thin; dead after 18 |
| workshop_drawing | plan kind; label turbine control (Outfall); loose at the Keelyard and at the Outfall in every raid | the level 3 of each of the 5 workshops | 4.6 / 0.19 | 5 + 0 | dead after five; one of the five buys a dead level |
| ledger_page | labels ledger pages, ledger, lightship's strongbox; loose at the Keelyard and Marigold | story takes 24, then contract fair_copy (3 for 70, repeats) | 4.2 / 0.20 | 24 + 0 | thin for the usual raider, and no trader takes it |
| halyard, sprat, longshore, donkey, gaff, fid, windlass, keelson, bollard, kedge, scupper | built only; never found, never sold by a trader | used in a raid, raised at the table, sale | - | - | fine; loot never contains a gun (known open question, `items.json` comment) |
| bodkin | built; Gunsmith; free kit (handed back) | as above | - | - | fine |
| bodkin_round | label ammunition; loose in most sites; Gunsmith; built | fired | 232 / 31 | - | rich |
| halyard_round | label ammunition; loose; Gunsmith; built | fired | 107 / 15 | - | rich |
| scupper_round | label ammunition; loose; Gunsmith; built | fired | 30 / 1.9 | - | thin |
| longshore_round | label ammunition; loose (Outfall); Gunsmith and recipe only from Gun bench 3 | fired | 15.5 / 0.7 | - | thin |
| bandage | label medicine; loose; Chandler; built; free kit | used in a raid; sale | 19.2 / 2.5 | - | rich |
| stim | label medicine; loose; Chandler; built | used in a raid (full stamina); sale | 8.2 / 1.0 | - | fine |
| decoy_bell | loose ×3; Chandler; built (Winch 1) | used in a raid | 3 / 0.4 | - | fine |
| fog_pot | loose ×6; Chandler; built | used in a raid | 6 / 0.6 | - | fine |
| limpet_charge | loose ×8; Gunsmith; built | used in a raid | 8 / 0.6 | - | fine |
| line_gun | built (Winch 1) | **sale only; no code gives it a use** | - | - | **dead** |
| hatch_key | one at each of the two open hatches' sites; Chandler 15% from morale 10; feast | opens a hatch; fetch_ames | 2 / - | 1 | fine |
| small_pack | free kit only, handed back | worn | - | - | fine; never owned, no worth |
| pack, big_pack | built | worn: slots and kg are read (`Pack::fit`) | - | - | works |
| vest_50, vest_75 | built | worn: takes damage (`RaidGame.cpp:315`, `Sim.cpp:583`); whole again after every raid (`Pack.cpp`, takeHome) | - | - | works; no upkeep, so one build ends the demand |
| quiet_boots | built | worn: steps, landings and slides heard from 60% of the distance (`RaidGame.cpp:390`, `PlayerMotor.cpp:303`); no effect in water deeper than 0.3 m | - | - | works |

## Mods, grouped

All 57 have a recipe, a worth, and an entry in the market; their changes are applied in a raid through `Sim::setMods` (`RaidGame.cpp:306`).

| Tier | Sources | Sinks | MAP / USUAL | Verdict |
|---|---|---|---|---|
| 1 (18) | supply cases; every "mods" and "mods sight" label; built from the start | fitted; sale | 22.2 / 1.2 | rich: "mods" labels give tier 1 only, even in tier 3 places |
| 2 (18) | supply cases; three at the Gunsmith; built with a drawing | fitted; sale | 3.8 / 0.18 | fair |
| 3 (18) | supply cases; built at Gun bench 3 | fitted; sale | 2.4 / 0.12 | thin to build: each needs ceramic plate |
| 4 (3) | supply cases; built after a beam emitter | fitted; sale | 1.2 / 0.06 | the map holds more than one a raid, so finding beats the Gantry route [I] |

## The nine newer robots

`salvageOf` (`RaidGame.cpp:15-35`) maps each to an older wreck, marked PLACEHOLDER. So **each leaves a searchable wreck and nothing is lost**; `machineBroke`'s silent `return 0` for an unknown kind (`Loot.cpp:473-474`) is not reached. Three come per raid from raid 2 on.

| Robot | Danger (deal_flats) | Wreck it leaves | Worth of that wreck (ask) |
|---|---|---|---|
| Lurcher, Urchin | 6, 5 | Picker (danger 2): picker_core 25%, pulse emitter, battery | 40 |
| Rookery, Gannet | 6, 4 | Drover (4): drover_core 40%, wheel motor, shell plate, gun barrels | 58 |
| Skua, Heron, Conger | 8, 6, 9 | Locker (6): locker_core 60%, rocket motors, wiring | 83 |
| Mantlet, Bailiff | 10, 13 | Bulwark (9): bulwark_core always, gun coil, ceramic plate, 70% power cell | 194 |

They have no core, no part and no entry in `loot.json` "machines" of their own.

## Do the workshop numbers do anything?

| Number | Read by | Verdict |
|---|---|---|
| Line Length, Lines (`workshop.json:30-32`) | nothing in `src/` | dead |
| Winch Time (`workshop.json:31`) | nothing. The "Winch Time" in `GadgetTuning.cpp:16` is how long a skip's winch is heard, read from another file | dead |
| Forecast | `HomeScene.cpp:295, 311, 373`: times on the page before a raid and on the map | works, before the raid |
| Heavy Patrols | `Campaign.cpp:111`, `HomeScene.cpp:318`, `RaidScene.cpp:631`: page and map marks | works. Counts Bulwark, Mantlet, Bailiff, Locker, Gantry (`Forecast.cpp:32`), so Drovers, Skua and Conger are left out. The text still says "Not decided" |
| Hear Gantry | `Campaign.cpp:112`, `RaidScene.cpp:634`: a mark on the map, to 40 m | works, but as a map mark; nothing is heard |
| Boat Wait | `Campaign.cpp:104`, `Raid.cpp:172` | works; level 1's 45 s equals the default |
| Waiting Boat | `Campaign.cpp:110`, `RaidGame.cpp:199` | works |
| Morale | contracts library (10) and feast (20), the Chandler's key (10), town decoration up to 50, one ending line | no effect in a raid; nothing but decoration and that line after 20 |

Skills cost points, looks cost money: neither takes an item.

## Labels

All 38 words in `loot.json` "labels" are used by a site, and no site word is unknown except **"any"** (38 of 132 places), which is meant to fall through to the site's kinds. So no label matches nothing.

## Demand against supply

Raids = Goal divided by USUAL, for that item alone, without traders **[I]**.

```
raids 8000
machines a raid {'Picker': 19.77, 'Lark': 12.8, 'Drover': 10.31, 'Locker': 5.75, 'Bulwark': 3.16, 'Gantry': 1.0, 'Bailiff': 0.51, 'Mantlet': 0.49, 'Urchin': 0.34, 'Conger': 0.33, 'Lurcher': 0.33, 'Gannet': 0.25, 'Rookery': 0.25, 'Skua': 0.25, 'Heron': 0.25}
no post for {'Mantlet': 3, 'Bailiff': 2} of 8000
newer machines a raid 3.0 wreck yields of them {'gun_coil': 1.501, 'rocket_motor': 1.5, 'ceramic_plate': 1.492, 'wiring': 1.338, 'bulwark_core': 0.999, 'pulse_emitter': 0.858, 'shell_plate': 0.759, 'power_cell': 0.699, 'locker_core': 0.498, 'wheel_motor': 0.401, 'battery': 0.398, 'gun_barrels': 0.251, 'drover_core': 0.201, 'picker_core': 0.17}
money {'levels': 3570, 'first': 4040, 'mod1': 90, 'mod2': 375, 'mod3': 1095, 'mod4': 200, 'table': 40, 'guns': 2835, 'story': 0}
item               supply   other  wrecks   newer   load  loose     MAP |  USUAL |  lvl  1st mod1 mod2 mod3 mod4 guns  tab story |   goal  raids
ceramic_plate        0.00    0.28    4.73    1.49   0.00      0    6.51 |  0.075 |    4    5    0    0   18    1    9    0     0 |      9    119
ledger_page          0.33    1.84    0.00    0.00   0.00      2    4.17 |  0.203 |    0    0    0    0    0    0    0    0    24 |     24    118
gun_barrels          0.11    0.00    5.16    0.25   0.00      0    5.52 |  0.314 |    2   20    0    9    9    0   24    0     0 |     22     70
gun_coil            14.96    5.28    4.72    1.50   0.93      1   28.39 |  0.877 |    5   37    0    6    6    6   57    0     0 |     42     48
bulwark_core         0.00    0.00    3.16    1.00   0.00      0    4.16 |  0.045 |    1    1    0    0    0    1    3    0     0 |      2     44
wiring               0.95    5.51    9.23    1.34   0.00      0   17.03 |  0.561 |   14    4    0    0    0    0    0    0     0 |     18     32
workshop_drawing     1.57    1.00    0.00    0.00   0.00      2    4.58 |  0.189 |    5    0    0    0    0    0    0    0     0 |      5     27
copper_cable        15.05   19.40    0.00    0.00   0.37      2   36.82 |  1.512 |   19   15    0    0    0    0    0    0     6 |     40     26
capacitor_bank       1.51    2.35    0.00    0.00   0.55      1    5.41 |  0.206 |    0    4    0    0    0    0    3    0     1 |      5     24
tools                6.10    5.46    0.00    0.00   0.07      2   13.62 |  0.596 |    3    7    0    0    0    0    0    2     0 |     12     20
wheel_motor          7.29    4.81    8.25    0.40   0.06      0   20.82 |  1.067 |   13    7    0    6    6    0    3    0     0 |     20     19
locker_core          0.00    0.00    3.44    0.50   0.00      0    3.94 |  0.145 |    1    1    0    0    0    1    6    0     0 |      2     14
power_cell           3.14    2.83    2.22    0.70   0.55      0    9.45 |  0.291 |    2    2    0    0    0    0    3    0     0 |      4     14
bolts               33.34   29.61    0.00    0.00   0.65      0   63.61 |  2.713 |   15   16   79   14   14    0   12    0     0 |     31     11
picker_core          0.00    0.00    4.93    0.17   0.00      0    5.10 |  0.423 |    2    2    0    0    0    2    6    0     0 |      4      9
lark_core            0.00    0.00    3.19    0.00   0.00      0    3.19 |  0.234 |    2    0    0    0    0    0    3    0     0 |      2      9
fan_motor            0.46    1.97    7.70    0.00   0.00      0   10.13 |  0.620 |    3    2    0    4    4    0    0    0     0 |      5      8
camera_glass        10.07    9.15   16.57    0.00   0.10      0   35.90 |  2.114 |    5    9    2    5    5    0    0    0     2 |     16      8
shell_plate         12.48    5.35   15.50    0.76   0.27      0   34.36 |  1.776 |    0    4   43   16   16    3   18    4     0 |      8      5
pump_valve          12.74    9.74    0.00    0.00   0.09      0   22.58 |  1.125 |    5    0    0    0    0    0    0    0     0 |      5      4
drover_core          0.00    0.00    4.11    0.20   0.00      0    4.31 |  0.245 |    1    0    0    0    0    0    6    0     0 |      1      4
tinned_food         10.18    6.44    0.00    0.00   0.17      3   19.79 |  1.135 |    0    0    0    0    0    0    0    0     4 |      4      4
pulse_emitter        1.22    0.00   25.55    0.86   0.00      1   28.63 |  2.325 |    5    0    0    0   18    0    0    0     0 |      5      2
battery              0.00    1.55   11.80    0.40   0.55      0   14.30 |  1.062 |    1    0    0    0    0    0    0    0     0 |      1      1
rocket_motor         0.00    0.00   10.50    1.50   0.00      0   12.00 |  0.434 |    0    0    0    0    0    0    0    0     0 |      0      -
beam_emitter         0.00    0.00    1.00    0.00   0.00      0    1.00 |  0.000 |    0    0    0    0    0    3    0    0     0 |      0      -
master_cell          0.00    0.00    1.00    0.00   0.00      0    1.00 |  0.000 |    0    1    0    0    0    0    0    0     1 |      2  never
medicine             7.56    5.59    0.00    0.00   0.14      1   14.29 |  0.705 |    0    0    0    0    0    0    0    0     0 |      0      -
books                6.02    2.65    0.00    0.00   0.10      1    9.76 |  0.421 |    0    0    0    0    0    0    0    0     0 |      0      -
weapon_drawing       2.71    1.37    0.00    0.00   0.00      0    4.08 |  0.164 |    0    0    0   18    0    0    0    0     0 |      0      -
bodkin_round         5.59   10.22    0.00    0.00   0.00    216  231.81 | 30.930 |    0    0    0    0    0    0    0    0     0 |      0      -
halyard_round        5.51    9.79    0.00    0.00   0.00     92  107.30 | 14.974 |    0    0    0    0    0    0    0    0     0 |      0      -
scupper_round        2.28    3.87    0.00    0.00   0.00     24   30.15 |  1.892 |    0    0    0    0    0    0    0    0     0 |      0      -
longshore_round      2.69    4.82    0.00    0.00   0.00      8   15.50 |  0.657 |    0    0    0    0    0    0    0    0     0 |      0      -
bandage              0.48    0.68    0.00    0.00   0.00     18   19.16 |  2.484 |    0    0    0    0    0    0    0    0     0 |      0      -
stim                 0.48    0.68    0.00    0.00   0.00      7    8.16 |  1.041 |    0    0    0    0    0    0    0    0     0 |      0      -
decoy_bell           0.00    0.00    0.00    0.00   0.00      3    3.00 |  0.390 |    0    0    0    0    0    0    0    0     0 |      0      -
fog_pot              0.00    0.00    0.00    0.00   0.00      6    6.00 |  0.619 |    0    0    0    0    0    0    0    0     0 |      0      -
limpet_charge        0.00    0.00    0.00    0.00   0.00      8    8.00 |  0.626 |    0    0    0    0    0    0    0    0     0 |      0      -
hatch_key            0.00    0.00    0.00    0.00   0.00      2    2.00 |  0.000 |    0    0    0    0    0    0    0    0     1 |      1  never
mods tier 1 map 22.23 usual 1.175
mods tier 2 map 3.75 usual 0.181
mods tier 3 map 2.39 usual 0.121
mods tier 4 map 1.15 usual 0.056
```

`load` is the convoy's and the ropeway's load. `guns` is one of each of the 12 guns raised to IV. "never" means the usual raider breaks no Gantry, or (hatch key) that the model doesn't count keys. Costs in chits: levels 3,570, first builds 4,040, gun levels 2,835.

## Faults, ranked

1. **The Winch room is a trap.** The line gun is an item with a recipe (`workshop.json:81`), 90 chits, and a kit slot, and its text says "Strips plates, trips machines, makes a way across" (`items.json:192`). No code uses it; README line 34 says it is not in the game. Levels 2 and 3 (`workshop.json:31-32`) set numbers nobody reads. Those two take 720 chits, 10 copper cable, 7 wheel motors, 2 pump valves, a Drover core and a workshop drawing for a change of scenery and one line of talk. Only decoy bells (level 1) work.
2. **Ceramic plate has almost no source outside Bulwarks.** It lacks `"cases": true` (`items.json:12`), its one label "scrap" (`loot.json:121`) stands on one tier 1 crate at the Keelyard, and no trader sells it. The vests that would help against a Bulwark need it, and so does every tier 3 part. About 119 raids for the goals [I]. The older simulation found the same wall.
3. **The nine newer robots pay like weaker ones.** Placeholder mapping, `RaidGame.cpp:23-32`. A Lurcher (danger 6) or Urchin (5) gives a Picker's 40, a Conger (9) a Locker's, a Bailiff (13) the same as a Bulwark (9). None has a part or core of its own, and the prompt and the page name the wreck after the wrong machine: `c.name = found->second.name + " wreck"`, so a Bailiff leaves a "Bulwark wreck".
4. **Gun barrels, then gun coils, gate all guns.** Barrels come from Drovers (50%) and two Keelyard places, with no trader: 22 for the goals, 42 more later. Coils: 42 and 75 more.
5. **Items with one kind of use or none:** line gun (none), rocket motor (limpets), books and tinned food (contracts), pump valve (3 for Boathouse 2, 2 for a dead level, one contract), battery (1 for a level, then consumables).
6. **Items that end:** beam emitter after 3, master cell after 2, workshop drawings after 5, weapon drawings after 18. Two workshop drawings and a capacitor bank lie in the same places in every raid (Keelyard, Outfall `things`; not in `deal_flats.json` "shuffled").
7. **Newer fliers probably show a grey stand-in over their own wreck [I].** `RaidGame.cpp:420` sets `body` for every airborne kind, as if nothing stayed of it, which is true only of a Lark. `Loot.cpp:365` then looks for `wreck_drover` or `wreck_locker`; only `wreck_lark.glb` exists, so it draws the boxes marked STAND-IN. The wreck test covers only the six older kinds (`tests/test_raid_game.cpp:566`). Worth one look in the game. Reach and the height of the core also use the older machine's size.
8. **Morale does nothing in a raid** and stops mattering at 20 but for decoration and one ending line.
9. **Tier 3 places with a "mods" label give tier 1 parts** (`Loot.cpp`, `labelled`): backwash gallery, sealed store, strongbox, washed into the drain. The better parts there come only from the separate 33% mod roll.
10. **Stale text:** `items.json:200` "Nothing reads their effect yet" (vests and boots work); `workshop.json:40` "Not decided. Proposal"; `workshop.json:41` "Hear where the Gantry is" (it is seen on the map).

## The older audit (`number-audit.md`)

Still true: 8 slots in a case, rounds a quarter to half a stack, mod chance × (0.7 + 0.4 (tier-1)), lower tiers × 0.4, one more stack from tier 3, 0.67 from the label, an empty wreck gives its first part. Its line numbers have moved. No longer true: the stacks of cabinets, crates and drawers are now in `containers.json`, not in `Loot.cpp`.

## Not checked

Whether a wreck can lie where nobody can reach it (deep water, a flier that crashes on a roof), and how any of this feels in play.

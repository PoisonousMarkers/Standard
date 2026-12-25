# Audit of the numbers on base 12 (from reading the code; nothing was run)

**Three copies:** weapons, robots and movement stand in the JSON, in the C++ defaults (Tuning.h, Tuning.cpp, LockerTuning.h, GantryTuning.h,
GadgetTuning.h) and in tests/plan/weapons-tiers.json. Most combat tests use the C++ defaults. Fix: one test helper that loads the shipped
JSON, then drop the equality tests.

## Hard-coded in src/
- RaidGame.cpp:53 firstHome: kit of the test raid only (the campaign starts empty).
- Loot.cpp: :14 8 slots in a case; :26 stacks in cabinet 1-2, crate 2-3, drawer 1; :135 rounds a quarter to half a stack; :227 mod chance x (0.7 + 0.4(tier-1));
  :229 lower mod tiers x 0.4; :235 one more stack from tier 3; :236 0.67 from the label; :560 an empty wreck gives its first part.
- PlayerMotor.cpp:66, 338: speed 1 to 0.88 over 15 to 30 kg, no slide over 30, no sprint, jump or roll over 45 (repeated in StorageScreen, PackScreen).
- GunKinds.h:32 Donkey walks only. Drover.cpp:131, 144, 258, 290. Bulwark.cpp:18, 68, 189. Lark.cpp:17. Picker.cpp:16. Rockets.cpp:10.
- KillTimes.cpp: target sizes by hand; Locker and Gantry are missing. The free kit stands in raid.json and loot.json; loot.json counts.

## Text that repeats numbers
items.json gains of all 45 mods, bandage, gadgets, vests; gun_mods.json gains; workshop.json "gives"; README tables; Tuning.cpp:39, 66. Mod and gun kg stand twice (items.json, gun_mods.json).

## Tests that pin today's numbers
test_guns 73, 102-168, 276, 298; test_kill_times 26; test_sim 512; test_line_up 56-306; test_gun_mods 216, 328; test_raid_rules 52, 66, 295; test_items 100; test_loot 92, 861;
test_town 427; test_home_screen 503-868; test_campaign 580; test_kit 122, 275, 586; test_raid_game 238; test_gantry 83, 366, 432; test_drover 149-387; test_bulwark 38-246;
test_locker 152-721; test_rockets 171, 195; test_lark 38, 116; test_picker 32, 80; test_robots 5; test_gadgets 712.
Rules to keep: test_town 116-235 (no money from nothing), test_items 38, 76, 137, 154 (searches literal JSON text), test_gun_mods 98, 126, 180, test_upgrades 134.

## Paid for, but without effect
All three Winch room levels and the line gun; Radio room 3 (`hearGantry` is never read). ledger_page has no worth and no use. Guns are in no loot.
master_cell is only for the Keelson, rocket_motor only for the limpet charge.

## Formulas
- d = Damage x falloff from 1 to Least Damage. Plate -= d x Damage To Plates; **the rest of a hit that breaks a plate or part is lost**. Weak point: core -= 2.5 d.
  Part: part -= d, core -= 0.5 d. Body, or anything broken: core -= d. A Gantry's two broken legs take 900 of its 1,500 core.
- To the player: damage x Damage Taken, then vest 1:1, then health. Falls skip the vest. A roll gives no immunity.
- Gun: weapons.json, levels, mods (set, mul, add), then limits, only on numbers something changed.
- Pay = floor(worth x 0.5 x max(1 - 0.2 x sold/stack, 0.4)), at least 1 from worth 2. One stack is forgotten each raid. Asking price never falls.
- Files are refused as a whole when: a trader sells a core, a price is under Pay x worth, a worth is not a whole number from 1, a level brings a gun nothing.
  Values outside the tuning ranges are clamped without a word (Tuning.cpp:170).

## Decided by Mark-Ryan
One press opens a case in 1 s and its things turn up one by one. All six robots are pure fighters. Everything else about prices, chances, the twelve guns and levels is a proposal.

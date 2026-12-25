# The full run for the demo: line gun, first four raids, free kit, new display joined

Branch `wrackline-full-run-13`, on `base14-candidate` (15ac705b), with `hud-1` (0cc35fc4) already joined in.
Take this one in place of `free-kit.bundle` and `hud-1.bundle`: both are in it.

    git fetch full-run-13.bundle wrackline-full-run-13

- **Line gun** (item `line_gun`, made in the Winch room): fire a line, slide or go hand over hand, trip or pull machines. Held in both hands, carried on the pack.
- **The first four raids** of a new game, each with a task, a mark and hints, own machines and loot. A returning player can skip them.
- **Free kit**: Gaff rifle, Bodkin pistol, 72 rifle and 60 pistol rounds, 2 bandages, small pack. Numbers in `loot.json` and `raid.json` ("Free Kit"), and `RaidRules.cpp`.
- When you join another branch: tests must not count on one bandage or 24 pistol rounds of the free kit; use `inFreeKit("...")`.

Pictures: `--raid-shot 37|38 --flats` line gun; `110` to `119` first raids (112 report); `--home-shot 200` to `203` pages; `--shot 28` to `35` line gun in the yard.
Long play tests need `sysctl -w vm.max_map_count=262144`, and 11 GB when two maps are swapped (`--game --selftest`): run that one alone.

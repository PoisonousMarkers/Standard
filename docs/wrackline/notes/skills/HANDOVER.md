# Skills (Mobility, Tech, Combat): hand-over for joining

24 December 2026. Five commits on top of base 14 (`15ac705b`). It hasn't been pushed or merged anywhere.

| Bundle | Head | What it has |
|---|---|---|
| `skills-2-part-1.bundle` | `73c85bc1` | the three new skills, eight steps each |
| `skills-2-part-2.bundle` | `cbd3dd7a` | three commits: also two quieter steps, clearer names, bigger text, new signs, a part counted only when you shot it off |
| `skills-2-part-3.bundle` | `4667d1f0` | all five commits: also plainer words on the page and at the end of a raid. **Take this one** |

## Joining
```
git fetch skills-2-part-3.bundle wrackline-skills-2:wrackline-skills-2
git merge wrackline-skills-2      # goes straight on while your branch is still at base 14
```
Outside the skill files it touches a few lines of: `HomeScene.cpp`, `RaidScene.cpp/.h`, `RaidHud.h`, `RaidGame.cpp`,
`Sim.cpp`, `Robots.h`, `RobotSave.cpp`, `Loot.*`, `GunMods.cpp`, `Tuning.h`, `PretendRaid.cpp`, `main.cpp`, `README.md`,
`items.json` (three texts without a time that a step can change).

- Old saves go on: Legs becomes Mobility, Ears Tech, Hands Combat. An old checkpoint of a raid opens too.
- The page is called exactly `Skills`.

## Looking at it
```
wrackline --raid --skills 8,8,8               # a test raid with steps of Mobility, Tech, Combat. Not saved
wrackline --home --home-shot 26               # the page: 24 new game, 25 one raid, 26 half way, 27 Tech 8, 28 Tech 4, 29 all
wrackline --raid --skills 3,2,5 --raid-shot 54   # 50..53 what you hear, 54 got out, 55 went down
```

## Self-tests on software graphics
`--game --selftest` crashes when it loads the second raid if Linux allows a program only 65,530 memory mappings: the
software driver goes past that (counted: 66,521). It is not the game's fault and doesn't concern Windows. Before the test:
`sysctl -w vm.max_map_count=1048576`

One of two runs of `--game --selftest` on this version crashed inside the software driver (libvulkan_lvp, while turning to the
storage page in town); the other passed to the end. The cause isn't known.

Everything it does and every number to change: (private page, not reachable)

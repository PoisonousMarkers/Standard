# Gun mods: report

All 16 gun mods from the design work in the engine, on all three guns. They are committed on a local branch and packed in `gun-mods.bundle`. Nothing was pushed or merged, and no checkout or build on the PC was touched. **Nobody has played this yet.**

## 1. What works and how to try it

- **All 16 mods come from one data file**, `gun_mods.json`, which reloads while the game runs. A file with a mistake is refused whole, with a message that says where the mistake is.
- **The changed numbers are used in play**: damage, range, plates, spread, recoil, magazine, reload, time to aim, aimed view, swap time and how far a shot is heard. A gun with standard parts plays exactly as before.
- **At the gun bench** (left wall at the firing line) every slot can be changed at once.
- **Anywhere else** only sights and magazines can be changed. You stand still for 4 seconds; moving or shooting stops it.
- **Another magazine empties the gun**, and the rounds are counted as returned.
- **The muzzle moves with the barrel**, and each part has a plain coloured shape on the gun.
- **The bench page** shows what every part gains and costs, next to the standard part.

To try it, start the game, go to the firing lane and press **G** (D-pad left on a gamepad) at the bench. Two start options help: `--bench` opens the page at once, and `--mods halyard_barrel_long,halyard_magazine_long` starts with parts fitted.

To unpack it into its own folder, from any copy of the repository that has commit `4329fd5` (the v3 demo):

```
git fetch gun-mods.bundle claude/project-thread-bf3a2p:gun-mods
git worktree add ../standard-gun-mods gun-mods
```

Pictures are in `pictures/`: the bench page for the Halyard and the Scupper, the page away from the bench, aiming with parts fitted, and the shapes on two guns.

### Kill times

The full tables are in `kill-times.md`, and all 63 combinations are in `kill-times.csv` (`kill-times-design-scupper.csv` has them with the design's Scupper reload).

- **Clearly the strongest: Slug cassette.** From 25 m on, no Scupper without it comes close. It downs a Drover through the radiator at 25 m in 1.25 s; the standard gun takes 18.35 s.
- **No effect on kill times: Large cassette**, with the way the game's Scupper reloads now.
- **Nearly always slower: Breaker rounds** (22% on average), even against plates, which they are meant for.
- **Costs far more than it gives: Short barrel.** At least a third slower when aimed, for 0.07 s off the time to aim.
- **Hardly any gain: Heavy rounds** (1% slower on average, with fewer shots needed).
- No combination is worse than another in every number.

Recoil, noise and view are left out of these times, so they say nothing about stocks, muffled barrels or the magnified sight.

## 2. What was checked

**Tested automatically, all passing on the final code**
- All 124 game tests, 17 of them new.
- Standard guns: 2,400 random steps with and without the mod file, with no difference.
- Every number in the design's mod table, using the design's Scupper.
- Refusing broken files, combining parts, returned rounds, changes that are stopped, and bullets already in flight.
- The game's own self-test in the running engine: G opens the page, a long magazine goes on, 28 rounds come back, G closes the page, and the gun loads 40.
- A separate review of the first version found 10 problems. All are fixed.

**Seen in the engine, in still pictures**
- The bench page for the Halyard and the Scupper at 1920 x 1080, and the page away from the bench at 1280 x 1024.
- Aiming with parts fitted, and the shapes on all three guns from the side.

**Not checked**
- How any of it feels to play, and sound.
- A gamepad.
- The progress bar on screen during a 4 second change. The change itself is tested; the bar was not looked at.
- The Bodkin's page on screen.
- Windows. It was built and run on Linux only.

## 3. Changes outside my own files, and what this depends on

It depends on the v3 demo commit `4329fd5` and nothing newer. It doesn't need PR 67. Hand and gun poses are unchanged.

| Existing file | Hook |
| --- | --- |
| `CMakeLists.txt` | Builds the kill time tool |
| `Guns.h`, `Guns.cpp` | The guns read their numbers from the fitted parts; a gun can be emptied; swap progress stays between 0 and 1 |
| `Sim.h`, `Sim.cpp` | Holds the fitted parts and the change under way; builds the bench; muzzle, aimed view and lowered gun follow the parts; a bullet keeps the numbers it was fired with |
| `PlayerModel.h`, `PlayerModel.cpp` | Tells where each gun and magazine is drawn; swap time comes from the fitted gun |
| `YardScene.h`, `YardScene.cpp` | Loads the file, opens and closes the page, draws the parts, scales mouse speed, extra self-test step |
| `Menu.cpp` | One line in the controls list |
| `main.cpp` | `--mods` and `--bench` |
| `README.md` | A section on gun mods |

New files: `gun_mods.json`, `GunMods`, `SimMods`, `GunParts`, `GunBench`, `KillTimes`, `mod_table.cpp` and two test files.

**When merging:** `PlayerModel`, `YardScene` and `Sim` are the likeliest places to clash with the Stage 03 demo and the other mechanics tasks.

**Stand-ins for other tasks**

| Stand-in now | Belongs to |
| --- | --- |
| All 16 parts can be used from the start | Loot: finding and owning parts |
| Returned rounds are only counted for each gun (`Sim::returnedRounds`) | Loot: the pack |
| Weight is worked out and shown but slows nobody | Loot: carrying |
| Parts aren't lost when you go down, and aren't saved when the game closes | Raid and Loot |
| Muffled barrels change the distance passed to the current hearing rule | Noise |

## 4. Placeholders and questions for Ryan

### Questions

**1. How should the Scupper reload?** The game loads 5 rounds one at a time (0.55 s each). The design says 6 rounds and one 2.4 s reload. The game's way is kept, and the mods work with both.
- a. Keep one at a time. The Large cassette then needs a different gain.
- b. Use the design's reload. This is a change in `weapons.json` only, and it gives magazine sizes a meaning.

**2. What should happen to the Slug cassette?** The design's numbers are used.
- a. Lower its damage or its range.
- b. Make it cost more, such as slower shots or a longer reload.
- c. Keep it as the long-range Scupper and make it rare.

**3. Should the weak parts change?** This is about Breaker rounds, the Short barrel, Heavy rounds and the Large cassette.
- a. Adjust their numbers after somebody has played with them.
- b. Adjust them now, from the kill times.
- c. Leave them as the design has them.

**4. Are Heavy rounds, Slugs and Breaker rounds separate ammunition?** Now they use the gun's normal rounds.
- a. Same ammunition: simple, and the magazine is the only choice.
- b. Separate ammunition: more to find and carry, and Loot must know about it.

**5. What does a sight do to the camera?** Now it only narrows or widens the aimed view. The eye position is worked out but not used.
- a. Keep the camera over the shoulder.
- b. Move the camera to the sight while aiming.

**6. Should the game pause while the parts page is open away from the bench?** It does now; the 4 seconds then run in play.
- a. Keep the pause.
- b. Keep the game running, so choosing a part is a risk too.

**7. Should being hit stop a change away from the bench?** Now only moving, shooting and similar actions stop it.
- a. No, as now.
- b. Yes, any hit stops it.

### Placeholders

- How far barrels move the muzzle, the eye positions, and the sizes and colours of the shapes are guesses. A shorter barrel is only a collar, because the standard barrel can't be taken off the model.
- G and D-pad left are the keys for the page.
- Mouse speed slows with a closer sight, so the picture moves at the same pace.
- The page can change any of the three guns, not only the one in hand.
- The bench is a plain block. Its place and size are mine.
- The lowest and highest allowed values only hold for numbers that a part changes.
- The sizes of the target spots in the kill times are hand estimates.

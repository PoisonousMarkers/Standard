# The Locker's rocket fight: report

The Locker now fights, on its own test ground, with the Stage 03 model animated in code. The work is committed on a local branch and packed in `locker.bundle`. Nothing was pushed or merged, nothing on the PC was touched, and no model file was changed. **Nobody has played this yet.**

## 1. What works and how to try it

- **Two pods of nine rockets.** A pod lifts, nine red marks appear in a 12 m line across you, and one second later its rockets come in one after the other. The left pod sweeps from its left to its right, the right pod the other way, 2.5 s later.
- **Damage.** 14 within 1.2 m of a mark, and never more than two hits from one salvo.
- **Reload.** It stands still for 6 s with both pods level. That is the time to go round it: the core sits between the pods at the back and takes 2.5 times the damage.
- **Distance.** It fires only when you are 8 to 45 m away. Closer than 8 m it backs off, beyond 45 m it closes in, and it prefers more than 20 m.
- **Solid cover stops the rockets**, from 1.2 m high. A rocket that cover will stop gets a small mark at the foot of that cover instead.
- **Parts come off.** With one pod gone it fires nine rockets a cycle. With both gone it rams you for 20. Lost wheels slow it down.
- **Breaking down.** The legs fold, the pods droop, and a pod and one or two wheels fall off. Killed through the core, it throws the core and both pods.
- **Noticing and searching** work like the Drover's: sight, hearing, going to where you were last seen, giving up.

To try it, start the game and choose **8, Locker ground**, or use `--area 7`. You start behind a wall at the end of a 34 m lane. The Locker's numbers are in the F1 panel under Locker, and in the "Locker" part of `robots.json`.

To unpack it into its own folder, from any copy of the repository that has commit `4329fd5` (the v3 demo):

```
git fetch locker.bundle claude/project-thread-3jecvy:locker
git worktree add ../standard-locker locker
```

### Pictures from the engine

| File | What it shows |
|---|---|
| `warning.png` | the warning, from behind the Locker |
| `warning-from-your-side.png` | the same marks from where you stand |
| `sweep.png` | rockets coming in along the strip |
| `reload.png` | pods level, you behind it, the core open to you |
| `wreck.png` | killed through the body |
| `wreck-through-the-core.png` | killed through the core |
| `stopped-by-low-cover.png` | a rocket stopped by 1.2 m cover |

`--locker 1` to `--locker 9` make these again. They are played by the real rules and then frozen.

## 2. What was checked

**Tested automatically: all 150 tests pass.** 107 are the old ones and 43 are new. The new ones cover:

- the Locker's numbers from the design sheet, in the data file and in the fight itself
- the marks, the flight and the two-hit limit
- cover, reload and minimum range
- lost pods and wheels, the ram, the core and the wreck
- the sheet's kill times for all three guns, on the body and on the core
- no more than two attacks starting in any second, with two Lockers, a Drover and two Pickers together (rams don't count, as with the Drover)
- the test ground: its sizes, its cover, and both ways round

**Three mistakes were found and fixed on the way**, and each now has a test:

- Shot from behind, the Locker stood still for up to 12 seconds before it turned.
- With the waiting pod shot off between two salvos, it still fired nine rockets from nowhere.
- The second pod could fire at up to 46 m.

**Seen in the engine, as still pictures:** everything in the table above, a pod shot off, the ground from above, the menu with eight areas, and Pass 02, which still starts and shows a Locker made of plain blocks. The game's own self-test passes.

**Not tested:**

- how it plays: whether the warning is long enough, and whether the fight is fair or fun
- the motion as you see it live
- the three new sounds: the machine that built this has no sound output
- frame rate on a real graphics card

## 3. Files changed outside the Locker's own

Own files, in `games/wrackline`: `src/Locker*`, `src/Rockets.*`, `src/RocketView.*`, `tests/test_locker.cpp`, `tests/test_locker_ground.cpp`, `tests/test_rockets.cpp`.

| File | Change |
|---|---|
| `Robots.h`, `Robots.cpp` | the new kind of robot, three new effect events, and calls into the Locker |
| `Drover.cpp` | the Locker shares the Drover's senses, driving and ram: five short hooks that do nothing for a Drover |
| `Sim.h`, `Sim.cpp` | owns the rockets, places the Locker, brings it back 10 s after its wreck |
| `Yard.h`, `Yard.cpp` | the eighth area |
| `YardScene.h`, `YardScene.cpp` | draws the rockets, one more staged picture (`--shot 17`), and `gridTexture` is now shared |
| `Effects.cpp`, `Sounds.cpp` | looks and sounds for a lifting pod, a rocket and a blast, and room for more puffs at once |
| `Tuning.h`, `Tuning.cpp`, `robots.json` | the Locker's numbers |
| `main.cpp`, `README.md` | the `--locker` option and the new area |
| `test_guns.cpp`, `test_fit.cpp` | rows for the Locker |

**Dependencies.** It needs only the v3 demo. When it is brought together with other work, expect overlaps in `Drover.cpp`, `Robots.*` and `YardScene.*` (the demo thread), and in `Sim.*`, `Yard.*`, `Sounds.cpp`, `main.cpp` and the README (the other mechanics). They are small additions. The three sounds are simple made-up ones that the audio work can replace.

**The model did not get in the way**, so there is nothing for Codex or Astra to fix.

**Left as it was:** the Model show's hint, its Locker sign (`Show.cpp`) and the README line about it still say the Locker has no fight. That was off limits here and is now out of date.

## 4. Placeholders and questions for Ryan

### Placeholders

None of these are in the design sheet. Those marked * can be changed in the F1 panel; the rest are set in code.

| What | Now |
|---|---|
| Patrol speed * | 1.5 m/s |
| How far it sees * | 50 m |
| Field of view, noticing, hearing and search | the Drover's |
| How fast the pods turn * | 80° a second |
| Rocket speed, flying height * | 45 m/s, 1.15 m, diving at the end |
| Backs off before firing when you are 8 to 20 m away * | up to 2.5 s |
| Ram: speed, warning, rest, from how far * | 6 m/s, 0.6 s, 1.2 s, 11 m |
| Effect of lost wheels | as the Drover: 70 %, then 40 % speed, and no ram with two gone |
| Comes back after its wreck | 10 s, test ground only |
| Marks | fixed when the warning starts, straight across you |
| From the first warning to the end of the reload | it stands still, and turns only if it has to |
| Rockets against other robots | no damage |
| The test ground's layout | everything |

### Questions

1. **Does the Locker belong in the mixed arena?** It is not there now.
   - A: No, keep it on its own ground until you have played it. *Suggested.*
   - B: Add it as a fifth robot. Its 45 m range would cover most of the arena.
   - C: Swap it for one of the Pickers.
2. **What should the second pod do when you are out of sight by then?**
   - A: Fire at where it last saw you, as now. It keeps you moving behind cover.
   - B: Hold its fire until it sees you.
3. **Should it move between the two salvos?**
   - A: No, as now. It is easier to read and to flank.
   - B: Yes, it drives a few metres. That makes it harder to pin down.
4. **What should walking straight at it cost?** Now that costs 14, because you stay in the path of the middle rocket. Walking back or to the side during the warning costs nothing.
   - A: Keep it, as a reason to go round.
   - B: Let rockets pass over until they reach their mark.
5. **Should cover lower than about 1.15 m stop rockets?** Now they fly over it.
   - A: No, as now. 1.2 m cover is what the sheet names.
   - B: Yes, by flying them lower.
6. **What should losing wheels do?** The sheet doesn't say.
   - A: The same as for the Drover, as now.
   - B: Less, so that the pods stay the better target.
7. **Is it all right that hugging it is safe?** Within 8 m it can't fire, and if it is cornered it can't back off either.
   - A: Yes, that is the reward for reaching it.
   - B: No, let it ram even with its pods on.

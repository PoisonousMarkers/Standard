# Balance of loot, prices and fights: paused, 23 December 2026, 15:20 UTC

**No game number has been changed yet.** What exists are the measuring tools, the "before" measurements and the research.
The job was paused on Mark-Ryan's word (fewer jobs at once). Nothing is running.

## What is here
- `wrackline-balance-paused.bundle` needs common base 12 (`cc55ed55`). Two separate branches, not merged with each other:
  - `balance-raid`, `ef6c0c3c`: `wrackline_market_sim` walks raids on the real map. All 933 tests passed before its last changes;
    after them only the walked and pretend raid tests were run, and they pass.
  - `balance-fight`, `02eec360`: `wrackline_fight_sim`, a pretend player against the real robots. `b65220c` is the last whole
    state. The commit on top is **half finished: not built, not run** (`tools/fight_bot.h`).
- `notes/economy-baseline.md`: the economy before any change, the map table, what is wrong.
- `notes/fight-baseline-*`: raw fight tables. **The written report on them is missing**, because the helper was stopped before it.
  They come from the simulator while it was still being changed, so run them again before relying on them.
- `notes/references.md`: numbers of other games with sources. Its last section, the targets, is judgement.
- `notes/number-audit.md`: where every number lives, what tests pin, what has no effect.

## Known to be unsure
- Survival in the raid simulation is set by one guess (`Walker::caught` = 1.4), not measured. No walked raid was compared with a played one.
- The pretend player breaks a Gantry in 25 s with a Bodkin. Check that in the game first: it may be the simulator or the Gantry.
- Both branches change `CMakeLists.txt`.

## Next, in this order
1. Build `balance-fight`, check or drop its last commit, run the tables again and write the fight report.
2. Join both branches; feed the measured fights to the raid simulation with `--fights`.
3. Make the tests read the shipped data (see the audit), so numbers can change in one place.
4. Balance fights, then loot and prices, then workshop and gun level costs. Look first at: ceramic plate (nobody sells it, and it
   blocks most progress), lost packs that nearly always come back, better kit that brings home no more, raids that end after
   8 of 25 minutes because the pack is full, the Outfall paying less than the Keelyard, three contracts filled from the shelves at a profit.
5. Play it in the real game, fresh critic, second pass, hand the branch to "Make the WRACKLINE demo with everything".

## Not sent yet: a budget for the skills thread ("Add skills you can level up")
- A full branch of eight steps is worth about one gun level: at most 15 % on a number that decides a fight, 25 % on comfort numbers.
- No flat bonus to gun damage, weak point damage or health. Reload, aim, recoil, bandage time, stamina, noise and searching are fine.
- Steps of 2 to 5 %, with one or two per branch that change what you can do.
- No chits and no cores as a cost. All 24 steps over about 50 to 60 raids, the first within two.

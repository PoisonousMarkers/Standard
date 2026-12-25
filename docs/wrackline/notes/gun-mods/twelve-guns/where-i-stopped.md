# Parts for all twelve guns: paused before the start

23 December 2026, 13:48 UTC. Mark-Ryan wants fewer jobs at once, so this waits for its turn (7th in line).

**State:** nothing made yet and no helper running. No code, model or number was changed. The last finished work is commit 0a5499f, in `../tiers/gun-tiers.bundle`.

## The job
- Give all twelve guns swappable parts in tiers. Nine have none yet.
- Bring the parts of the Halyard, Scupper and Bodkin up to the style of the approved weapon sheet.
- Hand the branch to "Make the WRACKLINE demo with everything". Local commits only, no push or merge.
- Mark-Ryan's quality brief applies: study references, a rough version first, then look and improve, then a picky fresh look and another full pass.

## First steps
1. Take the newest common base. When this was written it was base 12, commit cc55ed55, `../../full-run/wrackline-base-12.bundle`. Ask whether there is a newer one.
   It does not open on the old gun parts branch by itself: it needs base 11 (f2370dc1) and other commits first, so fetch those bundles before it.
2. Read how the twelve guns are made: `guns_c.py` (the Halyard and Scupper are already split into parts there) and `tools/guns/`.
3. Look at the finished attachment sheet of the weapon thread and agree the part list and shapes with it. It draws the 45 parts of the first three guns; the parts of the other nine are not on it unless it adds them.
4. Then list and numbers, models, the parts page, crafting, loot, market, tests, and a look at every part on its gun.

## Keep in mind
- Tier rule and numbers: `../tiers/` and the write-up at (private page, not reachable)
- Which guns can share a fitting: the table at the end of `../tiers/model-plan.md`. It is older than the weapon sheet, so check it against the sheet.
- The Gaff and the Longshore have the magazine ahead of the grip on the sheet.
- The look of the parts page belongs to the menus thread since commit 2045bf3; only words, tiers and swapping are ours.
- Tripo models may replace the parts later, so keep one file per part and the same slots.

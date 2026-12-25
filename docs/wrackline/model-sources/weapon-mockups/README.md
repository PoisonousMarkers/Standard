# Weapon mockups, style C

**Newest state, 24 December, 04:15 UTC: final pictures of all twelve guns and all 45 attachments are done. Mark-Ryan has not judged them yet.** Everything below the line "Older notes" is history.

- `weapon-sheet-final.jpg`, `attachment-sheet-final.jpg`: numbered overviews.
- `final/guns/` (2800 x 1400), `final/attachments/` (2000 x 1000): one picture each.
- `compare/`: the guns in the game (base 12) beside the improved designs, same camera and light.
- `src-final/`: the newest source, start with its README. `src/`, `drafts/`, `attachments/` and the two `-draft` sheets are older.
- **Plain views for Tripo are not made**: Mark-Ryan put all other Tripo work on hold on 24 December, 02:38 UTC. `python render_guns.py NAME --views picture,right,left,front,back,top,low,high` and the same with `render_parts.py` make them.
- "Put the improved guns in-game" turns these designs into game models.

Changed since the drafts: ejection ports sit above the magazines, on the right only; real openings, bolts, screws and muzzles; brass heads on the right, tips on the left; textured grips; new sights. The Scupper's hand rest is two pieces, the front one (`foretip`) comes off with the short barrels.

Known weak spots: folding stocks would touch the gun if really folded; heavy stocks reach 28.5 mm further forward than the game's part; the third heavy stock's strut hides part of its spring; backs of the magazines are plain; the Halyard and Gaff have large plain areas; no real photos could be opened, only written sources.

---
Older notes

**Newest state, 23 December, 14:45 UTC: all 45 attachments have draft mockups, see `attachments/README.md` for what is next. Paused again, because Mark-Ryan wants three jobs at a time.**

Paused on 23 December 2026, 05:55 UTC, because Mark-Ryan wants the work done one after another.

- `weapon-sheet-draft.jpg`: all twelve guns, numbered. Halyard and Scupper are the pictures from `styles/renders`.
- `drafts/`: the ten new guns, half size (700 x 350) and few samples. **Not Tripo input.** Nothing here is final.
- `src/`: `python render_guns.py all` makes the pictures (`pip install bpy pillow`, ran with bpy 5.3.1). `--views left,right,front,back,top,low,high` makes the plain grey views without words; written, not run yet. `sheet.py` makes the overview.

The guns are drawn in the game's metres (Blender y = game Z, z = game Y), with swapped or moving pieces as parts of their own.
**Mark-Ryan on the draft sheet, 05:57 UTC:** "that mockup is good, do the same for all attatchements". So all twelve guns stay as drawn.

Next, when it is this job's turn: (1) a numbered sheet of every attachment in the same style, 45 parts, list in `wrackline-mechanics/gun-mods/` (`tiers/` is the newest), fitting the guns here, tiers told apart by shape; (2) the final pictures and Tripo views of guns and parts.

## Still to do

1. Fid: the window with the six rounds in the grip is hidden behind the grip panels.
2. Sprat is 0.47 m with its sling ring, planned 0.45. Fid 0.33 (0.32), Kedge 0.39 (0.38).
3. Bodkin and Kedge are plain at the magazine foot. Bollard's ring sight stands alone on its base.
4. Look at every gun from the other sides, above all the Donkey's belt on the left.
5. Try the 45 parts from the game on the slots. Not done, so the fit is by numbers only.
6. Full size pictures, final sheet, Tripo views, then tell the Tripo thread which guns are ready.

Gaff and Longshore have the magazine in front of the grip. The game's reload and the place of the front hand are made for the Halyard's magazine behind it, so both need work in the game.

Note, 06:34 UTC: the Scupper's side views for Tripo are not made by "Plan all assets for Codex" after all, so they belong to this job too: `python match.py -- --item scupper --out out --tag reference --plain` in a copy of `reference-match/`. The Halyard's views in `reference-views/halyard/` are complete.

## Brief for the rest, noted 23 December, 12:18 UTC (still paused: new robots, then player colours, then this job)

Mark-Ryan, 06:40 UTC, is the standard for this job too: work "at the level of quality where someone who does this for a living would be impressed", take the hours needed, make the creative calls without asking. In order:

1. Study references of the real thing, get a rough version working end to end.
2. Spend most of the time looking: render, zoom in, compare with the references, fix the worst, look again. Rebuild what still looks off.
3. Treat "done" as the first draft. A fresh subagent critiques the pictures like a picky expert, then another full pass.
4. Quick previews while working, a really sharp final render, look that over too, and say what is still weak or unchecked.

Mark-Ryan, 06:21 UTC: "also add the weapon mockups to the GDD and the new tripio models once they are made". Do the mockups when the final pictures are done.

From the guns thread, by way of the coordinator, not checked here: all twelve guns are game models made from the draft sheet, inventory pictures of guns are no longer square, the Halyard and Scupper are split into parts in `guns_c.py`, nine guns have no swappable parts yet. Read `wrackline-mechanics/full-run/base-12.md` first, and find which `guns_c.py` is the newest before changing one.

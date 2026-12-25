# Loot matters: work plan (base: commit 15ac705b, branch wrackline-loot-matters)
Read first: audit-items.md, audit-screens.md, in-raid.md, purpose.md in this folder.

Goal: every lootable thing has a purpose you can see, in the raid as well as in town, and no part is a dead end or a wall.

## House rules
- Work only in your own worktree and branch. Commit in small commits with their tests, in the repository's style (read neighbours' code and
  comments first: short plain English comments, data in assets/data JSON with // PLACEHOLDER marks on numbers nobody chose, rules apart from screens).
  End commit messages with:
  Co-Authored-By: Claude Opus 5.6 <noreply@anthropic.com>
  Claude-Session: (private page, not reachable)
- Never push, no pull request, nothing on the person's PC. Don't touch other worktrees. No sub-agents.
- 4 CPU cores shared by three agents: build with `nice ninja -j2`, only the targets you need (wrackline_tests, wrackline, wrackline_market_sim). Run test
  cases by name with -tc / -sf while working, the suite's affected parts at the end, in parallel parts where possible. Report failures as they are.
- Old saves must open. A saved raid from before must load. Unknown or damaged new data never refuses a save.
- Tests that pin numbers may be changed only when the number changed on purpose; say which.
- Don't settle quietly: list every new number or design choice in your final report.
- Not ours: the line gun and Winch room levels 2/3 (another thread is finishing the line gun), final prices (balance thread), container models/Opening
  (containers thread), new special gun parts (gun parts thread adds entries to items/workshop/market/gun_mods), HUD look (HUD thread removes LootHud/LootHudState/kFadeTime:
  keep changes there tiny and isolated). Keep edits in shared data files local (add entries, don't reflow).

## A. "What is it for" (branch loot-uses)
As audit-screens.md section 5 to 9: Uses.{h,cpp}, Goals.{h,cpp}, line in pack, storage and pickup prompt, progress at the end of a raid, one pinned goal
(P / pad X on Contracts, Workshops, Build) with a cream mark on slots and a line on the page before a raid, a question before selling something that open
contracts, the goal or a wanted core still need. Include gun levels, the upgrade table and lessons (drawings, beam emitter). Test on shipped data: every scrap,
part, core, power and goods item has at least two uses of any kind, or is listed by name in the test as an exception (with why).

## B. Use found things during a raid (branch loot-field)
1. Make in the pack page during a raid: decoy bell, fog pot, bandage, from the same ingredients as at home; about 4 s, hands busy, the game goes on, moving off or being hit
   stops it and loses nothing; worse yield than at home (bandage 1, not 2). Data-driven: "field" entries in workshop.json or a small own file. Needs no workshop.
   No hatch keys, no rounds, no limpets.
2. Three found things can be used raw from the quick slots like gadgets: rocket_motor (thrown: skids and bursts, crude, loud, clearly weaker against plates than a limpet),
   pulse_emitter (thrown: stops small robots for a moment, slows bigger ones; one stun per robot per 20 s; reaches wider in shallow water and hits you there too),
   tinned_food (thrown: one short clatter machines go and look at; a machine ignores more of them for a minute). Reuse Gadgets/Distractions code. Saved with a raid. Item texts say
   what it does. Free-kit and carried counts stay right. If one proves too deep to do well, do the others well and say so.
   Every one of the fifteen robot kinds must behave under a stun, or be plainly immune with a reason.

## C. Dead ends and walls (branch loot-sources)
1. The nine newer robots get entries of their own in loot.json "machines": right name, size, own mix of EXISTING parts fitting what they are (read their code and
   README), value fitting their danger; core of the family they have now (no new core items). Fix the grey stand-in over newer fliers (check with a picture).
2. Ceramic plate gets honest sources besides Bulwarks (some armoured newer robots, a few labels/places, a rare and dear offer at the Breaker's after some raids).
3. Recipes that turn what lies about too much into what is missing: gun_barrels from pump_valve + shell_plate (Gun bench 2), gun_coil wound from copper_cable + fan_motor (Winch room 1),
   ceramic_plate from rocket_motor linings + shell_plate (Net loft 1), power_cell from batteries + wiring (Radio room 1), weapon_drawing pieced together from books + camera_glass (Radio room 2).
   No money from nothing: existing loop tests must hold. Pretend/market sim must know these recipes.
4. Bad luck protection for cores: each wreck of that kind without one raises the next chance, across raids, back to normal once found. Same seed and same count give the same raid;
   resuming a raid changes nothing. Not told to the player.
5. "mods" labels give better tiers in tier 2 and 3 places (Loot.cpp labelled).
6. Stale texts (items.json vests/boots comment, Radio room levels 2 and 3 "gives").
Measure with wrackline_market_sim and sim.py before and after (same seeds, usual/slow/good): raids per bottleneck, new things per two raids, longest wait, income. Income should not jump:
say what changed. Save tables in /home/user/loot-research/economy-before-after.md.

## D. The theme (branch loot-theme), from Mark-Ryan, 24 December: "the town and market should be more futuristic like the current weapon and robot theme,
that's the overarching theme of the game and the world"
Every lootable thing should look and sound as if the makers of these guns and robots had made it. Ids never change. Files keep their names.
Look today: pictures/items-before.png (guns bottom right are the measure: white ceramic shells, dark graphite, fine seams, small engraved marks, few bolts).
- Out of place now: books (strapped paper), tools (leather bag), tinned_food (cans), weapon_drawing (paper rolls), workshop_drawing (paper), pump_valve (hand wheel),
  battery (car battery), copper_cable, wiring, bolts, gun_barrels, power_cell. Cores, gadgets, ceramic plate, camera glass, vest are fine. ledger_page is the story's: leave it.
- New display names in plain words a player understands at once, short enough for a slot, e.g. Data slates, Ration packs, Weapon schematic. No jargon soup.
- Violet only for cores; amber means weak point; blue you and the ways out. Machine purpose must stay readable at 100 px.
- Words elsewhere that name the old things (contracts "about", workshop texts, story, README, tests) must still make sense; list lines of the story that need its author, change those only
  where a name would be wrong.

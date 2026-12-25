# WRACKLINE design defaults, 22 December 2026

**Why these exist.** Ryan was asked about the remaining design questions and said "Just go with the recommendation", as relayed by Mark-Ryan on 22 December, 19:51 UTC. The values below are Claude's recommendations, used on that word. Row 12, style, is the exception: it follows Ryan's own direction. Ryan did not pick them one by one, and may change any of them.

**What they are not.** A default is not a tested or finished thing. Nobody has walked a layout, played the gun parts or built the new case. Nothing here allows integration, a swap, a push or a merge.

**Still on hold:** the seven ways out, the hanging cable, the tip-over crate, the exit signs and the Bulwark v03 candidate. Accepting the layouts as a base does not release any of them.

## The defaults

| # | Question | Default, exact value | Main reason | Other options | Changing it later |
|---|---|---|---|---|---|
| 1 | Grey layouts | Use all three as the base for planning and for a grey play test, with the fixes below. Cable Halls is walked first. **No dressing and no site pieces until Ryan has walked it** | Codex found them ready for a grey test, and only walking shows if they feel right | Redraw one or more before testing; hold all three | Easy while grey, costly once dressed |
| 2 | Cable Halls bridge | **Roof: yes.** Solid, over the whole 36 m between the halls. Underside 3.0 m above the deck, so 6.6 m above the ground. Sides stay open above the 1.0 m walls. Clear width 2.4 m | The Lark doesn't dive at a player under a roof. The deck is too narrow to step out of its line, and this is the site's covered route | No roof, as drawn; a roof over half | Easy. It is one separate piece |
| 3 | Supply case look | One design. 1.2 x 0.8 x 0.8 m (width, depth, height). Low sealed chest with cut corners, on two skids, no wheels. Shell grey-green `#7FA396`, frame, latches and skids graphite. One steady neutral white lamp, 0.20 x 0.045 m, on the front, off once opened. Parts, hinge and latches as in batch 5 | Off-white is too close to the Locker. Amber, red and blue already have meanings | No other design exists in the plan. The test's off-white box is only a stand-in | Colour is easy, shape is moderate |
| 4 | First gun parts | Keep all 16 as the first set, with the slots in `gun-mods.md`. Numbers stay as they are until somebody has played them | They already work in the engine | Tune now from the kill times; cut the weak ones | Easy, one data file |
| 5 | Slug cassette (Scupper) | Keep its numbers for the first play test and make it rare: a quarter as likely as any other part (proposed). First on the list to weaken | On paper it beats every other Scupper from 25 m on | Lower its damage or range; make it cost more | Easy, data only |
| 6 | How the Scupper loads | **6 shots, whole cassette swapped, 2.4 s.** Was 5 shots, one at a time, 0.55 s each | The model has a six-shot cassette and no pump, and magazine sizes start to matter | Keep loading one at a time | Easy in the numbers. The movement is separate work |
| 7 | Special rounds | Heavy rounds, slugs and Breaker rounds use the gun's normal ammunition | Fewer things to carry and sort | Separate ammunition for each | Moderate, loot has to know about it |
| 8 | Camera while aiming | As the game does now: over the shoulder, moving in from 2.6 to 1.3 m behind the player, while the view narrows from 55 to 40 degrees. Aim in the middle of the screen | It is how the game works now, and it keeps the view round the player | Move the camera into the sight | Moderate |
| 9 | Changing a part away from the bench | The game keeps running while the page is open. Today it pauses. 4 s standing still, as now. Being hit does not stop it, as now | The pack doesn't pause the game either | Pause; let any hit stop it | Easy |
| 10 | Scupper length | **0.94 m** (0.9385), its present length | Ryan chose the longest for the Halyard. The shorter picture is squeezed, and grip and drum would need a redesign | 0.78 m (0.7785) | Moderate now, costly after its parts are made |
| 11 | Bodkin length | **0.27 m** (0.273), its present length | As above. It already reads as a pistol | 0.24 m (0.243) | As above |
| 12 | Style | **Keep the established style exactly as it is, suit included.** No A, B or C is adopted. Which comparison board matches the established style is **unverified** | Ryan: "there's a style already", and the earlier direction was to preserve it | A "Cleaner suit", B "Worn hardware" and C "Meet halfway" are optional comparisons only | Nothing changes, so nothing to undo |

## Layout fixes that go with default 1

- **Cable Halls:** bridge rails move outward so 2.4 m stays clear, and the roof in default 2. Also the points under "Claude fixes first" in batch 10.
- **Keelyard:** the covered route floods 19 s after the low-water route (15:25 and 15:06). Target: at least 50 s apart. In Cable Halls it is 53 s.
- **Keelyard, barge underside:** stays 1.4 m until played.
- **The Flats:** used as the map. The other five sites on it are only simple blocks and are not covered here.

## Already Ryan's own choices, unchanged

- Halyard 1.08 m. Red dot physically above the gun, aim in the middle. Supply cases stay. Normal guns: assault rifles, shotguns, pistols. Keep to the existing future style.

## Notes for whoever builds from this

- **Style.** Corrected 22 December, 19:54 UTC, on Mark-Ryan's word. An earlier version of this file made A the default. That was wrong, because A changes the existing suit. No style work starts from this file or from the comparison boards.
- **Sight.** How the eye gets behind the red dot is still open. The helmet's centre is about 155 mm left of the barrel. Default 8 means the game doesn't depend on it. Do not move the sight sideways.
- **Shot start.** With lengths 10 and 11 the drawn muzzles stay ahead of the point where the game starts a shot. The game follows the model.
- **Reload.** Default 6 is only how the Scupper loads. How reloading looks and feels ("the reload can be better") belongs to the reload thread.
- **Later guns** (Sprat, Longshore, Donkey): no lengths set. They need a shape first.

## Not decided here

- If the creeks fill first and cut off the straight way home
- When the hold on exits, cable, crate and signs ends
- The rule questions in the loot report other than the case's look. They stay as built

## Sources

`environment/STATUS.md`, `environment/layouts/src/`, `gun-mods.md`, `asset-plan/batch-02`, `-05`, `-10`, `-11`, `robots-style-c.md`, `../wrackline-mechanics/gun-mods/report.md` and `kill-times.md`, `../wrackline-mechanics/loot/report.md`, and Astra's `../art/wrackline/astra-comparison-v01/`, which are review renders and not fit-tested.

# LAMPLIT — design and balance

All numbers live in `assets/data/balance.json` (loaded with `data.load("data/balance.json")`); this file gives
the formulas the Luau game must implement exactly, the screens, the diorama mapping and the simulator results.
`tools/sim.py` implements the same formulas in log10 arithmetic; `python3 tools/sim.py --check` re-runs the
8-hour simulation and fails if the pacing targets below are missed. Change balance.json, then re-run it.

## Pitch and core loop

A dark harbour town at night. You are the lamplighter. Strike matches by hand, spend **Glow** on lamps that glow
by themselves, and watch the diorama light up tier by tier, from clay match pots on the quay steps to star kilns
that hang new stars over the bay. When the night drags, call **Dawn**: every lamp goes out, and the night's work
becomes **Embers**, a permanent production bonus and the currency for Ember upgrades.

Loop: Strike -> buy lamps (x1/x10/x100/Max) -> pass milestones -> buy upgrades as they unlock -> Dawn -> repeat
faster. After ~1.7 h of play runs are ~3 minutes long and numbers grow by ~3-8 orders of magnitude per Dawn.

## Numbers

Use the engine `big` type for every amount that can grow: glow, run/lifetime glow, gps, costs, embers, ember
multiplier, offline gain. Owned counts are plain numbers (they stay below ~1e5). Balance values that are strings
(`"1e320"`) go through `big(str)`; plain numbers through `big(n)` when used as amounts. Display with
`fmt.number(x, settings.notation)`.

## balance.json schema

- `strike`: `base`, `per_lamp_owned`, `apply_ember_bonus`, `gps_pct` (`sim_clicks_per_second` is sim-only).
- `generators[]` (in tier order): `id`, `name`, `flavour`, `base_cost`, `cost_ratio`, `base_gps`, `milestone_every`, `unlock`.
- `milestones`: `thresholds[] {owned, mult}`, `repeat_from`, `repeat_mult`, `repeat_every_default`.
- `upgrades[]` and `ember_upgrades[]` (sorted by cost): `id`, `name`, `description`, `cost` (number or big string),
  `effects[] {type, target?, value | fraction | ids}`, `unlock {type, target?, value?}`.
- `prestige`: `name`, `currency`, `min_run_glow`, `threshold`, `k`, `exponent`, `bonus_per_ember`, `bonus_mode`.
- `offline`: `cap_seconds`, `efficiency`, `max_efficiency`, `min_seconds`; `autosave_seconds`;
  `auto_buyer.interval_seconds`; `buy_amounts`; `defaults {notation, digits}`; `diorama` (below).
- `sim` is read only by `tools/sim.py`. Ids are stable lowercase snake_case (saves store them).

## Formulas (the game must match these)

Let `own_i` = owned count of generator i, `G` = generators table, `U` = glow upgrades bought this run, `EU` =
ember upgrades bought (permanent), `E` = **unspent** embers.

**Effect sums.** `prod(type[, target])` = product of `value` over effects of that type (and target) in U, and for
`all_mult` / `strike_mult` also in EU. `sum(type)` = sum of `value` over owned upgrades (U for `strike_gps_pct`,
`offline_cap_add` in U and EU; EU for the rest).

**Ember multiplier.** `emberMult = 1 + (prestige.bonus_per_ember + sum(ember_bonus_add)) * E` (additive; 5% per
ember, 10% with Deep Coals). Spending embers lowers it — show "spending lowers your bonus to xN" on the Dawn tab.

**Milestones.** `ms_i(n) = prod(t.mult for t in milestones.thresholds if n >= t.owned) *
repeat_mult ^ max(0, floor((n - repeat_from) / every_i))`, `every_i = G[i].milestone_every`
(fallback `repeat_every_default`). Next milestone: smallest threshold > n, else
`repeat_from + (floor((n - repeat_from) / every_i) + 1) * every_i`. So: x2 at 10, 25, 50, then x3 every 32 Match
Pots ... every 16 Star Kilns. Show "x3 at 82 (7 to go)" with a progress bar from the previous milestone.

**Production.** `gps_i = base_gps_i * own_i * ms_i(own_i) * prod(generator_mult, id_i) * prod(all_mult) * emberMult`;
`gps = sum(gps_i)`. Each tick: `glow += gps*dt`, and the same amount to `runGlow` and `lifetimeGlow`.

**Strike** (one click): `(strike.base + strike.per_lamp_owned * sum(own)) * prod(strike_mult) * emberMult` (only
if `apply_ember_bonus`) `+ (strike.gps_pct + sum(strike_gps_pct)) * gps`. Added to glow, runGlow, lifetimeGlow.

**Costs.** `c_i = base_cost_i * prod(cost_mult)`, `r_i = cost_ratio_i`, `k = own_i`.
Next one: `c_i * r_i^k`. `n` items: `c_i * r_i^k * (r_i^n - 1) / (r_i - 1)` (= `big.sumGeometric(c_i*r_i^k, r_i, n)`).
Max affordable with budget B: `n = floor(log(1 + B*(r_i-1) / (c_i*r_i^k)) / log(r_i))`, then decrement while the
cost of n exceeds B (= `big.maxAffordable(B, c_i*r_i^k, r_i)`). x10/x100 buy exactly that many (button disabled
if unaffordable); Max buys `n` (disabled if 0). Ratios are 9^(1/every_i): every 1.0711 ... 1.1472.

**Unlocks** (`unlock.type`): `always`; `owned` (own[target] >= value); `total_owned` (sum(own) >= value);
`run_glow` (runGlow >= value); `dawns` (dawn count >= value); `embers_total` (embers ever earned >= value).
A generator row appears when unlocked (Match Pot always; each later tier when one of the previous is owned) and
the next locked one shows as a silhouette "???". An upgrade appears in the Upgrades tab once its unlock holds and
stays listed until bought this run. Each upgrade is bought once.

**Upgrade effect types.** Glow: `generator_mult`(target, value), `all_mult`, `strike_mult`, `strike_gps_pct`,
`cost_mult` (multiplies base costs), `offline_cap_add` (seconds). Ember: `strike_mult`, `start_glow` (glow at the
start of each run; take the largest), `keep_owned` (target, fraction: own kept through Dawn = floor(own*fraction)),
`offline_cap_add`, `offline_efficiency_add`, `auto_buyer`, `keep_upgrades` (ids kept through Dawn if owned),
`ember_bonus_add`, `all_mult`, `ember_gain_mult`.

**Dawn.** `pending = floor(k * prod(ember_gain_mult) * (runGlow / threshold) ^ exponent)` with k=1,
threshold=1e8, exponent=0.49. Dawn is enabled when `runGlow >= min_run_glow` (1e8) and `pending >= 1`; the button
shows pending, the new multiplier, and a confirm dialog. On Dawn: `E += pending`, `embersTotal += pending`,
`dawns += 1`; owned -> 0 except `keep_owned`; glow upgrades cleared except `keep_upgrades`; `glow = start_glow`
(0 by default); `runGlow = 0`; ember upgrades, settings and stats are kept. Ember upgrades are bought with E.

**Offline.** The save slot's own timestamp (`save.timestamp`) says when it was written. On load: `away = now - savedTime` (0 if negative: a clock moved back gives nothing, and no popup). If
`away >= offline.min_seconds`: `counted = min(away, cap_seconds + sum(offline_cap_add))`,
`eff = min(max_efficiency, efficiency + sum(offline_efficiency_add))`, `gain = gps * counted * eff`, added to glow,
runGlow and lifetimeGlow; show "While you were away (3h 12m): +1.23e45 glow" (mention the cap if hit). No
purchases happen offline. Base: 8 h at 50%; Night Ledger +2 h; Night Shift +4 h and +25%.

**Auto-buyer** (after Lamplighters' Guild, toggle in Settings): every `auto_buyer.interval_seconds`, repeatedly
(max 50 times) buy the single generator with the lowest `cost / delta_gps` among those affordable now, where
delta = gps gain of buying 1 or up to its next milestone (whichever scores better).

**Saving** (format version 2, `scripts/lamplit/persist.luau`). Autosave every `autosave_seconds` (30), on
"Save now" and on quit (`onQuit`), into one **data-only** save slot `lamplit` (`save.save(slot, summary,
{world = false})`: globals and script data, no world snapshot, so a later build with a different harbour
still loads it). The whole game state is one save global, `lamplit.game`, a table: `version = 2`, the
bigs (glow, runGlow, lifetimeGlow, bestRunGlow, bestRate, embers, embersTotal) as `big`, the numbers
(dawns, strikes, playTime, runTime, buyMode), notation, autoBuy, `owned` keyed by generator id, and the
bought `upgrades` / `emberUps` as sorted id lists. Unknown ids are dropped and missing fields keep their
new-game values, so tiers and upgrades can be added or reordered. Sound settings are the player's, not
the night's: their own global `lamplit.settings` (kept through Reset). Version 1 (the first build: one
string in the world-snapshot quicksave) is migrated once at start-up (`Persist.fromLegacy`).

**Damaged saves.** Start-up uses `save.load`'s error: if the slot can't be read, its backup (the engine
keeps the previous save as `lamplit.save.bak`) is restored and loaded, and the player is told ("Your save
was damaged ... went back to the one before it"); without a usable backup a new night starts, the player
is told, and the damaged file is kept as `lamplit.save.corrupt` (the engine moves it aside instead of
saving over it). A save whose file reads but whose game state doesn't decode gets the same treatment.
A save written by a newer LAMPLIT (`save.info`'s game version above 2) is never overwritten: the player
is told, the night starts fresh, and saving is blocked for the session ("Save now" says why). The selftest
damages the file all three ways (cut short, garbage, newer version) and checks each path.

## Balance shape (why it works)

Every tier gets x3 per `every_i` owned while costs grow 9x over the same span, so production grows like the square
root of glow spent (elasticity 0.5) on every tier, and one tier never makes the others useless; higher tiers have
better gps/sqrt(cost), so the top unlocked tier usually leads late. Within a run glow grows ~polynomially; across
Dawns embers ~ runGlow^0.49 and glow ~ (emberMult)^2, so each Dawn multiplies the previous ember multiplier's
log by ~0.98: fast steady growth that slowly saturates (~1e900 after 8 h) instead of exploding.
**Keep `exponent < 0.5` and every tier's `cost_ratio = 9^(1/milestone_every)`**: exponent >= 0.5, a larger
`repeat_mult`, or any effect that raises the ember exponent makes the loop explode (sim: exponent 0.52 -> 1e66000 in 8 h; repeat_mult 4 -> 1e100000 in 2 h).
Permanent multipliers (`all_mult`, ember bonus) move the plateau a lot (x10 ~ +100 orders in the end state).

Targets (checked by `--check`): first Lantern Row < 15 min, first Dawn 25-40 min, 1e308 run glow in 3-5 h,
every tier >= 15% of production at some point. Sim player: 3 strikes/s, buys every affordable upgrade, buys the
best-payback lamp (`cost/delta + wait`; Buy Max with 10% of the bank when flush), spends up to 30% of embers on
the cheapest ember upgrades, Dawns when the ember multiplier would grow x3 and the run is >= 3 min.

## Screens (engine retained UI from Luau, `scripts/lamplit/ui/`)

The harbour is the stage. It takes most of the screen (the "stage" node, everything left of the side
panel), and the UI sits around its edges so the middle stays the town's: soft night-blue fades behind the
top and bottom UI instead of boxes, and a side panel of smoky glass that lets the lit harbour show at its
edge. The panel folds away with **H** or the button on the stage's right edge, and the camera eases into
the wider framing.

- **Glow (top centre, over the sky)**: the LAMPLIT logo sits in the top-left corner; the Glow (large;
  amounts below a million are shown whole so the number doesn't flicker through decimals), "+X Glow / s",
  Embers and the brightness bonus once there are any, and for a new player a hint of what to do next
  (strike -> light a Match Pot -> light more -> look at Upgrades), gone after the first upgrade. Toasts
  ("... bought", "Saved") appear under the logo.
- **Strike** (bottom centre, under the quay): click it, or press Space (Space goes to the game unless
  keyboard navigation shows a focus ring). A "+X" floats up from it, sparks fly and the quay flashes, and a
  match sound plays.
- **Side panel (right) with five tabs.** A tab shows an ember badge when there is something to do there:
  the number of upgrades you can buy now; "!" when a Dawn would at least double your brightness (else the
  number of Ember upgrades you can buy).
  - **Lamps**: buy amount x1 / x10 / x100 / Max; per tier: icon, name, share of the Glow, owned, each /
    total Glow/s, milestone bar "x3 at 82 (7 to go)", Buy button with the count and price (flavour text as tooltip).
    The next locked tier shows as "???" with a lock; later ones stay hidden.
  - **Upgrades**: unlocked, unbought upgrades by cost; bought ones collapse into a "Bought: ..." line.
  - **Dawn**: what a Dawn resets and what stays, Embers and the bonus per Ember, what a Dawn gives now with
    the brightness before -> after, Glow this night and the next Ember's mark, a tip when a Dawn would give
    less than x2, the Call the Dawn button (confirmation dialog), and the Ember upgrades.
  - **Stats**: Glow/s, best Glow/s, Glow this night, best night, all time, matches struck, Glow per strike,
    Dawns, Embers earned, this night's time, time played, lamps per tier.
  - **Settings**: notation (short / sci / eng), Sound (master, music, effects and harbour volume sliders and
    mute; see Audio), the auto-buyer toggle (once Lamplighters' Guild is bought), Save now, the offline
    rules, Reset (asks twice). No export / import: the engine has no clipboard API yet.
- **Popups** (modal; Esc / B closes them): "While you were away" (time counted, Glow gained, whether the
  cap was hit), confirmations (Dawn; Reset, twice), and a notice when the save was damaged.
- **Keyboard / gamepad**: the engine's focus navigation (arrows / d-pad, Tab, Enter / A, Esc / B); H
  folds the panel away and back.
- **Screen sizes**: laid out for 1920x1080 and scaled with the window (match 0.5), but never below a 0.62
  scale (smaller windows shrink the reference instead, so text stays readable); the camera keeps the
  harbour in the middle of the stage and backs off when it is narrow (4:3, small windows), so the whole
  quay stays in view from 960x600 to 2560x1080 ultrawide. It drifts slowly and leans a little towards the
  mouse over the stage, for some parallax.

## Audio (generated with ElevenLabs; `tools/import_audio.py` makes `assets/sounds/`)

Every sound was generated with ElevenLabs: the effects and the ambience with Sound Effects v3, the music
with Music v2.5, four takes each, one kept (the prompts, settings and generation ids are in
`tools/import_audio.py`). The script pitches the buy chimes down to E5 (the game pitches them up by tier,
up to +16 semitones), trims and fades every sound, folds the short ones to mono and matches each one's
loudness to the sound it replaced, so the mix and volumes hold. Music (a 137 s stereo instrumental, asked
for as slow felt piano, string pads, guitar and celesta in D major; its loop point is where the music comes
round to how it starts, crossfaded) and the harbour ambience (30 s, stereo: water at the quay, wind,
creaking moorings; generated as a loop) are Ogg Vorbis and loop on
the engine's music and ambience channels (`main.cpp`), ducked while a Dawn breaks. UI hover / click
sounds come from the theme (voice bus). Game events (`scripts/lamplit/sound.luau`, sfx bus): three
match-strike takes, a glass chime per purchase pitched up a pentatonic scale by tier (an arpeggio for
x100 / Max), upgrade, milestone bell, can't afford, the Dawn swell, the "welcome back" chime, the tab
swish, and a spatial "whoomp" where a lamp lights in the 3D harbour (`main.cpp`). The auto-buyer's
purchases are quieter and rate limited. Volume sliders (0..1) set their buses to position^2.

## Diorama lighting (`src/main.cpp`; `owned_per_prop` and `full_at` from `balance.json -> diorama`)

The harbour is built from the game's own models (`tools/make_models.py`, `assets/models`): modelled in
Blender from script, with baked textures (weathered paint, stone, timber, iron) and normal maps. Each
tier lights its own kind of lamp: an emissive "glow" part per lamp (flames grow out of the wick, windows
and glass brighten), switched on one per `owned_per_prop` owned (the first at 1 owned), the lamps fading
in one after another with a soft "whoomp". A few lamps per tier also carry a real point light whose
intensity is `base * min(1, 0.35 + 0.65*log10(1+own)/log10(1+full_at))`. Colours and intensities are in
`main.cpp` (the other `diorama` keys in balance.json are notes).

| tier | lamps in the harbour | point lights |
|---|---|---|
| Match Pot | 10 clay pots (7 on the quay edge, 3 on the steps), lit from the middle outward | 1 |
| Candle Shelf | 27 house windows, round-robin over the houses, with a candle shelf on each ground-floor sill | 1 |
| Oil Lamp | 7 brass lamps, one over each door | 2 |
| Street Lamp | 8 iron posts along the quay | 4 |
| Lantern Row | 14 paper lanterns on 7 strings between the posts | 2 |
| Beacon | the tar fire at the end of the pier (flickers) | 1 |
| Lighthouse | the lamp room and a turning spot-light beam | 1 (spot, long range) |
| Star Kiln | the kiln on the hill, then 30 stars over the bay | 1 |

That is 13 lamp lights plus the strike flash, well inside the renderer's light budget: it draws the 32 most
important point lights each frame (`Renderer::kMaxPointLights`, scored by brightness and reach falling off
with the distance from the camera, with a bonus for lights kept the frame before so none flicker at the
cut-off), so nothing is dropped. The moon is the sun light. On Dawn the sky ramps to a pale pre-dawn colour
while the lamps fade out, then back to night; each Dawn leaves the night a touch less dark.

## The living night (`src/main.cpp`, buildEffects / updateEffects)

Particles and lights on top of the diorama, with no models of their own (so they survive new art):

- **The lamps at work.** Every lit lamp lets go of Glow motes that rise into the sky, in its tier's
  colour, and brightens for a moment as it does: each tier releases about `(0.8 + 0.1*tier) *
  sqrt(lamps lit)` a second, so a growing harbour visibly makes more Glow. The Star Kiln fires streaks of
  sparks at the sky instead. The boats ride the swell, the lighthouse beam turns, flames flicker.
- **The auto-buyer** (Lamplighters' Guild, switched on in Settings) is a lamplighter's wisp: a small
  lantern light with a trail that drifts along the quay and darts to each lamp it lights.
- **Lighting a lamp** throws a few sparks where it lights (besides the "whoomp"); a struck match sprays
  sparks with its flash; calling the Dawn lifts the night's embers off the whole quay.
- **The sky and the bay**: the moon with a halo, its glitter on the water in a column from the camera
  towards its reflection, stars that fade in and out, and veils of mist drifting over the water, lit by
  the lamps. Dawn washes the moon, stars and glitter out with the pale sky.

## Content summary

8 generators (base cost 10 -> 2.4e9, base gps 0.4 -> 5.5e5), 24 glow upgrades (16 tier x2/x3, 2 strike, cost
-10%, offline +2 h, 4 global: x2, x5 at 1e20, x100 at 1e100, x1000 at "1e320"), 10 ember upgrades (1 -> "1e150"
embers: strike x10, start glow, keep Match Pots, offline, auto-buyer, keep x2 upgrades, +5%/ember, x10, x3 embers,
x10). Names and text are in balance.json.

## Simulator output (`python3 tools/sim.py --check`, balance as committed)

```
LAMPLIT sim: 8 h active play, 3 strikes/s, Dawn when ember multiplier grows x3

First of each generator:
  Match Pot     0m03s
  Candle Shelf  1m13s
  Oil Lamp      2m21s
  Street Lamp   4m55s
  Lantern Row   6m30s
  Beacon        10m14s
  Lighthouse    17m18s
  Star Kiln     46m18s

First run glow marks (log10 run glow -> time):
  1e6@3m15s  1e9@8m18s  1e12@48m37s  1e15@1h28m33s  1e25@1h50m24s  1e50@2h02m57s  1e100@2h29m28s  1e200@3h02m22s  1e308@3h47m22s  1e400@4h11m17s  1e500@4h35m19s  1e750@6h02m49s

Dawns:
    #         at       run   run glow    +embers     embers       mult  top tier shares
    1     28m30s    28m30s    1.86e11         40         40          3  lantern_row 26%, oil_lamp 26%, street_lamp 14%
    2     48m55s    20m25s    1.04e12         93        119          7  lantern_row 37%, street_lamp 19%, beacon 19%
    3   1h03m00s    14m05s    6.56e12        229        323         17  lantern_row 37%, beacon 20%, street_lamp 19%
    4   1h14m05s    11m05s    4.15e13        566        829         42  beacon 27%, street_lamp 23%, lighthouse 14%
    5   1h23m15s     9m10s    3.91e14      1,699      2,528        127  beacon 26%, street_lamp 21%, lighthouse 15%
    6   1h31m05s     7m50s    2.40e15      4,135      6,163        309  beacon 32%, lighthouse 19%, lantern_row 16%
    7   1h38m05s     7m00s    2.26e16     12,402     18,565        929  beacon 32%, lighthouse 20%, lantern_row 15%
    8   1h41m15s     3m10s    1.68e17     33,158     49,723      4,973  beacon 34%, lighthouse 22%, lantern_row 16%
    9   1h44m15s     3m00s    1.73e18    103,944    153,667     15,368  beacon 34%, lighthouse 22%, lantern_row 16%
   10   1h47m15s     3m00s    2.14e19    355,988    509,655     50,966  star_kiln 34%, beacon 24%, lighthouse 16%
   20   2h17m15s     3m00s    3.64e74    1.24e33    1.24e33    1.24e32  star_kiln 41%, beacon 23%, lighthouse 18%
   30   2h47m15s     3m00s   3.61e152    2.04e71    2.04e71    2.04e70  beacon 32%, lighthouse 24%, star_kiln 19%
   40   3h17m15s     3m00s   1.11e235   5.36e111   5.37e111   5.37e110  star_kiln 41%, beacon 23%, lighthouse 18%
   50   3h47m15s     3m00s   1.79e305   1.35e146   1.35e146   1.35e145  beacon 32%, lighthouse 25%, star_kiln 19%
   60   4h17m15s     3m00s   5.46e424   4.77e204   4.77e204   4.77e203  star_kiln 41%, beacon 23%, lighthouse 18%
   70   4h47m15s     3m00s   1.97e538   2.09e260   2.09e260   2.09e259  star_kiln 41%, beacon 23%, lighthouse 18%
   80   5h17m15s     3m00s   5.91e632   4.12e306   4.12e306   4.12e305  star_kiln 41%, beacon 23%, lighthouse 18%
   90   5h47m15s     3m00s   1.35e711   1.02e345   1.02e345   1.02e344  star_kiln 41%, beacon 23%, lighthouse 18%
  100   6h17m15s     3m00s   1.15e776   6.72e376   6.73e376   6.73e375  star_kiln 41%, beacon 23%, lighthouse 18%
  110   6h47m15s     3m00s   6.16e829   1.43e403   1.43e403   1.43e402  lighthouse 34%, star_kiln 26%, lantern_row 19%
  120   7h17m15s     3m00s   1.89e874   8.97e424   9.06e424   9.06e423  star_kiln 43%, beacon 24%, lighthouse 18%
  130   7h47m15s     3m00s   1.31e911   1.01e443   1.03e443   1.03e442  beacon 33%, lighthouse 26%, star_kiln 20%
  134   7h59m15s     3m00s   9.82e923   2.06e449   2.12e449   2.12e448  lighthouse 39%, star_kiln 31%, beacon 17%
  (first 10, every 10th and the last shown)

Dawns in 8 h: 134
Largest glow reached: 1e925.8   lifetime glow: 1e925.8   embers (unspent): 2.12e449
End of sim: owned {'match_pot': 30866, 'candle_shelf': 27977, 'oil_lamp': 26024, 'street_lamp': 24050, 'lantern_row': 21170, 'beacon': 19230, 'lighthouse': 17276, 'star_kiln': 15346}
Glow upgrades bought this run: 24/24; ember upgrades: 10/10 ['banked_fire', 'coal_cellar', 'deep_coals', 'first_light', 'harbour_song', 'lamplighters_guild', 'long_memory', 'night_shift', 'second_sunrise', 'warm_hands']

Peak share of production per tier (no tier useless):
  match_pot 100%, candle_shelf 66%, oil_lamp 51%, street_lamp 49%, lantern_row 47%, beacon 39%, lighthouse 40%, star_kiln 43%

Ember upgrades bought at:
  warm_hands@28m30s, first_light@28m30s, coal_cellar@28m30s, night_shift@48m55s, lamplighters_guild@1h03m00s, long_memory@1h23m15s, deep_coals@1h38m05s, harbour_song@1h47m15s, banked_fire@1h50m15s, second_sunrise@3h53m15s

First purchase of each glow upgrade:
  steady_hand@0m23s, sulfur_heads@0m37s, beeswax@1m17s, strike_echo@1m44s, pot_bellows@1m52s, clear_oil@2m23s, braided_wicks@2m44s, tide_tables@2m56s, brass_chimneys@3m59s, harbour_fund@4m17s, gas_mains@4m56s, night_ledger@5m06s, paper_shades@6m31s, night_watch@6m36s, signal_mirrors@10m17s, festival_strings@10m59s, ground_lens@17m29s, tar_barrels@27m55s, bottled_starlight@46m54s, keepers_log@1h08m12s, kiln_bellows@1h22m21s, moonrise@1h47m41s, aurora@2h29m35s, horizon_fire@3h53m18s

Offline example: 12 h away at the end state (gps 2.70e924) -> counted 12h00m00s at 75% = 8.73e928 glow

CHECK passed
```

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

**Offline.** Save stores `os.time()` and gps. On load: `away = now - savedTime` (0 if negative). If
`away >= offline.min_seconds`: `counted = min(away, cap_seconds + sum(offline_cap_add))`,
`eff = min(max_efficiency, efficiency + sum(offline_efficiency_add))`, `gain = gps * counted * eff`, added to glow,
runGlow and lifetimeGlow; show "While you were away (3h 12m): +1.23e45 glow" (mention the cap if hit). No
purchases happen offline. Base: 8 h at 50%; Night Ledger +2 h; Night Shift +4 h and +25%.

**Auto-buyer** (after Lamplighters' Guild, toggle in Settings): every `auto_buyer.interval_seconds`, repeatedly
(max 50 times) buy the single generator with the lowest `cost / delta_gps` among those affordable now, where
delta = gps gain of buying 1 or up to its next milestone (whichever scores better).

**Saving.** Autosave every `autosave_seconds` (30) and on quit; save glow/embers as big, owned, bought ids,
dawn count, stats, settings, timestamp.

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

## Screens (engine retained UI from Luau)

- **Main (always visible)**: top bar with Glow (large, notation setting), "+X /s", Embers and bonus if > 0.
  Big **Strike** button (flash + floating "+X"). Buy-amount toggle x1 / x10 / x100 / Max. Generator list (scroll):
  name, flavour (tooltip), owned, gps of the tier and share %, cost for the chosen amount, buy button (disabled if
  unaffordable), milestone bar "x3 at 82 (7 to go)". Next locked tier shown as "???".
- **Upgrades tab**: unlocked, unbought upgrades sorted by cost (name, description, cost, buy); bought ones collapsed.
- **Dawn tab**: run glow, pending embers, current -> new multiplier, Dawn button (confirm dialog), ember upgrade
  list (cost in embers, bought state), "spending lowers your bonus" note.
- **Stats tab**: lifetime glow, best run glow, total strikes, time played, current run time, dawns, embers earned,
  highest gps, lamps owned per tier.
- **Settings tab**: notation (short / sci / eng), auto-buyer toggle (when unlocked), save now, export/import
  (if the engine has a clipboard), reset save (double confirm), volume.
- **Popups**: "While you were away", Dawn confirm, first-time milestone toasts.

## Diorama lighting (data in `balance.json -> diorama`)

The harbour diorama is built from primitives; each tier lights its own kind of lamp. Emissive props are switched on
one per `owned_per_prop` owned, up to `props_max`; each tier has `point_lights` real point lights (positioned at its
most visible props) whose intensity is `base_intensity * min(1, 0.35 + 0.65*log10(1+own)/log10(1+full_at))`.
The engine draws at most 16 point lights (`Renderer::kMaxPointLights`), so the budget is 14 + 2 spare.

| tier | props (emissive) | max props | point lights | colour |
|---|---|---|---|---|
| Match Pot | clay pots on the quay steps | 12 (1 per 5) | 1 | deep orange |
| Candle Shelf | house window panes | 16 (1 per 5) | 1 | warm yellow |
| Oil Lamp | brass lamps over doors | 10 (1 per 5) | 2 | amber |
| Street Lamp | iron posts along the quay | 10 (1 per 5) | 3 | pale gold |
| Lantern Row | paper lanterns between masts | 24 (1 per 2) | 2 | red |
| Beacon | tar fire on the breakwater (fire particles) | 1 | 2 (flicker) | orange |
| Lighthouse | lamp room + rotating emissive beam | 1 | 1 (strong, long range) | white |
| Star Kiln | low stars over the bay | 30 (1 per owned) | 2 | cool blue |

Plus moon fill light and a short flash at the strike point. On Dawn the sky ramps to a pale pre-dawn colour while
the lamps fade out, then back to night.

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

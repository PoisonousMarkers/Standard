# WRACKLINE: open work, cut into tasks

## Demo 9 release checks

- All Windows WRACKLINE unit and gameplay checks and the Studio sweep passed at `c52ab77`.
- Recheck the 12-second hoist arrival and 20-second boarding window in live play.
  Try the culvert with both slung weapons and check the grille clearance.
- Investigate variable woodland frame times under controlled GPU load. The current
  runs do not isolate the cost of the MSVC optimisation workaround.
- The package manifest, six navigation files and demo marker passed inspection.
  Check the first interactive launch and profile selection during play review.

### Before general release

An old Uplands lost pack can remain more than 2.5 m above or below pickup range
after the terrain changed. Gear expires after the recovery raid. Check deployment
from home and three-exit checkpoint recovery. Keep valid raised floors and pack
contents intact. Test partial pickup and make sure recovery cannot duplicate gear.
Use separate fixtures and leave existing campaigns untouched.

The numbered briefs below are historical. Check the integrated code before
assigning work from them.

For a coordinator that hands each task to a thread of its own. [`STATUS.md`](STATUS.md) says what is done and what each branch holds.
Written 25 December 2026. Tick off, change and add here in the pull request that changes it.

**Character Studio** — Use F2 for the market, F3 for the max rifle and F4 for shoulder framing.
Check trigger-side transitions in motion. Use Save or Copy JSON at a paused frame to record a problem.
Recheck MSVC optimisation on compiler upgrades.

**Next Windows checks** — Select and deploy to each destination, rotate between portrait and landscape,
check market idle elbows and hands in shot 323, verify optional archive wording against the exit windows, and inspect the max rifle at rest and in motion.

**Local Windows demo on `codex/next`** · 1a, 1b, 2, 3 and 4a are joined. The requested parts of 4b are joined.
The experimental edge and terrain shaders are still on hold. See [STATUS.md](STATUS.md) for measurements and outstanding checks.
Review Sightline on a narrow window and ultrawide, including mixed orders and Walk around. Check F1 mouse capture and the depth-of-field slider.
Open Graphics on the main menu, then in the yard pause menu. Use F11, change quality and verify the window mode persists.
Check that the direction of a hit remains readable as the camera turns and the player aims.
Check the shorter held exit guide with open routes, upcoming rides and no available route.
Check muddy hills, kerbs and stowed weapons at the seven sites, including the transition to coarser terrain.
Check Pack ammo on a continued demo, with two guns sharing rounds and with full pockets.
Compare remaining rounds and loot space after two sites with the free kit and the stocked kit.
The field repair change uses an existing Shell plate and the vest wear already stored in saves.
Check both vest capacities, the last partial repair, and the disabled action without plates.
The fourth review build groups recipes and offers a separate maxed campaign in the local package.
The third review build separates the simplified raid HUD from the field depth-of-field change. See the review routes in STATUS.md.
The second local pass covers prop detail transitions, field focus, plants, the raid HUD, typeface cycling, unarmed movement and kicking.
See [STATUS.md](STATUS.md) for controls and capture commands. Continue the model review on `codex/realism`.
The original briefs below explain the intended behaviour. Main has not changed.

The order inside the table is the order of worth. "Waits for" means: start only when that task is in `main` (or in the branch you join on).

| Task | What | Waits for | Mainly touches |
|---|---|---|---|
| **1 Models** | 1a and 1b joined locally. Continue with 1c to 1e below | | |
| **2 Loot** | Joined locally. A dead robot's loot only shows after searching it | | `Loot`, `ItemUi`, `Search`, `Searching` |
| **3 Exits** | Joined locally. Animations for all four ways out | | `Raid`, `RaidProps`, `RaidPropsFlats`, `PlayerModel`, a few lines of `RaidScene` |
| **4a Speed** | Joined locally. Faster fog, clouds and light | | `shaders/`, `engine/src/render` |
| **4b Effects** | Joined locally. Shading under robots, motion blur and depth of field. Worn-edge shader deferred | 4a | the same, `ScreenFx`, `RobotModel`, `Graphics` |
| **5 Map check** | Do stones and plants stay put while you walk, and does nothing float | | nothing, or `SiteView`, `RaidLand` |
| **6a Bugs: ground** | A swimmer can't get out of a flooded room | | `PlayerMotor` |
| **6b Bugs: input** | Short presses, a lost window, double clicks, a failed save | | the engine's `Input`, `UiContext`, `Application`; `Campaign`, `HomeScene` |
| **6c Bugs: two guns** | Of two guns of one kind only the first works | | `GunMods`, `SimMods`, `GunParts`, `GunArt`, `PlayerModel` |
| **7 Containers** | The last container, better textures, one failing test | | `tools/containers`, `ContainerView`, their models |
| **8 Loot matters** | Join four branches about what loot is for | 2, 6b | the screens, `RaidGame`, `Sim`, `items.json` |
| **9 Balance** | Loot, prices and fights | 2, 8 | `assets/data`, `tools/` |
| **10 CI** | Much faster checks | | `.github/`, `cmake/` |

**Available after the local demo:** 1c, 1d, 1e, 5, 6a, 6b, 6c, 7 and 10. Then 8 and 9.

## Windows regression routes

Retain the stationary slope test, 60 and 144 Hz camera and reload checks, and the 540-frame Halyard IV
run with a vest. Check E over both inventories while search is incomplete, including a full bag.
Use a fresh player to assess Uplands clue readability without a walkthrough. Include the return wheel
upstairs, archive interruptions, checkpoint recovery, all three gates, West Culvert and North Hoist.

## Uplands review

For woodland changes, run `python -m unittest test_uplands_landscape` from the environment
tools folder. Check needle edges in low sun and follow the northern trail both ways.
Check the culvert and hoist approaches with the five-exit build. Review the change
to distant trees at 150 m in motion and compare frame times from the south trailhead.

On `codex/uplands`, review the timing of the south and east closures, whether the mill detour pays for itself,
and sightlines from Lookout into the rear approaches. The new sites borrow loot tables from the Flats pending balance feedback.
The Uplands generators, chart and navigation files live separately from the Flats assets.
For the first blind solo test, record where a player notices the matching specimen marks and the pressure line,
whether an incorrect attempt suggests what to try next, and which exit remains after both rewards.
Review hands on hardware in both camera passes from the game README.

## The tasks

**1 Models.** Mark-Ryan, 25 December: *"it feels like the world doenst mesh well with the robots"*, *"i think its just the models in the world"*.
Read the ranked list, [`world-models-to-improve.md`](notes/graphics/world-models-to-improve.md), and look at
[`robots-beside-world.jpg`](design/pictures/robots-beside-world.jpg). Shape comes before sharper pictures: panels, seams, bevels, thickness, fittings, broken corners.
How places and models are made is in [`ENVIRONMENTS.md`](../../games/wrackline/ENVIRONMENTS.md).
- **1a Props:** pipes, concrete blocks, containers, machinery (3, 4, 5 and 7 of the list). The scripts that made `prop_*.glb` don't exist any more, only the models. Write
  new ones the way `tools/env/relic_models.py` and `relic_kit.py` do, under the same file names, with the `col_` boxes in the same places, so that no layout changes.
- **1b Buildings:** cover blocks, small bunkers, large walls (1 and 6). They are drawn by `dress.py`, `pieces.py`, `halls_kit.py`, `works.py` and `kit.py` in `tools/env`. The worst of the list, but it
  rebuilds every site, so do it in one thread.
- **1c Ships:** hull pieces at Marigold and Keelyard (2), `hulks.py`, `keel_parts.py`. After 1b, or in the same thread: both write `site_keelyard.glb`.
- **1d Old robots:** `old_*.glb` (8), made from the real robots' models with rust and holes. Alone in its files.
- **1e The rest of the list:** Pumphouse, Ponds and Causeway have not been looked at beside robots. Only pictures and a longer list. Still open after 1b.

**2 Loot.** *"when a bot dies seeing the loot there is weird"*, *"have it not show you have to loot the actual bot then you get it"*. A robot's core lies on top of its wreck with
a violet light (`Loot.cpp`, `kCoreShine`, `kGlows`). Take both away until the wreck is searched. What drops stays the same. Every wreck must be reachable, the flying robots' too. Implemented on `codex/next`.

**3 Exits.** *"add animations to activating the things that trigger the exits, animations for the exits happening leading up to it and of the chracter entering and the
thing leaving"*. For gate, skip, boat and hatch: the hand on the trigger, what happens while you wait, getting in, and the thing leaving. The rules are in `Raid`
(`ExitKind`, `ExitState`), the picture in `RaidProps`. `--flats --raid-shot 90` to `93` show the four. Implemented on `codex/next`.
Reviewed shots 94 through 97 on `codex/exit-refinement` after the contact and camera changes.
The Windows checks passed. After integration, try approaching from the stern or behind the hatch in a manual raid.

**4a Speed.** The first three commits of `wip/graphics-effects` (up to `29fd9713`). Build, all tests, the 18 reference pictures (`ctest --preset cloud -R "render: |render native"`, build `sandbox` too). What
it gains on a real graphics card only the PC can tell.

**4b Effects.** The last commit of `wip/graphics-effects`. It was **never built as a whole**: start with [the handover](notes/graphics/HANDOVER.md), which has the steps and the research. Mark-Ryan asked for depth of field,
motion blur and other effects that help. Judge each by pictures before and after, and what it costs.

**5 Map check.** *"these rocks and stuff change like as you move they arent staying with the world"*. Fixed in `main`, but checked in still pictures only. Take a row of pictures along a walk and compare.

**6 Bugs.** Branches `wip/bugs-ground`, `wip/bugs-input`, `wip/bugs-items`. None is tested, one never compiled: [where they are](notes/bug-hunt/where-we-are.md).

**7 Containers.** `wip/containers`, and the note in it: `games/wrackline/tools/containers/wip/NOTE.md`.

**8 Loot matters.** One thread, one branch after the other: `wip/loot-theme`, `wip/loot-sources`, `wip/loot-uses`, `wip/loot-field`. The last two have many conflicts, because the screens were made anew
since. [Notes](notes/loot-matters/NOTE.md).

**9 Balance.** `wip/balance-raid`, `wip/balance-fight` and [the notes](notes/balance/PAUSED.md). Robots don't show any more that they are about to shoot (25 December), so look first at whether fights are still fair.

**10 CI.** Windows takes 45 to 90 minutes, its Debug job three hours. No compiler cache, and every job builds the editor and every game. Never by dropping tests. PR 22 is an older try that does.

**On hold, by Mark-Ryan's word:** new sounds, and the Bulwark's new version (`archive/bulwark-v03`).


## High Staithe residents

All 20 models on `codex/town-people` have passed the rig and clothing checks. See STATUS.md for timings.
The fixed two-metre camera in shots 200, 201 and 205–207 can be blocked by workshop fittings.
For future lighting review, check the backlit faces at the Radio room, Gun bench, Net loft, Winch room and Boathouse.

## Armour collection review

Checked on `codex/cosmetics` with a large pack, mixed saves, the mirror, both sleeve foundations in the rifle sequence,
and two sets against the issued suit on Windows. Recheck the Looks page inside the combined demo after integration.
Preserve the newer player weights. This branch changes no GLB files.


## Long Flats verification

The [inspection log](notes/flats-audit.md) records the terrain and access checks, model rebuilds,
motion captures and lighting investigation for tasks 5 and 6a. The Ponds door is visible during
the dive. Further checks include flooded exits elsewhere and the remaining light limit warning
in the full sweep. The Causeway guide no longer reproduces its 33-light warning.

## Industrial coast review

On `codex/realism`, compare Keelyard on approach and retreat, the port and town skyline in mist, the Cable Halls duct mouths
and the Causeway refuge. Check the same views and ten benchmark stops on the same machine. Keep the original smoke and robot models.
Both sites were regenerated with unchanged site data. Inspect the second tug from outside the sled, the new refuge drains and the cast duct mouths.

## Line gun removal checks

The HUD and game README now reflect the line gun removal. Check F and R3
with a gun drawn, F for splitting stacks, and the equipment layout with a controller. Open a Demo 8
save with an equipped line gun and verify the rest of the kit and Winch room levels survive a restart.

## Working side by side

- **A branch for each task,** `codex/<task>`, from the newest `main`, and a small pull request for each. To take over a `wip/…` branch, begin at `main` and merge it in.
- **One owner for each of these at a time,** because two versions can't be merged:
  - `shaders/` with `shaders/prebuilt`: tasks 4a, then 4b.
  - `tools/env`, `assets/sites`, `site_*.glb`, `assets/sites/ways`: tasks 1b, then 1c. A conflict in a made file is never solved by hand: join the scripts, then run them again.
  - `RaidScene.*`, `HomeScene.*`, `PackScreen.*`: keep changes there to a few lines and put the rest in files of your own.
- **Joining:** the coordinator does it, one branch at a time. Merge the newest `main` into the task's branch, build, run the tests, look at pictures, then merge the pull request with a merge commit. Then
  the other open branches take in the new `main` before they go on. No rebasing or force-pushing of what others have.
- **`main` changes only when Mark-Ryan says so.** Until then, join finished tasks on `codex/next`, so that they are tested together, and show Mark-Ryan pictures and what to decide.
- **Threads on one machine** share its memory and disk. Give each a `git worktree` with a build folder of its own, and let one compile or play at a time.
- **Subagents** are good for looking at pictures with fresh eyes, for reading code, and for models that don't share files. Tell them which files are theirs.
- **For a build on the PC** collect a list: what to try, and what to measure (`--bench-flats`).

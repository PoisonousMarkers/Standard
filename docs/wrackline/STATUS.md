# WRACKLINE: where it stands

## Demo 9 integration check, 26 December 2026

The Windows candidate `c52ab77` passed all 1,388 WRACKLINE unit tests in
RelWithDebInfo, all seven gameplay runs and the Character Studio sweep of 67 clips
and 13 primary equipment choices. The 121 focused checks include both slide rates, head recoil,
sprint and braking clearance, and knee jitter. The original limits are intact.
When a wall stops the body, the swinging foot now loses the excess forward speed.
The Halyard sheds its sprint offset as it returns to low carry.

Three-exit Uplands checkpoints now check the floor and headroom at the saved
position. If the hills moved, the player can resume on safe ground. The regression
uses a reconstructed checkpoint. It does not cover lost packs on changed terrain.
The separately packaged Demo 9 uses `wrackline-max-demo-9`. Both executable
hashes and all 3,322 copied files matched the manifest or source. The profile marker
and revision were checked separately. The packaged game was not launched.

### Windows visual and performance checks

Shot 150 on the RTX 4060 at 1080p High, Direct3D 12, RT and DLSS off, averaged
92.8 and 87.4 FPS with 1% lows of 68.6 and 53.1. Each run measured eight seconds
after warm-up. A separate run with `--window-review` measured 62.5 and 38.3.
The earlier woodland result was 95.2 and 67.2. The cause of the variation is unknown.

Shot 158 fit 1280×720, 1920×1080 and 3440×1440. The rifle sprint, braking,
market idle, both Uplands exit films and woodland camera moves were inspected
in sampled frames. Bright gear trails slightly at the culvert. Some fir tips
look flat edge-on. The scripted films do not test player input or exit timing.
Two private Studio camera captures using the game library showed both shoulder
transitions with Vest75 and a large pack. Close framing obscures some hand contact.

## Windows integration for Demo 9

Character Studio is a separate target, `wrackline_viewer`, beside the game. It shares models and
pose code. The gear inspector, searchable motion list, playback controls and pose adjustments
write only the viewer preset. F2 shows bare hands and F3 restores the max rifle. See the game README.
The raid side panels angle in toward the centre. Aim cues and the compass stay level.
The Halyard follows a low carry into and out of sprint. The correction follows the trigger side.
Windows review builds on MSVC 19.50 disable optimisation for PlayerModel.cpp after the compiler
stalled on this translation unit. Other targets retain their normal flags.

## Uplands woodland review, 26 December 2026

On `codex/forest`, the central climb has given way to offset shoulders, lower saddles
and drainage cuts. Field walls and gritstone break up the long approaches. Five fir
forms share their branching pattern between the near and distant models. The original
cutout sprays use `_cutout.png` on external mesh albedos, with the same 0.36 threshold
in the generator and raster passes. Shadow proxies still approximate whole shoots.
Use the five-exit runtime alongside this map for West Culvert and North Hoist.


25 December 2026. Keep this page true: whoever finishes or starts something changes it in the same pull request.

`main` has demo version 8 plus the newest map fixes: the start page, the town High Staithe with traders and workshops, raids on
the whole Long Flats with seven sites, fifteen kinds of robot, guns with levels and parts, loot, containers, skills, contracts, the story's
pages, the tide, weather, nine ways out, saving, and settings. It is a whole game loop you can play from start to end.


## Destination and equipment review on `codex/raid-atlas`

The ramp shows both survey charts. Pick a destination and deploy at standard difficulty.
Field reports are available on hover. The shoulder plates follow the corrected arm joint and
the lowered rifle pose leaves room for the magazine. Demo 9 uses its own max character slot.
Empty hands relax beside the thighs in the market and on foot. The idle pose reduces lateral
weight shifts and omits rifle adjustments when unarmed. All five Uplands routes start available. Neither terminal is required.

## Line gun removal on `codex/no-line`

Raids and the yard no longer equip the line gun. Legacy inventory slot 2 stays reserved so the
other slots keep their numbers. Old raids resume at the last standing position and discard saved
lines. The Winch room retains its levels and offers decoy bells in batches of one, two and three.
The larger batches and their cable costs are placeholders pending balance review.

## Windows review Â· Demo 8

Select the destination at the High Staithe ramp to switch between Long Flats and Uplands. A fresh max
demo has 300 rifle rounds and 120 pistol rounds in four bag slots. Stack limits are 120 rifle or pistol,
48 shells and 60 long rounds. Round weight and cache quantities are unchanged.

E in an open case takes everything that fits, including later search reveals. R moves one stack.
Use --loot-shot 10 for the transfer. F11 toggles borderless desktop fullscreen. With --window-review
the preference and save files are isolated. The interactive F11 check restored the original 1280 Ã— 720
window after a fullscreen restart. Capture and automated runs leave the window mode alone.

The faster player jump keeps the apex and shortens airtime by about a fifth. Feedback still uses drop
height. The camera, leg timing and gun compression follow the shorter arc. The arm solver now uses
the drawn rifle pose and limits inward shoulder motion. Review --flats --raid-shot 173 for 540 frames.

On Uplands the lab gallery and upper mill deck have matching navigation. The normal and close cameras
for --uplands --raid-shot 180 and 181 run for 1,404 frames each at 30 fps. These staged interactions
omit patrols. The route test clears nearby guards and the damage cancellation test covers interruptions.

## Sightline

F11 switches between windowed and borderless fullscreen. It updates both the main and pause menu switches when one page is hidden.

The section buttons and page tabs have a shared scale across the four sections. In Trade the depth
of field starts beyond the counter's subject. Compare `--home-shot 319 --dof-percent 100` and 0.
A 490-frame capture of `--home-shot 320` includes walking, section changes and packing ammunition.

The regular terrain grid now uses the same diagonal as the physics height field. Coarse edges still
use transition fans. Boots sample ground under the toes and edges and during the swing.
`--flats --raid-shot 173` exercises the sleeve under the upper-arm shell with a fully fitted Halyard IV.
Run `tools/elbow_pads.py` on a fresh wracker.glb after export.

The raid uses slim health and armour bars, numeric ammo and a shared compass and tide readout.
In Trade the two lists share a single column. Left and Right switch sides. D or right stick click opens
details. E or RB submits the staged order or trades one selected item when the order is empty.
Test with `--home-shot 319`, `--home-shot 320` for walking, and `--hud 74` for a quiet raid.

Graphics saves depth of field as a fraction. Older switches map to zero or full strength. Compare
`--shot 2 --dof-percent 45` against 0 and 100. F1 in editor-enabled Windows builds offers a session-only
picture preview in town and on raids. Practice tuning and campaign difficulty stay separate.

The rifle collision shape follows the selected pose. Shoulder contact corrects the previous
pose once per frame. A longer capture of `--flats --raid-shot 173` adds diagonal strides and a
jump after the first four seconds. Player gravity is 1.5625 times normal and takeoff speed is
6.25 m/s. A level jump should last about 0.82 seconds and rise 1.27 m.

## Ammunition

In Gear, open Storage and choose **Pack ammo**. Each press takes up to one stack of each calibre
your equipped guns use from storage, within pack limits. Existing saves keep their current packs.
A new max demo carries 300 rifle and 120 pistol rounds, with 10 spare stacks per calibre at home.
One slot holds 120 rifle or pistol rounds, 48 shells or 60 long rounds. The weight per round is unchanged.
The free kit carries 120 rifle and 60 pistol rounds. Gunsmith restocks and ammunition caches are larger.
These are trial quantities. Magazine capacities, fire rates, prices and crafting costs stay the same.
## High Staithe residents

On `codex/town-people`, all 20 residents have new faces, hair, fitted work layers and personal equipment.
`games/wrackline/tools/town/folk.py` calls `folk_finish.py` on export. For the same original bodies and clips
without MakeHuman, use the `folk_*.glb` files from `93c6173a` as input to `python folk_finish.py INPUT_DIR OUTPUT_DIR`.
Use an empty output directory. The 20 files grew from 30.2 to 39.9 MB in total.

The skeletons, original vertex weights and animation tracks matched the originals. The clothing scan
reported no holes or exposed skin above threshold in 1,840 views of 23 clips for either set.
All 61 focused unit tests passed. Compared all 20 residents in the game at close range and ten in motion.
A temporary camera in the local review build looked past workshop fittings. Several faces remain strongly backlit.
The Windows Direct3D 12 benchmarks below used 1920 Ã— 1080 High, VSync off, no ray tracing or DLSS,
with six measured seconds per shot. Small changes can be run-to-run variation.

| Home shot | Original FPS | Revised FPS | Original 1% low | Revised 1% low |
|---|---:|---:|---:|---:|
| 204, Breaker | 135.9 | 137.3 | 118.6 | 121.4 |
| 210, carrier | 121.9 | 123.1 | 105.7 | 108.3 |
| 270, talking to the carrier | 121.1 | 121.3 | 108.3 | 110.7 |

## Armour collections

Local source on `codex/cosmetics`. **Looks â†’ Explore sets** previews Caisson, Tern, Sounder, Shale and Bobbin.
The five free outfits share the existing six save slots. The mirror and player build the extra fittings on the same joints.
Windows D3D12 passed 26 focused tests. All five were reviewed in motion, including a separate Halyard IV check of both
sleeve foundations with Demo 7 weights. See [the design notes and measurements](armour-collections.md).


## Incoming damage

A short arc indicates where the hit came from. Check the vest with `--shot 26`, turning with `--hud 44`
and several hits together with `--hud 58`.

## Exit guide

Hold V or LB for up to three exits, prioritising active rides and open routes. At most one upcoming exit
fills a spare row. Use the map for all locations and times. Review the transition at the Causeway with
`--flats --raid-shot 170` or the late tide with `161`.

## Field repairs

Carry a Shell plate from salvage, a chain locker or a searched Drover. In the raid pack, **On you** shows
the equipped vest's condition and a **Repair** button when damaged. One plate restores up to 25 points
immediately. Repairs follow the vest through drops and saves. They leave health alone. For review use
`--flats --raid-shot 168` for two repairs on a 35/75 vest and `169` for a missing plate.

## Exit refinement on `codex/exit-refinement`

The gate button retracts into a fixed housing. The skip has a grab rail, the boat has a staged pull over
the gunwale and the hatch hand follows the turning bar. The new boot contacts affect the drawn pose only.
Shots 94 through 97 repeat so a benchmark includes the action after warm-up. The camera cut puts
off-axis arrivals on the clear side of each prop without moving the simulated player.

Windows verification on 26 December 2026 included 1,294 unit tests before the final pose and camera
adjustments, then 31 focused tests and the raid and Flats gameplay tests on the final build. All passed.
Reviewed captures of all four staged departures. At 1080p High, Direct3D 12, VSync, ray tracing and DLSS
off, the 10-second runs averaged 132.7 FPS at the gate, 125.7 on the skip, 118.5 on the boat and
140.8 at the hatch. The shots exercise a staged route, not every possible arrival in a manual raid.

## Long Flats inspection

The [inspection log](notes/flats-audit.md) covers the seven sites, terrain contact, six trench
approaches, shoreline scatter, site fittings and the flooded Ponds store. The audit branch includes
the rebuilt scenery, chart and navigation. Windows checks passed on 21 routes and 42 selected
game cases. The final underwater camera pass also passed six focused tests.

## Fourth Windows review build

**Build** in High Staithe now has a category column, a grid and the selected recipe's bill. The numbers at the left
count ready recipes, with one per displayed family of gun parts. Each tile shows the number of items you could make
or what is missing. The stepper still counts batches. Left from the first column goes to categories. Pick one with
Up, Down and Enter, or use the D-pad and A. Drawings have a separate shelf with the number of kinds owned.

The local review package has a `wrackline-demo.txt` marker beside the executable. **New max demo** starts the
separate `wrackline-max-demo-8` save with the workshops, training, looks, recipes, gun levels and equipment unlocked.
**Continue demo** resumes that save. Making a new one again asks before replacing it. A standard executable with
no marker uses its ordinary save and progression. Staged screenshots use in-memory accounts, see `--home-shot`
305 to 318 in the game README.

High Staithe opens on Trade on arrival, or Storage after the raid report. Use **Walk around** to leave
the counter and Tab to return. See `--home-shot 319` and `320`. In a raid the sight no longer gives a
range in metres. With depth of field on, aiming keeps a band around the target sharp and protects the
nearby suit and weapon. The tracked vehicles at the Causeway are cargo tugs. Check their running gear and
tow fittings with `--flats --raid-shot 150`.

## Uplands on `codex/uplands`

A second destination at the ramp with a dry security raid, a lab archive and an optional factory relay.
The open ridge has wooded flanks, three smaller sites and five exits available from deployment, including West Culvert and North Hoist. The game README gives the routes
and rebuild commands. Campaign version 2 reads version 1. Standalone raid version 3 reads version 2.
The review launchers use an isolated profile. Keep this branch separate for review.
The new instrument gallery and mill service level each have an optional circuit. `WorkMotion` supplies
the moving pivots and the corresponding grip targets. The last completed settings live in the security
section of a checkpoint. Older Uplands checkpoints start with both circuits idle.
[Design and review notes](uplands.md) include spoilers.
## Industrial models on `codex/realism`

The second pass at `ea89192` adds a continuous belt and running gear to both Causeway tugs, drainage and footings to the refuge,
and chamfered sleeves to the Cable Halls stacks. Regenerated both site meshes without changing the site JSON. Causeway has
233,079 triangles and Cable Halls 296,741, up 15,552 and 8,670 respectively. Both retain 21 materials.
Run `python games/wrackline/tools/env/test_coastal_detail.py` and `python games/wrackline/tools/env/test_causeway.py`.
All five checks passed. With the Demo 3 Windows executable and the replacement meshes, inspected the tug in raid shot 150
and at close range. The second tug's camera was obstructed. No isolated timing result for these meshes.

## Third Windows review build

The HUD work is isolated on `codex/hud-review-pass`. The health bar shows health, damage, armor and stamina, with a small
waveform and distance for noise. Supplies and their key bindings remain in the game. Only the persistent heal and stim indicators
have gone. Loaded and reserve ammunition use numbers. The top strip groups the compass, place, flood warning, clock and tide.
Use `--flats --raid-shot 150` for the Causeway and `--hud 6` with `--capture-from 0` for the moving count and reload.

The separate `codex/field-lens` branch supersedes Demo 2's shoulder blur. The optional field lens now leaves the player and first
nine metres clear and softens only the background. Aiming extends that clear range through the target. The full-resolution depth
check keeps the half-resolution blur from spreading onto the player. The menu effect still works on both sides of the focus plane.
Compare `--focus-blur` on and off at the Causeway, in `--shot 2` and in `--raid-shot 9`.

## Second Windows demo on `codex/next`

The packaged revision is `04800f5` in `build/WRACKLINE-next-2`. On the RTX 4060 at 1920 x 1080 High, the ten stops averaged
115.5 FPS across 1,680 frames, or 103.3 with both blur options on. The fight averaged 120.1 and 109.8 respectively.
All 1,932 unit tests and seven gameplay tests passed. The nine native rendering checks passed. Five of the nine Direct3D
image comparisons passed. UI, terrain, fluid and storybook still differ from the reference images. No thresholds were changed.
The Keelson sprint peaked at 24.05 mm in the focused check. Use reel part 33 for the unarmed low vault.

Press **L** to cycle Barlow, Inter, Jost and Routed Gothic. **O** goes back and holding **L** restores Barlow.
The name is kept in `ui-font.txt` beside the settings. Scripted looks still work. The raid timer sits beside the tide graph,
the load label fits the typeface, and the wreck action takes one line. Containers retain their regular prompt.

**X** or **hold LB and tap RB** kicks a machine in reach on foot, with a gun or empty hands. A wall blocks the strike.
The right boot lands 0.24 seconds into a 0.60 second action. Damage goes through the ordinary machine hit path.
Town and raid use the same empty-hand stride, with less lateral sway. The knee solver keeps its closest fit during a sprint.

Depth of field is optional. While walking, it softens the near shoulder and gun, pulls in for close aim points and clears the distance.
It eases back after passing cover. Motion blur and depth of field still default to off. Scenery keeps its world position for wetness
and object blur when a pool slot is reused. Grass now holds each blade detail level through small changes in viewing distance.

The Causeway scatter used an angle as a width multiplier. Rebuilding the mesh brought the 145 tufts beyond the yard and 25 over
the duct back onto the surface. All 505 remain. Run `python games/wrackline/tools/env/test_causeway.py` from the repository root.
Props now switch detail together across their parts, the coarse meshes preserve long narrow faces, and the shaders blend distant
surfaces toward the horizon and add drainage marks on fixed structures. This is the first pass on the world.

For repeatable checks, use `--loot-shot 9` for the Picker prompt, `--flats --raid-shot 166` or `167` for an empty gun or free hands,
`--home-shot 304` for the town stride, and `--reel DIR --part 31` or `32` for free or armed motion. `--ui-font 1` through `4` select a family.
Use `--flats --view "158.8 -0.556 6.2 150.8 -1.659 6.2 60 9" --view-bob 0.14 --motion-blur --focus-blur --capture-from 30 --frames 150 --capture grass.png`
for repeated steps at a grass detail boundary. `--view-speed 3` moves forward at three metres per second.

## First Windows build on `codex/next` on 25 December 2026

The local demo was built from `65e57a3`. It joins 1a, 1b, 4a, selected parts of 4b, 2 and 3. Main still has the earlier version.
The two model generators rebuilt 22 loose props and their distance meshes, and all eight site meshes. Their collision data and the navigation files did not change.
The new geometry adds pipe flanges, casting scars, exposed rods, freight doors, machinery, wall fittings and shelter details.

The speed changes come through `29fd971`. The unfinished tip of `wip/graphics-effects` was not merged. The new branch uses hull shading with ambient occlusion,
per-object motion when blur is on, and depth of field at the sight and behind menus. Both blur options keep saved choices and default to off.
The additional worn-edge and terrain shaders remain outside this build.

A wreck shows its core, light and skill marker only after the search reveals the core. The pack reports pickups when it closes.
All four exits have control and departure animation. Saving still happens as soon as the raid ends. The three-second departure is provisional.
Use `--loot-shot 8` for the search and `--flats --raid-shot 94` through `97` for gate, skip, boat and hatch, with `--capture-from 0`.

### Windows checks

On an RTX 4060, Direct3D 12, 1920 x 1080 High, the ten stops of `--bench-flats --bench-frames 120` averaged 96.8 FPS on `727c580`, 99.2 on the first package and
94.6 with both blur options on. The fight contributes 600 frames and the other nine stops contribute 120 each. Outfall went from 71 to 90 FPS, the fight from 110 to 98. Repeat runs vary.
Inspected matching site cameras, scripted combat sequences, a wreck search and all four staged exits. Scripted runs do not replace a manual raid.

- 1,914 of 1,915 engine and game unit tests passed. The Keelson sprint exceeds the gun motion limit in the baseline and the demo at the same peak of 42.25 mm against 25 mm.
- All nine native rendering checks passed. Five of nine Direct3D 12 image comparisons passed. UI, terrain, fluid and storybook exceeded tolerance. The reference images and limits are unchanged.
- All seven WRACKLINE gameplay tests passed, including the complete campaign loop, the Flats, loot and the raid exits.

## What to do next

See [TASKS.md](TASKS.md) for remaining work. Review the ship hulls, Cable Halls, Causeway and dead robot models, and compare the four sandbox images across drivers.

**On main since 25 December:** robots have no health bars, aim lines, landing marks or marks on the compass, and nothing on them lights
up before a shot (*"no indicators when in combat with them"*, *"remove the indicators that show here the robots are aiming or where the attacks are
going to land"*). What warns you is their movement and sound; the times and damage are as before. If fights feel unfair now, change those numbers, not the display.

**On an RTX 4060** at 1080p, High, version 8 runs at 62 to 98 frames a second, version 7 ran at 76 to 138. Shadows grew most, then light. The separate Windows demo on `codex/next` includes the map fixes and the newer robot display.

## Branches

None of these is in `main`, none has been joined with another, and the whole test suite has run only where it says so. Each merges
with its commits as they are. "Conflicts" is against `main` on 25 December.

| Branch | What it holds | How far | Conflicts |
|---|---|---|---|
| `wip/graphics-effects` | First three commits, up to `29fd9713`: fog, clouds and light in less time (fog 342 to 143 ms, clouds 210 to 177 ms on the software renderer), darker machines, muddy tracks. Last commit: worn edges, shade under robots, motion blur, depth of field | The three: all 1,918 tests passed before they were put on this `main`, not since; 6 of 18 reference pictures passed, 12 not run. The last: **never built as a whole, don't merge it as it is.** [Handover](notes/graphics/HANDOVER.md) | none |
| `wip/graphics-speed` | The same first part on an older `main` | Replaced by the one above | |
| `wip/containers` | New models for the containers, after the guns' look | 11 of 12 made, six with rough textures, the drum not begun. 13 of 14 container tests passed. See `games/wrackline/tools/containers/wip/NOTE.md` there | none |
| `wip/loot-uses` | Every thing says what it is still needed for; pin a goal in town; a question before you sell what is needed | Written, 627 chosen tests passed | 17 files, mostly screens. Its rules are in new files (`Uses`, `Goals`) and can be taken as they are |
| `wip/loot-theme` | Twelve things in the look of the guns, new names for seven | 355 chosen tests passed. Not seen in the game | 3 files |
| `wip/loot-sources` | More ways to get scarce things, recipes, own wrecks for the newer robots | Compiles. **No test result on record** | 7 files |
| `wip/loot-field` | Make bandages and gadgets during a raid, throw found things | **Unfinished.** One test failed and was not run again: "hearing: saved with everything that still sounds" | 16 files |
| `wip/balance-raid` | A simulation of raids on the real map, for prices and loot | Only its walked and pretend raid tests ran after the last change | README |
| `wip/balance-fight` | A pretend player against the real robots | The last commit was **never built** | `CMakeLists.txt` |
| `wip/bugs-items` | Two guns of one kind: only the first can be used | Compiled. The random player still finds lost rounds | 7 files |
| `wip/bugs-ground` | A swimmer in a flooded room can't get out | **Never compiled** | `CMakeLists.txt` |
| `wip/bugs-input` | Short key presses lost, a lost window lets go of keys, double clicks go through, a raid's gains lost when saving fails | **Untested** | 3 files |

More on each: loot in [`notes/loot-matters`](notes/loot-matters/NOTE.md), balance in [`notes/balance`](notes/balance/PAUSED.md) (no number of the game has been
changed for balance yet), bugs in [`notes/bug-hunt`](notes/bug-hunt/where-we-are.md), speed in
[`notes/graphics`](notes/graphics/HANDOVER.md), [`notes/immersive`](notes/immersive/HANDOVER.md) and [`notes/performance`](notes/performance/NOTE.md).

`archive/â€¦` is only for looking things up; newer work replaced it: `movement-body`, `movement-arms`, `movement-chest`, `new-player`,
`guns-against-body`, `player-colours`, `model-viewer`. Don't merge those.

### Older pull requests

| | |
|---|---|
| [66](https://github.com/PoisonousMarkers/Standard/pull/66), [68](https://github.com/PoisonousMarkers/Standard/pull/68) | Hollow Orchard, another game here: models and light nearer to its painted mockup. Finished, waiting for Mark-Ryan. 66 has conflicts |
| [67](https://github.com/PoisonousMarkers/Standard/pull/67) | Engine: models made of many parts. Not without Mark-Ryan's go-ahead. Compare it with what `main` has first |
| [22](https://github.com/PoisonousMarkers/Standard/pull/22) | Fewer CI checks. On hold |

## Not checked, or known to be weak

- Nobody has played a whole raid by hand on the newest state. The scripted runs pass.
- The map fixes have run on Windows. The sandbox RT checks ran, but a full raid with ray tracing still needs a visual review.
- Frame rate at the start page, in town and on slower cards than an RTX 4060 is unknown.
- The small `cloud` build was set up once from a fresh clone and compiled. Its tests, pictures and self-tests have not been run: the first thread that uses it should.
- Keys can't be changed by the player.
- Every number marked `// PLACEHOLDER`, or called a proposal in the notes, is a guess that nobody has decided.
- Other maps are wanted (*"the tide is only the first map"*), but which ones is open.

## What is not in this repository

- **WRACKLINE's 1,091 sound recordings.** They were made with ElevenLabs, whose terms don't allow publishing them as loose files, and this
  repository is public. Without them the game is silent and the tests that listen are skipped. `assets/audio/sounds.json` and
  `tools/audio_list.json` say what belongs where. Mark-Ryan has the files. To hear them in your own build, copy the `.ogg` files into
  `games/wrackline/assets/audio`; Git ignores them there.
- The raw pictures and models the assets were made from, about 4 GB.
- The design document's pictures. Its words are in [`design/`](design).

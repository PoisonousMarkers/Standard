# WRACKLINE (working title)

The movement and shooting test for a solo extraction shooter against robots: does running, climbing,
sliding and shooting feel right? The yard is grey boxes; the robots, the guns and
the player are the Stage 03 models (`--pass-02` brings the three robots and the boxes from before back,
`--grey-player` only the boxed player). One yard of 120 by 80 metres and a field on two sides, eight areas:

1. **Movement course**: hurdles of 0.5, 1.0, 1.2 and 2.0 m, a crawl space, a wall too high to climb,
   ramps, gaps of 4 and 6 m, drops of 3, 5 and 8 m.
2. **Water tank**: 0.3, 0.7, 1.2 and 2 m deep, and a strip of silt.
3. **Firing lane**: targets at 10, 25, 50 and 80 m, a rack of plates, a Drover that stands still, and a
   board with damage, time to kill and hit rate.
4. **Drover pen**: one Drover on patrol, with cover and a way round on both sides.
5. **Mixed arena**: a Drover, a Lark and two Pickers around a ruin, with a roofed corner the Lark won't dive
   at and ledges of 0.6 m that lift you over the Pickers' pulses. They come back when cleared.
6. **Bulwark ground**: 63 by 47 m of open ground with the Bulwark on patrol, concrete blocks of 1.2 and 2.5 m,
   two sheets of metal its rail gun shoots through, and a platform of 3 m to drop onto its roof from.
7. **Model show**: all six robots, the player and the three guns standing still, with their names. The Locker has its
   fight in 8; the Gantry has its in a raid, and `--gantry N` shows it.
   The robots' surfaces (seams, bolts, marks, wear, silt) are baked onto the plain models by `tools/robot_surface.py`:
    `robot_surface.py plain/locker.glb assets/models/stage-03/locker.glb`, then again with `--check`; its header says the rest.
8. **Locker ground**: a lane 12 m wide and 34 m long with the Locker at its far end, solid cover of 1.2 and 2.5 m
   along it, and a way round on both sides to the core on its back.

Health only comes back from items: a bandage gives 40 over three seconds, while you can walk but not shoot.
You start each area with two and can carry four; the pale tins with an ochre band around the pen, the arena
and the drop tower are more. Firing, jumping, rolling, reloading or H again stops it and keeps what it gave.
The roll covers 4 m in 0.6 s the way you are moving (backwards when standing still) and fits under the crawl
space. It gives no protection, and the gun is ready 0.2 s after it.

These are under "Test areas" on the main menu, with a test raid and a test town that have files of their own. The game
itself is [the first two buttons](#the-game).

Not in it yet: final art.

## Build and run

It builds with the engine (`SD_BUILD_GAMES`, on by default) as the target `wrackline`; its assets are
copied to `bin/wrackline_assets/`.

```sh
cmake --preset windows && cmake --build --preset windows-release --target wrackline   # Windows
cmake --preset ninja-render && cmake --build --preset ninja-render --target wrackline # Linux
```

## Controls

| | Keyboard and mouse | Gamepad |
|---|---|---|
| Move, look | W A S D, mouse | sticks |
| Sprint | Left Shift | L3 |
| Jump, climb | Space (hold to climb) | A |
| Crouch, slide out of a sprint | Left Ctrl or C | B |
| Roll | Left Alt | RB |
| Kick a machine within a step, even without a gun | X | Hold LB and tap RB |
| Aim, fire | right, left mouse | LT, RT |
| Reload | R | X |
| Use a bandage | H | D-pad down |
| Use a stim, in a raid (placeholder keys) | J | hold D-pad down |
| Change gun | 1 2 3 or wheel | Y |
| Swap shoulder | Q | D-pad up |
| Change gun parts | G | D-pad left (without gadgets) |
| Line gun: aim it, let go to fire (R puts it away) | hold F | hold R3 |
| Restart the area | F5 | |
| Pause, jump to an area | Esc | Start |
| Old or new movement | F4 | |
| Old or new reload | F6 | |
| Speed and frame rate line, engine stats | F2, F3 | |
| Switch between windowed and borderless fullscreen at desktop resolution. Graphics saves the setting for next time. | F11 | |
| Next UI font; previous; reset to Barlow | L; O; hold L | |

L and O cycle through Barlow, Inter, Jost and Routed Gothic in the HUD and menus. The game keeps the last choice in
`ui-font.txt` beside the settings. For a single run use `--ui-font 1` through `--ui-font 4` or `--ui-font-named 2` to
show the name as well. The old filters are still available with `--picture-look` and `--every-look`.

## The line gun

With `--gadgets` you have it in the yard; in the game only while it is in your Tool slot. Hold F and the dot says what
it would do there, let go and it does it. It makes less noise than any gun, needs no rounds, and is ready again once the line is
wound in.

- **A plate of a machine**: the winch pulls for 2.5 s (1.8 s from the Winch room's level 2) and the plate comes off, as if it
  was shot off. You can walk meanwhile. It lets go when you get further away than the line is long, lose sight of the
  plate for half a second, roll, or are hit hard. The machine notices, and a heavy one drags you. A plate row of the Bulwark gives one plate a
  pull; nothing on the Gantry holds a hook.
- **A wheel of a Drover or a Picker**: it trips and lies for 3 s with its weak points open, then can't be tripped for a while.
  A Bulwark and a Locker are too heavy.
- **A wall or an edge**: the line stays, up to 25 m of it (35 m from level 2), one at a time (two from level 3; the oldest comes down).
  E at either end takes you along, hand over hand, or in a slide where it goes down. On the way E turns you round and
  Space lets go. Hooks don't hold in what can move, and there must be room for you under the line.

How it is built: `LineGun` is the hand, the hook, the lines and the way along them; `RobotLine.cpp` what a machine makes
of it; `SimLine.cpp` joins the two; `LineGunView` draws it and its line. The models `line_gun`, `line_hook`,
`line_anchor` and `line_trolley` come out of `tools/guns/export_line_gun.py`, the picture in the pack out of `render_icons.py`. The numbers are in `gadgets.json` under `Line Gun`; the Winch room's go over them in a raid.

## The tide, on its own test ground

`wrackline --tide` opens a grey 900 by 900 m of falling sand instead of the yard: the design's seven sites at
their heights, a sea that follows the raid's clock, and boxes that stand in for a Drover, a Picker and a Bulwark at each
site and leave for high ground when the water reaches their hull. The keys are on the screen; the useful ones are
T (1, 10 or 60 times as fast), 1 to 5 (jump to a moment of the raid), G (the next site), F (fly), N (the navmesh) and P.

K swaps the creeks: as they are in the layout, or deeper and with one across the roads, so that they fill first and
cut off the straight way home (`--tide-creeks` starts with those). Which it should be is still open. The numbers for it,
the way home from every site by the time you leave, come from
`wrackline_tests -ns -tc="tide ground: the way home*"`.

`--tide --measure --novsync` writes what the sea costs to the log and closes.

## Gun mods

Every gun has two to four slots: barrel, magazine, sight, stock. One part goes in each, and an empty slot has the
standard part. Parts are changed in the inventory, on the sheet of a gun (`GunSheet`): right click, F or X on a gun.

- **In High Staithe**, on the storage page, the sheet takes the place of the pack. A change is made at once and is free.
  Parts come out of the storage or the pack, and one that comes off goes back into the storage.
- **In a raid** it stands in the pack page, between what you wear and what you carry; **G** opens it for the gun in your hands.
  A change takes 4 s for a magazine or a sight and 6 s for a barrel or a stock, standing still, while the raid goes on: the
  gun comes into your hands, the old part comes off, goes to your belt, and the new one goes on. Moving, firing or
  going down stops it, and the old part is still on. Only the guns in your two gun places can be changed.
- **In the yard** nothing is owned, so G opens the sheet on a page of its own with every part there is.

A part can also be dragged from a slot onto the gun or onto the sheet. Another magazine empties the gun. The free kit's gun
keeps its parts. The sheet shows the gun with a dot on each
part. For the place you look at it has a column for each kind of part you have, the best on top; of the one you
point at it says one thing it is good for and one it costs. In a raid the part that is going on stands faintly in its place.

Guns of a class share their parts:

| Parts | Guns |
|---|---|
| long, muffled and brake barrel, magnified and open sight | Halyard, Gaff, Longshore, Keelson, Donkey |
| long magazine | Halyard, Gaff, Longshore, Keelson |
| choke and short barrel | Scupper, Windlass, Bollard |
| large cassette | Scupper, Bollard |
| heavy and folding stock | Scupper, Windlass, Bollard, Gaff, Longshore, Donkey |
| long and muffled barrel | Bodkin, Fid, Sprat |
| long magazine for pistols | Bodkin, Fid, Kedge |
| one of their own | Donkey belt box, Windlass drum, Sprat magazine, Kedge short muffler |

| Tier | Does | Costs you | Built at | In 100 found parts |
|---|---|---|---|---|
| 1 | about half | nothing | Gun bench 1 | 50 |
| 2 | all of it | something | Gun bench 2, with a Weapon drawing | 30 |
| 3 | as much as tier 2 | half as much as tier 2 | Gun bench 3, with that same drawing | 14 |
| 4, special | changes what the gun is for, one for each of the twelve guns | something | Gun bench 3, learned from a Beam emitter | 6 |

No tier does more damage for being a higher tier. A part's own model shows its tier: plain grey metal, cream shell, light cream with champagne. The ids
of tier 2 have no number at the end (`halyard_barrel_long`), because saves from before the tiers have those.

`assets/data/gun_mods.json` holds them all and is read again while you play. A file with any mistake is refused as a
whole, and the message says where it is.

| Key | Means |
|---|---|
| `slots`, `seconds` | which gun has which slots, and how long a change of each takes in a raid |
| `gun` or `guns` | the one, or all, that a part goes on |
| `weight`, `eye` | of the standard guns: kg, and where you look through (metres; the shoulder end is 0, the barrel runs along -Z) |
| `limits` | the lowest and highest a changed number can get |
| `mods` / `changes` | `stat` as in `weapons.json`, or `Aimed View` or `Weight`, with one of `set`, `mul` or `add` |
| `only: whole reload` | leave this change out on a gun that loads one round at a time |
| `tier`, `family` | 1 to 3 and the id all three share; 4 for a special, which has no `family` |
| `muzzle` | barrels: metres the muzzle moves ahead, one number or one for each gun |
| `eye` | sights: where you look through |
| `gain`, `cost` | the few words on the page: what the part is good for, and what it costs (not at tier 1) |

`assets/models/gun-parts/<id>.glb` is the model of a part. Its origin is where it meets the gun and the barrel runs along
-Z; without one the standard part is shown. Where a part needs another shape on some guns, `models` in `gun_pieces.json` names
it: `halyard_barrel_long@longshore.glb`. A part is read from the disk the first time it is seen. `assets/data/gun_pieces.json` says where each slot is on a gun and which
loose pieces of the gun's model are its standard part. The guns' files come in pieces: meshes called `body`, `bolt` or
`slide` and after the slots are taken as they are, without those boxes. `foretip` is the front end of a body, such as the
Scupper's magazine cap and barrel clamp, that isn't drawn with a barrel 5 cm or more shorter than the standard one. The
models are made by `tools/guns/export_guns.py --parts all` from the drawings in `parts_*.py`.

Every `set` comes first, then every `mul`, then every `add`, then the limits. `wrackline_mod_table <data folder>`
prints kill times for every gun, level, mod and combination. Weight and the eye position are worked out, but nothing uses them yet.

## Twelve guns, and their levels

**A proposal of 23 December 2026 that nobody has confirmed or played**: the line-up, every number, and what the levels
bring and cost. The test yard keeps its three guns. In a raid you have the two you carry: key 1 is the first gun place,
key 2 the second. `wrackline --raid --guns gaff,donkey:3` puts a Gaff and a level III Donkey with your things.

| Tier | Guns | Built at |
|---|---|---|
| 1 | Bodkin, Scupper, Gaff | Gun bench 1 |
| 2 | Halyard, Sprat, Fid | Gun bench 2 |
| 3 | Longshore, Windlass, Donkey | Gun bench 3 |
| 4 | Keelson, Bollard, Kedge | Gun bench 3 |

- **Rounds** are shared: an ammunition item in `items.json` names all its `guns`. Two guns with the same rounds take them
  from one supply. `was` names items that are gone; older saves get the new ones for them.
- **Levels** I to IV belong to one single gun and are in `gun_levels.json`. Order: the gun's numbers in `weapons.json`,
  every level up to its own, its parts, the limits in `gun_mods.json`. They are raised at the upgrade table, the last
  page of `--home`, which is bought first. A raised gun can't be sold or used up, and the free kit's can't be raised.
  One that is lost for good leaves its level behind: the next one you build of its kind has it again, once.
- **Models**: all twelve are drawn by `tools/guns/guns_c.py`, the source of the approved weapon sheet, and made into
  `assets/models/stage-03/<item id>.glb` by `tools/guns/export_guns.py` (it needs `pip install bpy numpy scipy pillow xatlas`). A gun without a file
  borrows the nearest one's model (`GunKinds.h`). A file needs the bones `grip`, `support`, `muzzle`, `magazine`, `slide` or
  `bolt`, and `handle` where the free hand cocks it. What the hands do on each is in `Arms.cpp`. For a sound of its own add `MuzzleFlash:<number>`
  to `sounds.json`; the number is the gun's place in `WeaponId`. All twelve take gun parts (`gun_mods.json`).

## Your skills: Mobility, Tech, Combat

The three are decided. **What each of their eight steps is, its number and the ways to earn one are a proposal of
24 December 2026 that nobody has confirmed or played.** All of it is in `assets/data/skills.json` and can be changed there
while the game runs. A mistake in the file is told and the numbers before it stay.

- **Mobility**: longer sprints, faster climbs and swims, and a jog, wading, climbs and swims that are heard less far.
  **Tech**: containers opened more quietly and searched faster, bells and fog that last longer, and marks for the machines, supply containers and cores you hear. **Combat**: faster reloads, aim,
  changes of guns and bandages, and a steadier gun. No hit does more damage.
- **Earned** in raids by what you do (`SkillWork`). Mobility: new sites, high climbs with a machine about, swims, machines
  shaken off or left behind unnoticed. Tech: containers searched, supply containers opened unnoticed, machines heard first,
  gadgets used near one. Combat: machines brought down, a part broken off, reloads and bandages finished in danger. Most deeds
  count once for a place, a machine or a container, and only so many of each count in a raid.
- **Kept** whatever happens: going down takes neither steps nor points. Getting out brings a quarter more. One step of
  each skill a raid is the most, and points beyond it stay for the next. About 45 good raids make all eight.
- **Used** from the next raid on. `"gives"` is what holds from that step on, in all. Most of it is put on the numbers of
  `movement.json`, `weapons.json` and `gadgets.json` when a raid begins (`SkillEffects::on`), after the difficulty; a gun's
  reload is made shorter after its level and its parts.
- **The marks** (`Ears`) never change a sound. They stand on the compass, and those of machines go while one fights you: waves open towards a machine
  you hear, one for a light and three for a heavy one, later with its name, how far off it is and whether it comes or
  goes. `"sound carries"` is the end of each machine's sound in `sounds.json`; nothing is marked from beyond it.
- A file from when the three were Legs, Hands and Ears is read: Legs go on as Mobility, Ears as Tech, Hands as Combat.

The page **Skills** in High Staithe shows them (`SkillScreen`). `wrackline --raid --skills 8,5,3` tries steps of Mobility, Tech
and Combat in a test raid; those on the test pages are not saved.

## Changing the numbers while you play

**F1** opens live picture controls at home, in raids and in the yard when built with
`SD_BUILD_EDITOR=ON` (the default). Click the game to play with the panel still up. Switch **Enabled**
off for a comparison. Picture changes last until you quit. In the practice yard the panel also offers
gameplay sliders saved in `tuning.json`. Campaign difficulty stays separate. **Copy changes** copies
the visible sections' changes and **Reset all** resets those sections.

The same numbers are text files, for when there is no panel:

Every number is in `movement.json`, `weapons.json`, `robots.json` and `gadgets.json` in `assets/data/`. The running game
reads the copies next to it, in `bin/wrackline_assets/data/`: edit one, save, and it applies within half a
second (also in Release). A file with a mistake is refused and says so on the screen. Carry the values you
like back to `games/wrackline/assets/data/`, because the next build copies those over. The defaults in
`src/Tuning.h` are the design document's, and a test keeps the shipped files equal to them; change both.

**F4** changes between version 3's way to draw the movement and the new one, in the middle of a move too: feet that
plant and step, a body that leans, a camera without edges. Speeds, jumps and where the body goes are the same in both.
The `Motion` section has the numbers of the new one (how far you turn before the feet follow, step time, bounce, lean,
how much the view drops back and tips); `Fluid` off is the old way.

**F6** does the same for the reload: version 4's, or the new one, in which the hand goes where the magazine goes and
every sound comes when its part is seen to move. How long a reload takes and when it counts is the same in both. The
new one also keeps an R pressed a moment too early (in a roll, between two shots) for 0.8 s. The `Reloading` section
has it as `New Reload`, and two rules that are proposals and off: `Seated Magazine Counts` (broken off after the new
magazine clicked home, the gun is loaded) and `Broken Off Keeps Its Time` (a normal reload taken up again does not
become the longer one of an empty gun). The Scupper changes its whole drum, 6 shots in 2.4 s; `Shell By Shell` with
`Magazine` 5 and both reload times 0.55 is how it was.

Toggles for sprint, aim and crouch, inverted look and camera shake are under `Controls` in `movement.json`.
Those that are a matter of taste are on the settings page of the menus: look, aim and stick speed, inverted look, press
once or hold for sprint, aim and crouch, camera shake, the hints of the first raids, field of view (50 to 70 degrees) and volume. They are kept in
`settings.json` in the SDL pref path (`%APPDATA%\Standard\Wrackline\` on Windows) and win over `movement.json`.

`session.log` in the same folder says when the game started, when it closed and why. A start with no end
under it means it crashed or was stopped from outside.

## The game

"New game" starts in High Staithe with an empty storage and the town's first money; "Continue" says where you are and goes
on there, in a raid too. There is one game, in `wrackline-game.save` in the player's folder, and a new one asks first.

A build with a file named `wrackline-demo.txt` beside the executable offers **New max demo** instead. It starts with
a full kit and stocked storage. **Continue demo** keeps what you have done in `wrackline-max-demo-8.save`. Starting a
new demo asks before replacing that slot. The regular campaign and its backups are separate.

From the town, **Go out** (G) leads to a page with the difficulty, what you take, a pack you lost last time, and what the
workshops know: the Radio room forecasts the water, the ways out and when each site floods (1) and names the heavy
machines (2); the Boathouse sends boats in 30 s (2) and lets one wait where you choose (3). With nothing packed you go
with the free kit. Then the raid (see [below](#a-raid-on-the-grey-ground)), its report, and home with what you carried.
Pausing a raid saves it.

### The first raids

The first four raids of a new game teach it, on the same ground as all others: **The Causeway** (moving, cases, the clock,
the way out; no gun), **Follow the Drover** (being quiet, the first gun, the skip), **The way back** (plates, weak points,
the bandage, a decoy bell) and **The whole tide** (all 25 minutes, and your first boat). The go-out page says what each is
about in place of difficulty and forecast, and has "Skip the first raids". In the raid the goal stands under the place at
the top left, with a mark over it in the world, and hints come one at a time, each once in a game, with the keys of the
device in use. In the first three the town lends you what you need: your own things stay at home, and going down costs only
what you had just found. What you find is yours when you get out. The next one comes when the goal is met; till then it is
the same again. A game file from before there were any is past them.

All of it is in `assets/data/first_raids.json`: clock, machines and their rounds, what is lent and what lies where, ways
out, goals, hints and reward. Places are metres from the middle of a site, so they move with it. A mistake there is said
when the game starts, with where it is. `FirstRaids` has the rules, without a screen: `RaidGame::plan()` is all it changes
in a raid, `Campaign` asks it before and after one, and `RaidScene` shows it.

`Campaign` is all of that without a screen: `Home`, `Town`, `RaidProfile` and one `HomeFile` with a section for each. You
are out exactly as long as the file has a raid to go on with, so a crash never doubles or loses a thing. A raid that can't
be read is called off, and you have what you set out with. A file that is damaged gives way to the one before it; one that
can't be read at all, or is from a newer version, is refused and stays, and a new game puts it aside as `.save.kept`.
`Forecast` works out the go-out page's times with the raid's own rules. `TownHelp` (in `RaidGame.h`) carries what else the
workshops change into a raid; `hearGantry` and `heavyPatrols` wait there for the machines.

## Sound

The recordings are in `assets/audio/`, and `sounds.json` there says which event of the game plays which of them,
how loud and how far. `"RobotNotice:2"` is a notice by robot kind 2 only; `"RobotNotice"` is for every kind without a line
of its own. An event with no recording gets a sound made from noise and sine waves, so nothing new is ever silent.

Everything was made with ElevenLabs. `tools/audio_list.json` holds the prompt, the takes that were kept and the level of
each one, or the layers it is built from; `tools/import_audio.py` turns the takes into the files, and writes `sounds.json` too, so change the list and not
the catalogue. The recordings that wait are for the Gantry, nine guns that do not exist yet (`MuzzleFlash:3` to `:11`), and floors of silt or metal
(`Sounds::setSurface`). The winch and the slide along a line run from `Soundscape`, because they stop when the pull or the ride does. The theme plays on the start page and on the walk out, the band after a good return, and nothing
in between. The numbers nobody has decided yet stand together at the top of `RaidSounds.cpp`.

## Command line

| | |
|---|---|
| `--game --selftest` | plays the game with real keys: menu, new game, the first of the first raids and the way past the others, town, three raids, stop and go on (`LoopTest`) |
| `--seed N` | of a new game: its stock, contracts and raids |
| `--raid` | a raid on the grey ground instead of the yard; with `--selftest`, its own self-test |
| `--flats` | a raid on the real Long Flats, see below |
| `--set-out` | with `--raid` or `--flats`: past the start page, on with the raid you are in or a new one with the free kit |
| `--site-shot SITE:NAME` | a picture that a site's file asks for, such as `cable-halls:yard`; a wrong name lists them all |
| `--screenshot FILE` | ends after 40 frames and saves the last one |
| `--area N` | straight into an area: 0 course, 1 water, 2 firing lane, 3 pen, 4 arena, 5 Bulwark, 6 models, 7 Locker |
| `--beside DEG` | with `--shot`: the player seen from this many degrees round them, 0 from behind |
| `--gadgets` | the decoy bell, fog pot, limpet charge and line gun, cables and crates to break, and the rules for what machines hear |
| `--shot N` | a staged moment for screenshots, 1 to 35 (26 a hit on the vest, 27 the settings, 28 to 35 the line gun), or 0 for the menu (with `--frames`, `--capture`) |
| `--raid-shot N` | a staged moment of a raid, 1 to 36 (23 the parts of a gun, 36 one going on, with `--flats` 37 a slide down a line and 38 aiming the line gun), 40 to 42 for marks and tracks, 50 to 53 for what the ears hear and 54, 55 for the end of a raid (with `--skills`), with `--flats` 60 to 69 for the map and 70 to 79 for what happens in a raid, or 90 to 93 for the ways out (gate, skip, boat, hatch; with `--flats` those of the Long Flats), 94 to 97 for clips of those exits (30 fps, 102 frames for gate and hatch, 240 for skip and boat, with `--flats --capture-from 0 --frames N --capture exit.png`), 110 to 119 the first raids of a game: hints at their places, 112 a report; `--shot 40` to `46` are those of the yard; with `--flats` 150 to 164 stand you on the real ground, to judge the display there: 150 to 157 at the sites, 158 at a skip's post, 159 at a case, 160 a Drover hunts you, 161 the last water, 162 your lost pack, 163 through a case, 164 a car at the post, 165 the creek, 166 kicking a Picker with an empty gun, 167 the same with empty hands, 168 repairing a vest (frames 75 and 140), 169 without a Shell plate, 170 holding and releasing the exit guide, 171 and 172 clean field and Causeway views for interface comparisons |
| `--hud N` | the display in a raid by itself, in a staged situation, without a raid behind it: 1 to 14 the whole of it, 20 to 28, 40 to 49 and 54 to 58 the middle of the picture, 30 to 39 another map's hazard and none, 50 to 53 what happens in a raid, 60 to 64 hints and prompt cards, 70 to 73 the top. The list is at the top of `HudStage.cpp` (with `--size`, `--frames`, `--capture`) |
| `--hud-back FILE` | with `--hud`: this picture behind the display, in place of plain grey |
| `--hud-bare` | with `--hud`: without the raid's part, the top of the screen |
| `--weather N [--sky-at S]` | this weather for a picture: 0 overcast, 1 clear haze, 2 drizzle, 3 squall, 4 sea mist; S from 0 to 1 is how far the raid has got |
| `--motion-blur` | blur moving objects and soften camera turns. Off by default. Also available under Motion blur in Graphics. |
| `--focus-blur` | soften distant scenery and the scene behind menus. Aiming keeps your suit, gun and a band around the target sharp. The ground in between and the background soften. With no target the usual field view returns. Use Graphics > Depth of field to adjust strength in 5% steps. Zero disables it. The setting is saved. For captures use `--dof-percent 45` for 45% strength. |
| `--no-robot-shade` | compare the same scene without the extra shade under robot hulls |
| `--quality Q [--scale N]` | low, medium, high or ultra for this start, whatever is in the settings, with the picture's size from 0.5 to 1 |
| `--screen NAME` | a screen effect held for a picture: hit, low, down, under, wet or blast |
| `--graphics-page` | opens the graphics page, with `--shot 0`, another `--shot`, or `--raid-shot 9` |
| `--fx <folder> [--part N]` | the effects, one by one, as pictures |
| `--bench-graphics [file]` | what a frame costs here; `--bench-frames N`, `--bench-short` |
| `--bench-flats [file]` | the same for a raid on the real Flats: loading time, memory, and at every site and in a fight with a Locker the frames, the slowest hundredth and every hitch with its cause; `--bench-at NAME` for one place ("Fight"), `--bench-stops N`, `--bench-frames N`; always the same raid, so two runs can be compared |
| `--fight-film FOLDER` | a fight on the real Flats seen from above, as numbered pictures; `--film-at Keelyard`, `--film-plan fight` or `hide`, `--film-seconds N`, `--film-every N` frames, `--film-eyes` for the player's own view |
| `--locker N` | a picture of the Locker's fight, 1 to 9, played by the real rules and then held (with `--steps`, `--frames`, `--capture`) |
| `--gantry N` | the same of the Gantry's fight, 1 to 10: its round, just before the beam, the beam, the missiles, kneeling (5), the wreck (6, 7), its far missiles, under it, the same from inside |
| `--size W H` | window size |
| `--mods ID,ID` | start with these gun mods fitted (ids in `gun_mods.json`) |
| `--bench [--swap ID]` | start with the parts of the gun open, and put that part on |
| `--fit 26 --mods <gun> [--wears BPV]` | the player with any gun, held in a pose; the list of poses, and what `--wears` puts on, are in `FitScene.h` |
| `--looks SLOT=ID,...` | how the player looks in the yard, the test raid and `--fit`: `helmet`, `arms`, `legs`, `plates`, `cloth`, `marks`, with the ids in `looks.json` |
| `--fit 59 --swap ID [--steps N]` | the player changing that part in the hands, held after N sixtieths of a second (of 240) |
| `--panel` | start with the slider panel open |
| `--reel <folder> [--old] [--side]` | plays the same 21 second run every time and saves every picture of it, sixty for each second of the game; `tools/reel.sh <folder>` makes videos of it with version 3's movement and the new one side by side |
| `--reel <folder> --reloads [--old] [--side] [--every N] [--part N] [--mods ID,ID]` | the same for the reloads, seven short parts, with these gun parts on; `tools/reload-reel.sh <folder>` makes videos of the old and the new ones side by side |
| `--loot` | the yard with loot in it, see below. `--seed N` decides the cases (1 if left out) |
| `--loot-shot N` | a staged moment of that for screenshots, 1 to 9 (5: a Drover's unsearched wreck, 6: a Bulwark's, searched, 8: search a Bulwark and step back out of the pack, `--frames 330 --capture-from 1`, 9: an unsearched Picker wreck). Containers: 20 one of each kind, shut, 21 half open, 22 open and searched; 30 to 41 one kind by itself, in the order of `containers.json`: it opens after half a second and is searched (`--frames 330`, or `--capture-from` for all of it) |
| `--storage` | what you own at home and what you take along, see below |
| `--storage-shot N` | a staged moment of that for screenshots, 1 to 4 (4: the robot cores) |
| `--home` | High Staithe between raids, the test town, see below |
| `--skills M,T,C` | with `--raid` or `--flats`: these steps of Mobility, Tech and Combat |
| `--home-shot N` | a staged moment of that for screenshots, 1 to 29; 12 and 13 are the go-out page of the game, 14 and 15 its upgrade table, 16 and 17 its map, 18 and 19 the looks, 20 and 21 the town, 22 and 23 the parts of a gun, 24 to 29 the skills; 30 and on in front of each place, 50 and on its page. 100 is the ledger of a new game, 101 and on each of its sheets, 140 to 142 the last one, 143 to 145 the contracts of the story, 150, 160 and 170 and on the endings, step by step; 200 and on each of the people of the town from 2 m, 230 and on from behind, 260 and on you in front of them and what they say; who comes in a later act is there too; 300 to 303 the pages of the first four raids |
| `--home-shot 305` to `318` | 305 opens Build in a fresh town. 306 to 313 visit each category with the demo supplies, 314 makes rounds, 315 to 318 open Storage, Upgrades, Skills and Workshops. Use `--frames 96` to let the key presses finish. These pictures use a temporary campaign and never save it. |
| `--home-shot 321` and `322` | Clean views of the Gunsmith and Breaker's yard for comparing interfaces. |
| `--home-shot 319` and `320` | 319 opens the demo town on Trade. 320 chooses Walk around at frame 40 and presses Tab to return at 130. Use `--frames 200 --capture-from 0` for the sequence. Neither picture uses your save. |
| `--skills L,H,E` | with `--raid` or `--flats`: these steps of legs, hands and ears |
| `--selftest` | presses real keys on the real scene and exits 0 or 1 (with `--loot`, `--storage` or `--home`: that part's own run) |

Without a graphics card (Mesa's software Vulkan) every descriptor set is a memory mapping of its own, and SDL keeps them. A long self-test with
several raids in one run goes past Linux's usual 65,530 and dies inside the driver; `sysctl -w vm.max_map_count=262144` before it.

## Loading and memory

- The build ends with `sd_cook`, which compresses every picture of the models (BC7, all sizes) into `wrackline_assets_cooked`
  beside `wrackline_assets`. It only does the ones that changed. **Pack both folders** (about 400 MB more): without the second
  one the game looks the same, but takes more than twice the graphics memory and some seconds more to load.
  A graphics card that is only software doesn't use them, since it would draw ten times as slowly;
  `SD_COOKED_PICTURES=0` or `1` in the environment decides it by hand, to compare.
- A model, picture or sound needed in play is asked for early: `Renderer::loadModelAsync`, `loadTextureAsync` and
  `SoundBank::prepare` read it on a worker, and whoever needs it sooner waits for just that one. Something new that is first
  loaded at the moment it is seen or heard shows up as a hitch in `--bench-flats`.
- The save once a minute is written by a worker (`SaveSystem::writeLater`). Every page that opens saves again and waits for it,
  so what it says about a full disk is true.

## Loot, the pack and containers (`--loot`)

Three to five containers stand in the yard. Press E once to open one: that takes a second, and
then its things turn up one after another while the page is open, half a second each. Machines hear both from 15 m.
Walking off stops it.

There are twelve kinds, from the sealed case and the wooden crate to a safe and a cabinet on the wall, and each opens
its own way: lids, doors, drawers, a drum's ring. A paper tag hangs on every one that is still shut and throws a little
light back from a few metres. What you find lies in it to be seen, up to six things. What a kind is called, its size, how
it moves and where hands go is in `assets/data/containers.json`; its model is `assets/models/props/<kind>.glb`, with one mesh
for each part that moves, `seal` for the tag and `lamp` for a light. Plain boxes stand in for a model that is missing.
`tools/containers/build.py` makes all twelve, shape and paint, and the rounds that lie about; run it again after a change to a hinge, a grip or the space inside.
The movement and shooting test without `--loot` has none of this, and no weight on the legs.

| | Keyboard and mouse | Gamepad |
|---|---|---|
| Open a container, search a wreck | E | X |
| Pick up | E | hold X |
| Open or close the pack | Tab | View |
| In the pack: take and place a stack | click, drag, or arrows and Enter | stick or D-pad, A |
| half of it | right click or F | X |
| Take everything that fits from an open container, including items as the search reveals them | E | Select Take all |
| Move one stack between the pack and an open container | R | RB |
| Move one stack between your pack and your kit or pouch with no container open | E | RB |
| drop it on the ground | G, or drag it off the panels | Y |
| put back, close | Esc | B |
| Save the loot, load it | F6, F7 | |
| New containers from the next seed | F8 | |
| The wreck of a broken machine ahead of you (a stand-in, another kind each time) | F9 | |

The game goes on behind the pack, and you can walk with W A S D. Items are in `assets/data/items.json`, the
limits, the places of the containers and what is in them in `assets/data/loot.json`; all apply while the game runs.

A broken machine is searched where it lies. The bigger it is the longer that takes, and machines hear it from 20 m.
There is always something in it, and sometimes its core, which nothing else has: the wreck glows violet only once you find the core, until you
take it out. The machines of the yard leave none, so F9 stands in for them here; in a raid they do.


## A raid on the grey ground

Where the game's raids are. On its own: "Test raid" among the test areas, or `wrackline --raid`. The design's seven sites in grey boxes, 90 m wide and 45 to
55 m deep each, going down from the shore, with the tide of board 02 over them and all four ways out. A higher road
runs along the right-hand wall, with a ramp from each site, so that machines get out of the water. It is a test
ground, not the map. Ten robots are on it: two Drovers, three Pickers, two Larks, a Bulwark, the Locker and the Gantry. Movement, guns,
parts and gadgets are the yard's. Rounds, bandages and gadgets come out of the pack, and go back into it.

| | Keyboard | Gamepad |
|---|---|---|
| Use: call, ring, open, take | E | X |
| The pack | Tab | View |
| The map (see [below](#the-map)) | M | hold View |
| Exit guide, up to three choices. For all exits open the map. | hold V | hold LB |
| Gun parts: only what you carry | G | View, then X on a gun |
| Use a stim | J | hold D-pad down |
| Only in the test raid: one minute ahead, take 50 damage | T, K | |

The display names the two nearest ways out that can be used, or the next one to open, and says one line at a time
(`nearestExits`, `RaidSays` in `RaidHud.h`). Nothing marks a
machine that notices, hunts or aims at you: no bar over it, nothing on the compass or round the aim, no line and no ring where its attack will land, and nothing
on it lights up before a shot. You have its body, its lamp (white; red once it is after you), its sounds and what it fires. The page after a raid adds up what you found, or lost, at what the traders pay.

What you find is yours once you are out. Go down and what you carried is lost, but for the dry pouch; the pack lies on
the wrack line in the next raid. The raid saves itself, and quitting goes on where you were. Neither that nor F5 undoes
going down.

What you wear counts:

- A **vest** takes damage before your health does, 50 or 75 points (`points` in `items.json`). A fall goes past it.
  During a raid, open your pack away from a container and choose **Repair** under **On you**.
  From the vest, press Down then Enter or A. One **Shell plate** restores up to 25 missing points.
  Look in salvage, chain lockers or a searched Drover wreck. Damage and repairs follow the vest if you drop
  it or resume a raid. Vests you bring home are whole again.
- A **stim** fills up your stamina after 1.5 s (`Stim Time`, placeholder) of walking. Whatever stops a bandage stops
  it too: then it is used up and gives nothing.
- **Quiet boots**: jogging, sprinting, aimed walking, crouching, landing and sliding are heard from 60% of the distance
  (`Heard: In Quiet Boots`, placeholder). Wading, silt, swimming, rolling, jumps and guns are as loud as ever.

Every number is in `assets/data/raid.json`, with the defaults in `src/RaidRules.h`; the ones marked
"Placeholder" there are not in the design. It is read when the game starts. What is at home the first time is in
`RaidGame::firstHome()`, also a placeholder.

The Gantry (`Gantry.h`, its numbers under "Gantry" in `robots.json`) walks a round in the open part of the Outfall from 4:00 and
goes to the deepest stop of it at 20:00, to wait for the sea. `RaidGame::gantryAt()` says where it is, for whoever wants to hear of it.
It follows its stops in straight lines and knows no navmesh, so a route needs 6 m to each side with nothing higher than cover to
climb.
It hears shots, bells and blasts: it walks along its round to where that is nearest and looks round. It never leaves its round, and your
steps it does not hear.

How the machines behave on a raid's ground (the numbers are placeholders, in the `.cpp` files where they are used; `chase` is in `robots.json`):

- They go round each other and don't drive through each other. The smaller one makes room; one that has waited pushes past wrecks.
- Once they lose you they go where they lost you, then look at places you could have got to unseen, on the side you went, each at places
  of its own. No machine tells another where you are; they only see what the others do.
- They follow you 20 m (`chase`) out of their area. 45 s after you last hit one it draws back, and it looks for you less long.
  For 25 s after a search it notices you sooner.
- They take ground with a clear shot, behind something, on a side where no other one fights. Shot at from where they can't get at you
  they go behind something. None shoots through another, and behind your back they attack one at a time.
- Larks steer round walls and dive only when the line is clear and you are in their range.

- `RaidGame`: a whole raid without a screen. It joins `Sim`, `Loot`, the pack (`PackCarried`), the sea and `Raid`.
- `Raid`: its rules. The clock, the phases, the exits, the lost pack, going down, the sea.
- `RaidParts`: what those need from others, as interfaces: `RaidTide`, `Carried` (the pack) and `RaidPart`
  (anything that has to be saved). `StandInTide`, `StandInPack`, `RaidSim` and `RaidMachines` fill them only in the
  tests of the rules.
- `RaidSave`: the profile and the checkpoint, in one file.
- `RaidScene`, `RaidHud`, `RaidProps`: devices, pages, and the sea and ways out as you see them. `--raid-shot N`
  (1 to 31) shows a staged moment, 13 to 19 the seven sites from above, 26 to 29 wrecks, 30 and 31 a hall without sky;
  40 to 42 marks and tracks, 110 to 119 the first raids of a game: hints at their places, 112 a report.
- `RaidGround`: the boxes, both navmeshes, the machines' posts, the places for containers (`raid_...` in `loot.json`) and
  what lies about. `RaidSea`: `RealTide`, the tide of `Tide.h` stretched over a raid's own phases.

A saved raid leaves out what lasts for moments: bullets and rockets in the air, gadgets at work, smoke, loose pieces
of wrecks, and a line gun's hook that flies, pulls or is wound in. Lines that hang are in it, and so are you if you hang from one.

## A raid in the Uplands

At the High Staithe ramp, select **Long Flats** to switch to **Uplands**. Select the destination again to switch back.
**M** opens the survey sheet. Each ground keeps its own marks. The free kit, your own kit, search, wounds and returns to town work as on the Flats.

You start at the south trailhead facing north. The direct climb exposes you on the ridge. The woodland paths
lead past the Sawmill to the west and the Nursery to the east. Lookout overlooks the rear service track.
All five exits are available at deployment. The Field Lab archive and Rolling Mill relay are optional.
Use **E** at either terminal in any order. Both can attract patrols.
Walk through South Trail or crouch and press **E** to lift the West Culvert grille before 65% of the raid has passed.
East Service seals at 85%. West Service stays open until lockdown.
At North Hoist, press **E** at the post and stand clear for 12 seconds. Step aboard within 20 seconds or before lockdown,
whichever comes first. The hoist runs once and stops taking calls 12 seconds before lockdown.
Use `--uplands --raid-shot 182` for the culvert departure and `183` for the hoist.

For a standalone run use `--uplands --set-out`. The standalone Uplands shortcut and `--preview-profile` use
a separate local profile so a Windows review build can coexist with earlier demos.
Use `--uplands --raid-shot 150` to `154` for spawn, archive, relay, final gate and chart. Use `--home-shot 410`
for the departure page. For a tour use `--uplands --site-shot all --screenshot PATH/`.

The lab and mill each contain an optional machine circuit. The clues are part of the buildings. Use **E**
while still at a control. Move or press **E** again to let go. Completed settings persist through a
checkpoint. Leaving in the middle of a stroke restores the last complete setting. Released parts lie
beside the machine until collected. A new raid starts with fresh settings.

For motion review capture 1404 frames at 30 fps with `--uplands --raid-shot 180` at normal gameplay distance
or `--uplands --raid-shot 181` for the close camera. These review shots omit patrols and exercise actual
use input. They cancel under load before a full stroke. They visit the archive, relay, dial, slider twice, drawer, intake, return and press. The shot
aborts if any grip fails to start or the control fails to reach the intended state.

Rebuild from the repository root with NumPy, Pillow and SciPy. Use the newly built executable with refreshed assets for the last step.

```sh
python games/wrackline/tools/env/build.py field-lab rolling-mill sawmill nursery lookout uplands
python games/wrackline/tools/map/uplands_chart.py
wrackline --uplands --bake-ways games/wrackline/assets/sites/upland-ways
```

The six site generators, woodland meshes, procedural surfaces and survey artwork were authored for this map.
They reuse the project's industrial material library, props, container models, ground cover, and fonts.
The two navigation folders are separate because each bake prunes obsolete files from its own folder.

## A raid on the real Flats

`wrackline --flats` is the same raid on 900 x 900 m, dressed from `assets/sites/*.json` and `assets/models/env`
([ENVIRONMENTS.md](ENVIRONMENTS.md) says what is in them). A site that is missing is left out, and what is wrong in a file is
in the log. The first start builds the navmeshes, which takes some seconds; they are then kept in `flats/` beside the
saves until a file changes. A saved raid goes on where it is, whichever ground you ask for.

- `RaidLand`: what the game asks of either ground. `greyLand()` is the strip.
- `SiteFile`: reads and checks a file. `FlatsLand`: the ground, what is solid, the ways, the machines, the loot, the exits.
- `SiteView`: the models, a part at a time, and the nearest 14 lamps.
- The words on a site's loot ("filters", "optics") are looked up under `labels` in `loot.json`; one that is not there
  counts as anything.
- `--site-shot "cable-halls:hall a" --screenshot out.png` takes a picture without devices, at the shot's minute.

## The map

**M** in a raid, or **Study the map** (M) on the page before one, unfolds a printed chart of the ground. The paper is a
picture; on it is drawn what is so now: the sea, with the ground that is under water within five minutes hatched, you and
where you look, where you walked in this raid, the ways out (blue: open, black: shut; a second ring round the nearest open
one), your lost pack, and your own marks, in the magenta that is written over the print of sea charts. The Radio room
adds the heavy machines (2) and about where the Gantry is (3). Beside it are the tide from the start to the end, when it is
back at each site (their numbers are on the sheet), how far each way out is and when it is open, all on one scale of time,
and when the water reaches the ground you stand on.

| | Mouse and keys | Gamepad |
|---|---|---|
| Move the sheet, closer | drag, wheel | left stick to the edge or right stick, triggers |
| Make a mark; which one | click; 1 to 6 | A; LB, RB |
| Rub one out | right click on it | X |
| Set a course | right click anywhere else | Y |
| The sea later in the raid | drag along the tide | D-pad left, right |
| Back to you | Space | D-pad up |
| Put it away | M or Esc | B |

The raid goes on behind it. You can walk with W A S D, but not look round, shoot or run, and a hit makes you put it away.
In High Staithe it knows the times only with a Radio room (1); without one it still shows low and high water. Marks stay
from raid to raid, up to 40 and one course, in the game's file (`RaidProfile::chart`, by the ground's key).

- `Chart`: the sheet, the marks and the way it is held, without a screen. `ChartPage`: the page. It takes a `ChartState`, so
  it knows neither the raid nor the town; without a tide in it there is no sea and no scale of time.
- `RaidLand::chart()` names the sheet of a ground. For another map: three files in `assets/ui/map`, `NAME.jpg`, `NAME.json`
  (where on it the ground is) and `NAME.levels.png` (how high it lies: 16 bits, red the upper and green the lower half;
  blue: how dark the print is, which keeps it readable under the water).
- `tools/map/chart.py` prints the sheet of the Flats out of `assets/sites`. **Run it after any change to the land, a site or a
  way out**; `test_chart.cpp` fails when the heights no longer fit.
- The water is `UiDrawList::levels` in the engine: one draw, worked out in `ui.frag.hlsl`.

## What you own, and what you take along (`--storage`)

Your storage on the left, what you wear and hold in the middle, the pack and the dry pouch on the right. It starts
with sample things. **Set out to the yard** takes the kit into the loot yard, which stands in for a raid: F10 there
brings you home with everything, and going down leaves you only what is in the pouch.

| | Keyboard and mouse | Gamepad |
|---|---|---|
| Take and place a stack | click, drag, or arrows and Enter | stick or D-pad, A |
| half of it | right click or F | X |
| to its place in the kit or the pack, or back | E | RB |
| put a part on a gun | place it on the gun | the same |
| take all parts off a gun | R | Y |
| turn the thing you look at | drag it on its card | right stick |
| all, guns, gear, salvage, goods, papers | 1 to 6 | LB for the next |
| put back, close | Esc | B |
| start over with sample things | F8 | |

It is saved after every change, in `storage-test.save` in the player's folder. The guns you fire in the yard are
still the test's own, whatever you packed.

## High Staithe between raids

A new game or **Continue** in town opens **Trade**. After a raid, dismiss the report to open **Storage** and see what came home.
Use the tabs to visit any page. Choose **Walk around** to explore High Staithe on foot.

The car deck of the beached ferry has stalls and workshops along its sides, your stores, a notice board and the ramp to the
Flats. In front of a place, **E** opens its page with the place in view beside it. **Tab** or a left click reopens the last
page from anywhere. What you build is there afterwards, and with the town's morale come more people, flags and lamps.

Come near somebody, or up to their stall or workshop, and they say a line, which stands over their head. It stays while you are with
them and a little after. When you have been away and come back, or stood there for a good while, they say another. Of several, the
one you stand close to and face speaks; then whoever works at the place that **E** would open; then the nearest. Two are always on
their way through the hall: they stop to talk, wait when you are in their way, and go round you when you stay there.

Twenty people live here when all have come. Cass Tully, the chandler's grandchild, is by the counter from the start; Mr Ames sits by
the stove from act 3.

The storage, three traders, the town's contracts, five workshops, and building with what you learned from drawings.
In the test town (`--home`, or "Test town" among the test areas) **Go out** is a raid nobody plays: the game opens real cases, breaks machines and fills the pack within its limits,
and two in three come home. Then the traders restock and new contracts come up.

| | Keyboard and mouse | Gamepad |
|---|---|---|
| Walk, look, hurry | W A S D, mouse, Shift | sticks, left stick pressed |
| Open what is in front of you | E | A |
| Return to the last page while walking | Tab, Esc or left click | View or Menu |
| Page to the left, to the right | Q, W, or click | LT, RT |
| Choose | arrows, Enter, or click | stick or D-pad, A |
| Build: from the left column to categories, choose one, open it | Left, Up Down, Enter | D-pad, A |
| Build: one more or less, ten; the most | Left Right, Up Down; F | the same; Y |
| Trade between Buy and Sell | Left and Right | D-pad |
| Trade item details | D | Right stick click |
| Trade: one onto the table, or off it | Enter, or click it | A |
| Trade: all of it onto the table, or off it | F, right click, or drag it | Y |
| Trade: one back | R | LB |
| Trade: make the deal | E, or click | RB |
| Trade: turn the thing on the card | drag it there | right stick |
| Next trader | X | X |
| To "Go out" | G | View |
| Back, close, and walk again | Esc | B |
| To the main menu | M, or click | Menu |
| Only in the test town: start over; some of everything and 500 chits | F8; F9 | |

Use the four town buttons to return to the last page you visited in each section.
Gear holds Storage and Looks. Market has Trade and Contracts. Workshop contains Workshops, Build
and Upgrades. Progress has Skills and Ledger. Q and W still step through every page.

Choose a trader and select Buy or Sell. Click an item category or press C or the left stick to cycle filters.
The two lists keep separate filters and switching categories keeps the order intact. The right side shows the item, quantity, price and remaining balance.
With an empty order, E or RB trades one selected item. Stage items from either list to make a mixed order.
The sale offsets the purchase, and chits cover the difference. The whole exchange succeeds or fails together.

It is saved after every change; the test town in `home-test.save` in the player's folder. Prices, stock and contracts are in
`assets/data/market.json`, workshops and recipes in `assets/data/workshop.json`, the levels of guns in
`assets/data/gun_levels.json`; all apply while the game runs, and
a mistake in one leaves the old numbers in place and says where it is.

Robot cores come only out of the wreck of their robot: no container holds one, and a trader that sells one is refused as a
mistake. The breaker buys them, two contracts ask for one, and the third level of every workshop and the tier 4 gun
parts need them. They are violet on every page, and nothing else is.

`wrackline_market_sim` plays many raids with a simple player and prints how often something new comes, how the money
goes and what is missing. Try numbers with it before you play them: `--seeds N`, `--raids N`,
`--raider slow|usual|good`, `--data DIR`. It is built with the tests.

## The story, and the ledger

All of it is a proposal and easy to change. In 24 pages of a dead company's register you learn why the machines are here, who
is keeping them off the town, and what it costs; then you write the last sheet yourself, one of three ways.

- Every ledger page (`ledger_page`) you bring home becomes the next page of the register, on the page "Ledger" (the table in your
  stores). They come in their order wherever you found them, so no raid and no map is tied to one, and none of it hangs on the tide.
- There are three parts of eight pages. Pages of a part that isn't open wait in your storage. A contract opens the next: it comes
  up beside the others as soon as you have the pages for it, and says who asks.
- Notes from people in town come by themselves, when you have read or done what they are about.
- After the third contract the last sheet lies on top. Choose a line and press twice, and it is told. Nothing is posted until the
  morning: raids go on, and you can come back and write another.

The words are in `assets/data/story.json` (pages, notes, endings) and `townspeople.json` (who lives in the town, and what they say as
the story goes on; `Story::say` gives a line, and the town shows it when you come near them). The contracts are in `market.json`: `"story"`, `"opens"`, and the
needs `"act"` and `"pages"`. The game reads all three again when you save them, and says what is wrong with them.

`Story` has the rules without a screen, `Sheet` draws a sheet of paper with print, type and hands on it, `LedgerScreen` is the page.
The paper comes from `tools/art/wrackline_ui/paper.py`, the pictures of the endings from `endings.py` beside it. The eight hands are
free fonts under the Open Font License, in `assets/fonts` with their licences.

## How the player looks

The page **Looks**, in the town and in the test town (`--home`), changes how the armour looks and nothing else: no rule asks for it.
Four other helmets, a light and a heavy set for the arms and for the legs, and colours for the plates, the cloth, and the marks
and lights, in any mixture. What you go over is tried on at once; what is not yours yet is paid for once with the town's money.
Looks are not items: they take no room, and going down does not lose them.

**Explore sets** opens five free outfits. Choose a name to preview the whole outfit and **Put on set** to wear it.
The rows below let you change one part or dye at a time. **Back to standard pieces** keeps what you have on.
Try `--home --home-shot 18 --looks set=caisson` in the mirror or `--fit 32 --looks set=tern,helmet=shale`
for a mix. The other sets are `sounder` and `bobbin`. The fittings in `ArmourFittings.cpp` use the joints of the
existing models. Their metal and rubber stay the same when the enamel and inlay change colour.

| | Keyboard and mouse | Gamepad |
|---|---|---|
| Try on | arrows, or click | stick or D-pad |
| Put on; for what is not yours, first to its price, then buy | Enter, or click | A |
| Turn round | A, D, or pull at the picture | right stick |

What there is, and the prices (placeholders), is in `assets/data/looks.json`; the rules are in `Looks`, the page in `LookScreen` with
its picture in `LookMirror`. `LookArt` changes the models while they are loaded: it takes the plates off the suit that another part
replaces, and dyes the sheets of the suit, the parts, the packs, the vests and the boots where a mask says so. The parts and
the masks are in `assets/models/looks`, made by `tools/looks`. A new part needs its model on the player's bones, its mask, and a line in
`looks.json`. Amber and red are left out of the marks on purpose: amber means a weak point. `--looks helmet=runner,plates=rust` puts looks
on in the yard, a raid's test and `--fit`.

## How it is built

- `Tuning`: every number, described once with the engine's reflection.
- `PlayerMotor`: the body, on the engine's `CharacterController`. `Guns`: ammunition, rhythm, spread, recoil,
  and what a hit does to plates, weak points and parts. `Camera`: the shoulder camera and the gun's line.
- `Footwork`: where the drawn feet stand and step. `PlayerModel` poses the rest of the body over them: `Trunk` the spine and
  the hips, `Arms` arms and hands on the guns, `Roll` and `StepUp` those two moves, `ReloadBody` what the body does in a reload.
- `Contact`: the figure, what it wears and the guns as solid shapes, read from their model files, so a new body or gun brings
  its own along. A gun is pushed out of the body, arms go round the gun, and the ground pushes both.
- `Searching`: the body and the hands at a container, a wreck or a bag; `SearchView` is what they need to know of it.
- `GunLevels`: the levels of guns. `GunKinds.h`: whose model, sounds and reload a gun without its own takes. `UpgradeScreen`
  is the page of the upgrade table; its rules are in `Town`.
- `GunMods`: the parts, what they change and which are fitted. `SimMods`: fitting them. `GunSheet` is the panel for them in the
  storage and the pack, `GunArt` takes the models apart, `GunParts` draws them in the hands, `KillTimes` the balance table.
- `Reload`: when each thing in a reload happens and what the gun, the hand and the magazine do then. `Guns` takes its
  sounds from it and `PlayerModel` its picture.
- `Robots`: what all robots and targets share. `Drover`, `Lark`, `Picker` and `Bulwark`: how each one fights and dies.
  `RobotWits`: how they search, choose their ground and take cover, with parts that know no robot and serve new kinds too:
  `Crew` (round each other, lines of fire), `Search` (where you could be), `Places` (where to fight from or hide), `Flight` (round walls in the air).
  `wrackline_fight_lab` (`tools/fight_lab.cpp`) plays fights on the real map without a screen and counts what goes wrong; `tools/fight_film.py` draws its traces.
  `Chassis`: bodies on wheels. `Breakup`: pieces that tear off. `Yard`: the level, in code.
- `RobotTide`: what drives leaves for high ground before the sea, by the rule in `TideRetreat`. `RobotSave`: robots in a saved
  raid; a new member that lasts longer than a step belongs in its list there.
- `Hearing`: every sound on its way to the machines, and the rules on top of their own senses. `Smoke`, `Gadgets` and
  `Distractions`: clouds, what you throw and place, and what there is to break. `GadgetView` shows them. On in the demo and in a raid; off in screenshots, self-tests and `--pass-02` without `--gadgets`.
- `Sim`: all of that together, without a screen. The tests run it. `SimField`: the same on a raid's ground, and saving it.
- `Items`, `Pack`, `Loot`: what can be carried, the slots, and the things in the world, without a screen.
  `Containers`: the kinds, and how things lie in them; `Opening`: how their parts move, for the picture and for hands alike.
  `ContainerView` draws one, `ItemModel` a thing. `PackScreen` shows the slots.
  `ItemShots` takes the pictures of things from those same models, a gun with the parts that are on it; `ItemCard` shows one thing: it
  turns, with bars for its numbers, how many you have and what it is worth. `PackScene` adds them to the yard's scene, for `LootScene` (`--loot`) and `RaidScene`.
- `Home`: the storage, the kit you get ready, going out and coming back; and `HomeFile`, one file with a section for
  each part of the game at home. `Compare`: two things side by side in numbers. `StorageScreen` shows it,
  `StorageScene` runs it for `--storage`, and `ItemUi` is the look of all menus: ceramic plates, dark glass, slots,
  signs, titles, and `pictureOf(item)`. `Fittings` is what is painted on those and screwed to them: wear, a sea chart
  behind the glass, seams, hoses, lamps, gauges, key caps. It says nothing that the words don't. The pictures are in `assets/ui` and are made by `tools/art/wrackline_ui`.
  An item without `assets/ui/items/icon_<id>.png` fails a test. Text is Barlow, titles are Jost.
- `TownData`, `Town`: money, traders, contracts, morale, workshops, drawings and building, without a screen. `Town`
  reaches the storage through `Holdings`. `HomeScreen` shows it, with `TradePage` for the traders, and takes other screens as pages, `PretendRaid` is the
  raid nobody plays, and `HomeScene` runs all of it for `--home`.
- `Staithe`: the town you walk in, without a screen: what stands where, what is solid, and which page is in front of you.
  `StaitheView` shows it, with its lamps and people. `assets/town/staithe.json` and the models in `assets/models/town` are
  written by `tools/town/staithe.py` (`parts.py` has the shapes and materials: shell plates, graphite, dark glass, white light; `hall.py`, `stalls.py`, `workshops.py` and `commons.py` what stands where), the pictures on them by `textures.py`, the benches and small things by `props.py`; the people are made by `folk.py` and checked for holes in their clothes by `folk_look.py`, from
  MakeHuman's bodies (CC0; `HUMAN_DATA` says where its data is). `folk.py` can make a child too (`age="child"`, as Cass). New figures go at
  the end of its `FOLK`: each face hangs on its place in that list, so nobody else changes. A place whose page the game does not have is scenery only.
- `StaitheTalk`: who in the town has a word for you, for how long, and where on the screen it stands, without a screen. The words are
  `Story`'s, and `HomeScene` shows them. In `staithe.json`, `"since"` is a workshop's level, `"morale 10"` or `"act 3"`.
- `Campaign`, `Forecast`: the whole game without a screen, see [The game](#the-game). `SaveVersion`: each file keeps a version of its own.
  written by `tools/town/staithe.py`, the pictures on them by `textures.py`; the people are made by `folk.py` from
  MakeHuman's bodies (CC0; `HUMAN_DATA` says where its data is). A place whose page the game does not have is scenery only.
- `Campaign`, `Forecast`, `FirstRaids`: the whole game without a screen, see [The game](#the-game). `SaveVersion`: each file keeps a version of its own.
- `YardScene`: devices in, picture and sound out, with `PlayerModel`, `Effects`, `Sounds`, `Soundscape`, `Hud` and `Menu`.
- `Props`: the small models of `assets/models/props`: loot (`item_<id>`), containers (`<kind>`), gadgets, bandages. Without one a box
  stands in. Meshes called `col_...` in a file are never drawn; what is solid is in the code. `shot_rocket` and
  `shot_missile` fly in `RocketView`, `gear_holster` (`tools/guns/export_holster.py`) sits on the hip.
- `ThreatFx`: the paint of the Gantry's beam; `tools/beam_mouth.py` makes a part of its pictures.
- `SettingsPage`: the settings and `settings.json`. Any scene opens it over its own page with
  `m_settings.open(*this, m_tuning)` (the yard and a raid: `openSettings()`); `add(sign, name, fill)` before that gives it
  one more part.
- `Sounds`: one sound for every event of `Sim`. `Soundscape`: what goes on sounding (machines, the machines talking, shells coming down, the
  heart, the flats, the radio, music). `SoundBank`: the recordings and which event gets which. `Radio`: one voice at a time.
- `RaidSounds`: the raid on top of that: the air of each site, the horns, the ways out, what High Staithe says and the
  company's loudspeakers. `TownSounds`: the rooms of High Staithe. `UiSounds`: every button. `PackCues`: loot in the hands;
  a container that has `open_<sound>` and `end_<sound>` in the bank sounds like that, the others like a case.

The dot is honest: a shot looks along the camera first, then flies from the muzzle to that point as a real
bullet with speed and drop. If something close is in the gun's way, an amber cross shows what it will hit.

`tests/Feel.h` plays moves at any frame rate and measures the drawn figure: how far feet glide, what jumps, how deep
soles sink. `wrackline_tests -tc="feel table" --no-skip` prints it for every move.
`-tc="reload table" --no-skip` does that for the reloads (`WL_OLD=1` for the old ones).
`-tc="contact table" --no-skip` prints how many millimetres every gun is in the body in every move (`CONTACT_GUN=3,8`: only
those); run it before and after changing a gun's or the player's model. `--reel <folder> --openings` films every container.

`ctest -R wrackline` runs the unit tests; `gameplay: wrackline`, `gameplay: wrackline_raid`, `gameplay: wrackline_loot`,
`gameplay: wrackline_storage` and `gameplay: wrackline_home` are the self-tests (need `SD_RENDER_TESTS`).

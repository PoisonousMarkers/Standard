# Missing sounds, base 14 (`15ac705b`)

Read from code on 24 December 2026. **Nothing was run, listened to, generated or changed.** Lines are of base 14, in `games/wrackline`.
"In code" means I found it there; "read" means it comes from a thread's report or the pause note only.

| Priority | Sounds | Takes | Seconds | Credits (s x 1.67) | Of that, needs no code |
|---|---|---|---|---|---|
| A | 51 | 200 | 453 | 757 | 195 |
| B | 94 | 242 | 360 | 602 | 313 |
| C | 15 | 43 | 136 | 228 | 8 |
| **All** | 160 | 485 | 950 | 1586 | 516 |

- Credits are seconds x takes x 1.67. No take is planned under 0.5 s, the shortest length used so far. The smallest billed length is unknown.
- **Spare takes are not in it.** For mud steps 12 takes were made to keep 8. Reckon with half as much again.
- Takes from further off (`_mid`, `_far`) are made from the near ones by `tools/import_audio.py`, so they cost nothing.
- The balance was last noted as 63,761 of 142,364 used (read, end of round 3).
- No breathing and no new voices are in the list. Robot notice and attack calls are tones; no new "talk" sets for the nine, because voices are to be left alone.

Priority A by part:
- Mud and feet: 49 credits
- Guns: handling: 69 credits
- Guns: around the shot: 59 credits
- Hits: 24 credits
- Weather and air: 556 credits

## 1. Free first: recordings we have, no credits

| Fix | What to do | In code |
|---|---|---|
| Stim sounds like a bandage | Add `BandageStart:1` = `stim` and give `BandageDone:1` a cut of it. No code | `Sim.cpp:382`, no such line in `audio_list.json` |
| Metal floors and thin steel are silent as metal | CODE: `setSurface` in `RaidScene.cpp:49` only answers silt or concrete. `Effects.cpp:506-531` already works out steel; share it. 12 recordings wait (`step_metal` 8, `hit_metal_thin` 4) | yes. The town does play `step_metal` |
| The Bulwark's rail also plays the Drover's gun | CODE: drop the `RobotMuzzle` sound for value 6, keep its flash | `Bulwark.cpp:236` |
| `bollard_shot` has a pump in it | Take the `gun_pump` layer out of its recipe and import again | `audio_list.json` |
| Gaff, Keelson, Kedge, Bollard reloads | Existing takes at another pitch and weight, as list lines `:3`, `:9`, `:11`, `:10`. Needs the import, no code. See the `BoltHome:10` warning below | they borrow by `gunLike` (`Sounds.cpp:603`) |
| Muffled barrel sounds plain | The `gun_silenced` layer exists. CODE: the shot event must say which barrel | event carries only the gun, `Sim.cpp:489` |
| Gun level bought | `workshop_upgrade` would do. CODE: one line in `townCue` | `TownSounds.cpp:63-69` |
| Ledger page read | `ledger_page` would do. CODE: one cue | no such cue in `LedgerScreen.cpp` |
| Idle bell buoy | `buoy_bell`, softer. CODE: at random near a buoy | only played when rung |
| Wreck and limpet shut-downs, line gun, zip line | Seven recordings are in the game and never named by it: `machine_down` (3 takes), `limpet_fuse`, `line_fire`, `line_hit`, `line_winch`, `line_tear`, `zip_ride`. `line_tear` can start `tear_big`, `line_winch` can start `load_sway`, `machine_down` can go under several `_down` sounds | yes |
| Echo indoors | `Audio::setReverbTarget` is not used by the game at all. Reverb by room makes every sound sit in its place for no credits. Do this before buying tails | no call in `src` |

**Watch out:** the Rookery docks its drones with `Fx::BoltHome` and its own number, 10 (`Rookery.cpp:304`). 10 is also the Bollard. A line `BoltHome:10` for the Bollard would be played by the Rookery too.

## 2. The note's items, checked again

| Note | Base 14 | Where |
|---|---|---|
| Section 1: raid sound tied to the grey map | **Still so.** Places, radio reach, speakers, beds and horns all come from `RaidGround::sites()` | `RaidSounds.cpp:9, 29, 67, 96, 207, 445` and on |
| Section 2: nine guns borrow handling | **Still so.** No list line for guns 3 to 11 except their shots | `Sounds.cpp:603`, `GunKinds.h` |
| Section 2: hands, swap, empty click shared by all twelve | **Still so** | `audio_list.json` |
| Section 2: pump in `bollard_shot` | **Still so** | `audio_list.json` |
| Section 2: braked or muffled barrel, falling cases | **Still so.** Cases are drawn, but send no event | `Sim.cpp:489`, `Effects.cpp:557` |
| 3.1 Hit from over 30 m is silent | **Still so.** Played where the shooter stood, ends at 30 m. The event now says what the vest took (0, 1, 2), so three sounds need only lines once it is moved | `Sim.cpp:587`, `Sounds.cpp:163` |
| 3.2 Bulwark's rail plays the Drover's gun | **Still so** | `Bulwark.cpp:236` |
| 3.3 Rain, squall, wind silent | **Part done.** A dealt squall plays `amb_squall`, a noise made by a script. The day's own rain and wind are still silent | `RaidSounds::air`; `Weather.cpp:56-66` |
| 3.4 Close bullets silent | **Still so** | `Sim::stepBullets`, no event |
| 3.5 Rockets: 2 burst takes, no flight | **Still so, and worse:** Skua missiles, Rookery drones and shot Gannet bombs use the same two | `Rockets.cpp:117`, `Rookery.cpp:370`, `Gannet.cpp:366` |
| 3.6 Heavy pieces land silently, all tears alike | **Still so.** The tear event has the size, but the sound ignores it | `Breakup.cpp:203`, `Sounds::play` |
| 3.7 Gantry: notice, fall, beam ends, rising | **Still so** | no `RobotNotice:8` or `RobotFall:8`; `Soundscape::beamSounds` |
| 3.8 Metal never plays; landing, sliding, rolling ignore the ground | **Still so in a raid.** Fixed only for steps in the town | `RaidScene.cpp:49`, `Sounds.cpp:664-671` |
| 3.9 Stim, cloth | **Still so** | above |
| 3.10 Hurt, sparking, burning machines; one part-break set | **Still so.** I did not check the Lark's lost fan by itself | `RobotWounds.cpp` sends no event |
| 3.11 All containers sound like the company's case; refusals are text | **Still so for containers.** Code looks for `open_wood` and so on; none exist. Way-out refusals do play `ui_deny`; bandage and stim refusals are text | `PackCues.cpp:13-22` |
| 3.12 Flood under 60 s, ways out, idle buoy, fog | **Still so** | `RaidSounds::events` |
| 3.13 Gun level and upgrade table only click | **Still so** | `TownSounds.cpp:63-69` |
| 3.14 One take only | **Still so** for all named; every hit mark too | `sounds.json` |

## 3. Mud

- Out on the Flats all bare ground that is not marked hard counts as silt, sand and weed too (`Marks.cpp:204`, `FlatsLand.cpp:148`). So `step_silt` is the step heard most in the game: 8 takes, each cut to 0.35 s, with one sound for walking and running.
- Landing, sliding, rolling and jumping on it play the **concrete** recordings.
- Not a sound, but it may be part of the complaint: in a raid the body is told there is no silt (`Sim.cpp`, `Footing{m_water, false}`), so mud neither slows you nor stops a sprint or slide. Only the test yard does that. Someone should decide if that is wanted.

## 4. The nine new robots

Hurt is the same for all: `hit_core`, `hit_plate`, `hit_weak`, `plate_break`, `part_break`, `tear`. When they go down all nine use **the Drover's** `drover_down`, then `debris_fall`, or a splash in water.
All nine use **the Drover's** `drover_notice` and `drover_hostile`: no line has their numbers (9 to 17).

| Robot | Moving, idle, calm talk (`Soundscape.cpp:28-30`) | Wind-up | Attack |
|---|---|---|---|
| Skua | Lark's hum at 0.80, Lark's talk | `drover_spin`; missiles `locker_warn` | `drover_shot`; `locker_rocket`, `locker_blast` |
| Rookery | Lark's at 0.62, Lark's talk | `lark_warn` | launch `bulwark_lob`; drone in flight **silent**; `locker_blast`; docking `scupper_bolt_home` |
| Lurcher | Picker's legs at 0.86, Picker's talk; steps **made by the program** | `drover_spin` | `drover_shot` |
| Mantlet | Bulwark's engine at 1.15, Bulwark's talk | `drover_spin` | `drover_shot` |
| Bailiff | Gantry's hum at 1.25, Drover's talk; steps **made by the program** | cannon `drover_ram_warn`; pile `picker_charge` | `bulwark_lob`, `shell_burst`; pile **made by the program** |
| Heron | Lark's at 0.95, silent when it stands, Lark's talk; steps **made by the program** | `bulwark_charge`, `bulwark_lock` | `bulwark_rail`; taking off repeats the notice call |
| Gannet | Lark's at 0.52, Lark's talk; crash bounces **made by the program** | `lark_warn` | `bulwark_lob`, `shell_fall`, `shell_burst` |
| Urchin | Locker's motor at 1.2, Locker's talk | opening **made by the program** | `drover_shot`; bump `ram_hit` |
| Conger | Drover's motor at 0.7, Drover's talk; crawling **made by the program** | arc `picker_charge`; gun `drover_spin` | `picker_pulse`; bite `ram_hit`; `drover_shot` |

"Made by the program": `RobotStep`, `PileDriver` and `Unfolds` have no line in `audio_list.json`, so the synthesised stand-in plays.
The Ears skill counts on these borrowings (`SkillWork.cpp:14-28`). Whoever gives a robot its own sound with another reach must change that table too.

## 5. Raid events, town, story, skills, gun parts

| Place | Now | How I know |
|---|---|---|
| Squall | Noise made by a script; nobody has listened to it | in code; the second half read |
| News of any event | The radio's click and text | in code, `RaidSounds.cpp:280` |
| Convoy | Machines sound as always; the sled is **silent** | in code |
| Loose load | Swaying and falling **silent**; landing is `crate_tip` with `debris_fall` twice | in code |
| Skip out of order | `ui_deny` when tried, nothing at the place | in code |
| Moved or shut ways out | **Silent** | in code |
| Fog bank, search flight | Fog **silent**; the flight sounds like any Larks | in code |
| Town: steps | `step_metal`, 8 takes, everywhere on the deck | in code, `StaitheView.cpp:383` |
| Town: rooms | A bed by the place you are near, winch room at the ramp | in code, `HomeScene.cpp:462` |
| Town: doors | There are none to open; places open a page | in code, `staithe.json` |
| Town: stove, 18 people at work, ramp | **Silent** apart from the bed | in code |
| Fitting stand | Page clicks only | in code |
| Gun bench and parts | `mod_barrel`, `mod_stock`, `gun_mod_fit`, the magazine of the gun it is like. In a raid all parts use the magazine out and in | in code, `PackCues.cpp`, `SimMods.cpp:95` |
| Story pages, signing, endings | **Silent**; only a tick on the first press | in code; the report says the same |
| Skills: a step gained, what Ears shows | **Silent**. Ears marks may be better so | in code |
| Map | Opens and closes with the pack's sounds. Good enough | in code |

## 6. Shopping list A: guns, mud, weather and air

| Name | For | Event key or hook | s a take | Takes | Seconds | Credits |
|---|---|---|---|---|---|---|
| **Mud and feet** | | | | | | |
| `mud_step_walk` | A walking step in wet silt: heel in, soft squelch. New takes, as the present 8 are cut to 0.35 s and are the sound of nearly all open ground | `Footstep:2`, existing event, list line only (replace `step_silt`) | 0.6 | 8 | 4.8 | 8 |
| `mud_step_run` | Running or heavy step: wetter slap, more spray | CODE: `heardAs` picks a louder set by `e.strength`, new surface value | 0.6 | 8 | 4.8 | 8 |
| `mud_pull` | The boot coming out: short suck, played quietly under some steps | CODE: second layer in `Sounds::play` for silt steps | 0.5 | 6 | 3.0 | 5 |
| `sand_step` | Firm sand, shell and weed, so that not all bare ground is mud | CODE: a surface from the terrain layer; `hard()` only knows hard or not | 0.5 | 8 | 4.0 | 7 |
| `mud_land` | Landing in mud | CODE: `Land` through the surface lookup in `heardAs`, then `Land:2` | 0.7 | 4 | 2.8 | 5 |
| `mud_slide` | Sliding over wet silt | CODE: same, `Slide:2` | 1.2 | 3 | 3.6 | 6 |
| `mud_roll` | Rolling in mud | CODE: same, `Roll:2` | 0.9 | 3 | 2.7 | 5 |
| `gear_move` | Straps, cloth and pack while running, landing, turning. No breath | CODE: layer on steps and landings | 0.6 | 6 | 3.6 | 6 |
| **Guns: handling** | | | | | | |
| `donkey_belt_free` | Box and belt lifted off | `MagazineFree:8`, existing event, list line only | 1 | 3 | 3.0 | 5 |
| `donkey_box_in` | New box on, belt laid in | `MagazineIn:8`, existing event, list line only | 1 | 3 | 3.0 | 5 |
| `donkey_bolt_back` | Heavy charging handle | `BoltBack:8`, existing event, list line only | 0.6 | 3 | 1.8 | 3 |
| `donkey_cover_home` | Cover slammed, bolt home | `BoltHome:8`, existing event, list line only | 0.7 | 3 | 2.1 | 4 |
| `longshore_mag` | Long steel magazine: one prompt for out, one for in | `MagazineFree:6`, `MagazineIn:6`, existing event, list line only | 0.7 | 6 | 4.2 | 7 |
| `longshore_bolt` | Big bolt up and back; home and down | `BoltBack:6`, `BoltHome:6`, existing event, list line only. Between shots too: CODE, no event there | 0.6 | 6 | 3.6 | 6 |
| `windlass_drum` | Drum out, drum in | `MagazineFree:7`, `MagazineIn:7`, existing event, list line only | 0.9 | 6 | 5.4 | 9 |
| `windlass_bolt` | Its bolt home | `BoltHome:7`, existing event, list line only | 0.5 | 3 | 1.5 | 3 |
| `sprat_mag` | Thin stick magazine out, in | `MagazineFree:4`, `MagazineIn:4`, existing event, list line only | 0.5 | 6 | 3.0 | 5 |
| `sprat_bolt` | Small open bolt snapping | `BoltHome:4`, existing event, list line only | 0.5 | 3 | 1.5 | 3 |
| `fid_cylinder` | Cylinder out and cases dropping; loader in; cylinder shut | `MagazineFree:5`, `MagazineIn:5`, `BoltHome:5`, existing event, list line only | 0.7 | 9 | 6.3 | 11 |
| `halyard_more` | More takes of `halyard_mag_seat` and `halyard_bolt_back` (one take each, heard at every reload) | `MagazineIn`, `BoltBack`, existing event, list line only | 0.5 | 6 | 3.0 | 5 |
| `heavy_swap` | Donkey, Longshore, Keelson, Bollard brought up | `Swap:6`, `:8`, `:9`, `:10`, existing event, list line only | 0.7 | 4 | 2.8 | 5 |
| **Guns: around the shot** | | | | | | |
| `case_brass` | Rifle and pistol cases on concrete or steel | CODE: new event where Effects throws the case, or play it from there | 0.6 | 6 | 3.6 | 6 |
| `case_hull` | Shotgun hulls, plastic and brass | CODE: same | 0.5 | 4 | 2.0 | 3 |
| `bullet_past` | Robot rounds passing close: small crack and whip | CODE: nearest point to the head in `Sim::stepBullets`, new event | 0.5 | 8 | 4.0 | 7 |
| `tail_open_more` | The echo of nearly every shot outside: 2 takes now | `tail_open`, read by name, list line only | 3 | 3 | 9.0 | 15 |
| `tail_small` | Small concrete room or shelter | CODE: choose the tail by room (`SiteFile::rooms`) | 1 | 3 | 3.0 | 5 |
| `tail_tunnel` | Outfall tunnels, ducts, trenches | CODE: same | 2.5 | 3 | 7.5 | 13 |
| `tail_hull` | Lightship hold, barge, steel hulls | CODE: same | 2 | 3 | 6.0 | 10 |
| **Hits** | | | | | | |
| `hurt_bullet` | A round hitting you through cloth and flesh, no voice | CODE: play at the listener, not at the shooter (`Sim.cpp:587`). Then `PlayerHit:0`, list line | 0.5 | 6 | 3.0 | 5 |
| `hurt_vest` | The vest takes it: dull plate knock | `PlayerHit:1` and `:2`, list line, after the same CODE | 0.5 | 5 | 2.5 | 4 |
| `vest_gone` | Vest used up: ceramic crack and sag | CODE: new event beside the text at `Sim.cpp:585` | 0.8 | 2 | 1.6 | 3 |
| `hit_water` | A round into water; now the same splash as a thrown object | CODE: `Splash` of 0.25 strength needs its own value | 0.5 | 4 | 2.0 | 3 |
| `blast_near` | More bursts for rockets, missiles, drones: 2 takes for up to 18 at once | `RocketBurst`, existing event, list line only | 1.3 | 4 | 5.2 | 9 |
| **Weather and air** | | | | | | |
| `rain_flats` | Steady rain on open mud and pools | CODE: air layer from `skyLook(clock).rain` in `RaidSounds::air` | 24 | 1 | 24.0 | 40 |
| `squall_heavy` | The squall: hard rain and wind, in place of the noise made by a script | `amb_squall`, read by name, list line only | 29 | 1 | 29.0 | 48 |
| `rain_roof` | Rain on a steel or concrete roof, heard inside | CODE: same layer when `indoors()` | 22 | 1 | 22.0 | 37 |
| `wind_low` | Open flats, light wind bed under everything | CODE: air layer from `skyLook(clock).wind` | 29 | 1 | 29.0 | 48 |
| `wind_strong` | The same place in strong wind, to fade to | CODE: same | 23 | 1 | 23.0 | 38 |
| `wind_inside` | Wind moaning round a building or through a hatch | CODE: same, indoors | 22 | 1 | 22.0 | 37 |
| `squall_front` | The gust that comes first, rolling in | CODE: at the `told` or `on` step of a squall | 5 | 2 | 10.0 | 17 |
| `gust_more` | Gusts, some with loose sheet, rope or grass | `amb_wind_gust`, read by name, list line only | 4 | 4 | 16.0 | 27 |
| `sea_far` | Far surf and tide gut, louder toward the Barrage | CODE: air layer by place | 24 | 1 | 24.0 | 40 |
| `mud_life` | Single mud pops, trickles, small crabs, at random | CODE: a third choice in `Soundscape::flats` | 1.5 | 6 | 9.0 | 15 |
| `shore_birds` | Gull, oystercatcher, geese far off; now one curlew with 3 takes | `flats_bird`, read by name, list line only | 3 | 5 | 15.0 | 25 |
| `steel_rattle` | Loose sheet, chain, cable slap near wrecks and masts | CODE: same random picker, by place | 2 | 5 | 10.0 | 17 |
| `drip_inside` | Single drips and small ticks indoors; `flats()` returns at once under a roof | CODE: an indoor list in `Soundscape::flats` | 1.2 | 6 | 7.2 | 12 |
| `groan_inside` | Hull or concrete settling, near, indoors | CODE: same | 3 | 3 | 9.0 | 15 |
| `air_ponds` | The Settling Ponds: filter hall, slow water. No air of its own now | CODE: line in `kBeds`, with the places taken from the real map | 22 | 1 | 22.0 | 37 |
| `air_tunnel` | Ducts, passages, cellars | CODE: air by room | 22 | 1 | 22.0 | 37 |
| `air_room` | Small dead rooms: control room, shelter, toll room | CODE: air by room | 18 | 1 | 18.0 | 30 |
| `air_hold` | Ship and barge holds, water knocking on plate | CODE: air by room | 22 | 1 | 22.0 | 37 |

`tail_*` and the inside airs may shrink if reverb by room works well. Buy them last in A.

## 7. Shopping list B: new robots, raid events, containers

| Name | For | Event key or hook | s a take | Takes | Seconds | Credits |
|---|---|---|---|---|---|---|
| **Skua** | | | | | | |
| `skua_fly` | Twin fans, lower and rougher than a Lark | CODE: name in `driveFor` (`Soundscape.cpp:31`) | 8 | 1 | 8.0 | 13 |
| `skua_notice` | It notices: tones, no words | `RobotNotice:9`, list line | 0.8 | 3 | 2.4 | 4 |
| `skua_hostile` | It turns on you | `RobotHostile:9`, list line | 1 | 3 | 3.0 | 5 |
| `skua_spin` | Barrels winding up | `BarrelsSpin:9`, list line | 1 | 2 | 2.0 | 3 |
| `skua_shot` | Its gun | `RobotMuzzle:9`, list line | 0.5 | 4 | 2.0 | 3 |
| `skua_pods` | Missile doors, the warning before the salvo | `PodUp:9`, list line | 1 | 2 | 2.0 | 3 |
| `skua_down` | Losing its lift | `RobotDown:9`, list line | 1.8 | 2 | 3.6 | 6 |
| **Rookery** | | | | | | |
| `rookery_fly` | A slow ring of many small motors | CODE: name in `driveFor` (`Soundscape.cpp:31`) | 8 | 1 | 8.0 | 13 |
| `rookery_notice` | It notices: tones, no words | `RobotNotice:10`, list line | 0.8 | 3 | 2.4 | 4 |
| `rookery_hostile` | It turns on you | `RobotHostile:10`, list line | 1 | 3 | 3.0 | 5 |
| `rookery_warn` | One drone wakes on its arm | `LarkWarning:10`, list line | 1 | 2 | 2.0 | 3 |
| `rookery_launch` | A drone lets go; now the Bulwark's mortar | `Lob:10`, list line | 0.8 | 3 | 2.4 | 4 |
| `rookery_drone` | A drone diving at you, a whine that climbs | CODE: loop on each drone in flight | 4 | 1 | 4.0 | 7 |
| `rookery_dock` | A drone clamps on again; now a shotgun bolt | CODE: own event. `BoltHome:10` is also the Bollard's | 0.6 | 2 | 1.2 | 2 |
| `rookery_down` | The ring comes down | `RobotDown:10`, list line | 2.2 | 2 | 4.4 | 7 |
| **Lurcher** | | | | | | |
| `lurcher_run` | Servos of a running dog, no steps in it | CODE: name in `driveFor` (`Soundscape.cpp:31`) | 6 | 1 | 6.0 | 10 |
| `lurcher_step` | Steel paws; now made by the program | `RobotStep:11`, list line | 0.5 | 6 | 3.0 | 5 |
| `lurcher_notice` | It notices: tones, no words | `RobotNotice:11`, list line | 0.8 | 3 | 2.4 | 4 |
| `lurcher_hostile` | It turns on you | `RobotHostile:11`, list line | 1 | 3 | 3.0 | 5 |
| `lurcher_shot` | The gun on its back | `RobotMuzzle:11`, list line | 0.5 | 4 | 2.0 | 3 |
| `lurcher_down` | Legs give out | `RobotDown:11`, list line | 1.4 | 2 | 2.8 | 5 |
| **Mantlet** | | | | | | |
| `mantlet_drive` | Slow heavy tracks behind a shield | CODE: name in `driveFor` (`Soundscape.cpp:31`) | 8 | 1 | 8.0 | 13 |
| `mantlet_notice` | It notices: tones, no words | `RobotNotice:12`, list line | 0.8 | 3 | 2.4 | 4 |
| `mantlet_hostile` | It turns on you | `RobotHostile:12`, list line | 1.2 | 3 | 3.6 | 6 |
| `mantlet_spin` | Its gun winding up | `BarrelsSpin:12`, list line | 1 | 2 | 2.0 | 3 |
| `mantlet_shot` | Heavy steady gun | `RobotMuzzle:12`, list line | 0.5 | 4 | 2.0 | 3 |
| `mantlet_down` | Shield drops, core dies | `RobotDown:12`, list line | 2.6 | 2 | 5.2 | 9 |
| **Bailiff** | | | | | | |
| `bailiff_idle` | Two-legged giant standing: hydraulics and hum | CODE: name in `driveFor` (`Soundscape.cpp:31`) | 8 | 1 | 8.0 | 13 |
| `bailiff_step` | Three metres of plate setting a foot down | `RobotStep:13`, list line | 1 | 5 | 5.0 | 8 |
| `bailiff_notice` | It notices: tones, no words | `RobotNotice:13`, list line | 0.8 | 3 | 2.4 | 4 |
| `bailiff_hostile` | It turns on you | `RobotHostile:13`, list line | 1.4 | 3 | 4.2 | 7 |
| `bailiff_aim` | Cannon laid, the warning | `RobotWarning:13`, list line | 1 | 2 | 2.0 | 3 |
| `bailiff_cannon` | The cannon; now the Bulwark's mortar | `Lob:13`, list line | 1.4 | 3 | 4.2 | 7 |
| `bailiff_wind` | The pile drawn back; now the Picker's chirp | `PulseCharge:13`, list line | 0.9 | 2 | 1.8 | 3 |
| `bailiff_pile` | The pile driver; now made by the program | `PileDriver`, list line | 1.2 | 4 | 4.8 | 8 |
| `bailiff_down` | It falls | `RobotDown:13`, list line | 3 | 2 | 6.0 | 10 |
| **Heron** | | | | | | |
| `heron_fly` | Fans while it crosses to the next roof | CODE: name in `driveFor` (`Soundscape.cpp:31`) | 6 | 1 | 6.0 | 10 |
| `heron_step` | Thin steel feet | `RobotStep:14`, list line | 0.6 | 5 | 3.0 | 5 |
| `heron_notice` | It notices: tones, no words | `RobotNotice:14`, list line | 0.8 | 3 | 2.4 | 4 |
| `heron_hostile` | It turns on you | `RobotHostile:14`, list line | 1 | 3 | 3.0 | 5 |
| `heron_charge` | A thin charge, unlike the Bulwark's | `RailCharge:14`, list line | 1.5 | 2 | 3.0 | 5 |
| `heron_shot` | Its needle shot; now the Bulwark's rail | CODE: `Rail` always carries 0 (`Sim.cpp:748`), pass the kind | 1.6 | 3 | 4.8 | 8 |
| `heron_rise` | It takes off; now its notice call again | CODE: own event at `Heron.cpp:160` | 1.4 | 2 | 2.8 | 5 |
| `heron_down` | It drops from its place | `RobotDown:14`, list line | 1.6 | 2 | 3.2 | 5 |
| **Gannet** | | | | | | |
| `gannet_jet` | A jet bomber circling | CODE: name in `driveFor` (`Soundscape.cpp:31`) | 8 | 1 | 8.0 | 13 |
| `gannet_past` | Low pass right over you | CODE: at its nearest point on a run | 3 | 3 | 9.0 | 15 |
| `gannet_notice` | It notices: tones, no words | `RobotNotice:15`, list line | 0.8 | 3 | 2.4 | 4 |
| `gannet_hostile` | It turns on you | `RobotHostile:15`, list line | 1 | 3 | 3.0 | 5 |
| `gannet_run` | The bomb run begins; now the Lark's sweep | `LarkWarning:15`, list line | 1.4 | 2 | 2.8 | 5 |
| `gannet_drop` | A bomb leaves the bay; now the Bulwark's mortar | `Lob:15`, list line | 0.6 | 3 | 1.8 | 3 |
| `gannet_down` | Jet dies, long fall | `RobotDown:15`, list line | 2.6 | 2 | 5.2 | 9 |
| **Urchin** | | | | | | |
| `urchin_roll` | A steel ball rolling fast | CODE: name in `driveFor` (`Soundscape.cpp:31`) | 6 | 1 | 6.0 | 10 |
| `urchin_notice` | It notices: tones, no words | `RobotNotice:16`, list line | 0.8 | 3 | 2.4 | 4 |
| `urchin_hostile` | It turns on you | `RobotHostile:16`, list line | 1 | 3 | 3.0 | 5 |
| `urchin_open` | Six catches and the lift: the warning; now made by the program | `Unfolds`, list line | 1 | 3 | 3.0 | 5 |
| `urchin_shot` | Guns all round | `RobotMuzzle:16`, list line | 0.5 | 4 | 2.0 | 3 |
| `urchin_bump` | It rolls into you | `Melee:16`, list line | 0.6 | 2 | 1.2 | 2 |
| `urchin_down` | It rocks to a stop | `RobotDown:16`, list line | 1.4 | 2 | 2.8 | 5 |
| **Conger** | | | | | | |
| `conger_slide` | A long steel body through mud | CODE: name in `driveFor` (`Soundscape.cpp:31`) | 8 | 1 | 8.0 | 13 |
| `conger_surface` | Mud heaving as it works its way along; now a made paw step | `RobotStep:17`, list line | 1 | 5 | 5.0 | 8 |
| `conger_notice` | It notices: tones, no words | `RobotNotice:17`, list line | 0.8 | 3 | 2.4 | 4 |
| `conger_hostile` | It turns on you | `RobotHostile:17`, list line | 1 | 3 | 3.0 | 5 |
| `conger_charge` | The arc charges | `PulseCharge:17`, list line | 0.9 | 2 | 1.8 | 3 |
| `conger_arc` | The arc jumps | `RobotPulse:17`, list line | 0.7 | 3 | 2.1 | 4 |
| `conger_bite` | Jaws | `Melee:17`, list line | 0.6 | 3 | 1.8 | 3 |
| `conger_shot` | Its gun | `RobotMuzzle:17`, list line | 0.5 | 4 | 2.0 | 3 |
| `conger_down` | The segments go dead one by one | `RobotDown:17`, list line | 2 | 2 | 4.0 | 7 |
| **All machines** | | | | | | |
| `gantry_notice` | The Gantry notices; now the Drover's two tones | `RobotNotice:8`, list line | 2 | 2 | 4.0 | 7 |
| `gantry_beam_ends` | Beam strikes; beam dies | CODE: start and stop in `beamSounds` | 1 | 4 | 4.0 | 7 |
| `gantry_rise` | It gets up | CODE: event when it rises | 3.5 | 2 | 7.0 | 12 |
| `gantry_fall` | Fourteen metres of it down; now small debris | `RobotFall:8`, list line | 2.5 | 2 | 5.0 | 8 |
| `tear_big` | Turret, wheel or door torn off; also when it lands | CODE: `Tear` has the size in `strength`, pick a set by it | 1.3 | 4 | 5.2 | 9 |
| `piece_land` | Heavy pieces landing on mud and concrete | CODE: contact of a dropped piece | 0.8 | 5 | 4.0 | 7 |
| `hurt_sparks` | Sparks and short circuits on a hurt machine | CODE: event in `RobotWounds.cpp`, which sends none | 0.6 | 5 | 3.0 | 5 |
| `wreck_burn` | A burning wreck | CODE: loop at the wreck | 8 | 1 | 8.0 | 13 |
| `rocket_past` | A rocket or missile in flight | CODE: loop on `Rockets` in flight | 3 | 2 | 6.0 | 10 |
| **Raid events** | | | | | | |
| `sled_drag` | The convoy's sled over mud and shell | CODE: loop at `Happenings::sled()` | 8 | 1 | 8.0 | 13 |
| `load_sway` | The load swinging, rope creaking, before it falls | CODE: from `falling()->soon` | 3 | 2 | 6.0 | 10 |
| `load_drop` | It falls and lands: rope parts, a second and a half of air, deep mud thud | CODE: at `fallen = 0`; `RobotFall` of -1 is clamped to 0 (`Sounds.cpp:638`) | 2.8 | 2 | 5.6 | 9 |
| `skip_dead` | The lever of a skip that is out of order: dead relay, slack clunk | CODE: a refusal of its own; now `ui_deny` | 1.2 | 2 | 2.4 | 4 |
| `exit_opens` | A way out opens or shuts, heard from afar | CODE: watch `Raid::window` | 2 | 2 | 4.0 | 7 |
| `flood_last` | The last minute: water and wind building | CODE: air layer by the clock | 22 | 1 | 22.0 | 37 |
| **Containers** (all sound like the company's case) | | | | | | |
| `open_wood` | Wooden crate, opening | read by name (`PackCues.cpp:17`), list line only | 1 | 3 | 3.0 | 5 |
| `end_wood` | Wooden crate, lid or door at its stop | same | 0.5 | 2 | 1.0 | 2 |
| `open_steel` | Stores box, cargo box, opening | read by name (`PackCues.cpp:17`), list line only | 1 | 3 | 3.0 | 5 |
| `end_steel` | Stores box, cargo box, lid or door at its stop | same | 0.5 | 2 | 1.0 | 2 |
| `open_sheet` | Lockers, cabinets, wall box, opening | read by name (`PackCues.cpp:17`), list line only | 1 | 3 | 3.0 | 5 |
| `end_sheet` | Lockers, cabinets, wall box, lid or door at its stop | same | 0.5 | 2 | 1.0 | 2 |
| `open_drawer` | Tool and chart drawers, opening | read by name (`PackCues.cpp:17`), list line only | 1 | 3 | 3.0 | 5 |
| `end_drawer` | Tool and chart drawers, lid or door at its stop | same | 0.5 | 2 | 1.0 | 2 |
| `open_drum` | Steel drum, opening | read by name (`PackCues.cpp:17`), list line only | 1 | 3 | 3.0 | 5 |
| `end_drum` | Steel drum, lid or door at its stop | same | 0.5 | 2 | 1.0 | 2 |
| `open_heavy` | Ship's safe, opening | read by name (`PackCues.cpp:17`), list line only | 1 | 3 | 3.0 | 5 |
| `end_heavy` | Ship's safe, lid or door at its stop | same | 0.5 | 2 | 1.0 | 2 |

## 8. Shopping list C: nice to have

| Name | For | Event key or hook | s a take | Takes | Seconds | Credits |
|---|---|---|---|---|---|---|
| `stove_fire` | The stove in the mess | CODE: loop at the lamp marked `stove` | 8 | 1 | 8.0 | 13 |
| `town_wind` | Canvas and halyards at the open bow, by the ramp | CODE: loop at the place `out` | 14 | 1 | 14.0 | 23 |
| `town_work` | File, plane, sweeping, pots, a crate set down: single sounds at the 18 people | CODE: by the clip in `folk[].does` | 1.2 | 8 | 9.6 | 16 |
| `town_step_wood` | Matting and planks at the stalls | CODE: surface in `StaitheView::fixedUpdate` | 0.5 | 6 | 3.0 | 5 |
| `fitting_cloth` | A coat or vest changed at the fitting stand | CODE: cue in `LookScreen` | 0.8 | 3 | 2.4 | 4 |
| `gun_level` | A gun raised a level at the upgrade table | CODE: line for `Upgrade` in `townCue` | 2 | 2 | 4.0 | 7 |
| `morale_up` | The town cheers up: small, no voices | CODE: line for `Morale` in `townCue` | 1.5 | 2 | 3.0 | 5 |
| `story_sign` | Pen on the last sheet, then the seal | CODE: cue after `story->sign` | 2 | 2 | 4.0 | 7 |
| `story_page` | Stiff ledger sheet turned | CODE: cue in `LedgerScreen`; `ledger_page` would do | 0.8 | 3 | 2.4 | 4 |
| `ending_air` | A quiet bed for each of the three endings | CODE: loop in `LedgerScreen::tell` | 22 | 3 | 66.0 | 110 |
| `skill_up` | A step gained, on the last page | CODE: cue in `RaidScene` | 0.8 | 2 | 1.6 | 3 |
| `fog_air` | Inside the fog pot's cloud; a fog bank coming in | CODE: loop / air layer | 12 | 1 | 12.0 | 20 |
| `marks_more` | Two more takes of the commonest hit marks | list line only | 0.5 | 4 | 2.0 | 3 |
| `fall_down` | More takes of `player_down` | `PlayerDown`, list line only | 1.5 | 2 | 3.0 | 5 |
| `last_rounds` | A gun close to empty: thinner click under the shot | CODE: rounds left in the `MuzzleFlash` event | 0.5 | 3 | 1.5 | 3 |

## 9. Order I would buy in

1. The free fixes, and the raid's places taken from the real map. Without that new airs play in the wrong place or not at all.
2. Mud and feet, being hit, bullets passing, rain, squall and wind.
3. Donkey, Longshore and Windlass handling, then the rest of A.
4. The nine robots, guns and warnings first, then their loops.

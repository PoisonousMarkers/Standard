# Sound, round 4: paused on 23 December, 13:50 UTC

Paused because Mark-Ryan asked for half as many jobs at once. No game file has been changed in this round and no ElevenLabs credits
were used (63,761 of 142,364 used when round 3 ended). What there is so far is this survey. All of it comes from reading the code of common base 12
(`cc55ed55`). Nothing was run or measured yet.

A build of base 12 was stopped half way; nothing is running. To go on: branch `wrackline-sound-2` from base 12 (or the newest base), and work down this list. Round 3 (`98193846`) is already in base 12.

## 1. The biggest fault: on the real map the raid's sound is tied to the old grey test map
`RaidSounds.cpp` asks `RaidGround::sites()` where things are. The grey map runs from z +28 to -414 with the sea at the low end.
On the real Flats the Barrage and the sea are at +z, and the raid starts near z = -389. So on the real map:
- the radio's reach is judged by the grey map's Pumphouse, so the start counts as past the edge: High Staithe is probably cut off from the first second
- the walk-out theme probably ends at once
- each site's own air plays by the wrong strip of z, or not at all
- the ten loudspeakers hang where the grey map had them
- (sides: ENVIRONMENTS.md puts the Barrage at +z, and the ground falls that way from +9 to -8 m. The comment in TideGround.h says the opposite; that is only the tide test's ground)
- the horns, the flood's roar and the boats' way in come from the wrong side
Fix: take places from `RaidLand` / `FlatsLand::files()` (`bounds`, `rooms`, `exits`, `lamps`), keep the grey map working for its tests, add a test that
walks all seven real sites. `rooms` have names and boxes, so halls, tunnels, holds and cellars can have their own air, reverb and gun tail.
The engine already has reverb zones (`Audio::setReverbTarget`), occlusion and buses.

## 2. The guns
All twelve shots are wired in (6 to 8 takes each). The sentence in base-12.md is about handling, which is shared:
- all twelve: hands, swap, empty click
- Gaff, Longshore, Donkey, Keelson use the Halyard's magazine and bolt; Windlass and Bollard the Scupper's; Sprat, Fid, Kedge the Bodkin's
- worst: Donkey (belt, box, cover), Longshore (bolt, also between shots), Windlass (drum), Sprat, Fid
- only a line such as `"MagazineFree:8"` in `tools/audio_list.json` is needed, no code
- my own mistake from round 3: `bollard_shot` contains a pump, but the Bollard has a cassette and fires once per pull. Take the pump layer out
- a braked or muffled barrel sounds like a plain one; falling cases are silent
| Gun | From empty: hands 0, bolt back, magazine free, in, bolt home, hands (s) |
|---|---|
| Gaff | .46 .80 1.76 2.06 2.4 |
| Sprat | - .60 1.60 1.76 2.0 |
| Fid | - .57 1.52 1.67 1.9 |
| Longshore | .65 1.14 2.50 2.92 3.4 |
| Windlass | - 1.04 2.93 3.20 3.6 |
| Donkey | .95 1.68 3.68 4.30 5.0 |
| Keelson | .63 1.11 2.43 2.84 3.3 |
| Bollard | - .81 2.28 2.49 2.8 |
| Kedge | - .51 1.36 1.50 1.7 |

## 3. Silent or wrong in a raid, by how much a player notices
1. Being hit from more than 30 m is silent: `PlayerHit` is played where the shooter stands (Sim.cpp:547) and ends at 30 m. Play it at the listener. Bullet, rail, blast, ram and fall share 3 takes; a used-up vest is only text.
2. The Bulwark's rail also plays the Drover's gun (Bulwark.cpp:220 sends RobotMuzzle 6, which falls back).
3. Rain, squall and wind have no sound. `skyLook(clock)` has rain, wind, wet.
4. Bullets passing close are silent (Sim::stepBullets, no event).
5. Rockets: `locker_blast` has 2 takes for up to 18 bursts; heavy Gantry missiles sound like the Locker's; no flight sound.
6. Heavy pieces land silently; a small plate and a turret tear off alike.
7. The Gantry has no notice of its own (uses the Drover's), falls like a Picker, its beam has no start or end, rising is silent.
8. Metal steps and hits never play: `groundAt` never says metal. 12 recordings wait. Landing, sliding and rolling ignore the ground.
9. Stim sounds like the bandage although `stim` is recorded. Cloth and gear are silent (keep breath out: Mark-Ryan found it annoying).
10. A Lark losing a fan, hurt machines, sparks and burning wrecks are silent. `part_break` (3 takes) is every part on every machine.
11. Cabinets, crates, drawers and lost bags open like the company's case. Refusals such as "No bandages left" are text only.
12. Flood warning under 60 s, exits opening and closing, an idle bell buoy, the fog cloud: no sound.
13. Town: raising a gun's level or buying the upgrade table only clicks (TownSounds.cpp:63).
14. One take only: `halyard_mag_seat`, `halyard_bolt_back`, `limpet_tick`, `player_down`, every hit marker.

## 4. References, as targets to measure against
- Shots: own tail for open flats, small room, tunnel and hall, chosen by the place (Modern Warfare, The Outer Worlds, Scars Above). Onset to peak under 3 ms. Vary tone rather than volume. Sustained fire gets a little duller (Helldivers 2).
- Machines: a different pattern for roaming, searching and fighting, heard before they are seen (ARC Raiders); one clear call at each step up (Hunt). Warnings stay tonal and nearly the same every time (Overwatch, Saros).
- Places: each part of the map has its own air and reverb (Warzone). Loops of unrelated length, such as 23, 29 and 37 s, plus small sounds at random times.
- Concrete rings much longer low than high. Starting values of my own, without a source: small room 0.6 to 1.2 s, tunnel 2 to 3.5 s, hall 3 to 5 s, steel hull 1.5 to 3 s.
- Whole mix about -24 LUFS plus or minus 2 over 30 minutes, true peak at most -1 dBTP (sources differ by a dB or so). Radio at least 15 LU over ambience and 10 over music (Salford).
- No published figures were found for ducking, mechanism levels or occlusion; those stay my own choices, to be marked as such.
- ElevenLabs: name the model `eleven_text_to_sound_v3`; prompts up to 450 characters; make crack, body, mechanism and tail apart.

## 5. Order of work
1. Real map: places, radio, speakers, horns, boats, rooms with reverb and gun tails, with tests. 2. Items 1 to 4 of section 3. 3. Reloads and handling for the nine guns.
4. Rain, wind and the air of each place. 5. The Gantry, rockets, pieces, metal, cases. 6. The rest. 7. Whole raid on the real map as a mix, a fresh critic, second pass, sound board, hand-over.

# The sound of a full WRACKLINE run

Branch `wrackline-sound`, tip `98193846`, in `wrackline-sound.bundle`. It sits on the demo's base 7 (`9de83617`), holds the whole robot-loot branch (`1e361591`) and needs only `4329fd5`. Nothing was pushed, and nothing was started on the PC. Older rounds are described further down.

Listen: (private page, not reachable) (private to you). The three rifles and every "before" and "now" are at the top.

**Known fault, found on 23 December after round 3:** the raid's radio, site air, loudspeakers, horns and boats take their places from the old grey test map. On the real map of the game they are at the wrong places or silent. The whole-raid mixes in this report were all made on the grey map. The survey and the plan are in `round-4/pause-note.md`.

## Round 3, 23 December: your sound review

| You said | Now |
|---|---|
| "the breathing is annoying" | Breathing is gone from the game, also from the sounds of being hurt and of falling. The heartbeat at low health stays |
| "the robots sounds didnt sound very futur robotoy" | 54 new sounds: electronic voices, energy weapons, engines that hum. Each kind has its own pitch, from the Bulwark at about 80 Hz to the Lark at about 1,700 Hz. A calm robot now talks to itself every 7 to 16 seconds, never two at once, and each kind powers down in its own way |
| "and the shooting sounds are also bad" | Every gun is now built from a crack, a body, a deep thump and its own mechanism |

**What was wrong with the guns, by measurement.** The old Halyard had almost nothing below 120 Hz (-26 dB; now -4 dB), started 10 to 24 ms late in two of its eight takes, and five takes had a second bang inside them only 3 to 7 dB below the first. In a burst that sounded like different guns. Now every shot starts within a millisecond, has one bang, and its takes differ only a little.

**The rifle is settled: Mark-Ryan chose A, heavy, on 23 December.** The three directions for the Halyard were: A heavy (in the game now, and the model for all twelve), B sharp and dry, C magnetic. The recipes of B and C are in `work/gun_directions.json`, so changing over takes minutes and no credits.

Also new, for the robot-loot branch: a case that opens in one second, prying a wreck open, a light tick for each thing that turns up, and a shimmer for a robot core. The radio line about cases lost its sentence "Takes three seconds", which was cut out of the old recording.

**Checked:** all 785 unit tests that ran pass (5 are always skipped), as do the self-tests of the yard, the raid, the loot yard, storage, home and the whole game. A whole raid was mixed again: peak 0.89, no clipping. New tests check that each gun hits at once and only once, that no two robots talk together, and that a core sounds different. **Not checked:** nobody has listened to any of it, and Windows was not tried.

**Weak spots by measurement:** the Bulwark's engine and warning are very deep and may be faint on small speakers, some Bulwark and Locker sounds far off are mostly noise, and the Picker's legs are more hiss than tone.

**Files changed besides the recordings:** `Soundscape.cpp/.h` (no breath, robots talking), `PackCues.cpp` (three sound names), `tools/import_audio.py` (layers, pitch slides), `tools/audio_list.json`, `README.md`, and the tests `test_recordings`, `test_soundscape`, `test_pack_cues`.

**For the full-run thread:** the shots of the nine new guns are named and tied to their numbers already, `MuzzleFlash:3` to `MuzzleFlash:11`: `gaff_shot`, `sprat_shot`, `fid_shot`, `longshore_shot`, `windlass_shot`, `donkey_shot`, `keelson_shot`, `bollard_shot`, `kedge_shot`. The Gantry has new `gantry_idle`, `gantry_hostile`, `gantry_ring` and `gantry_beam` under the same names.

**Credits:** 1,030 for this round. 63,761 of 142,364 are used.

**Placeholders:** how often robots talk, and all loudnesses.

**Questions for Mark-Ryan**

1. Is the robots' talking on patrol right, too much or too little?

## Round 2, 23 December: near and far, more takes, even loudness

One commit, `0308a23e`, answers the scoring of commit `8d47db0` (sound 4.5 of 10).

| Point in the scoring | Now |
|---|---|
| 17 events without a recording | Already fixed in `d3215bd`: every event has one, and a test checks it |
| No middle and far versions | The Drover's and Lark's guns, the Bulwark's mortar and rail, the Locker's rockets and all blasts have three versions. The engines of the Bulwark and the Locker have two |
| Takes of one sound differ in loudness | At most 1.6 dB apart in the loudest tenth of a second, weighted as an ear hears it (ITU-R BS.1770). A test holds this under 2.5 dB |
| Few takes of what repeats most | 8 takes each for the Halyard, the Bodkin and steps on silt, water and metal; 7 for the Scupper and the Drover; 5 for the Lark |
| Peaks over full scale | None. The highest is about -0.45 dBFS after encoding, and a test holds that |

How it works: a sound names its middle and far recording and two distances. Up close only the near one plays, past the second distance only the far one, and between them they fade over at the same total loudness. The far ones carry further than the near ones do, because a Drover at 95 m was lost under the wind at first. The middle ones are made from the near ones by calculation. The distances and loudnesses are placeholders in `tools/audio_list.json` and `Sounds.cpp`.

- **Your own guns have no far version**, because you play alone and never hear them from afar.
- **The scoring's figure for evenness still shows larger differences** (10.5 dB for the Lark). It takes the average of a sound's fading tail, so a short take and a long one differ even when they are as loud as each other.
- One faulty take (a 43 Hz rumble in the Drover's louvre) and three doubtful ones of the machines' guns were taken out or left out.
- All 736 unit tests and the yard and raid self-tests pass; the storage and home self-tests passed just before the last change to the loudness of far sounds. The whole raid was mixed again: peak 0.89, no clipping. Still, nobody has listened to it.
- Files changed: `SoundBank`, `Sounds`, `Soundscape`, a comment in `RaidSounds.cpp`, `tools/import_audio.py`, `tools/audio_list.json`, two test files, and the recordings. No other game code.
- **Credits:** about 200. 62,731 of 142,364 are used.

## 1. What plays now

**221 of 244 sounds play in the game** (205 of 228 before round 2, 95 of 210 at first). The other 23 wait: 9 for the Gantry, 5 for the line gun and zip line, 3 for guns that don't exist, 3 for floors of silt or metal, and one each for the stim, the limpet's long fuse and the radio's word on the Bulwark (it lives past the radio's reach).

| Where | What you hear |
|---|---|
| Setting out | the walk-out theme, until a machine is in sight within 60 m, and High Staithe on the radio |
| Raid | each site's own air, indoors and under water; ebb, slack and flood; the horns at 13:00, 20:00 and 24:00 with a radio warning; water at your feet |
| Ways out | skip (call, winch, arrival), boat (bell, engine from the sea, boatman), hatch, gate |
| Radio | news of the tide, sealed cases, small talk; it breaks off past Pumphouse Nine and comes back on the way home |
| Loudspeakers | ten company announcements, once each in a raid |
| Machines | the Locker's engine, warning, rockets and reload; a Lark falling; rams; a rail shot passing you |
| Hands | loot by kind, cases, pack, gun parts by place, gadgets, every step of the new reload; shots ring differently in a room |
| Town | a room sound for each page, coins, ledger, building, upgrades, all buttons |
| Home again | a radio line that fits how it went, and the band after a good return |

**Credits before round 2:** 134 for 18 new sounds.

## 2. The mix over a whole raid

A raid of 25 minutes was run without a picture, from the first step to the Outfall and back until the sea came, with shooting. Its sound was measured second by second.

- Nothing clips. The loudest peak is 0.89 of full scale.
- The horns stand about 11 to 13 dB above the air around them. Radio lines stand 6 to 11 dB above it when nobody is shooting.
- **Found and fixed:** the walk-out theme began with 15 seconds of near silence. Radio lines were lost under gunfire, so they now wait up to 8 seconds for a lull; a horn's warning does not wait. The ebb, the flood and the loudspeakers were too quiet.

## 3. What was tested

- All unit tests passed on the demo's base 2. On base 4 the 326 sound, raid, pack, town, home and storage tests passed, and so did the yard, raid, storage and home self-tests. After the last change, which was only the theme's start, the recording tests were run again and passed.
- **Not tested:** nobody has listened to it, on Windows or anywhere else. Everything above is measurement. The town and raid in one go could not be tried, because that loop is still being joined.
- Two crashes during the work went away after a rebuild and did not return. I think it was stale object files, but I did not prove it. Make a clean build before packaging.

## 4. Files

New: `src/RaidSounds.*`, `src/TownSounds.*`, `src/UiSounds.*`, `src/PackCues.*`, `tests/test_raid_sounds.cpp`, `tests/test_town_sounds.cpp`, `tests/test_pack_cues.cpp`, and 40 recordings.

Small hooks: `RaidScene` (5 calls and `soundPlace()`), `HomeScene` and `StorageScene` (4 calls each), `YardScene`, `PackScene`, `PackScreen`, `HomeScreen`, `StorageScreen`, `GunBench`, `Menu`. Larger changes in the sound code itself: `Soundscape`, `Radio`, `Sounds`.

`work/test_zz_wholeraid.cpp` and `work/margin.py` make and measure the whole raid again. They are not part of the game.

## 5. Placeholders and questions for Ryan

Every number is a placeholder and stands at the top of `RaidSounds.cpp`, `TownSounds.cpp` or `PackCues.h`.

1. **A good return, for the band:** settled on 23 December. It stays at four finds or more.
2. **Where do the loudspeakers hang?** The design has the texts and no places, so each hangs where its text fits. a) Keep. b) Tell me where.
3. **Music in the town?** a) None, as now. b) A quiet piece for the hall.
4. **What should bare ground sound like?** The game can't tell silt or metal from concrete yet, so dry steps are all concrete. a) Leave it. b) Mark the floors, and the finished sounds play.
5. **Narration** is still as it was: radio, boatman and announcements, and no storyteller.

Known limits: a raid that is resumed after closing the game may repeat an announcement or a radio line. Going down with no pack to find gets the line for coming home with nothing.

---

# First delivery, 22 December: the recordings

Branch `wrackline-audio`, on top of the v3 demo `4329fd5`. Four commits, handed over as `wrackline-audio.bundle`. Nothing was pushed or merged.

Listen to everything: (private page, not reachable) (private to you). It has every sound, line and piece of music, and three recordings taken from the running game. Press Redo on what is wrong and copy the list back.

## 1. What works, and how to try it

210 sounds were made with ElevenLabs: 166 effects and ambiences, 42 voice lines and 2 pieces of music. They are 393 files, because most effects have several versions. They add 15 MB to the game.

**95 of the 210 play in the game now.** The other 115 are made, levelled and tested, and wait for a feature that is not in the v3 demo.

In the game now:

- Every synthesised sound that existed now has a recording at the same loudness: guns, reloads, hits, breaking parts, steps, swimming, bandages, machine warnings. If a recording is missing, the old one plays.
- Shots have an echo that rolls over the flats.
- Machines have an engine or a rotor that rises with their speed. You hear a Drover's louvres open and shut, a Bulwark vent, and its shell coming down.
- You breathe hard when tired, and hear your heart under 30% health.
- The flats have wind, creaking metal and birds.
- High Staithe calls on the radio when you start, the first time each of three machines sees you (Drover, Lark, Bulwark), and when you are hurt and have a bandage left. Each call comes once.
- The walk-out theme plays on the main menu. There is no music in play.

Made and waiting:

| For | Sounds |
|---|---|
| Tide and raid | horns, rising water, flood, skip winch, buoy bell, boat, hatches, Outfall and Lightship air, 5 boatman lines, most radio lines |
| Locker and Gantry | their engines, warnings, attacks, damage |
| Guns to come | Sprat, Longshore, Donkey, fitting a mod |
| Loot and pack | case, items, pack, stim |
| Gadgets | bell decoy, fog pot, limpet, line gun, zip line |
| Town | room air, workshop, coins, ledger, menu clicks |
| Story | 10 machine logs |
| A good return | the brass band |

To play one from code: `bank.find("horn_1300")`, or `radio.say("radio_horn_1300")` for a line. `radio.setInReach(false)` cuts the radio off past Pumphouse Nine.

**To try it:** in a clone that has `4329fd5`, run `git fetch wrackline-audio.bundle wrackline-audio:wrackline-audio`, check it out and build as usual. `--area 4` is the mixed arena and `--area 5` the Bulwark ground.

**To change a sound:** `tools/audio_list.json` holds the prompt, the kept takes and the loudness of each one. Put new takes in `elevenlabs/<name>/` and run `tools/import_audio.py`. All 721 takes are kept beside this report, so another version can be chosen without paying again.

**Credits:** about 9,460 used. About 80,000 of 142,364 were left on 22 December.

## 2. What was tested

**Automatically**
- All 120 tests pass. 13 of them are new: which sound plays when, radio order and reach, loops, and that every file on the list exists, loads and has a clean start and end. After the last change, which was one radio line, only the recording tests were run again. They pass.
- The game's own self-test passes with the recordings in.
- Voice lines: an offline speech recogniser had to pick each clip's line out of all 42. It got 41. The other one ended in a whisper too quiet for a radio, so it was made again and is now recognised.

**In the engine**
- The game ran without a window on Linux with its sound written to a file: the self-test, the arena, the Bulwark ground and the menu. The loudest peak is 0.89 of full scale, so nothing clips.

**Not tested**
- **Nobody has listened to any of it.** Takes were chosen by measuring them: start, length, clipping, second sounds, pace. A take can pass and still sound wrong, and that is most likely for the odd ones (louvres, picker, tearing metal, birds).
- Windows, headphones, and how the balance feels while playing.
- Whether the voices have the right accent, age and character.

## 3. Files changed

New: `src/SoundBank.*`, `src/Soundscape.*`, `src/Radio.*`, `tests/test_soundscape.cpp`, `tests/test_recordings.cpp`, `tools/audio_list.json`, `tools/import_audio.py`, `assets/audio/`.

| Existing file | Change |
|---|---|
| `src/Sounds.h/.cpp` | recordings are used in place of the synthesised sounds, the echo on shots, a second sound for a big splash |
| `src/YardScene.h/.cpp` | 9 lines: loads the recordings, updates the soundscape every frame, stops it on exit |
| `README.md` | the Sound section |

**Dependencies:** none new in the game. The import tool needs Python 3, numpy, ffmpeg and oggenc.

**When the branches come together:** `Sounds.*` and `YardScene.*` are also changed by the reload, Locker and noise tasks. Their new sounds play as they are, synthesised, until a line under `events` in `audio_list.json` names a recording. Machine hearing is untouched: this branch only plays sound.

## 4. Placeholders and questions for Ryan

Placeholders: all lines and all three voices, the menu theme, the breathing and heartbeat limits, and how often gusts and birds are heard.

1. **Who narrates?** The design document has machine logs and short radio calls, and no storyteller, so that is what was made. a) Keep it so. b) Add a storyteller outside raids, for example over the walk out. c) A storyteller in raids too, which changes the design document.
2. **Are the voices right?** High Staithe is Ellen (London), the boatman Ciarán O'Connor (Devon), the logs Rebecca (clear, flat). a) Keep. b) Change one or more. One new take of every line costs about 1,600 credits.
3. **Are the lines right?** a) Keep. b) Send me the changes, line by line. c) You write them.
4. **Should the theme stay on the main menu?** It was meant for the walk out, which does not exist yet. a) Until the walk out exists. b) For good. c) Take it off now.
5. **What counts as a good return, for the band?** a) Any return with loot. b) Over a set value. c) Only a big find.
6. **How much should the radio talk?** a) Each call once each time you start, as now. b) Also when a machine comes back. c) Only the horns and the greeting.

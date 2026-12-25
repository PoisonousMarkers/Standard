# A raid from start to end: exits, loss and saving

Branch `wrackline-raid`, one commit (`1bc7f7a`) on top of the v3 demo `4329fd5`. Nothing was pushed or merged.
Without `--raid` the game behaves as before.

## 1. What works, and how to try it

Get the v3 demo from its two bundles first (see the shared brief), then:

```sh
git fetch wrackline-raid.bundle wrackline-raid:wrackline-raid
git checkout wrackline-raid
# build the target "wrackline" as usual, then
wrackline --raid
```

You get a grey test ground: seven steps down from the shore, at the heights of the seven sites, with the tide over them. E (X on a pad) uses things. T skips one minute ahead and K takes 50 health, only for trying things out. Nothing can be shot here yet.

- **The clock.** 25:00, with the four phases and the three horns. The water follows it.
- **Causeway gate.** Open until 22:21, when the water reaches it.
- **Skips.** Three pylons, 4:00 to 20:00. The car comes after 40 seconds, each pylon works once, and the winch is heard from 120 m.
- **Boats.** Three buoys, each once the water there is 2 m deep. The boat comes after 45 seconds, is heard from 200 m, and the last one leaves at 24:30.
- **Service hatch.** Any time, and it uses up a hatch key. A key lies at Pumphouse Nine.
- **Going down.** You lose what you carried except the dry pouch. On Fair Tide the pack lies on the wrack line in the next raid, with a marker, and is gone after that.
- **At 25:00** the sea takes what you carry.
- **Free kit.** Always on the start page: Bodkin, 24 rounds, one bandage, small pack.
- **Three difficulties**, chosen on the start page.
- **Quit and go on.** Esc pauses, and the tide stops with it. Quitting saves, and the start page offers to go on where you were. It also saves once a minute in case the game is killed.
- **A last page** says how you got out or went down, what came home and what was lost.

Every number is in `assets/data/raid.json`. It is read when the game starts.

## 2. What was checked

**Tested automatically**
- All 206 test cases of the game ran and gave the expected result. 99 of them are new.
- One of the 99 is marked as *expected to fail*, because it shows a real gap: **the difficulty does not change how fast a Lark or a Picker notices you.** Their notice times are written in `Lark.cpp` and `Picker.cpp`, which I left to the demo task.
- To see if the rules tests catch mistakes, 21 faults were put into the code on purpose. All were caught in the end.
- A raid saved and resumed while standing still with full stamina goes on exactly as the one that was never stopped, with the stand-in machines. While swimming it was within 2 mm.
- A run of real key presses in the engine (`--raid --selftest`) passes: all four exits, going down, fetching the pack, quitting, resuming, a damaged file and a file that can't be written. It puts the player next to each exit instead of walking there. The demo's own run passes too.

**Seen in the engine:** still pictures of the start page, the exits, the lost pack and the last pages, on a software renderer.

**Not tested**
- Nobody has played it.
- Mouse look, a gamepad, and pausing when the window loses focus.
- A real graphics card, frame rate, and a Windows build.
- Real robots in a saved raid. See the next section.

## 3. Files changed outside my own, and what it depends on

New files: `Raid`, `RaidRules`, `RaidParts`, `RaidSave`, `RaidSim`, `RaidGround`, `RaidMachines`, `RaidScene` and `RaidHud` in `src/`, `raid.json`, and four files in `tests/`.

| Existing file | Change |
|---|---|
| `src/main.cpp` | options `--raid` and `--raid-shot N`; a raid keeps its own save folder and has no slider panel |
| `CMakeLists.txt` | the raid's self-test |
| `README.md` | a section on all this |

I tried a merge with Loot and Gun mods in a throwaway copy. The only conflicts are in `main.cpp` (both), and in `README.md` and `CMakeLists.txt` (Loot). In `main.cpp` with Loot, both sides only add lines in the same places, so both can stay. I did not build the merged result.

**What is still a stand-in**
- **Tide:** the real one has to give the height at a time and the time a height is reached (`RaidTide`).
- **Loot:** the pack has to fill `Carried`. Two things are missing on its side: hatch keys, guns, ammunition and bandages are not items yet, and the pack has to know what you set out with, what you found and what is free kit.
- **Machines:** two simple ones walk a round, see, hear and shoot.

**What saving real robots and the player still needs (demo task)**
- `Robot`: save and load for health and broken parts, mood and what it last saw, its place on its route, its timers, turret and chassis, and what has come off a wreck.
- `PlayerMotor`: stamina, speed and the move you are in. Now you come back standing where you last stood, with full stamina, so quitting in mid-fall cancels the fall.
- `GunRack`: rounds in each magazine, a reload under way, and spare rounds, which it does not count at all.
- `Sim`: the bandage in use, shots in the air, its random numbers, and what was picked up.
- `Lark` and `Picker`: notice times as tuning numbers.

There are no sounds yet for the horns, the winch or the boat's bell. The noises are there as events with their distance.

## 4. Placeholders

All but the last two lines are in `raid.json`.

- The car and the boat wait 20 seconds for you.
- The winch is heard every 4 seconds while it runs.
- You can use things from 2.5 m, and are in the car or boat within 1.8 m of its middle.
- The wrack line is at +7 m, the top of the tide.
- The game saves every 60 seconds.
- At 25:00 the pack can still be found in the next raid (question 1).
- The ground, the loot on it, your "own things", the two machines and where the hatch is.
- With no map yet, the lost pack is marked on screen by direction, distance and a beam.

## 5. Questions for Ryan

The first option is how it works now.

1. **What does the sea do with your things at 25:00?**
   a) It counts as going down, so the pack lies on the wrack line next raid. b) It takes them for good.
2. **Where is the wrack line?**
   a) At the top of the tide, close to the start, so fetching the pack is easy. b) Further along the shore. c) Lower down, where you went down.
3. **How long does a skip or a boat wait for you?**
   a) 20 seconds. b) Shorter, so you must stand ready. c) Until you get in.
4. **When is the last boat?**
   a) It leaves at 24:30, so the last ring is at 23:45. b) The last ring is at 24:15, and the boat comes just as the raid ends.
5. **Can you ring again for a boat you missed?**
   a) Yes. b) No, once for each buoy, like the skips.
6. **What if you call a skip just before 20:00?**
   a) It still comes. b) It must have left by 20:00.
7. **Does a pylon work under water?** Keelyard floods at about 16:19 and the skips run to 20:00.
   a) Yes. b) No, so Keelyard's skip ends when it floods.
8. **Do the exit times stretch with a longer or shorter raid?** Calm is 32 minutes, Spring is 20.
   a) Yes, with the tide; the 40 and 45 second waits stay. b) No, the clock times stay.
9. **Do you keep the free kit if you bring it home?**
   a) No, it is handed back. b) Yes, so you can collect Bodkins.
10. **Where are the service hatches, and do they open under water?**
    a) One at Settling Ponds, and yes. b) One in each site. c) Only while dry.
11. **Does the difficulty change damage from falls?**
    a) Yes, all damage. b) No, only what machines do.
12. **You go down again before fetching the first pack. What happens?**
    a) The new pack replaces it. b) Both lie there.

# Noise and gadgets

Nobody has played or heard this yet. Everything new is off unless the game starts with `--gadgets`. Nothing was pushed, and nothing on the PC was touched.

## 1. What works and how to try it

- **Noise.** Every sound now goes through one system: shots, steps by pace, the bell, broken things, the limpet's blast, and long sounds such as a winch. Each has its own distance.
- **Curious machines.** They turn, go and look, and give up after 8 seconds (GDD). A bell or broken thing holds them for as long as it lasts.
- **Distract.** Cut a hanging cable or tip a crate, and the nearest machine in earshot goes to look. The yard has seven: one cable and two crates in the Drover pen, two of each in the arena.
- **Escalate.** After 30 seconds of fighting, the nearest Bulwark within 30 m comes. It stops at the edge of its own ground.
- **Decoy bell.** Rings for 12 seconds. Machines go to it before you, unless they can see you.
- **Fog pot.** A cloud 6 m across for 15 seconds. It blocks a machine's sight, the Bulwark's line and a Lark's dive.
- **Limpet charge.** Does 150 to one plate after 2 seconds.

To try it, build the branch in `noise-gadgets.bundle` and run `wrackline --gadgets`. It sits on the version 3 demo, commit `4329fd5`, which you need to have already.

| | Keyboard | Gamepad |
|---|---|---|
| Choose | 4 bell, 5 fog pot, 6 limpet | D-pad left |
| Throw or place | hold the number, let go | hold D-pad right, let go |
| Put it away | R or a gun key | tap X, or change gun |
| Cut a cable, tip a crate | E | hold X |

## 2. What was tested

**Automatically**
- All 185 test cases pass, 78 of them new. In the last full run 184 passed. The other one expected the old behaviour of a Bulwark that hears shots, so I corrected the test and ran it again alone.
- Two runs of the real game with simulated key presses pass on the final code: 18 checks without `--gadgets`, 28 with it.
- Without `--gadgets`, the machines behaved exactly as before in 18 comparison runs. Those were made before the last fixes. On the final code, one demo picture matches the old build except for a single pixel.
- A separate review ran 48,000 random game steps with a memory checker and found no fault. It also found 8 mistakes, now fixed. The random run was not repeated after the fixes.

**Seen in the engine, as still pictures:** the bell's throw, fog from outside and inside, a limpet on a Drover, a crate and a cable. The pictures are in this folder.

**Not tested**
- How it feels, and how any of the sounds sound.
- A real gamepad.
- How much the fog costs on a real graphics card. One cloud is about 100 soft puffs.
- Putting a gadget away when you switch to another window.

**Known gaps**
- Nothing is shown in the figure's hand while you aim a throw.
- A throw over the yard's outer wall is lost.

## 3. Files changed, and what it depends on

New files are `Noise.h`, `Hearing`, `Smoke`, `Gadgets`, `Distractions`, `GadgetView` and `GadgetTuning`, with `gadgets.json` and four test files.

**Hooks in the shared robots code.** `Drover.cpp` and `Bulwark.cpp` are unchanged.

| File | Change |
|---|---|
| `Robots.h` | `Noise` moved to its own file. Nine new effect names. `inSmoke`, `attend`, `hears` and one flag |
| `Robots.cpp` | Sight also asks about smoke. The flag is cleared each step |
| `Lark.cpp` | Calls off a dive it has only warned of if smoke hides you |
| `Picker.cpp` | Stays with a sound that is still going on |

**Other files changed**

| File | Change |
|---|---|
| `Sim` | Owns the new parts, passes noises on, handles the limpet's damage |
| `YardScene` | Keys, staged pictures 17 to 22, self-test, display |
| `Hud`, `Menu`, `Effects`, `Sounds`, `Yard.h` | Counts and hints, controls list, effects, sounds, fog texture |
| `Tuning`, `main.cpp`, `README.md` | The new file of numbers and the `--gadgets` option |
| `test_sim.cpp`, `test_guns.cpp` | The new file's name in a list |

**For the other tasks**
- **Locker:** `context.inSmoke(from, to)` answers "is this line of sight blocked by smoke?"
- **Raid and Loot:** `sim.hearing().start(Sound::Winch, at)` runs a long sound, and `stop(id)` ends it. `SupplyCase` and `BellBuoy` work the same way. Neither task uses this yet. Loot's own `makeNoise` should call it.
- **Loot:** `gadgets().give(gadget, count)` adds to the counts, which are a stand-in until gadgets are items. Loot also uses E and hold X, so one place should decide what E does.
- **Gun mods:** the bench page uses D-pad left too. Its changed gun distances should go into the shared noise system.

**Joining the branches.** I tried each one against mine in a scratch copy. Raid and Tide join without conflicts. Loot conflicts in 2 files, Gun mods in 3 and Locker in 8, mostly `Sim`, `YardScene` and `Tuning`. I have not resolved these. I did not try the demo's newer work.

**For the demo thread**
- A Lark that hears a shot turns curious and forgets it in the same step. My rules cover this only with `--gadgets`. The fix is `m_unseen = 0.0f` when it hears the shot.
- A Bulwark can never be made deaf, because it has no mast part set.

## 4. Placeholders and questions

From the GDD: winch 120 m for 40 s, supply case 15 m for 3 s, bell buoy 200 m for 45 s, and the gadget numbers in section 1.

**My placeholders**, nearly all in `gadgets.json`, which can be changed while the game runs:

| What | Value |
|---|---|
| Heard from: bell, broken thing, limpet blast | 60 m, 60 m, 100 m |
| Longest a machine spends on a broken thing | 40 s |
| Bell works on a fighting machine after it loses sight of you for | 1 s |
| Long fight: length, pause that ends it, heavies, their distance | 30 s, 10 s, 1, 30 m |
| Fog: time to grow, how far one can see into it | 0.8 s, 1.5 m |
| Limpet reach | 2 m |
| Throw: speed, upward angle, bounce, hands busy | 16 m/s, 10°, 0.35, 0.35 s |
| Carried at the start, and at most | 2 of each, 3 of each |
| In the code: reach for a cable or crate, hold time for X | 1.8 m, 0.35 s |

**Questions for Ryan.** The first option is what the game does now.

*These change how it plays most:*
1. **Do walls and water muffle sound for machines?** a) No. b) Walls shorten the distance. c) Both do.
2. **Does a decoy bell pull a machine that is fighting you?** a) Only after it loses sight of you for a second. b) Always. c) Never.
3. **Does one shot bring every machine in earshot?** a) Yes. b) Only the nearest one or two.
4. **What is a long fight, and what comes?** a) 30 seconds, one Bulwark. b) Longer. c) More machines each time.
5. **How far may a machine leave its own ground?** a) To the edge. b) As far as the sound. c) A set distance.
6. **How do gadgets share your slots?** The GDD says "Two guns, one tool and three quick slots". a) Gadgets have their own keys and counts. b) Each takes a quick slot, beside bandages.

*These are details:*

7. **Is the fog 6 m across, or 6 m from the middle?** a) Across. b) From the middle, twice as wide.
8. **What does a Bulwark do when fog hides you?** a) It keeps its rail aimed at your last place, and lobs shells there after 4 seconds. b) It gives up the shot.
9. **Can a limpet go on a weak point?** a) Yes, at the usual 2.5 times, so 375. b) Yes, at 150. c) Plates only.
10. **Can you throw a limpet, and can its blast hurt you?** a) Neither. b) Thrown too. c) It can hurt you.
11. **Do Larks and Pickers hear steps?** a) No, only shots and one-off sounds. b) Yes, like the Drover.
12. **How far should a curious machine get?** At 2 m/s for 8 seconds it covers about 14 m, so it often turns back before it arrives. a) Keep that. b) The time starts when it arrives.
13. **Should breaking something with a loud gun distract?** a) Mostly no, because they hear the shot. b) Yes, the broken thing wins.
14. **Are the keys right?** a) 4, 5, 6 and E. b) One gadget key and a wheel.

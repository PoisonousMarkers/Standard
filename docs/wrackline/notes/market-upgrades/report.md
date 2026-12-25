# Market and upgrades for WRACKLINE

22 December 2026. Branch `wrackline-market`, commit `9df2ee3`, built on the loot thread's `a78dc4d`. Nothing was pushed, and nothing was opened on the PC. Nobody has played it yet.

**In short:** trading, contracts, workshop upgrades, drawings and building work in one screen, with the storage as its first page. The design's target of something new every two raids is only partly met. A simulated usual player gets 1.1 new things per two raids on average, but in one pair of raids out of three nothing new comes.

"CPU market" was read as traders run by the game, with prices the game sets. There are no other players and nothing is online.

## 1. What works, and how to try it

Get the v3 demo from its two bundles first (see the shared brief). This bundle already holds the loot thread's work.

```
git fetch wrackline-market.bundle wrackline-market:wrackline-market
git checkout wrackline-market
cmake --preset ninja-render && cmake --build build/render --target wrackline
build/render/bin/wrackline --home
```

| Page | What you do there |
|---|---|
| Storage | The loot thread's storage: sort, compare, and choose what to take |
| Trade | Three traders. Each buys only their own kinds of things. A price falls as you sell more of the same, and recovers over the next raids |
| Contracts | Three requests from the town at a time. They pay chits and raise morale |
| Workshops | Five workshops with three levels each, with what the next level brings and costs |
| Build | Rounds, guns, gear and gun mods. A weapon drawing teaches one mod for good, and you choose which |

- **Go out** is a raid nobody plays. The game opens real cases, breaks machines and fills your pack within its limits. Two in three come home. It takes a second, so you can try the whole loop quickly.
- **F9** gives you some of everything and 500 chits. **F8** starts over.
- Mouse, keyboard and gamepad each have a way to do everything. The keys are in the README.
- Every change is saved. A broken or missing part of the save is refused and your file stays as it is.
- Prices are in `market.json`, workshops and recipes in `workshop.json`. Both apply while the game runs.

**No effect in a raid yet:** the levels carry numbers such as boat wait, line length and forecast, but no raid reads them. The raid code can ask for them with `town.number("Boat Wait", 45)`.

## 2. What was checked

**Tested automatically, all on `9df2ee3`:**
- The whole suite: 304 of 304 cases pass, 77 of them new here.
- All four self-tests pass: the demo, `--loot`, `--storage` and the new `--home`. The last one presses real keys to pack a gun, buy, upgrade, build, go out and come back, then restarts and finds everything again.
- The tests include 20,000 random actions with every coin and item accounted for, and a check that buying, building and selling never makes money from nothing.

**Seen in the engine (software graphics on Linux):** every page as a still picture at 1600x900, 1280x720, 1024x768 and 3440x1440. The Storage page was looked at again after its layout fix; the other pages did not change.

**Reviewed:** an independent review found 8 faults, all fixed. One of them: after the last contract, one Enter too many started a raid.

**Not tested:** Windows, a real gamepad, sound (there is none on these pages), and whether any of it is fun.

**Fixed since the first version:** the gun numbers on the Storage page ran out of their panel on very wide screens.

## 3. Do the numbers reach the target?

`wrackline_market_sim` played 80 raids for 200 players of each kind. The full output is in `simulation.txt`.

| Over the story's 65 raids | Slow | Usual | Very good |
|---|---|---|---|
| Raids that come home | 50% | 67% | 85% |
| New things per two raids | 0.85 | 1.12 | 1.20 |
| Pairs of raids with something new | 56% | 66% | 54% |
| Longest wait in the first 50 raids, median | 7 raids | 5 raids | 10 raids |
| All levels and first builds done, median | after raid 80 | raid 62 | raid 35 |

- There are 39 new things in all: 13 levels, 16 drawings to learn and 10 first builds. That is enough on average. The trouble is that they come in bunches.
- Changing prices alone did not get the usual wait below 5 raids. About 250 variations were tried.
- **Ledger pages would help most.** They aren't placed in the world yet, so they aren't counted. With a 20% chance of a page on each successful raid, the usual wait falls to 4 raids and 73% of pairs have something new.
- A very good player runs out of new things halfway through. Holding back higher levels until a certain raid moved that from raid 35 to about 50.

How much a raid brings home is a guess, because nobody has measured one: two sites, four cases and about four machines. The simulated player's habits are a guess too.

## 4. Files changed outside my own

| File | Change |
|---|---|
| `src/main.cpp` | `--home` and `--home-shot N` |
| `CMakeLists.txt` | The self-test and the simulator |
| `README.md` | A section on `--home` |

New: `TownData`, `Town`, `HomeScreen`, `HomeScene`, `PretendRaid`, `tools/market_sim.cpp`, the two data files and three test files.

**Depends on:** the loot thread's `Home`, `HomeFile`, `StorageScreen`, `Items`, `Pack` and `Loot`.

**For whoever joins it to the real raid:** `HomeScreen` calls `goOut`. Use `home.setOut()`, play the raid, then `home.comeBack(...)` and `town.raidOver()`, and save. Add `townSection(town, seed)` to the home file.

**Found in the engine, not fixed:** `PhysicsWorld.cpp` can crash if the last physics world closes on one thread while another opens one. The game doesn't do this today.

## 5. Questions for Ryan

Every price, cost, stock and contract is a placeholder. In each question, a) is how it works now.

**These change how the game feels:**

1. **How should the gaps without anything new be closed?** a) They stay. b) Ledger pages in cases, about one in five successful raids. c) Smaller steps between workshop levels. *I'd pick b, because the design already counts pages as something new.*
2. **Should higher workshop levels wait for a certain raid?** a) No, only cost holds you back. b) Yes, so good players don't run out by raid 35. c) They wait for town morale instead.
3. **Do prices move?** a) They fall as you sell more of the same and recover after raids. b) Always the same price. c) They also change from raid to raid.
4. **What does town morale do?** a) It opens a few contracts and one offer, and never falls. b) Better prices as well. c) It can fall if you ignore the town.
5. **Does a drawing let you choose?** a) You choose one of its things. b) It teaches one by chance.
6. **Do you also want the skills from board 08 (Legs, Hands, Ears)?** a) Not built. b) Yes, as the next piece of work.

**Smaller ones:**

7. **What is the money called?** a) Chits. b) Another name. c) No money, only barter.
8. **Are these the right traders?** a) Breaker's yard, Gunsmith, Ship's chandler. b) One trader for everything. c) One for each workshop.
9. **What is the Net loft's "bigger pack"?** a) The normal pack, 20 slots, against the free kit's small one. The 25-slot pack exists but can't be got. b) The 25-slot pack, and the normal one is sold. c) Both, at levels 1 and 3.
10. **What does Radio room level 2 bring?** a) Where heavy machines will patrol, the proposal on board 05. b) Something else.
11. **Where are decoy bells, limpet charges and stims made?** a) Winch room, Gun bench and Net loft. b) Somewhere else. c) Only bought.
12. **Do guns wear out?** The Gun bench on the boards says "Repair", but there is no rule for wear. a) No wear. b) Wear, repaired with scrap.
13. **Which workshops do you start with?** a) Gun bench and Boathouse at level 1. b) None. c) All at level 1.

**Good to know:**
- Medicine, books, tools and tins lie only in the test yard's cases until the other sites that have them get case places. Several contracts depend on them. The pretend raid makes up places for those sites.
- Three contracts can be filled with bought goods at a small profit: deck repairs, lamps and the carpenter's tools. It works once per contract, so it can't be repeated without going on a raid.
- A gun with mods on it can't be sold until the mods are taken off.
- Nobody buys rounds, because making them costs less than they would sell for.

# Loot, the pack, supply cases and the storage at home

Branch `wrackline-loot`, eleven commits (last `a78dc4d`) on top of the v3 demo `4329fd5`. Nothing was pushed.
The demo without `--loot` or `--storage` behaves as before. The last two commits
make the storage screen fit inside the market's home screen.

## 1. What works, and how to try it

Get the v3 demo from its two bundles first (see the shared brief), then:

```sh
git fetch wrackline-loot.bundle wrackline-loot:wrackline-loot
git checkout wrackline-loot
# build the target "wrackline" as usual, then
wrackline --storage         # what you own, what you take, out to the yard and back
wrackline --loot            # only the yard with loot; --seed 7 for other cases
```

### New: the storage and your kit (`--storage`)

- **Your storage.** A list with shelves (all, guns, gear, salvage, goods, papers), sorted by kind, name, weight or count, and a button that tidies it.
- **Your kit.** Two guns, a tool, three quick slots, a pack, a vest and boots, beside the pack and the dry pouch. E sends a thing to its place or back. Buttons give you the free kit, the same kit as last time, or put everything away.
- **Everything is an item now:** six guns with their fitted parts and loaded rounds, ammunition, bandages, stims, gadgets, the line gun, hatch keys, packs, vests and boots.
- **Parts on guns.** Put a part on its gun to fit it, for free. R takes them all off.
- **Comparing.** A gun, pack or part is shown beside what you take along, with plus and minus for better and worse. The guns' numbers are the ones the game shoots with. What parts change is described in words, but not counted in these numbers yet.
- **Out and back.** "Set out to the yard" takes the kit into the loot yard, which stands in for a raid. F10 brings you home with everything. Going down leaves you only the pouch.
- **Whose a thing is.** The pack knows what you brought, what you found and what belongs to the free kit, which is handed back and never becomes yours.
- **One file for home,** apart from a raid. Each part of the game adds its own section, and all of them load or none does. A damaged file falls back to the save before it. If the game stops in the middle of a raid, you get back what you set out with.
- **In the yard,** the pack screen shows your kit on the left when no case is open.

### Loot and supply cases (`--loot`)

- **Supply cases.** Three to five stand in the yard, with a steady white light while sealed. Hold E (hold X on a pad) for 3 seconds to open one. Machines hear it from 15 m. Letting go starts it over.
- **The same raid again.** A seed decides which places have a case and what is in each.
- **The pack.** 20 slots and 45 kg, plus the dry pouch with 2 slots. Tab (View on a pad) opens it. You can move, split, swap, drop and pick up, with mouse, keyboard or pad. The game goes on behind it, and W A S D still walks.
- **Things on the ground.** They fall, lie still, don't go through walls or floors, and can be picked up again, also while swimming.
- **Parts from broken machines.** F9 drops the parts of a stand-in machine, another kind each time. The real robots are not connected yet.
- **Weight.** With `--loot`, what you carry slows you by the steps of the movement page.
- **Saving.** F6 saves the pack, everything on the ground, every case and which machines have paid out. F7 loads it. F8 starts a new raid with the next seed.

The keys are listed in `games/wrackline/README.md`. Items are in `assets/data/items.json` and the limits, places and contents in `assets/data/loot.json`. Both can be changed while the game runs.

## 2. What was checked

**Tested automatically**
- The whole game's 227 test cases pass on `a78dc4d`. 120 of them are for this work.
- Three runs of real key presses in the engine pass: the demo's own, `--loot`, and `--storage` (choose a gun, set out, come home, set out again, go down, and start again after a raid that never ended).
- Random play on the rules and on the storage screen, thousands of steps with mouse, keyboard and a simulated gamepad, neither lost nor doubled anything.
- A second reader checked the storage work at `78aff4e` and proved ten faults (`review-78aff4e.md`). All ten are fixed in `2c25571`. The earlier review of the loot found nine; eight are fixed, and what is left of the ninth is the Bulwark note below.
- The part that connects the pack to the raid (`raid-pack/`) passes its tests with the real raid rules of `1bc7f7a`, again on the fixed version. It is not on this branch.

**Seen in the engine:** still pictures of the storage (1920x1080, 1600x900, 1280x720, 3440x1440), the storage inside the market's home screen (1600x900, 3440x1440), the kit beside the pack, a sealed case, one being opened, the pack beside an open case, and things on the ground. All on a software renderer.

**Not tested**
- Nobody has played it. How it feels, and whether the numbers are right, is open.
- A real gamepad, a real graphics card, frame rate, and a Windows build.
- How it sounds. It borrows sounds the game already has.
- A storage with a limit, on the screen. Its rules are tested.
- `raid-pack/` in the raid's own scene. The playable demo is connecting that.
- The case places in Cable Halls and Keelyard. They are copied from the grey layouts, and those sites are not in the engine.

**Known and left as it is**
- If you take the pack off, everything in it stays, over the limit, and you can set out like that.
- The guns you fire in the yard are the test's own, whatever you packed. The same goes for rounds, bandages and gadgets.
- With about 1,000 stacks the storage list costs 5 to 7 ms a frame here; with 300 it is under 2.

## 3. Files changed outside my own, and what it depends on

New files: `Items`, `Pack`, `Loot`, `PackScreen`, `LootScene`, `Home`, `Compare`, `ItemUi`, `StorageScreen`, `StorageScene` in `src/`, `items.json`, `loot.json`, and eight files in `tests/`.

| Existing file | Change |
|---|---|
| `src/PlayerMotor.h`, `.cpp` | `setLoad(kg)` and `carried()`. The load is 0 unless someone sets it, which only `--loot` does |
| `src/Sim.h` | `makeNoise(...)`: a noise from outside that robots hear in the next step |
| `src/YardScene.h` | `private` is now `protected`; `wantsMouse` and `selftestStep` are `virtual` |
| `src/main.cpp` | options `--loot`, `--seed N`, `--loot-shot N`, `--storage`, `--storage-shot N` |
| `CMakeLists.txt` | the self-tests of the loot and the storage |
| `README.md` | sections on all this |

The demo task is changing `YardScene` now. If `YardScene.h` conflicts, keep its version and repeat that one line of changes.

**For the other tasks**
- **Real robots (demo):** call `loot.machineBroke({kind, id, place})` when one is destroyed. The id must stay the same for the whole raid, also after loading. `Sim`'s own robot ids don't.
- **Raid:** `loot.start(seed, sites)`, `loot.save()` and `loot.load(json)`. For a lost pack: `pack.lose()` hands over what was in it and keeps the pouch, and `leaveBag(...)` puts it in the world. Build the navigation mesh before `start`.
- **Bulwark:** it uses a second navigation mesh that doesn't know about the cases. It matters only if cases stand on its ground.
- **Gun mods:** the 16 mod items use the ids of the gun mods page. Here they are fitted in the storage only; changing them in the field belongs to the gun mods and the playable demo.
- **Market and upgrades:** reaches the storage by item through `Home` (`count`, `room`, `add`, `take`, `takeSlot`, `giveBack`), adds its own section to `HomeFile`, and can show `StorageScreen` in a tab.
- **Playable demo:** takes `Pack` and the items as they are. `raid-pack/` fills the raid's `Carried` interface.
- A thing still falling when you save starts from rest when you load.

## 4. Placeholders

All are in the two data files unless noted.

- Weights and stacks of ammunition, bandages, stims, gadgets, tools, keys, packs, vests and boots. Gun weights are board 06's.
- The small pack (12 slots, 25 kg) and the bigger one (25 slots, 55 kg). Without a pack: 4 slots and 10 kg.
- The storage has no limit (`Storage Slots`, 0).
- What leaves a stack first: the free kit's, then what you found, then your own.
- LB for the next shelf and the other keys of the storage screen. (In code.)
- The sample things in `--storage`, and F8 and F10. (In code.)
- Each item's own weight (inside the ranges of board 07), stack size and how many turn up together.
- Which kinds a site's cases hold, and in what shares. 2 to 4 stacks in each case.
- One case in three holds a gun mod. That number comes from board 13, which is still a proposal.
- What each machine leaves comes from board 03. The chances are mine.
- Reach 1.9 m. Which way the cases face in the two real sites.
- Tab and View as the pack's keys. The controls page lists none. (In code.)
- Plain boxes for the case and all items, coloured by kind, and borrowed sounds. (In code.)
- Causeway, Lightship, Pumphouse, Ponds and Outfall have contents but no case places yet.
- Batteries count as a part, and the rail gun's coil is the same item as the gun coil.
- Ledger pages exist as an item but are not in cases, since the design puts them in offices.

## 5. Questions for Ryan

The first option is how it works now.

1. **Do supply cases stay in the game?** They are still marked as a proposal.
   a) Yes, as built. b) Yes, with changes. c) No: the pack, drops and machine parts work without them.
2. **Does what you wear and hold count towards the 45 kg?** Now the pack holds 45 kg, and guns and gear come on top for speed only. This is one switch, `Kit Weight`.
   a) On top, as now. b) Inside the 45 kg, so a heavy gun leaves less room. c) It weighs nothing for speed.
3. **What happens at 45 kg?**
   a) The pack takes nothing more. b) It takes more, and you can only walk. This is one switch, `Weight Is A Limit`.
4. **How fast is a sprint above 30 kg?** The movement page says 5.4 m/s. The demo already took off the 12% for weight as well, which gives 4.75 m/s. I left that alone.
   a) 4.75 m/s. b) 5.4 m/s.
5. **What does "small items up to 1 kg each" mean for the pouch?**
   a) Each pouch slot holds 1 kg in all, so five medicines but one bolt. b) Any stack of items that weigh up to 1 kg each.
6. **Can gun barrels and stocks go in the pouch?** The design only names sights and magazines.
   a) No. b) Yes, if light enough.
7. **What if you let go of a case early?**
   a) The 3 seconds start over. b) It goes on where you stopped. This is one switch, `Case Keeps Progress`.
8. **Can you move with the pack open?**
   a) Walk only, with the keyboard; on a pad the stick works the pack. b) Stand still. c) Move freely.

New with the storage:

9. **Does the storage have a limit?** The upgrades could raise it.
   a) No. b) Yes, a number of slots.
10. **Is the pack something you wear, that you can lose?**
   a) Yes, it has its own place, and you can go without. b) No, everyone has the same pack, and upgrades make it bigger.
11. **Do gadgets share the three quick slots with bandages and stims?**
   a) Yes. b) No, they get places of their own.
12. **Can guns be found as loot?** Now they exist as items but are in no case.
   a) No. b) Yes, some of them.
13. **Can the free Bodkin go in the dry pouch, and so be kept when you go down?**
   a) No gun fits the pouch. b) Small ones do.

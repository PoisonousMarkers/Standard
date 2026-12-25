# Loot from robots, and boxes that open with one press

Branch `wrackline-robot-loot`, commit `1e361591`, in `wrackline-robot-loot.bundle`. It stands on the demo's base 7 (`9de83617`) and needs only `4329fd5`. Nothing was pushed, and nothing was started on the PC.

## 1. Opening and searching

What was asked: "just press once then it opens, but it still takes a second to open with an animation opening as well, then you search the box loading each item".

- **One press of E** (on the gamepad a tap of X) opens a supply case. It takes one second. The seal gives way, the lid sticks a moment, then swings up. Walking off stops it and the lid falls shut.
- **Then the page opens and the things turn up one after another**, half a second each. What is still to come lies under a cover with a small bar that fills. A thing can only be taken once it has turned up.
- **Take all** also works during the search: each thing goes into the pack as it turns up. What does not fit stays, and the search goes on.
- Closing the page stops the search. What was found stays found, also in a saved raid.
- Machines hear the opening and the search, both from 15 m for a case and 20 m for a wreck.
- X on the gamepad still reloads, unless a case that has something left to find was ahead when it went down.

## 2. Robot cores

A broken robot now stays where it falls and is searched like a case. Its old parts lie in it, not on the ground. Some wrecks also hold a **core**, which exists nowhere else: no case holds one and no trader sells one. A wreck with a core glows violet until you take it out.

| Robot | Core | How often | kg | Used for |
|---|---|---|---|---|
| Lark | Lark core | 25 % | 0.6 | Radio room 3 (2), a contract |
| Picker | Picker core | 25 % | 0.8 | Net loft 3 (2), the best breaker part (2) |
| Drover | Drover core | 40 % | 1.8 | Winch room 3, a contract |
| Locker | Locker core | 60 % | 2.5 | Gun bench 3, the best slug part |
| Bulwark | Bulwark core | always | 4.0 | Boathouse 3, the best heavy rounds |
| Gantry | Master cell | always | 6.0 | nothing yet, see the questions |

- Lark and Picker cores fit in the dry pouch, so you keep them when you go down.
- The breaker in town buys cores for 35, 35, 50, 70, 90 and 250 chits.
- Opening a wreck takes 1.0 s for the small robots up to 1.4 s for a Bulwark and 2.0 s for the Gantry.
- In a trial of the economy, income rose by 7 to 11 %, and how often you can afford something new hardly changed.

## 3. How to try it

```sh
git fetch wrackline-robot-loot.bundle wrackline-robot-loot:wrackline-robot-loot
wrackline                       # New game, then a raid
wrackline --loot                # only the yard; F9 puts a wreck of the next kind in front of you
wrackline --raid-shot 26        # 26 to 29: a real wreck of a Lark, Picker, Drover, Locker
wrackline --storage --storage-shot 4   # all the cores
```

## 4. Checked

- All 782 tests that ran pass; 5 are always skipped. The self-tests of the whole game, the raid, the loot yard, home, storage and the plain yard pass.
- A subagent reviewed the change on its own and found ten small faults. Nine are fixed. One was left: swapping a found thing with one from the pack during a search puts the pack's thing into the case, and it does no harm.
- Looked at in the engine on Linux with a software renderer: the lid, the search, the wrecks of Lark, Picker, Drover and Locker in a raid, the cores in the storage.
- **Not checked:** a real gamepad (its rule has a test), how it sounds, the Gantry's wreck, Windows. A Lark that breaks slightly inside a wall may leave its wreck there.

## 5. For the other threads

- **Demo:** `RaidUse` is now `{pressed, able, looking}` and `LootInput::useHeld` is gone. A test that still passes `{true, false, true}` compiles and means something else, so look for those. A searched wreck does not count as an opened case in the report of a raid. The guide still says "Hold E for three seconds".
- **Full run:** the cores are in `items.json`. The Gantry calls `Loot::machineBroke` with the kind `gantry`. Your suggestion for the master cell (Keelson: 1 bulwark_core and 1 master_cell) fits this.
- **Sound:** `case_open` was made for three seconds and is cut after one. A thing that turns up uses `item_metal` or `item_soft` for now (`PackCues.cpp`, `LootEvent::ItemFound`). Wanted: a one second opening, getting into a wreck, a thing found, a core found. The radio line `radio_case` says "Takes three seconds".

## 6. Placeholders, and questions for Mark-Ryan

All numbers above except the one second are placeholders.

1. Are cores the special loot you had in mind, and is violet right for them?
2. Is half a second for each item right, or should rare things take longer?
3. Should how you break a robot change its chance of a core, for example a core that is lost when you blow it up?
4. What is the Gantry's master cell for? The full-run thread suggests the Keelson.
5. The covers show how many things are still to come. Should the number stay a secret?

## 7. Files changed against base 7

New: `src/PadUse.h`, and from Codex the models `item_*_core.glb` and `wreck_lark.glb` and the pictures `icon_*_core.png`. Changed, besides the tests and the README:

- `assets/data/items.json`
- `assets/data/loot.json`
- `assets/data/market.json`
- `assets/data/workshop.json`
- `src/HomeScreen.cpp`
- `src/ItemUi.cpp`
- `src/ItemUi.h`
- `src/Items.cpp`
- `src/Items.h`
- `src/Loot.cpp`
- `src/Loot.h`
- `src/LootScene.cpp`
- `src/LootScene.h`
- `src/Pack.cpp`
- `src/PackCues.cpp`
- `src/PackCues.h`
- `src/PackScene.cpp`
- `src/PackScene.h`
- `src/PackScreen.cpp`
- `src/PretendRaid.cpp`
- `src/RaidGame.cpp`
- `src/RaidGame.h`
- `src/RaidHud.cpp`
- `src/RaidScene.cpp`
- `src/StorageScene.cpp`
- `src/StorageScreen.cpp`
- `src/TownData.cpp`
- `src/main.cpp`

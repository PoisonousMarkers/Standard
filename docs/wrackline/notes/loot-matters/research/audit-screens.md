# WRACKLINE: what the game tells you about an item, and how to make it tell you more

Read-only audit of `/home/user/standard/games/wrackline` at commit 15ac705. Nothing was built, run or changed.
File names without a folder are in `src/`. What I conclude about tests comes from reading them; none was run.

## 1. Short answer

| Place | What it is for | Still needed? | How many at home | Worth |
|---|---|---|---|---|
| Looking at it on the ground | no | no | no | no |
| Pack, case and wreck | only gear, rounds, gun parts and cores | no | no | no |
| Storage | the same | no | yes | no |
| Trade | yes: "Still wanted" | partly, see 2 | yes | yes |
| Contracts, Workshops, Build | from the other side: the bill | have / want | yes | reward only |
| Upgrades | the same as the pack | cost lines | have / want | no |
| End of a raid | no | only contracts that can be delivered now | no | yes |
| Map, radio, page before going out | no | no | no | no |

So the player finds out what a Pump valve is for only at home, on the Trade page, when about to sell it. In the raid,
where picking and leaving things is the decision, the game says a name and a weight.
The kinds that most need a purpose (scrap, parts, goods) are the ones for which `whatItDoes` returns nothing.

## 2. What exists already: extend it, don't write it twice

`HomeScreen.cpp:429 Impl::wantedFor(item)` already lists the open uses:

- `Contract "Deck repairs" needs 10` for each contract that is up
- `Gun bench level 2 needs 10` for the next level of each workshop; for a core, every level ahead (`ahead = 99`)
- `To build: Scupper shotgun 8; gun parts 2 to 6` for recipes that are known, even when the bench is too low

It is shown on Trade (:748, heading "Still wanted" :809) and for a drawing on Build (:1245). Beside it:
`forLevels` :452, `isDrawing` :458, `in(bill, item)` :423, `kindLine` just above it ("Scrap, 1.0 kg each. You own 0.").

What it lacks:

- It is private to `HomeScreen::Impl`, so no other screen and no rules test can reach it.
- It says what is asked for, never what you have. With 50 bolts it still says "needs 10".
- It leaves out gun levels and the upgrade table (`GunLevels::cost`, `GunLevels::table`), so shell plates and tools look less useful than they are.
- It leaves out recipes not yet learned, and says nothing of a drawing that would open them.
- It does not explain ledger pages.
- `doDeal` (:678) sells at once, whatever it says.
- It is worked out again every frame. Cheap on one page, but don't copy that into the raid.

Other parts to reuse: `Town::canDeliver / canUpgrade / canBuild / canRaise` with `Can.why` ("Needs 2 more Bolts"),
the `BillView` have/want lines, `Impl::ask` (a yes/no question), and `RaidReport::contracts`.

## 3. Place by place

**Items** (`Items.h:35 ItemDef`). `gain` and `cost` are the only texts. No field for a purpose, and none is needed: it follows from the town's data.

**Shared texts** (`ItemUi.cpp`). `aboutItem` :301 gives "Scrap, 1.0 kg each, 3.0 kg together. Up to 10 in a slot.";
`whatItDoes` :311 gives gain/cost, "Only from the wreck of a Drover." for a core, "For the ..." for rounds and gun parts, else "".

**Loot HUD** (`PackScene.cpp:142 lootHud`). Item: `E   Bolts x3   3.0 kg` (:155). Case: its name, "empty", "Open the ...", "Search the ...".
After picking up: "Bolts x3" or "Took 2 of 3" from `Loot::notice`, handed on at :138 and shown by `RaidHud::say` (`RaidScene.cpp:726`).

**Pack, case and wreck** (`PackScreen.cpp:391`). Plate with name, `aboutItem`, `whatItDoes`. The bottom of the plate is empty for salvage.

**Storage** (`StorageScreen.cpp:412-463`). The same texts, "7 in the storage, 0 with you" (:429), what is on the gun now, a comparison table. No worth, no use.

**Trade** (`HomeScreen.cpp:688`). Price, how prices fall, "You own N", "Still wanted". Only things in the storage can be sold.

**Contracts :892, Workshops :1005, Build :1163.** Good from the project's side: bill with have/want, lamp when ready, reason when not.
The focused card or row is always one project, which makes it the natural place to pin it.

**End page** (`RaidScene.cpp:459 openEnd`, `RaidHud.cpp:669-760`). Worth of each thing and in total, best find, lost things.
Lines from `info.contracts`: register pages (:486) and "You have what a contract asks for: X" (:487).
`Campaign::finish` (`Campaign.cpp:151`) names a contract only when **all** of it is there and something found belongs to it.
"You now have 8 of 10 bolts for the gun bench" is never said, and workshops and recipes never appear.

**Before the raid** (`RaidOutInfo`, `RaidHud.h:100`; drawn from `RaidHud.cpp:762`). Kit, forecast, "Word from the flats" (:820). No reminder of what you need.

**Map** (`ChartPage.h ChartState`, filled at `RaidScene.cpp:607`). Ways out, sites, lost pack, machines, news. Nothing about items or goals.

**Radio** (`Radio.h`, `RaidSounds.cpp`). Recorded lines only, so goal lines would need new recordings. Leave it alone.

## 4. Town data during a raid: all of it is there

`RaidScene` holds `std::shared_ptr<Campaign> m_campaign`; `real()` says whether there is one. During a raid these are alive:
`town`, `home`, `holdings`, `story`, `skills`, `data.market`, `data.items`.

- `home.storage` does not change while you are out. `home.pack` is **empty** then (`Home::setOut`): what you carry is `m_game->loot().pack`.
- `RaidGame` knows no town, only `help` (`TownHelp`). Keep it so; do the work in `RaidScene`.
- `PackScreen::build` knows only `Loot`, so it needs a callback. Model: `PackScreen::useParts`, called at `RaidScene.cpp:171`.
- A test raid (`--raid`) and the yard (`--loot`) have no town. Callback not set: nothing extra is shown.
- Things of the free kit are handed back: count `count - free`, never `count`.
- `PackScene::lootHud` is in the base class. Give it a virtual or a `std::function` that `RaidScene` fills.

## 5. Proposal

Two new rules units without a screen. CMake globs `src/*.cpp` and `tests/test_*.cpp`, so new files need no CMake change.

### 5.1 `Uses.h / Uses.cpp`

```cpp
struct Use {
    enum class Kind { Contract, Level, GunLevel, Table, Build, Learn, Story };
    Kind kind;
    std::string id, name;  // "gun_bench", "Gun bench level 2"
    int level = 0;
    int need = 0;          // of this item
    bool later = false;    // a level further on, or a bench that is too low
    bool goal = false;     // the pinned one
};
struct ItemUses {
    std::vector<Use> open; // the goal first, then contracts, levels, the rest
    int home = 0, with = 0;
    int keep = 0;          // open contracts + next levels + the goal, the goal not counted twice
    int promised = 0;      // open contracts + the goal: what a sale asks about
    int have() const { return home + with; }
    int missing() const { return std::max(keep - have(), 0); }
    int spare() const { return std::max(have() - keep, 0); }
};
ItemUses usesOf(const std::string& item, const Town& town, const Pack* with = nullptr, const Goals* goals = nullptr);
std::string wantedText(const ItemUses&);                  // today's wording, many lines: Trade, Build
std::string useLine(const ItemUses&, size_t most = 55);   // one line: pack, storage, HUD
```

Rules:

- `Town` alone is enough for everything but the pack: `contracts()`, `level()`, `next()`, `knows()`, `canBuild()`, `hasTable()`, `data()`, `items()`, `holdings()`.
- `home` is `holdings().count`, which leaves out guns with parts on them, as delivery does. `Store::count` includes them, so the storage's own line can show another number for guns.
- Recipes, gun levels and the table are shown but do **not** count in `keep`: otherwise nothing is ever spare.
- Cores keep the look at all levels ahead, marked `later`.
- An unknown recipe is not named. Say it once, for the drawing (`Kind::Learn`, from `Town::teaches`).
- `ledger_page` (`Story::kPage`): `Kind::Story`, "The next page of the register". It has no price. The contract `fair_copy` wants three later on; the normal contract rule covers that.
- Move `wantedFor` here and let `HomeScreen` call `wantedText`. Keep the wording exactly: tests read it.

Texts for `useLine`, the first that fits:

- `Goal: Gun bench level 2, 7 of 10`
- `Needed: 3 more for Deck repairs`
- `Enough for all that is open. 4 to spare`
- `For building: rounds, Scupper shotgun`
- `Nothing asks for it now. About 12 chits`

Money: `TownData::worthOf(item) * rules.pay`, the formula the end page uses. Say "about": a trader's price falls with every one sold.

### 5.2 `Goals.h / Goals.cpp`: one pinned goal

```cpp
struct Goal { enum class Kind { None, Level, Recipe, Contract }; Kind kind = Kind::None; std::string id; int level = 0; };
class Goals {
public:
    const Goal& goal() const;
    void toggle(Goal g);                      // the same one again: off
    std::string fit(const Town& town);        // drops what is done or gone; gives the line to say
    const Bill* bill(const Town& town) const; // null: none
    i64 money(const Town& town) const;
    std::string name(const Town& town) const; // "Gun bench level 2"
    Json save() const;
    void load(const Json& j);                 // never fails: what can't be read is no goal
};
HomeFile::Section goalsSection(Goals& goals);
```

One goal, not a list: one mark in a slot stays readable. Save it as a list of one, so more can come without a new format.
Done means: `town.level(id) >= level`; the contract is no longer in `contracts()`; the recipe was built (tell it from the build hook, as the town only knows first builds).

### 5.3 Hooks

| What | Where |
|---|---|
| Member `Goals goals` | `Campaign.h`, after `town` |
| Section | `Campaign.cpp:19-23`, after `skillSection`, before "raid"; test town `HomeScene.cpp:62-66` |
| `goals.fit(town)` | `HomeScene::save()` (runs after every change in town), the hot reload beside `m_town->fit()` (`HomeScene.cpp:~221`), the end of `Campaign::finish` |
| Give it to the town's pages | `HomeScreen::Actions`, a new **last** field `Goals* goals = nullptr`: tests fill the first three by position |
| Pin | `HomeScreen.cpp addOwn` :1343: `page.update` of Contracts and Workshops (none yet) and Build. Which one: `cardWithFocus` :850, `shopSeen` :1085, `recipe()` :1081 |
| Pack | `PackScreen::useUses(std::function<ItemUses(const std::string&)>)`, set beside `RaidScene.cpp:171` when `real()`; text at `PackScreen.cpp:391` as the plate's last line when `whatItDoes` is empty |
| Prompt | `LootHudState` gets `std::string use; bool goal`; filled at `PackScene.cpp:155` |
| Storage | `std::function<ItemUses(const std::string&)> uses` on `StorageScreen`, set where `useLevels` is called in `HomeScene.cpp`; new label after `haveLine` (:640), inside the part that scrolls |
| Sale | `HomeScreen.cpp:678 doDeal` |
| Report | `RaidReport` gets `std::vector<std::string> progress`; filled after `Campaign.cpp:179-182`; passed on at `RaidScene.cpp:487`; drawn with the `line(...)` lambda at `RaidHud.cpp:751` |
| Before the raid | `RaidOutInfo` gets `std::string goal`; `HomeScene::openOut`; drawn above "Word from the flats" at `RaidHud.cpp:820` |

Speed: fetch uses only when the selected item, the pack's contents or the target changes, not each frame. For slot marks,
work out the goal's bill once when the pack opens, then compare ids.

### 5.4 The warning at a sale

- Always, while choosing how many: one line, "You need 2 of these for Boathouse level 2". Use `why` or the "Still wanted" text.
- Ask only when the sale goes below `promised` (open contracts and the goal), or when it is a core any level still wants:
  `ask("... is still needed for ... Sell it anyway?", "Sell", "Keep it", run)`. The focus starts on No, so pressing twice keeps it.
- Asking for every next workshop level would be a nuisance: with five workshops nearly everything is wanted early on.
  It would also break the selling test (section 8).
- The dialog's hint line (:1507) already says "keep it".

### 5.5 End of the raid

At most three lines, the goal first, only where something found counts:

- `Gun bench level 2: bolts 8 of 10, wheel motors done`
- `Gun bench level 2: you have everything for it`
- `You have what a contract asks for: Deck repairs` (as now)

Compare before and after: note the counts before `home.comeBack` in `Campaign::finish`. After a fall, skip progress lines without a gain.

## 6. Save file

- `HomeFile::Section{name, save, load, hold}` (`Home.h:90`). All are in `game["sections"]` of the slot `wrackline-game`. Names today: home, market, story, looks, skills, raid.
- A **missing** section: `load(null)`, a new start. So old files open without a goal. `test_campaign.cpp` has the model ("a file from before the story, the skills and the looks opens").
- A `load` that returns **false** refuses the whole file, puts everything back and locks saving. A goal is never worth that: always return true, as `ChartNotes::load` does in spirit.
- An **unknown** section is kept and written back (`Home.cpp:~391, ~425`), so an older build does not lose "goals".
- `kVersion` stays 1. Raising it would make older builds refuse the file.
- The raid is the section "raid": `RaidProfile::toJson` plus "boat"; the running raid is `profile.raid`, from `RaidGame::checkpoint()`.
  `RaidScene::save` writes the whole campaign file. So the goal goes in its own section and **not** in the checkpoint: it is there after resuming anyway, and `test_campaign` compares checkpoints exactly.

## 7. Screen: helpers, room, keys

**Helpers** (`ItemUi.h`): `label`, `OneLine` (shrinks to 15, then "..."), `setText`, `ItemPlate`, `SlotBox`, `sign`, `wellLook`, `plateLook`, `kilos`, `fullName`; `Lamp`, `roundel`, `KeyHints` (`Fittings.h`).
`BillView`, `Row`, `List` and `Mark` are local to `HomeScreen.cpp`: move them only if another screen needs them.

**Goal mark in a slot.** A flag on `SlotBox`, drawn in `SlotBox::draw` (`ItemUi.cpp:~470`), like `lit` and `on`. No child nodes: tests index the children.
Free place: bottom left, above the name. Taken: count (top left), kg (top right), tier (bottom right), colour of the kind (bottom edge).
Colour: ceramic or cream, with a shape. Amber means weak point, violet only cores, blue you and the ways out.

**Room for text** (interface units, from the layout code; the characters are estimates):

| Place | Room |
|---|---|
| Pack plate | 102 high, about 480 wide: name and 2-3 lines of about 55 characters |
| Pack line under the slots | one line, 24 high, about 65 characters |
| Loot HUD prompt | one line of 23, centred; add at most about 35 characters or a second, smaller line |
| Slot | 116 x 100; name strip only |
| Trade side | a third of the width, size 18, wraps; `why` is one line |
| Workshop card | five side by side, narrow; `why` two lines |
| End page line | about 1150 wide at size 21, about 100 characters |
| Storage | scrolls, so a line more is safe |

**Keys**

| | Free |
|---|---|
| Raid, keyboard | B F I L N O P U X Y Z (T and K are used in the test raid only) |
| Raid, pad | right stick press only; no code uses it |
| Pack open, keyboard | R X Z B N P T |
| Pack open, pad | both triggers, both stick presses, right stick |
| Contracts, Workshops, Build | keyboard P, E, R, X and others; pad X, both stick presses, both shoulders |

Pin: **P** and pad **X** on those three pages. On Trade, X is "next trader", so don't offer pinning there.
Use `Impl::took(in, key, button)` (:1527), add P to the `wait` list (:1638; pad X is in it), and add "P  pin" to the hints of the three tabs.
The raid needs no new key: V (held; LB on the pad) shows all ways out and can show the goal's bill too.

## 8. Tests that this touches

| Test | Why |
|---|---|
| `test_home_screen` "says what an item is still wanted for", "a core says where it comes from..." | exact wording of `wantedFor`; one also checks that an unknown recipe is **not** named |
| `test_home_screen` "selling, with prices that fall", "nobody buys rounds..." | sell power cells, a battery and 49 bolts to the last with single presses. A question for next workshop levels stops them. With contracts and goal only they should pass, unless seed 1 puts up `lamps` (battery) or `deck_repairs` (bolts): check that first |
| `test_home_screen` "everything fits at every size" | longer texts in cards, Trade, hints |
| `test_home_screen` "nodes stay while nothing changes" | show and hide lines, don't add and remove them |
| `test_home_screen` "buying" | reads "Scrap, 1.0 kg each. You own 0." |
| `test_storage_screen` "holds things against..." and the two "fits" tests | reads "1 in the storage, 0 with you"; layout |
| `test_pack_screen` "everything stays on the screen..." | name is slot child 0, corner is child 1 |
| `test_pack_screen` "the lines under the slots" | one-line labels must fit; no town there, so also test with the callback set |
| `test_pack_screen` "loot hud..." | weight is child 1 of the HUD's root: add new nodes after it |
| `test_campaign` report, resume, "before the story" | extend them for progress and goals |
| `test_raid_hud` | builds the end and out pages; new fields need defaults |

Self-tests that press real keys in the town (`HomeScene`, `LoopTest`) also sell: run them after the sale question is in.

New: `test_uses.cpp` with `tests/TownFiles.h` (`smallTown()`, `Place`, `shippedTown()`); `test_goals.cpp`: pin, done, gone, damaged section, unknown kind, old file.
A useful one on the shipped data: every scrap, part and goods item has at least one use somewhere. It fails when somebody adds loot that is good for nothing.

## 9. Order of work

1. `Uses` with tests, moving `wantedFor`. Nothing changes on the screen.
2. The line in the pack and the storage. The biggest gain for the least code.
3. Progress at the end of the raid.
4. `Goals`: section, pin, slot mark, prompt, line before the raid.
5. The question at a sale, last, as it touches the most tests.

## 10. Not checked

- Nothing was compiled; signatures are proposals. Line numbers with `~` are approximate, and all move with the next merge.
- Text widths are estimated from the layout code, not measured.
- Which contracts seed 1 puts up in the home screen tests.
- The pretend raid of the test town has a report page of its own (`HomeScene.cpp:~389-425`), slots only. It would need the progress lines separately.

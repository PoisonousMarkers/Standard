# Every raid plays differently

Branch `wrackline-raid-variety`, on the final base 13 `7d5586c0` (merged in, nothing left out). Bundle: `raid-variety.bundle` in this folder. Nothing is pushed or merged.

## What you get

Before each raid the game deals it from one seed, so the same game and raid number always give the same raid.

- **Machines.** One site is busy, two are quiet, and the rest are as usual. There are 38 more rounds to pick from than before. About 57% of the rounds are the same as in the raid before.
- **Danger stays even.** Over 1,500 dealt raids the total was 193 to 221, against 207 as the map was written.
- **Loot.** The busy site has more cases and better ones, the quiet ones have fewer. Loose things and hatch keys change places.
- **Ways out.** Two of four hatches open, three of six bell buoys are there, and in about 40% of the raids one skip is out of order. The gate always works.
- **Happenings, one to three a raid.** Squall, fog bank, convoy with cargo, loose load on the ropeway, a search flight of Larks, a test car at a skip. Each is announced ahead on the radio, on the screen and on the map, and the panel says what you can do about it.
- **Cargo stays yours to find.** A load that fell, or that a stopped convoy left on its sled, stays on the panel until somebody has opened it. A lamp blinks on it.
- **Word from the flats.** The page before you set out names the busy and quiet sites, what is out of order and which hatches open. With the Radio room it also gives the times.
- **Your first raid is a plain one:** no busy site, nothing shut, one loose load.

## To see it

| Command | What it shows |
|---|---|
| `wrackline --deal N` | raid N of a game, on the Flats |
| `wrackline --flats --raid-shot 70..79 --capture x.png` | each happening, staged by the real rules |
| `wrackline_deal_lab --check` | walks every round, road, key place and way out |
| `wrackline_deal_lab --deals 2000` | how fair the deals are |

All numbers and places are in `assets/data/deal_flats.json`.

## For whoever joins the branches

New files: `RaidDeal`, `Happenings`, `HappeningView`, `NewsShots`, `tools/deal_lab.cpp`, `tests/test_deal.cpp`, `assets/data/deal_flats.json`, `assets/audio/amb_squall_1.ogg`.

Hooks in files of others:

| File | Hook |
|---|---|
| `Sim` | `plan(start, posts)` (the first-raids branch has a function of this name too), `arrive(post)`, `robot(id)`; `start` resets hearing and sight |
| `Robots`, `Drover`, `Picker`, `Lark`, `Chassis` | `Robot::march`, `Robot::reassign`, `Robot::shove` with `Chassis::brush` (keeps machines out of a sled or load that is in no navmesh), `RobotContext::clear` (how far they see) |
| `Hearing` | `muffle(share)` |
| `Loot` | `add(site, place, stream)`, `Site::more` |
| `Raid` | `RaidFx::News`, `ExitPlace::shut`, `sendCar`, `Exit::test`, the text "Out of order" |
| `RaidLand`, `FlatsLand` | `Low::bounds` |
| `RaidGame` | `begin(..., deal)`, `deal()`, `happenings()`, `written()`; the saved raid has two new keys, `deal` and `happenings` |
| `Campaign` | `deal(land)`; `deals = false` turns it off, which the teaching raids should do |
| `HomeScene` | the page before a raid uses the dealt ground; heavy machines are one line a site |
| `RaidScene` | the ways out are built after the raid has begun; `placeProps`; `--deal`; the day's weather now follows the game's own raid number |
| `RaidHud`, `ChartPage` | panels for news, marks and ways on the map |
| `Weather` | `SkyClock::squall`, `soaked`, `bank` |
| `RaidSounds`, `sounds.json` | the radio click, the load's fall, `amb_squall` |
| `shaders/fog_over.frag.hlsl`, `Renderer` | thin things before the sky get their fog; it needs the sky map as a third texture. The prebuilt SPIR-V is renewed |
| `Effects` | `RobotFall` with the value `FxEvent::kLoadFell`: wet sand and water instead of smoke |
| `MarkShots` | its camera stops at shot 59 |

New kinds of robots: add their names to `"danger"` and rounds for them in `deal_flats.json`. A kind that the code does not know makes the file be refused, with the reason in the log.

The map now has a Lightship hatch, a Pumphouse hatch and buoys D, E and F. A key opens any hatch that is open that day.

## Checked

- All 1,016 automatic tests pass on this branch with the final base 13. They include every convoy road both ways, a convoy whose hauler is stopped, saving and going on in the middle of a convoy and of a fall, and the same seed giving the same raid.
- A whole raid on the Flats was played by a script: setting out, searching a case, being noticed, saving, going on, and leaving. It ran 50 minutes without a failure and used five ways out (Causeway gate, Ponds hatch, Service hatch, Skips A and C). My time limit then ended it, so the script did not get through Skip B and the bell buoys on this version.
- The scripts for the whole game and the test raid passed too, before the last round of changes and before base 13 was final. They were not run again.
- Every happening was looked at in pictures, drawn by a software renderer. In neighbouring frames of the convoy, the hanging load and the fog bank no flicker was found. The pictures are in `pictures/`.
- A separate reviewer criticised the pictures. Its points on the texts, the load, the sled and the landing are done.

## Weak, or not checked

- **Nobody has played it.** The fairness figures come from dealt raids, not from people.
- **The squall's sound is made from noise by a script and nobody has listened to it.** The radio lines are text and a click, with no voice.
- **The sled goes through you.** Machines go round a sled that stands still, but nothing stops you or a machine from standing in one that is being pulled.
- **Larks of the search flight have no searchlights.** They look like any other Lark, so the panel has to say what they are doing.
- **The Windows shader for Direct3D was not built here.** `fog_over.frag.hlsl` has a third texture now; the Vulkan version is renewed.
- The new robots and the robot-behaviour branch have not been run together with this.

## Placeholders

- How much danger each kind of robot counts for, and how far a raid may be from the usual sum.
- The odds and the times of the happenings, how fast a convoy drives (3 machines, 76 to 168 s from site to site), how far a squall or fog bank cuts sight and hearing.
- What is in a cargo box: as good as the best supply case of a site.
- `amb_squall_1.ogg`.

## Questions for you

1. **Should the Radio room keep the times to itself?** Now everybody sees which sites are busy, and only its owner sees when things happen. The other way is to show the times to all.
2. **How often should a skip be out of order?** Decided by Mark-Ryan on 24 December: in about 40% of the raids (it was 60%). The change is in `../three-choices/`.
3. **Should a convoy be worth a fight for one player?** Now it is one heavy machine with an escort and one very good case. More cargo or a weaker escort would make it a regular target.

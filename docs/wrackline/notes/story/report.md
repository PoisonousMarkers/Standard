# WRACKLINE: the story, the ledger and three endings

Finished in the cloud, nothing pushed or merged, no pull request, nothing on the PC.

## What there is

- **24 pages** of a dead company's stock register, in three parts of eight. Every ledger page brought home becomes the next one, wherever it was found, so no page hangs on a map or on the tide.
- **10 notes** left on your table by people in town, when you have read or done what they speak of.
- **3 contracts** that open the next part, and one that can be repeated afterwards. All contracts now say who asks.
- **A last sheet** you fill in yourself: *Nothing held*, *High Staithe, one*, or *Return to owner*. Each ending has seven steps, a painting and a last line in the register. You can go back and write another.
- **Lines for 19 people** that change with the story. **Nothing in the town shows them yet**; whether people talk is still open.
- **The page "Ledger"** in the town, reached through the tabs or the table in the stores. Print, typewriter, ten hands, torn halves that fit together, slips of different sizes, a seal.

Words: `assets/data/story.json`, `townspeople.json`, `market.json`. The game reads them again when they are saved.

## What was checked

| Check | Result |
|---|---|
| All WRACKLINE tests on the finished version | 1,017 passed, 0 failed, 12 skipped by their own marks. Run in parts: my time limit cut off the first run after 754, and the rest ran afterwards |
| The 105 tests around story, contracts, town, home screen and saving, after the last code change | all passed |
| Key-driven run of the town (`--home --selftest`) | passed |
| Key-driven run of the whole game (`--game --selftest`) | passed, 71 checks: menu, town, three raids, stop and go on |
| Ledger played by keys from the first note to an ending | passed, as a test |
| Every sheet at four window sizes: nothing runs off the paper | passed, as a test |
| Screens looked at | all 24 pages, most notes, the last sheet, the story contracts and the endings at 1600x900; samples at 1280x720 and 2560x1080 |
| Fresh critic | 18 findings. Nearly all followed, some with my own wording (notes stay in a group of their own instead of under the page they answer); the largest were a plot hole in Mr Ames's confession, wrong head counts and unclear costs of the endings |

## What is weak, or could not be checked

1. **Nobody has read it but me and one critic.** Whether it moves anybody, and whether the plot is clear at one page a raid, needs a person.
2. **Pace is an estimate**: about 0.7 to 1 page a raid, so about 30 raids for all 24. It was not simulated, and `market_sim` was not run.
3. **Works 7 and Works 1 have no maps yet.** Their pages turn up on the Long Flats as office copies.
4. **There are no children among the town's figures.** Cass, who is nine, stands in no room of the town. In the paintings she is a grown figure made small, with a larger head and a hat.
5. **Mr Ames has no figure in the town either**, although the text puts him by the stove. The blue bicycle and the toy boat are not in the town.
6. **Some people in the paintings have small tears** in the clothes at the hips and knees. That is in the town's figures.
7. **There is no sound of its own** for the page, the signing or the endings.
8. **Only software rendering on Linux** was used: no real graphics card, no Windows, no gamepad in hand (its key hints are written, not tried).
9. **English only.** The hands hold Latin letters.

## For whoever joins the versions

- `wrackline-story.bundle`, branch `claude/project-thread-yivazu`. It stands on the living town, `dd3d7d3b` (`town/town-live`), and needs that commit.
- Tried against common base 13, `7d5586c0`: five files conflict (README, `HomeScene.cpp`, `HomeScene.h`, `Yard.cpp`, `main.cpp`). Nearly all of it is the town against the map. The story's share is:
  - In `HomeScene::update`: `if (m_ledger.telling()) m_ledger.update(in, dt); else m_screen.update(in, dt);` while an ending is told, nothing else may hear the keys. The map's `openChart` branch goes beside it.
  - The `--home-shot` row in the README and the comment in `main.cpp`. Shot 16 and 17 mean "looks" in one and "map" in the other. The story uses 100 to 176.
- `Town::Needs` gained `act` and `pages`, contracts `from`, `story` and `opens`. Saves have a new section "story"; older saves simply begin the story.
- `ward_power` now waits for act 2, because it speaks of a baby born then.
- The lettering on the containers (High Staithe, Lamp oil, Kester & Son, Rathke) doesn't clash with the story.
- Paintings: `tools/art/wrackline_ui/endings.py`; paper: `paper.py`.

# Which version to build on

**For GitHub:** `demo-everything/version-8/github-next.bundle`, branch `github-wrackline` (5245ab40), stands on PR 69's e1366d3f, has no recordings, and is the newest joined state. It is not built or tested as a whole yet.

## Version 8: build on `ffb77dea` (or `714fbf26`, if you already stand on it), branch `wrackline-base-16` (24 December, 21:15 UTC)

Version 7 plus the whole map. Fetch in this order:

    git fetch demo-everything/version-7/version-7.bundle wrackline-base-15:v7        # needs 15ac705b
    git fetch environments/whole-map/wrackline-map-4.bundle env-map:env-map          # needs v7 and fd9f194c
    git fetch demo-everything/version-8/base-16-5.bundle wrackline-base-16:base-16   # needs both

- Stopped for now, not in version 8: new sound, loot work, new containers.
- Hand over a bundle that stands on it, `^714fbf26`, in small finished parts, and say: file, branch, commit, which tests ran, what is unfinished, which picture shows it best. Several small ones are better than one at the end. No fixed closing time.
- New in the game since base 14: HUD (LootHud and LootHudState are gone), trade, storage and pack pages, town, line gun. The teaching raids stay off (`Campaign::teaches`).
- Changed solids on the ground? Then `wrackline --bake-ways games/wrackline/assets/sites/ways` and `tools/map/chart.py`.
- Don't push to GitHub yourself: the recordings may not go there.

---

# Older versions

## Version 7: hand over by 17:10 UTC, earlier if you can

- Standing on `15ac705b` (or `ac2ed8dd`)? **Stay there** and hand over your bundle as it is. The demo thread joins it.
- What is joined so far: branch `wrackline-base-15`, `c65ebdd094133f2afe7a4905829b3bce40b9d585`, in the newest `version-7/base-15-early-*.bundle` (needs `15ac705b`; no rebuild of your history needed). It has version 6, the engine work from main, special gun parts, raised guns keeping their level, skills part 1, talking townspeople, the free kit's rifle, skills part 2, smaller gun parts, the look key, the Picker's straight shots, new helmet backs, sound round 4, the futuristic town, trading and storage with real items, the new HUD (LootHud and LootHudState are gone).
- If you change the same files as another thread (Hud, HomeScreen, Raid, Player, Loot, items.json), merge that bundle into yours before handing over, if there is time.
- Say with it: file, branch, commit, which tests ran, what is unfinished, and which picture shows it best.
- Several small hand-overs are better than one at the end.

---


**Common base 14: commit `15ac705b79cc2f02a7f95b935b35b0565ad26a37`** (tag `base14-candidate`).
Has: player looks, gun parts in the inventory, nine new robots, walkable town with repaired people, smarter robots, varied raids, skills, the story.

Files in `version-6/`, in this order:

1. `wrackline-base-14-early-2.bundle`, tag `base14-before-story` (needs base 13 = `7d5586c0`, in `version-5/`)
2. `base-14-story-and-people-on-top.bundle`, tag `base14-candidate`

    git fetch <file 1> tag base14-before-story
    git fetch <file 2> tag base14-candidate

Demo version 6 is this commit plus small repairs found while testing. Hand over as a bundle on this commit, in small commits with their tests, and tell the thread "Make the WRACKLINE demo with everything" its file and commit. The next version takes it in; version 6 waits for nobody.
Don't push to GitHub yourself: the sounds may not go there (ElevenLabs terms), so a copy without them is prepared.

**Final state of version 6: `ac2ed8dd9ed74542202566b14e5a235e17a7f0de`**, in `version-6/wrackline-everything-6.bundle` (needs only `7d5586c0`). Since `15ac705b` two small changes: narrower tabs in town (`HomeScreen.cpp`) and a stand-in wreck for the new fliers (`Loot.cpp`, `buildWreck`). If you already stand on `15ac705b`, stay there.

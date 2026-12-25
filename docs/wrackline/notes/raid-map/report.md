# The map in raids

Branch `wrackline-map` in `wrackline-map.bundle`, four commits on `wrackline-base-13` at ac9955cd. Nothing was pushed or merged.

## What it does

- **M** in a raid (or View held 0.3 s on a pad; a tap still opens the pack) unfolds a printed sea chart of the Long Flats. **Study the map** or M does the same on the page before a raid.
- The paper is printed from the real ground, buildings, roads and wrecks. The game draws on it what is true now: the sea, the ground that floods within five minutes (hatched), you and where you look, your trail, ways out, your lost pack, known heavy machines and your own marks.
- Beside it: the clock, the tide, how far each way out is and when it is open. The nearest open one is lit in the list and ringed on the paper. One line says when the sea reaches the ground you stand on.
- Drag along the tide to see the sea later. It says so in large letters and goes back when you let go.
- Six kinds of mark, up to 40 of them, and one course. They stay from raid to raid in the saved game. Old saves still load.
- The raid goes on behind the map. You can walk, not look round, shoot or run. A hit puts the map away.
- In town, times are shown only with Radio room 1. Radio room 2 adds the heavy machines, 3 roughly where the Gantry is (in the raid).
- The tide is a part only this ground adds. A ground without a sea has no water and no tide scale on its map.

## Tested, seen, and not checked

Tested on the joined state (ac9955cd plus these commits): all 591 engine tests and all 990 game tests that run (12 are marked to be skipped) pass, run in parts; one part ran into my own time limit and its remaining tests were run again and passed. Four self-played runs pass: the whole game from town to raid and back (it opens the map in both, marks it, and is hit while reading), the town, the test raid and a raid on the Flats. A separate reviewer went through the pictures as a picky expert; most of the points are fixed, the rest are under Still weak.

Seen in pictures: the start, 11:00, 14:30 and 20:30 of a raid, three zooms, a later sea, both states of town, at 1280x800, 1920x1080, 2560x1080, 2560x1440 and 4K, and the unfolding frame by frame at 60 a second.

Not checked: a real mouse, pad, graphics card or ears (all pictures are from a software driver); how fast it runs on the PC; the pad's layout on screen; a player's own feel for it.

## Still weak

- At 1280x800 the small print of the legend is hard to read.
- At the closest zoom the print is soft (3.2 dots a metre) and shows no more than from afar: no doors, floors or room names.
- The sites stand on straight-edged terraces, so the water line round Marigold and Pumphouse is a rounded box. The paper is right; the ground looks like that.
- Signs of heavy machines can lie over each other or under a mark at the widest view.
- `flats.jpg` is loaded as it is, about 64 MB on the graphics card. It could be compressed like other pictures.

## Files changed outside my own

- Engine: `shaders/ui.frag.hlsl` (mode 8, water on a picture of heights) and `shaders/prebuilt/ui.frag.spv`; `ui/UiDraw.h/.cpp` (`levels`, `imageTurned`); `render/Renderer.h/.cpp`, `RendererPasses.cpp`: **all UI pictures now use their smaller versions when drawn small**, so small icons in every menu are a little cleaner; `tests/test_ui.cpp`.
- Game: `RaidLand.h`, `FlatsLand.h` (`chart()`), `Raid.h` (`tide()`), `Forecast.h/.cpp` (where heavy machines patrol), `RaidSave.h/.cpp` (`RaidProfile::chart`), `PackScene.h/.cpp` (tap or hold of View), `RaidHud.h/.cpp` (the button, the list of keys), `RaidScene.h/.cpp`, `HomeScene.h/.cpp`, `LoopTest.h/.cpp`, `main.cpp`, `README.md`.
- New: `Chart`, `ChartPage`, `tests/test_chart.cpp`, `tools/map`, `assets/ui/map`, `assets/ui/signs/map.png`. The font Old Standard is under the Open Font License, kept beside it.

**After any change to the land, a site or a way out, run `python3 tools/map/chart.py`.** A test fails when the heights no longer fit.

To look at it: `wrackline --flats --raid-shot 60` to `68`, `wrackline --home-shot 16` and `17`.

## For Mark-Ryan to decide

- Names I made up for the paper: West Gut, Middle Gut, Keel Deep, Pilot Sand, Lantern Flat, Drovers Flat, Low Ground, Barrage Flat, High Staithe Pilot Office.
- You always see where you are. A harder game could leave that out.
- You can walk while reading, and a hit closes the map.
- Heavy machines show only with the Radio room.
- Your marks are magenta, a new colour in the game, taken from what is overprinted on sea charts.
- Opening and closing use the sounds of the pack for now.

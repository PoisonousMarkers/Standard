# Hollow Orchard

A first-person orchard-keeping game on the Standard engine. This is the GDD's M1 prototype:
one row of ten trees on the hill, the day clock and sleep, Burr, three tier-1 hints, the
painted storybook look and the ElevenLabs audio set. The design lives in the Figma GDD
(boards 03a–03d for play, board 10 for the engine mapping).

## Build and run

The game builds with the engine (`SD_BUILD_GAMES`, on by default):

    cmake --preset ninja-render && cmake --build build/render --target hollow_orchard
    build/render/bin/hollow_orchard

Assets are copied next to the binary as `bin/hollow_orchard_assets/`.

| Option | What it does |
| --- | --- |
| `--play` | skip the title page (continues a save if there is one) |
| `--new` | ignore the save and start on the first morning |
| `--day N --hour H` | start a new game on day N (0 = spring day 1) at hour H (5..24) |
| `--shot N [--hud]` | fixed camera for screenshots, with the engine's `--frames` / `--capture` |
| `--panel` | start with the settings panel open |
| `--selftest` | scripted first year through the real scene; exits 0 or 1 (`ctest -R hollow-orchard`) |

## Controls

WASD / left stick to walk, mouse to look, hold right mouse (LT) to lean in and study,
1–3 or the wheel for hands, shears and can, left mouse to cut, pour or pick, E to use,
J for the almanac, Esc (Start) for the menu: settings, the title page, save and quit. F8 sleeps, F9 skips a season (testing).

F1 opens the settings panel: sliders for walking, the view, the hand, focus, light, paint and
quality, live. Click the game to play with it open, F1 to go back to the sliders, F1 again to
close it. Values you change are kept in `tuning.json` beside the save and used at the next start,
except by `--shot` and `--selftest`, which show the game's own unless `--panel` is given too.
**Reset all** puts everything back. The panel is only there when the editor is built
(`SD_BUILD_EDITOR`, on by default); see "Tuning panel" in the main README.

## Layout

- `src/Calendar.h` – seasons of eight days, the eight-minute day and its phases
- `src/TreeSim.*` – limbs, growth, pruning, structure, buds, water, fruit and grades
- `src/TreeMesh.*` – branch tubes and leaf / blossom clumps built from the limbs
- `src/Orchard.cpp` – the hill, the house, the walls, the Old Grove and the row
- `src/OrchardPlay.cpp` – player, tools, days and nights, environment, audio, selftest
- `src/Tuning.*` – the numbers for walking, view, hand and light, and their sliders; the defaults are
  in `Tuning.h`
- `src/OrchardBurr.cpp`, `OrchardHints.cpp`, `OrchardHud.cpp`, `OrchardSave.cpp`
- `src/OrchardMenu.cpp` – the Esc menu and the settings page; `src/PlayerSettings.*` – what is
  chosen there, kept in `settings.json` beside the save
- `src/OrchardUi.*` – what the interface is made of: painted paper, wood and leather, the
  lettering, key caps and icons; `OrchardHud.cpp` arranges them into the HUD and the pages
- `tools/ui/` – paints every picture in `assets/ui/` from SVG with Playwright's Chromium:
  `node games/hollow_orchard/tools/ui/icons.mjs [name ...]`, and the same for `paper.mjs`
- `tools/import_audio.py` – encodes the 48 kHz WAV set to Ogg Vorbis in `assets/audio/`
- `tools/make_lods.py` – makes the distance models in `assets/models/lod/`; run it again after
  changing a model it lists
- `tools/make_flowers.py` – makes the meadow's wildflower, at most 40 triangles a plant
- `src/OrchardLod.cpp` – picks a full or a distance model for every tree, wall and apple

Models come from the Hollow Orchard art set (`assets/models/`): leaf-card clusters, blossom
sprays and apples hung on the simulated branches; whole trees for the lower rows and the Old
Grove; the Keeper's House, the dry-stone and bee walls, the Old Grove gate, Mabry's grave, the
crates and the songbird; rigged Burr (walk, trot, sit, lie, idle); the shears, the can and the
gloves that hold them. The trunks and branches are grown by the simulation (pruning cuts them),
and anything without a model falls back to a primitive shape.

Fonts, all under the SIL Open Font License (see `assets/fonts/`): Fraunces for the interface,
Kalam for your own hand in the almanac, Caveat for Mabry's, and Inter as the engine's fallback.
Fraunces, Kalam and Caveat are cut down to Latin letters, and Fraunces and Caveat are fixed
weights of the variable fonts.

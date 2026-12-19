# LAMPLIT

An original incremental / idle game on the Standard engine, made to stress-test it: big numbers past
1e308, a retained UI driven from Luau, data-only saves with offline progress, many lights, and
audio generated with ElevenLabs. A dark harbour town at night; you are the lamplighter. Strike matches for Glow, light eight tiers
of lamps (Match Pot to Star Kiln) that make Glow by themselves, buy upgrades, and when the night grows long
call the **Dawn**: the lamps go out and the night's Glow cools into **Embers**, a permanent brightness bonus
and the currency of Ember upgrades. The 3D harbour lights up lamp by lamp as you play.

Design, formulas and balance: [DESIGN.md](DESIGN.md). Numbers live in `assets/data/balance.json`.

## Build and run

It builds with the engine (`SD_BUILD_GAMES`, on by default) as the target `lamplit`; its assets are copied
to `bin/lamplit_assets/`.

```sh
cmake --preset ninja-render && cmake --build --preset ninja-render --target lamplit
cd build/render/bin && ./lamplit
```

Saves go to the SDL pref path, `Standard/Lamplit/saves/lamplit.save` (`~/.local/share/...` on Linux,
`%APPDATA%\Standard\Lamplit\...` on Windows), next to `lamplit.save.bak` (the previous save) and, if a save
was ever damaged, `lamplit.save.corrupt`.

## Controls

| | |
|---|---|
| Mouse | everything: Strike, buy buttons, tabs, upgrades, settings |
| Space | strike a match (unless keyboard navigation shows a focus ring: then it presses the focused button) |
| Arrows / Tab / Enter | move the focus and press (gamepad: d-pad or left stick, A) |
| Esc (gamepad B) | close a popup or a confirmation |
| H | fold the side panel away to watch the harbour, and back (also the button on the panel's edge) |
| F3 | engine stats overlay |

## Command line

| | |
|---|---|
| `--selftest` | the scripted test (also `ctest -L gameplay`): number helpers, formulas, hours of play in fast-forward, buy max past 1e308, Dawn, every UI text at 1e308 / 1e1000 / 1e123456 in each notation, rapid clicks, Dawn spam, sound settings, the version 1 save migration, save / load of every field, offline progress (an hour, three days, ten years, a clock moved back), and damaged saves (cut short, garbage, from a newer version). Prints `SELFTEST PASSED` and exits 0, or `SELFTEST FAILED: ...` and exits 1 |
| `--debug-state NAME` | starts from a canned game for screenshots: `early`, `mid`, `late` (Glow past 1e308), `dawn`, `away` ("While you were away"). `NAME/tab/notation` also opens a tab and sets the notation, e.g. `late/stats/sci`. Saves go to `Lamplit-debug`, never over your game |
| `--debug-state playtest` | a scripted new player plays through the real UI (mouse clicks and key presses as SDL events): strikes, buys, folds the panel away and back, opens Upgrades when its badge lights up, calls the first Dawn through its confirmation, buys an Ember upgrade, visits Settings and Stats, tries keyboard navigation, Space and Esc, and comes back after 3 hours away. It runs in fixed 1/60 s steps (about 2,000 frames, game time sped up), prints `PLAYTEST PROBLEM: ...` for whatever doesn't work, and ends with `PLAYTEST PASSED` / `FAILED` (exit 0 / 1) |
| `--shots DIR` | where the playtest's screenshots go (`01_first_look.png` ... `16_away.png`, and `05b_harbour_view.png` with the panel folded) |
| `--perf` | UI / script timings and the audio bus levels at exit |
| `--hot-reload` | reload changed scripts and assets in any build |

The engine's own flags work too: `--size WxH`, `--frames N` (fixed-step run, then exit), `--capture FILE`
(screenshot of the last frame), `--novsync`. Headless, with Mesa's lavapipe:

```sh
cd build/render/bin
SD_GPU_DRIVER=vulkan SDL_AUDIO_DRIVER=dummy xvfb-run -a -s "-screen 0 1600x1000x24" \
    ./lamplit --debug-state late/stats/sci --frames 120 --capture late.png --novsync
SD_GPU_DRIVER=vulkan SDL_AUDIO_DRIVER=dummy xvfb-run -a -s "-screen 0 1600x1000x24" \
    ./lamplit --debug-state playtest --shots /tmp/shots --size 1600x900 --novsync
```

## Code

- `src/main.cpp`: the C++ side, kept small: builds the harbour from the models, lights lamps from the
  script's `lamplit.view` save global, the particle effects (Glow motes, the auto-buyer's wisp, sparks,
  moon, stars, mist), moves the camera (framing the harbour on the stage left of the panel at any aspect), the UI
  theme and its scaling, music and ambience, and the playtest's input bot.
- `assets/scripts/game.luau` and `assets/scripts/lamplit/`: the game. `econ` (formulas), `persist` (save
  format), `session` (start-up: load, damaged saves, migration), `ui/` (build, refresh, actions, kit),
  `sound`, `harbour` (what the diorama shows), `debugstates`, `playtest`, `selftest`.

## Tools (regenerate the assets)

| | |
|---|---|
| `tools/sim.py --check` | the balance simulator: 8 hours of play with the DESIGN.md formulas; fails if the pacing targets are missed (Python 3, standard library) |
| `tools/make_models.py <outdir>` | the 24 harbour models as binary glTF: built in Blender from script, their procedural materials baked to colour / normal / roughness-metal-occlusion textures (the `bpy` module from PyPI, no Blender install; setup and options in the file; `--previews DIR` renders each one, `--verify` checks names, sizes and budgets). The kit is `modelkit.py`, the models are in `models_*.py` |
| `tools/make_icons.py [outdir]` | UI icons, the logo and the panel frames (Pillow) |
| `tools/import_audio.py <masters> [outdir] [--check]` | every sound and both loops from the ElevenLabs takes (MP3) kept for the game: pitch, trim, fades, loudness, the music's loop point; short sounds as WAV, the loops as Ogg Vorbis (numpy, ffmpeg). The prompts and generation ids of the takes are in the file |

Fonts: Inter (SIL Open Font License, `assets/fonts/LICENSE-Inter.txt`).

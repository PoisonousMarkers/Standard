# RELIEF

A first-person exploration game for the Standard engine. You are the relief keeper for one night at
Sallow Reach Wayhouse. Fill the Lamp. Wind the clock. Ring out at six. Touch nothing else.

The design document lives in the project files (`game/design.md`); the dialogue is in
`narrative/script.md`. The whole game is here: porch and causeway, hall, kitchen, pantry,
dormitory, Lamp Room, the cellar, Wick, Tallow and Snuff, the eleven-step hidden sequence, and
both endings.

## Run

```powershell
cmake --preset windows
cmake --build --preset windows-debug --target relief
build\windows\bin\Debug\relief.exe
```

On Linux: `cmake --build --preset ninja-debug --target relief` then `./build/debug/bin/relief`.

## Controls

WASD walk, mouse look, E or left click interact (also advances dialogue and closes notes),
1 to 4 select an item, Q or right click put it away, F examine the selected item, Esc pause.
F2 shows the game's flags (debug).

`--selftest` walks the real player controller through all eleven steps to ending B, and
`--selftest-a` through the ordinary shift to ending A. Each checks flags and inventory at every
step, saves screenshots (`relief_b_*.png`, `relief_a_*.png`) to the working directory and quits
with `selftest PASSED` (exit 0) or `selftest FAILED` (exit 1). `--speed N` sets how many
simulation steps run per frame in a self test (default 4).

## Files

- `src/main.cpp`: the game (world, rules, dialogue, UI, self test).
- `assets/sounds/`: every sound and music loop, synthesized by `tools/gen_sounds.py`
  (`python3 tools/gen_sounds.py assets/sounds`).

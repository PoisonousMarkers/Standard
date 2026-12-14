# RELIEF

A first-person exploration game for the Standard engine. You are the relief keeper for one night at
Sallow Reach Wayhouse. Fill the Lamp. Wind the clock. Ring out at six. Touch nothing else.

The design document lives in the project files (`game/design.md`). This is milestone 1: the hall,
kitchen, pantry, dormitory and Lamp Room, Wick and Tallow, and the hidden sequence up to step 5.
The porch, ending A, the cellar, Snuff and ending B come in later milestones.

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

`--selftest` plays the sequence by script, checks each step, saves screenshots (`relief_*.png`)
and quits. It logs `selftest PASSED` or `selftest FAILED`.

## Files

- `src/main.cpp`: the game (world, rules, dialogue, UI, self test).
- `assets/sounds/`: every sound and music loop, synthesized by `tools/gen_sounds.py`
  (`python3 tools/gen_sounds.py assets/sounds`).

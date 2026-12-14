# SECOND SHIFT

A prototype follow-up to RELIEF, built around the thing Standard does that other engines don't:
the engine is made to be driven by an AI while it runs, and to be played by bots with no window.

You come back to the wayhouse three nights running. Each night the job is the same: find the oil
can, fill the Lamp, walk back out over the causeway. Between nights a **director** reads what you
did (where you lingered, what you stared at, which doors you trusted, whether you spoke to the
keeper) and rewrites the house for the next night: it seals the doors you relied on and opens
ones you never saw, moves the thing you stared at into the Lamp Room, puts the oil can in the
room you avoided, turns the room you hid in red, puts the keeper where you stood, writes you a
note. When you feed the Lamp, the house changes again behind you.

The director may only change the house through a fixed set of edits, every edit is checked, and
every new version of the house is **played by headless bots** before you see it, so a night can
never be impossible to finish.

## Run

```
cmake --build --preset ninja-release --target second_shift
./build/release/bin/second_shift            # title, then the night you are up to
./build/release/bin/second_shift --new      # start again from night 1
```

Windows: `cmake --build --preset windows-release --target second_shift`, then
`build\windows\bin\Release\second_shift.exe`. The game uses RELIEF's models and sounds; the build
copies them next to the executable (`second_shift_assets/`).

Controls: WASD walk, mouse look, E or left click to use, M toggles the house map, Esc pause.
Between nights, Tab shows the director's notes: what it changed and why, what it was refused, and
what the bots found.

## The director

Without an API key the director uses its own rules (`--offline` forces this). To let Claude
plan the house, set an API key before starting the game:

```
export ANTHROPIC_API_KEY=...        # or ANTHROPIC_AUTH_TOKEN for a bearer token
export SHIFT_MODEL=claude-opus-5-5  # optional; this is the default
export SHIFT_API_URL=...            # optional; another Messages API endpoint
```

The request goes to the Messages API through `curl` (the key is passed in a temporary header
file, never on the command line) with structured output: the reply must be JSON that matches the
edit schema in `Director.cpp`. If the call fails, is refused or does not parse, the night is
planned by the rules instead, and the notes say so.

Whatever planned them, the edits then go through the same three gates:

1. **Each edit is validated** (`applyEdit`): a known op, a real room, door, spot or prop, plain
   short text with no links, no more than three door changes per phase, nothing placed on a taken
   spot, and the late (after-Lamp) changes may only touch doors and the keeper.
2. **The house must stay sound** (`checkInvariants`): the front door open, the Lamp reachable, the
   oil can reachable, and after the Lamp a way back out to the porch.
3. **Bots play it** (`runShiftBot`): the house is built headless with real colliders, and a bot
   with the game's own first-person controller walks an A* route to the oil can, picks it up
   through the game's interaction rules, feeds the Lamp, takes the late changes and walks out.
   If it cannot (a chair in a doorway, a sealed route), the director drops edits one at a time,
   from the last, until a bot finishes the night, and records what it dropped and why.

The edit ops: `seal_door`, `open_door`, `move_prop`, `add_prop`, `remove_prop`, `set_look`,
`set_mood`, `move_keeper`, `keeper_lines`, `keeper_absent`, `add_note`, `remove_note`.

## Tools

- `--selftest` plays all three nights with a scripted player (night 1 stares at the clock and
  hides in the kitchen; later nights read the note and talk to the keeper), runs the rule
  director between nights, saves screenshots (`second_shift_n{1,2,3}_*.png`,
  `second_shift_interlude_{2,3}.png`) and `second_shift_selftest.json`, and quits with
  `selftest PASSED` (exit 0) or `selftest FAILED` (exit 1). Add `--offline` to keep Claude out of
  it. `--speed N` sets simulation steps per frame (default 4).
- `--revise` runs the director once on the saved progress, without a window, and prints what it
  would change. Useful for trying a prompt or a model: `SHIFT_MODEL=... second_shift --revise`.
- `--save-dir DIR` keeps progress somewhere else. Each night also writes
  `telemetry_nightN.json` and `revision_nightN.json` there.
- `second_shift_tests` (doctest, label `unit`): the base house is sound, bad edits are refused,
  bots catch a blocked doorway, the rule director over two nights, and the Claude schema.

## Files

- `src/Plan.*`: the house as data: rooms, doors, props on nine spots per room, moods, notes,
  the keeper, the late changes; JSON in and out; reachability.
- `src/Builder.*`: turns a plan into a world (RELIEF's kit pieces, lights, colliders,
  interactables, the Lamp and keeper rules). The same code builds the game and the bots' house.
- `src/Telemetry.*`: what the player did on a night.
- `src/Director.*`: edits, validation, the rules, the Claude call, and `revise`.
- `src/Bot.*`: the nav grid and the bot that plays a night headless.
- `src/SecondShift.*`: the scenes (title, night, interlude, ending), save, the self test.

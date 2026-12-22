# WRACKLINE (working title)

The movement and shooting test for a solo extraction shooter against robots: does running, climbing,
sliding and shooting feel right? The yard is grey boxes; the robots, the guns and
the player are the Stage 03 models (`--pass-02` brings the three robots and the boxes from before back,
`--grey-player` only the boxed player). One yard of 120 by 80 metres and a field on two sides, seven areas:

1. **Movement course**: hurdles of 0.5, 1.0, 1.2 and 2.0 m, a crawl space, a wall too high to climb,
   ramps, gaps of 4 and 6 m, drops of 3, 5 and 8 m.
2. **Water tank**: 0.3, 0.7, 1.2 and 2 m deep, and a strip of silt.
3. **Firing lane**: targets at 10, 25, 50 and 80 m, a rack of plates, a Drover that stands still, and a
   board with damage, time to kill and hit rate.
4. **Drover pen**: one Drover on patrol, with cover and a way round on both sides.
5. **Mixed arena**: a Drover, a Lark and two Pickers around a ruin, with a roofed corner the Lark won't dive
   at and ledges of 0.6 m that lift you over the Pickers' pulses. They come back when cleared.
6. **Bulwark ground**: 63 by 47 m of open ground with the Bulwark on patrol, concrete blocks of 1.2 and 2.5 m,
   two sheets of metal its rail gun shoots through, and a platform of 3 m to drop onto its roof from.
7. **Model show**: all six robots, the player and the three guns standing still, with their names. The Locker and the Gantry
   are only here: they have no fight and no animation yet.

Health only comes back from items: a bandage gives 40 over three seconds, while you can walk but not shoot.
You start each area with two and can carry four; the pale tins with an ochre band around the pen, the arena
and the drop tower are more. Firing, jumping, rolling, reloading or H again stops it and keeps what it gave.
The roll covers 4 m in 0.6 s the way you are moving (backwards when standing still) and fits under the crawl
space. It gives no protection, and the gun is ready 0.2 s after it.

Not in this test: inventory, extraction, the tide, rival scavengers, progression, the line gun, final art.

## Build and run

It builds with the engine (`SD_BUILD_GAMES`, on by default) as the target `wrackline`; its assets are
copied to `bin/wrackline_assets/`.

```sh
cmake --preset windows && cmake --build --preset windows-release --target wrackline   # Windows
cmake --preset ninja-render && cmake --build --preset ninja-render --target wrackline # Linux
```

## Controls

| | Keyboard and mouse | Gamepad |
|---|---|---|
| Move, look | W A S D, mouse | sticks |
| Sprint | Left Shift | L3 |
| Jump, climb | Space (hold to climb) | A |
| Crouch, slide out of a sprint | Left Ctrl or C | B |
| Roll | Left Alt | RB |
| Aim, fire | right, left mouse | LT, RT |
| Reload | R | X |
| Use a bandage | H | D-pad down |
| Change gun | 1 2 3 or wheel | Y |
| Swap shoulder | Q | D-pad up |
| Restart the area | F5 | |
| Pause, jump to an area | Esc | Start |
| Old or new movement | F4 | |
| Old or new reload | F6 | |
| Speed and frame rate line, engine stats | F2, F3 | |

## Changing the numbers while you play

**F1** opens a panel with a slider for every number, over the running game (when the editor is built too:
`SD_BUILD_EDITOR`, on by default). Click the game to play with the panel still up. Changes are kept in
`tuning.json` in the player's folder; **Copy changes** puts them on the clipboard, **Reset all** goes back.

The same numbers are text files, for when there is no panel:

Every number is in `movement.json`, `weapons.json` and `robots.json` in `assets/data/`. The running game
reads the copies next to it, in `bin/wrackline_assets/data/`: edit one, save, and it applies within half a
second (also in Release). A file with a mistake is refused and says so on the screen. Carry the values you
like back to `games/wrackline/assets/data/`, because the next build copies those over. The defaults in
`src/Tuning.h` are the design document's, and a test keeps the shipped files equal to them; change both.

**F4** changes between version 3's way to draw the movement and the new one, in the middle of a move too: feet that
plant and step, a body that leans, a camera without edges. Speeds, jumps and where the body goes are the same in both.
The `Motion` section has the numbers of the new one (how far you turn before the feet follow, step time, bounce, lean,
how much the view drops back and tips); `Fluid` off is the old way.

**F6** does the same for the reload: version 4's, or the new one, in which the hand goes where the magazine goes and
every sound comes when its part is seen to move. How long a reload takes and when it counts is the same in both. The
new one also keeps an R pressed a moment too early (in a roll, between two shots) for 0.8 s. The `Reloading` section
has it as `New Reload`, and two rules that are proposals and off: `Seated Magazine Counts` (broken off after the new
magazine clicked home, the gun is loaded) and `Broken Off Keeps Its Time` (a normal reload taken up again does not
become the longer one of an empty gun). The Scupper changes its whole drum, 6 shots in 2.4 s; `Shell By Shell` with
`Magazine` 5 and both reload times 0.55 is how it was.

Toggles for sprint, aim and crouch, inverted look and camera shake are under `Controls` in `movement.json`.
Mouse speed and volume are in the menu, and are kept in `settings.json` in the SDL pref path
(`%APPDATA%\Standard\Wrackline\` on Windows).

`session.log` in the same folder says when the game started, when it closed and why. A start with no end
under it means it crashed or was stopped from outside.

## Command line

| | |
|---|---|
| `--area N` | straight into an area: 0 course, 1 water, 2 firing lane, 3 pen, 4 arena, 5 Bulwark |
| `--shot N` | a staged moment for screenshots, 1 to 11, or 0 for the menu (with `--frames`, `--capture`) |
| `--size W H` | window size |
| `--panel` | start with the slider panel open |
| `--reel <folder> [--old] [--side]` | plays the same 21 second run every time and saves every picture of it, sixty for each second of the game; `tools/reel.sh <folder>` makes videos of it with version 3's movement and the new one side by side |
| `--reel <folder> --reloads [--old] [--side] [--every N] [--part N]` | the same for the reloads, seven short parts; `tools/reload-reel.sh <folder>` makes videos of the old and the new ones side by side |
| `--selftest` | presses real keys on the real scene and exits 0 or 1 |

## How it is built

- `Tuning`: every number, described once with the engine's reflection.
- `PlayerMotor`: the body, on the engine's `CharacterController`. `Guns`: ammunition, rhythm, spread, recoil,
  and what a hit does to plates, weak points and parts. `Camera`: the shoulder camera and the gun's line.
- `Footwork`: where the drawn feet stand and step. `PlayerModel` poses the rest of the body over them.
- `Reload`: when each thing in a reload happens and what the gun, the hand and the magazine do then. `Guns` takes its
  sounds from it and `PlayerModel` its picture.
- `Robots`: what all robots and targets share. `Drover`, `Lark`, `Picker` and `Bulwark`: how each one fights and dies.
  `Chassis`: bodies on wheels. `Breakup`: pieces that tear off. `Yard`: the level, in code.
- `Sim`: all of that together, without a screen. The tests run it.
- `YardScene`: devices in, picture and sound out, with `PlayerModel`, `Effects`, `Sounds`, `Hud` and `Menu`.

The dot is honest: a shot looks along the camera first, then flies from the muzzle to that point as a real
bullet with speed and drop. If something close is in the gun's way, an amber cross shows what it will hit.

`tests/Feel.h` plays moves at any frame rate and measures the drawn figure: how far feet glide, what jumps, how deep
soles sink. `wrackline_tests -tc="feel table" --no-skip` prints it for every move.
`-tc="reload table" --no-skip` does that for the reloads (`WL_OLD=1` for the old ones).

`ctest -R wrackline` runs the unit tests; `gameplay: wrackline` is the self-test (needs `SD_RENDER_TESTS`).

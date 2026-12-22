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

Not in this test: extraction, the tide, rival scavengers, progression, the line gun, final art.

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
| `--loot` | the yard with loot in it, see below. `--seed N` decides the cases (1 if left out) |
| `--loot-shot N` | a staged moment of that for screenshots, 1 to 7 |
| `--storage` | what you own at home and what you take along, see below |
| `--storage-shot N` | a staged moment of that for screenshots, 1 to 3 |
| `--home` | High Staithe between raids, see below. `--seed N` decides a new game's stock, contracts and raids |
| `--home-shot N` | a staged moment of that for screenshots, 1 to 10 |
| `--selftest` | presses real keys on the real scene and exits 0 or 1 (with `--loot`, `--storage` or `--home`: that part's own run) |

## Loot, the pack and supply cases (`--loot`)

Three to five white cases stand in the yard. Hold E for three seconds to open one; machines hear it from 15 m.
The movement and shooting test without `--loot` has none of this, and no weight on the legs.

| | Keyboard and mouse | Gamepad |
|---|---|---|
| Pick up, open a case (hold) | E | hold X |
| Open or close the pack | Tab | View |
| In the pack: take and place a stack | click, drag, or arrows and Enter | stick or D-pad, A |
| half of it | right click or F | X |
| to or from the case, or else its place on you or the pouch | E | RB |
| drop it on the ground | G, or drag it off the panels | Y |
| put back, close | Esc | B |
| Save the loot, load it | F6, F7 | |
| New cases from the next seed | F8 | |
| Parts of a broken machine (a stand-in, another kind each time) | F9 | |

The game goes on behind the pack, and you can walk with W A S D. Items are in `assets/data/items.json`, the
limits, the cases' places and what is in them in `assets/data/loot.json`; both apply while the game runs.

## What you own, and what you take along (`--storage`)

Your storage on the left, what you wear and hold in the middle, the pack and the dry pouch on the right. It starts
with sample things. **Set out to the yard** takes the kit into the loot yard, which stands in for a raid: F10 there
brings you home with everything, and going down leaves you only what is in the pouch.

| | Keyboard and mouse | Gamepad |
|---|---|---|
| Take and place a stack | click, drag, or arrows and Enter | stick or D-pad, A |
| half of it | right click or F | X |
| to its place in the kit or the pack, or back | E | RB |
| put a part on a gun | place it on the gun | the same |
| take all parts off a gun | R | Y |
| read on, when what a thing does is longer than its place | Page Down, Page Up | right stick |
| all, guns, gear, salvage, goods, papers | 1 to 6 | LB for the next |
| put back, close | Esc | B |
| start over with sample things | F8 | |

It is saved after every change, in `storage-test.save` in the player's folder. The guns you fire in the yard are
still the test's own, whatever you packed.

## High Staithe between raids (`--home`)

The storage, three traders, the town's contracts, five workshops, and building with what you learned from drawings.
**Go out** is a raid nobody plays: the game opens real cases, breaks machines and fills the pack within its limits,
and two in three come home. Then the traders restock and new contracts come up.

| | Keyboard and mouse | Gamepad |
|---|---|---|
| Page to the left, to the right | Q, W, or click | LT, RT |
| Choose, then how many | arrows, Enter, or click | stick or D-pad, A |
| One more or less, ten | Left Right, Up Down | the same |
| The most | F | Y |
| Next trader | X | X |
| To "Go out" | G | View |
| Back, close | Esc | B |
| Start over; some of everything and 500 chits | F8; F9 | |

It is saved after every change, in `home-test.save` in the player's folder. Prices, stock and contracts are in
`assets/data/market.json`, workshops and recipes in `assets/data/workshop.json`; both apply while the game runs, and
a mistake in one leaves the old numbers in place and says where it is.

`wrackline_market_sim` plays many raids with a simple player and prints how often something new comes, how the money
goes and what is missing. Try numbers with it before you play them: `--seeds N`, `--raids N`,
`--raider slow|usual|good`, `--data DIR`. It is built with the tests.

## How it is built

- `Tuning`: every number, described once with the engine's reflection.
- `PlayerMotor`: the body, on the engine's `CharacterController`. `Guns`: ammunition, rhythm, spread, recoil,
  and what a hit does to plates, weak points and parts. `Camera`: the shoulder camera and the gun's line.
- `Robots`: what all robots and targets share. `Drover`, `Lark`, `Picker` and `Bulwark`: how each one fights and dies.
  `Chassis`: bodies on wheels. `Breakup`: pieces that tear off. `Yard`: the level, in code.
- `Sim`: all of that together, without a screen. The tests run it.
- `Items`, `Pack`, `Loot`: what can be carried, the slots, and the things in the world, without a screen.
  `PackScreen` shows them, and `LootScene` adds them to the yard for `--loot`.
- `Home`: the storage, the kit you get ready, going out and coming back; and `HomeFile`, one file with a section for
  each part of the game at home. `Compare`: two things side by side in numbers. `StorageScreen` shows it,
  `StorageScene` runs it for `--storage`, and `ItemUi` is the look of a slot on every screen.
- `TownData`, `Town`: money, traders, contracts, morale, workshops, drawings and building, without a screen. `Town`
  reaches the storage through `Holdings`. `HomeScreen` shows it and takes other screens as pages, `PretendRaid` is the
  raid nobody plays, and `HomeScene` runs all of it for `--home`.
- `YardScene`: devices in, picture and sound out, with `PlayerModel`, `Effects`, `Sounds`, `Hud` and `Menu`.

The dot is honest: a shot looks along the camera first, then flies from the muzzle to that point as a real
bullet with speed and drop. If something close is in the gun's way, an amber cross shows what it will hit.

`ctest -R wrackline` runs the unit tests; `gameplay: wrackline`, `gameplay: wrackline_loot`,
`gameplay: wrackline_storage` and `gameplay: wrackline_home` are the self-tests (need `SD_RENDER_TESTS`).

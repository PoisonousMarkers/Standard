# The display in a raid: design

As it is in the code on 24 December. The source is `games/wrackline/src/Hud*.h` and `RaidHud.h`. Their comments say more.

## The idea
The display is part of the suit's armour. It is built like the guns and the machines: off-white ceramic shells with straight
chamfers, thin dark gaps, slots and a few black fasteners, over a graphite core. Nothing in the general look comes from the sea.
Only the tide's own part does, and that belongs to the first map.

- Graphite lies under everything that has to be read. Ceramic is what is in your hand, and a number that is low.
- A block that stays is a graphite tray with one piece of shell on the side of the screen's edge. What comes and goes is the tray alone.
- Detail comes from more truth inside a few blocks: what is spent, plates that break one at a time. Never from ornament.

## Rules
- Units: 1920 x 1080, whatever the screen's pixels are. Margins: 56 at the sides, 40 above and below.
- Amber only for a weak point. Red only for what wants to kill you, and for health you lose. Blue only for you and for ways out.
- A low value turns round: a ceramic plate with dark figures. It pulses slowly three times, then stays.
- Every word lies on graphite or ceramic. Over the open world there are only marks and very short words, each with a dark edge.
- Two voices: Barlow for words and figures, Routed Gothic (engraved) for what never changes. Engraved print carries nothing you need.
- No words under 19 units, and nothing under 13 pixels on any screen. Under 16 pixels the print is a little bolder.
  A line that stands still has its baseline on whole pixels. A line that moves is not snapped, so it doesn't hop. All of this is in `HudInk`.
- Nothing flashes faster than once a second, except the two points of a machine about to fire.
- A thing appears in 150 ms and leaves in 120 ms. It holds 4 s after its last change and fades in 400 ms.

## Parts
| Place | Part | Code | Shown |
|---|---|---|---|
| Top middle | Compass tape with the bearing. On it: ways out (blue), the lost pack, the task, your course, machines that hunt (red) or search | `HudTop` | always |
| Under it | The clock: time left, and in its window how the raid runs. Marks for when the shown ways out close | `HudTop` | always. The last minutes: it turns round |
| Under that | One line that says what happened. News of the raid: what is awaited, what is here, what is dangerous | `RaidHud`, `HudTop` | a few seconds, or while it lasts |
| Top left | The place's name, the hazard's line under it and the hazard's instrument in a mount. Below: the task, and the lost pack | `HudTop`, `HudHazard` | always. No hazard: only the name |
| Top right | The two nearest ways out: sign, name, time, distance, an arrow that turns with you | `HudTop` | always. V held: all of them, a mark over each in the world, and the hazard's numbers |
| Bottom left | An eight-sided shell: health as twenty cells with the number inside, breath on an inner track. Beside it vest plates, bandages and stims with their keys, how far you are heard | `HudBody` | always. Breath only while used |
| Bottom right | Gun card: key, name and level, picture from the side, magazine large, reserve, a mark for each round. The other guns as thin strips. Gadget tiles and the line gun beside it | `HudGear` | always. Reload, swap, low and empty change it |
| Right, over it | What you just picked up, with what still needs it. The load, and when it slows you | `HudGear` | 3 to 4.5 s |
| Middle | The aim of each kind of gun, five marks for what a shot did, magazine arc and range while aiming. The plate of the machine you aim at: its plates and its core | `HudAim` | gun up |
| Around it | Who has noticed you, and from where you were hurt, on a ring that keeps off your figure | `HudAim` | when it happens |
| At the thing | The prompt card: key, verb, name, picture, weight, what needs it. A dot on the thing and a line to the card | `HudPrompt` | in reach |
| Low or middle | One hint with its keys drawn as caps | `HudHint` | while the raid gives one |

## A map's own hazard
The clock, the ways out and the place's name belong to every raid. The hazard belongs to the map. The Flats have the tide (`HudTide`).
A map without one shows a straight track of time and only the place's name.

Another map adds its own in three steps:
1. Write a class with the face `HudHazard` (`HudHazard.h`). `read` takes what it needs from the raid once a frame.
2. Give its words: `phase()` ("Low tide"), `urgent()`, `here()` (the line under the place's name, with a time) and `more()` (numbers while V is held).
3. Give its three drawings: `level(share)`, which the clock puts its marks on, `course()` in the clock's window, and `instrument()` in the mount.
   `run()` draws the usual line with its body.

Then the map's `RaidLand::hazard()` returns a new one. Nothing else in the display changes. `--hud 31` and `32` show a storm that no map has, to try this out.

## What the game tells the display
`HudState` (`Hud.h`) is the body, the guns and the aim. `RaidHudState` (`RaidHud.h`) is the raid. The newer fields:

- **Line gun** (`HudState`): `lineGun` you have one, `lineAimed` it is in the hand, `lineReady` 0 to 1 while it is wound in, `linePulls` the winch at work,
  `linesUp` lines that hang, `atDot` what it would do where you aim, `dotWorks` whether it would. Its key is `keys.line`.
- **Hint** (`RaidHudState::hint`): one short sentence. A key stands in square brackets: "[Ctrl] to crouch." Empty: it goes.
  The hint moves out of the way of what is in `busy`.
- **Task** (`RaidHudState::task`): `title`, `line`, `key` (only while it can be pressed), `count` of `of` (`of` 0: not counted), `where` for the compass and
  the mark in the world, `done`. A teaching raid that knows its place only in the picture uses `goalOf`, `goal` and `mark...` in its place.
- **Need**: `HudPrompt::need` and `HudFind::need`, "3 more for Deck repairs". Empty: nothing wants it. `rare` is 0 to 3 pips on both.
- **Prompt** (`HudState::prompt`): `key` ("E", "Hold X", or empty when it can't be done), `verb`, `thing`, `more`, `item` or `sign` for the picture,
  `count`, `held` 0 to 1, `at` in pixels when the thing is in the picture.
- **Keys** (`HudKeys::of(pad, gadget)`): what to press as the player holds it now, keyboard or pad.

## Looking at it
`wrackline --hud N` shows a staged situation without a raid. The list is at the top of `HudStage.cpp`. `--hud-back FILE` puts a picture behind it,
`--hud-bare` leaves the raid's part (the top) off. `--flats --raid-shot 150` to `164` stand on the real ground. The pictures are made by `tools/art/wrackline_ui/hud*.py`.

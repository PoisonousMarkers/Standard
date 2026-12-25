# What the line gun and the teaching raids need on the screen

Answer to the HUD thread. Working code to replace is on `wrackline-full-run-line` and `wrackline-full-run-teach`
(`line-and-first-raids-wip.bundle`), later in the next common base. Only the drawing should change; the fields can stay.

## Line gun (`HudState`, filled in `YardScene`, from `m_sim->line()`)
| Field | Says | When |
|---|---|---|
| `lineGun`, `lineAimed` | you carry one (Tool slot, key F); it is in your hands | always |
| `lineReady` | 0 to 1 while the line is wound back in; 1 = ready | after each shot |
| `linesUp` | how many lines hang. There is a most, the oldest comes down | above 0 |
| `atDot`, `dotWorks` | what the hook would do there, in words from `lineSays()`: "Strip the plate", "Trip it", "Fix a line, 15 m", "No way along a line there", too far, slips off; and whether it holds | while aiming |
| `linePulls` | 0 to 1 while the winch pulls at a plate or a wheel; a hit or losing sight lets go | pulling |
| `doing` | the prompt: put away, let go, turn round, "Along the line" | as before |

The dot is not where a gun shoots, so it wants its own look. The word beside it matters more than the range.

## Teaching raids (`RaidHudState`, filled in `RaidScene`, from `FirstRaids`)
| Field | Says |
|---|---|
| `goal` | one line, one task at a time, for the whole of that step. There are no counts such as 2 of 3 |
| `mark`, `markAt`, `markAhead`, `markDistance` | one place in the world: a case, a way out, a machine or a spot. At the edge of the screen when it is behind you. No distance under 6 m |
| `hint` | one short sentence with its keys in [ ], drawn as keys: "[Ctrl] to crouch. Low, you are harder to notice." Up to 2 rows. It comes and goes, and the task stays |

A hint about the pack also shows over the pack, so it needs a place there. The others wait until it is closed.
So a task card and one marker, as you suggested, plus a place for one hint near the prompt.

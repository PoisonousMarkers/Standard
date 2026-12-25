# Paused: opening a chest, and movement round 2

Paused on 23 December 2026 because Mark-Ryan asked for work in succession. Nothing is running. Turn order: chests first, then round 2.

Handed over already: round 1, `../wrackline-movement-round-1.bundle`, commit f1975653 (for version 4).

Here: `wrackline-movement-round-2-parts.bundle`, three branches. Each starts at f1975653 and is finished and tested by itself. They are NOT joined yet.

| Branch | Commit | What | Tests in its own copy |
|---|---|---|---|
| `chest` | 89232f4 | hands open cases, wrecks and bags, then search | 804 passed |
| `round2-body` | see bundle | slide, jump, stops, roll into a stride, aimed stance, less head bounce | 803 passed |
| `round2-guns` | 13c93ec | reloads worked at the chest, sprint and jog carry, aim, stowed guns, bandage | 801 passed |

## Next steps
1. Put `chest` on the newest version first, look at it again picture by picture, hand it over.
2. Join `round2-body` and `round2-guns`. Expected clashes in `PlayerModel.cpp`: guns on the back near the ground (all three touch it), `b.lift` on landing against the new jump, head and chest lines.
3. Film everything at every drawn frame and check back-to-back frames for flicker and strange motion. Fresh, picky reviewers, then another full pass.

## Standard to reach (Mark-Ryan, 23 December)
Someone who does this for a living should be impressed. Study references of the real thing, spend most of the time looking and improving, zoom in, check back-to-back frames, throw out and rebuild what stays off. Treat "done" as a first draft: a fresh critic, then another full pass, then a sharp final film, and say what is still weak or unchecked. Settle creative questions without asking.

## Known weak points
- Chest: the figure is drawn up to 1.1 m from the real body while it kneels at a case, so shots hit where the body really is. This is too much and has to be solved (options: let the body really step up, or shorten the step). Brief knee clip at the case's corner when opened from behind. Hands 5 to 6 cm off the edge at worst.
- Slide hardly changes in its middle and ignores slopes; knees stay bent 0.3 s after a stop.
- The Halyard's magazine is hidden from the player's camera for much of its reload. On the left shoulder the stowed gun covers part of the view. Two long guns look bulky.
- `round2-body` changed one older test on purpose: "the body leans the same at any frame rate" now wants a forward lean in a stop instead of a backward one.
- Not looked at: gun-part swaps, chest at the left shoulder, long idle.

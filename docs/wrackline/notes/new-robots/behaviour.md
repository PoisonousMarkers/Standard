# How the nine new robots behave

24 December 2026. Commit `5b468e9`, ref `robots-alive` in `robots-alive.bundle` (needs `665e510`, early base 13). Local commits only: nothing is pushed or merged, and the demo is as it was.

**To see them:** `wrackline --flats --robots skua,rookery,lurcher,mantlet`. Up to four names from: skua, rookery, lurcher, mantlet, bailiff, heron, gannet, urchin, conger. Without the option a raid has the same line-up as before.
For one fight on film: `wrackline --fight Skua --film <folder> --shoot "4:part_duct_FL:0"`.

| | How it fights | How you take it down |
|---|---|---|
| Skua | Circles you, a burst of sixteen, and eight missiles to where you are going | Flies on three motors, slower and lower. On two it falls. |
| Rookery | Keeps off and lets go its drones, which flare up and dive at you | Each drone you shoot off costs it lift. With two left it comes down, and with three it comes for you. |
| Lurcher | Runs, plants its feet, warns, fires | Walks on three legs, drags itself on two |
| Mantlet | Comes straight on behind its plates and walks its fire up to you | Shoot off the plates, the gun, or a track. On one track it only turns. |
| Bailiff | Cannon from afar, a pile driver up close | Each attack goes with its arm. A knee brings it down to kneeling. |
| Heron | Lands to fire a rail that freezes its aim just before the shot | A wing keeps it on the ground for good, the rail leaves it nothing to shoot with |
| Gannet | Bombing runs, six in a row across where you stand | Three engines, it flies on two. A bomb hit in its bay takes most of it. |
| Urchin | Rolls at you, opens, fires all round | Nothing hurts it while it is shut. Lost blades leave gaps. |
| Conger | Circles, fires, rears up and bites | Break a joint and everything behind it is gone |

All warn before each attack (light and sound), notice and lose you, hear, flee the tide, save and load in the middle of a fight, and leave wrecks to search.

## Checked
- All 1,006 tests pass on this commit.
- One of the tests is new and plays raids on the whole map with all nine on their posts: they go their rounds, stay on the ground, and one of each kind comes for the player. One step of the game takes 1.5 to 3.4 ms here without drawing, with 61 machines.
- Damage a standing or strafing player takes in 45 seconds, beside the first set (measured before the last fixes to the Bailiff and Conger, and before a small raise for Urchin and Gannet).

## Follow-up: they know of the others

Commit `0b5a6953`, ref `robots-team` in `robots-team.bundle` (needs `6f5d7d65`, base 14).

- **Round each other.** Each has a size, weight and height. On the ground they go round everybody and make room, except in the middle of an attack or when they can't move any more. In the air they keep off each other, and a Gannet, which can't stop, goes over.
- **Looking for you.** They go to one place after another where you could be, and give up when they have seen them all. A Heron looks at the places from its roost, then goes to look from elsewhere.
- **Your sides.** They prefer a side of you that no other robot has, and start no burst or rail shot through a friend. A Mantlet whose line stays blocked drives round to a clear one.
- **They follow you a little out of their area** and come back, as the first set does.

Left out, because it fits badly:
- Taking cover (only the first set does): a Mantlet and a Bailiff are their own cover, and the others live from moving.
- An Urchin fires all round and a Bailiff lobs over heads, so neither minds a friend in the way. A Gannet's bombs and the Rookery's drones don't either.
- A Conger counts with its front only. Others may walk through its tail.
- Two Urchins head-on in a passage one robot wide can stand there for up to nine seconds before one turns to another place.

Damage in 45 s to a player who doesn't shoot back, alone with one robot in the yard, mean of four runs:

| | standing | strafing | core health |
|---|---|---|---|
| Drover | 428 | 40 | 240 |
| Locker | 56 | 0 | 180 |
| Bulwark | 520 | 342 | 700 |
| Skua | 388 | 86 | 320 |
| Rookery | 132 | 88 | 420 |
| Heron | 228 | 0 | 380 |
| Gannet | 72 | 0 | 620 |
| Lurcher | 305 | 56 | 300 |
| Urchin | 61 | 97 | 300 |
| Conger | 398 | 195 | 520 |
| Mantlet | 794 | 32 | 900 |
| Bailiff | 502 | 216 | 1300 |

Checked: all 1,075 tests. In ten one-minute fights on the map with them on the posts, none stood inside another on the ground; two Skuas came too close for half a second once, and after a stronger push the same fight had none.

## Not checked, or still weak
- Nobody has played against them with a mouse and a real graphics card. Difficulty is measured with a player who does not shoot back.
- Sounds are the synthesised ones only, tested for being there. I cannot hear them, and footsteps, the pile driver and the Urchin's opening have no recordings yet.
- Each kind has its own model in graphics memory, so three or four kinds in one raid.
- Pickers keep their posts, because many are in rooms and pipes.
- On posts under water at the start they wait for the ebb, just as the Drovers do.
- The Conger needs mud, sand or snow. It only fits the first map and others like it.

## For whoever merges
- With `new-robots.bundle` (`158d18d`) there is one conflict, a comment in `main.cpp`: take their line for `--fit` and mine for `--model`.
- `src/Roster.*` only tries line-ups. The thread for seeded raids decides who stands where, and may drop the call in `RaidScene.cpp`.
- Damage numbers are in `assets/data/robots.json` and `src/MachineTuning.h`, and must match.

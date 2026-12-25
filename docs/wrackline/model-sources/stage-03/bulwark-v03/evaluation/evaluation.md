# Bulwark armour v03 in the engine: evaluation

22 December 2026. For Mark-Ryan, Ryan and Astra. Nothing is adopted: the joined demo, version 4, pass 02 and the main
checkouts are unchanged, and nothing was pushed, merged or started on the PC. **Nobody has played this.**

## In short

- **At rest, v03 is better.** Its six hull tiles and two turret cheeks no longer cross the hull or the turret, which is
  what flickered. Bones, names, hit boxes, health groups and the order in which tiles fall are unchanged.
- **When a hull side tile comes off, it goes through the suspension arm every time**, with version 4's model and with v03
  (168 of 168 tiles on living robots, each). v03 shortens it: median 383 ms instead of 450 ms.
- **The cause is the shape together with the release.** Every side tile closes all round the pin of an arm, with the arm's
  thick shoulder outside and the hull inside. No whole tile can leave that place without crossing something, whichever way
  the code moves it.
- **Two other releases are built as options.** Straight down still crosses the pin, but hidden behind the arm. In two halves
  crosses nothing while it lets go. Whether to use one is Ryan's choice.

## What the game does now

A hit that takes a third of a side's 150 health breaks the tile nearest to the hit. In version 4 it swings outward on its
lower edge or one of its side edges, by 37 to 52 degrees in 0.20 to 0.29 s, with a slight shake, then flies off with the push of the shot
and falls. Loose tiles pass through living robots by design; only wrecks stop them.

## Measured in the game's own code

208 robots for each row, 60 steps a second, the same random numbers in every row: 48 standing, 48 on uneven blocks up to 18 cm, 48 in a
fight (32 of them moving at that moment), 24 without a wheel, 24 losing turret or front tiles, 16 dying. The table is about
the 168 hull side tiles of living robots, and leaves out the hull itself.

| Model | Release | Tiles that go through something | While letting go | Contact in all, median | Deepest, median |
|---|---|---|---|---|---|
| Version 4 | swings out (now) | 168 of 168, arm | 100% of steps | 450 ms | 123 mm |
| v03 | swings out (now) | 168 of 168, arm | 81% | 383 ms | 111 mm |
| Version 4 | 1: straight down | 168 of 168, arm | 100% | 217 ms | 38 mm |
| v03 | 1: straight down | 168 of 168, the pin | 80% | 133 ms | 48 mm |
| Version 4 | 2: two halves | 168 of 168, arm | 80% | 150 ms | 38 mm |
| **v03** | **2: two halves** | **41 of 168, later on** | **none (0 of 2,688)** | 150 ms, of those 41 | 34 mm |

- The 41 are pieces in free flight that meet a wheel (22), the gun (12), the turret (9) or another tile (12).
- **On a dying robot** even the halves of v03 meet a folding arm (33 of 69 tiles) or its lower part (47 of 69) after letting go.
- With version 4's model the options help less, because its tiles have no hole and already cut into the arms at rest.

## Can a player see it?

Measured as the line where tile and arm cross, as far as nothing hides it, in a 1920 by 1080 picture while aiming, from the
side that was hit. The Bulwark keeps 15 to 40 m away.

| v03, from 15 m | Longest visible line, median | Visible for, median | Tiles with more than 5 px |
|---|---|---|---|
| Swings out (version 4's model: 91 to 102 px, 317 to 433 ms) | 72 to 86 px | 300 to 333 ms | 168 of 168 |
| 1: straight down | 0 px | 0 ms | 16 to 53 of 168, nearly all a wheel later on |
| 2: two halves | 0 px | 0 ms | 24 to 29 of 168 |

At 5 m the swing shows 239 to 289 px, at 25 m 42 to 50 px. So it **can** be seen: about a third of a second, as a line about
2 cm long on a normal desktop screen. Whether anybody notices it in a fight is not something these numbers can say. In the
still picture from 15 m the swinging tile is hard to make out behind the arm (`from-15-m.png`). Up close it is plain
(`release-side-by-side.gif`, about a quarter of real speed).

## How this differs from Astra's 634 of 648

Both are right. Repeating Astra's sampling with separate code gives exactly 648 of 648 for version 4 and 634 of 648 for v03. The 14 free
poses are the first 1.4 to 2.9 degrees of the swing, before the edge of the hole reaches the arm.

| | Astra | Here |
|---|---|---|
| Poses | 108 a tile, evenly spaced to 0.9 rad, three hinges | the steps the game really makes: slow at first, 0.64 to 0.90 rad, with shake |
| Counted | poses | tiles, and time |
| Suspension | at rest | moving, on blocks, a wheel gone, dying |
| After letting go | not included | until the tile lies on the ground |

## The three releases

| | For | Against |
|---|---|---|
| Swings out | Reads well, thrown towards you, nothing to do | Through the arm every time |
| 1: straight down | Code only; the crossing is hidden behind the arm | Less lively; the tile lands under the robot, and wheels then pass through it in some cases (70 of 168) |
| 2: two halves | Touches nothing while letting go on v03 | The upper half can meet a turned gun or turret; the game cuts the model itself for now, and proper halves would be a model job |

A third way needs the model only: a slot at least 98 mm wide from the hole to the tile's top edge would let a whole tile
drop free. Measured offline at the arms' limits, not built. At 100 mm it removes about 92 cm² of armour, which the arm covers when
seen square on.

## Also checked

- **v03's files**: archive 9,777,964 bytes, SHA-256 33d452a0…7e46; sixteen meshes changed, everything else is identical. The
  eight new tiles are inside the hit boxes. Distances: 5.2 mm to the hull, 5.5 mm to the turret, 7.7 mm to the arms. No nearly
  parallel surfaces within 3 mm are left between cheek and turret.
- **Uncovered hit box**: 7.2% of a hull tile's box shows no tile (version 4: 4.2%), of which the hole is 3.0%. The arm covers the
  hole from straight ahead.
- **Automatic, Linux**: 117 of 117 tests (18,968 assertions), four of them new. The self-test passes as version 4 and with v03 in two halves.
- **Without options it behaves as version 4**: a fresh reviewer ran both builds side by side for four robots, with
  identical movement and random numbers, and repeated a sample of the measurements with separate code. The reviewer's findings are
  fixed, apart from the last point in the next section.

## Not checked

- Windows, human play, sound, and how noticeable any of this is in a fight.
- Flicker while moving: the crossing surfaces are gone and still pictures are clean, but no moving comparison was made.
- On living robots only the first tile of a side was measured, not the second and third.
- Depth is a lower limit, from points 1 cm apart. Lines ignore sparks, light and contrast.
- With `--tiles 2`, do not change the Bulwark's model file while the game runs: the robot would disappear until a restart.

## Files, all beside this one

- `release-side-by-side.gif`, `release-steps.png`, `from-15-m.png`, `at-rest.png`
- `measuring/`: the programs, and `compare.txt` with every number
- `wrackline-bulwark-v03.bundle`: branch `wrackline-bulwark-v03`, commit `fce6162`, one commit on version 4 (`77ebcb1`, needed to
  unpack it). 4,664,470 bytes, SHA-256 cc4fdc3addcf4e6a6a52a6e647f23d5b9d19f618a305f4470b5680f1a20df367.

Options: `--bulwark-v03` for the new armour, `--tiles 0`, `1` or `2` for the release, `--area 5` for the Bulwark's ground.
Without them it is version 4.

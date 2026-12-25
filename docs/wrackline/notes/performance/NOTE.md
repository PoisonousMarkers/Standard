# WRACKLINE: frame rate, stutter, loading, memory

24 December 2026. Bundle `wrackline-performance-5.bundle`, branch `claude/project-thread-8yftes`, commit bfb7022558b4
(sha256 37b4c6a0753972bf...). It needs base 12, `wrackline-everything-4b.bundle` and `graphics/wrackline-graphics-5.bundle`, which
it already joins. Bundle 3 (d87c48a) was built and run on the RTX 4060 with Direct3D 12. Bundle 5 adds truer colours in the
compressed pictures (sd_cook makes them anew once), cheaper fog near lamps and a steadier measuring run; these are **not yet run on Windows**.

## On the RTX 4060 (bundle 3, Direct3D 12, 1920 x 1080, High)

| | compressed pictures | without |
|---|---|---|
| Until you can play the real map | 5.0 s | 5.9 s |
| Memory on the graphics card | 1173 MB | 2380 MB |
| Memory of the program, at most | 1406 MB | 1746 MB |
| Hitches at all ten places | 0 | 2 |

Median frame between 6.5 ms (open land) and 13.0 ms (Outfall): 77 to 155 frames a second; the slowest hundredth 10 to 18.4 ms (Pumphouse Nine).
The processor needs 4.5 to 6.4 ms of it, so the card sets the pace.

**Compressed pictures do not make places slower.** The two runs differed at the Causeway (10.5 and 6.9 ms), Marigold (8.3 and 11.7)
and the Settling Ponds (10.7 and 8.2), in both directions. Most of that is one pass, the fog (1.2 to 1.6 ms, or 3.6 to 4.7 ms), the rest is the light.
Which of the two varied with the raid, whose cases and machines were drawn by lot in each run. My reading: with lamps near, each step
of each ray asked every lamp. Since bundle 5 a ray finds its lamps once: the pass costs a quarter less in the cloud (87 to 65 ms on the
software card, three pairs of runs at the Outfall), with the 24 pictures unchanged. The gain on the RTX 4060 is not measured.
The Outfall is slowest because of light (4.8 ms) and fog (4.6 ms). `--bench-flats` now plays the same raid each time.

The first two runs there came up 1078 pixels wide, one with a stop of 1.2 s in the window's events: something outside the game
resized the window, I think. The measuring window can't be resized any more. Their files are in `pc-performance-3/` with the others.

## What changed, in numbers from the cloud
Measured in the cloud (4 cores, no graphics card; its driver was made to draw nothing, so only the processor's work counts).

| | before | now |
|---|---|---|
| Until you can play the real map | 14.2 s | about 6 s |
| Memory on the graphics card | 2141 MB | 1015 MB |
| Memory of the program, at most | 3617 MB | 2324 MB |
| Drawing a frame of the fight, the scene's part | 6.9 ms | 2.4 ms |
| A step of the game in the fight | 4.8 ms | 1.9 ms |
| Longest stop when the raid saves itself | 14 ms | 3 ms |
| Changes of pictures between draws, a frame | about 1100 | about 60 |

"Before" for loading and memory is this version without the compressed pictures and before the later work; for the frame it is the
fight before the fixes (the player could not shoot yet in that run, now he can: the comparison is fair to a few tenths).

- Pictures of the models are compressed when the game is built (BC7), into `wrackline_assets_cooked` beside `wrackline_assets`.
  **A packaged game needs both folders** (394 MB more). Without the second one it runs, and looks the same.
- Models, pictures, sounds, the ground's layers, the sea's waves and the water's patterns are read or made on other cores.
- Bodies of machines' turning parts were made anew in every step; now they move.
- The save once a minute is written in the background.

## Checked
- 590 engine tests, 927 game tests (9 more are skipped as before), the self-tests of the raid, the Flats and the whole game.
- 24 views before and after: without compressed pictures the same to the pixel, apart from two walls that lie in each other (below).
  With them the average pixel differs by about 1 of 255. A fresh critic, not told which was which, saw no difference at normal
  size, and a faint tint in plain concrete when enlarged, which was then halved.
- Eight pictures of a short walk: no more flicker than before.
- All 74 shaders through Microsoft's compiler (Linux build of it), the changed C++ through MinGW.

## Not checked
- Bundle 5 on Windows: its fog on a real card, and how its compressed pictures look there. The PC runs gave numbers, no pictures.
- Other graphics cards than the RTX 4060.
- A long session (hours), and a slow hard disk.

## Seen on the way, for others
- **Ponds, filter hall**: on the low wall at the right of the view `ponds:filter hall` two surfaces lie in the same place and flicker (map).
- **Ponds, gallery**: a fine woven pattern on the beam under the lamp, a surface shadowing itself; the lamp's reflection in the
  water ends in a straight edge (graphics).
- **Keelyard, gantry ground**: thin dark lines of far things stand in the sky over the horizon, not taken by the fog (graphics).
- `--site-shot` draws two frames, so its stills show grain that is gone in play. `--drawn 16` shows what a player sees.

## Measuring
`--bench-flats [file]`, `--bench-at Fight` and so on: see the game's README. `SD_COOKED_PICTURES=0` or `1` compares.
`cloud-runs/` has the last run here; its "Submit" and "card" columns are the software driver's and say nothing about a real card.

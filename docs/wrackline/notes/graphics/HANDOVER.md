# Graphics work, stopped half way on 25 December

Mark-Ryan asked for depth of field, motion blur, research into other effects, and a world that fits the robots better.
He then stopped all work, so this branch is a saved state, not a finished one.

## State of the branch

| Commit | What | Checked |
|---|---|---|
| The first two after `main`: "The new light costs less" and "What walks about is as dark" | Fog, clouds and light in less time; darker machines; muddy tracks | Built together with `main` and pictures taken. All 1,918 tests passed before they were put on this `main`, not since. 6 of the 18 reference pictures passed, the other 12 were not run. Frame time was measured on a software renderer only |
| "Prebuilt shaders renewed" | Prebuilt shaders for those two | Same |
| "Unfinished: ..." | Everything below | **Never built as a whole. No test was run.** |

Nothing here has run on Windows, on Direct3D 12 or on a real graphics card.

## In the unfinished commit

- **Worn edges** (`softenEdges` in `shaders/mesh.frag.hlsl`): the edges of buildings and props look rounded and chipped and catch the light, up to 24 m away. Looked at in pictures of Keelyard, Marigold and Outfall: good. Cost not measured. Not checked for flicker.
- **Shading in corners** (`shaders/ssao.frag.hlsl`): a new method that reaches 1.8 m. Looked at: clean, but it leaves almost nothing under a robot.
- **Shade under robots** (`Renderer::addUnderside`, `shadeBelow` in `RobotModel.cpp`): meant to fix that. The shader compiles; the C++ was not compiled to the end. Never seen in a picture.
- **Steep banks** (`shaders/terrain_surface.hlsli`): the ground's picture was stretched into streaks. The change was drawn, but no bank was looked at.
- **Motion blur** (`motion*.hlsl`, `motionblur.hlsli`, `camerafx.frag.hlsl`, `Renderer::passMotion`): what moves by itself blurs by its own movement, turning the view blurs 35 percent as much, and the runner should stay sharp. TAA uses the same movement, which should make moving robots less smeared. Shaders compile; never seen running.
- **Depth of field** (`ScreenFx.cpp`): the old blur of the gun down the sight, and now also the world behind a menu. Never seen running.
- Both blurs are now on by default. In `settings.json` they have new names ("Moving Blur", "Depth of Field"), because every old file says "off" without anyone having chosen it. One existing test was changed for the new default and one was added.

## Next steps

1. Build, then run all tests.
2. Look at a robot on sand, a turn of the view, a robot driving past, the sight, a menu, and a steep bank.
3. Renew `shaders/prebuilt`. The new shaders have no prebuilt files, and the changed ones are out of date.
4. Run the 18 reference pictures (`ctest -R "render: |render native"`). The new corner shading will change some on purpose: look at each before renewing it.
5. Measure on the PC with `--bench-flats`, against version 8 (62 to 98 frames a second). Only then decide what stays on.
6. Correct the README's description of the graphics settings.

## Research into effects

- The main cause of the mismatch is the models, not missing effects: see [`world-models-to-improve.md`](world-models-to-improve.md).
- ARC Raiders blends rocks and buildings into the ground, and owes much of its look to soft light and shadow ([interview](https://www.unrealengine.com/en-US/developer-interviews/embark-studios-build-the-award-winning-arc-raiders-with-unreal-engine)). Low shadow quality there gives hard, jagged edges, while reflections cost almost nothing ([measurements](https://en.gamegpu.com/test-gpu/mmorpg-games-online/Arc-Raiders-review-and-comparison-of-graphics-settings-and-their-impact-on-performance)).
- Call of Duty: Advanced Warfare leaves the blur from turning the camera out, and keeps bloom low ([slides](https://www.iryoku.com/next-generation-post-processing-in-call-of-duty-advanced-warfare/)).
- Many players dislike full-screen motion blur ([PC Gamer](https://www.pcgamer.com/why-people-hate-motion-blur-in-videogames)). That is why turning the view blurs only a little here, and why there is a switch.
- Ideas not started: blending the feet of buildings into the sand, softer shadow edges, finer detail in concrete close up.

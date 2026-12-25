# One key for 29 looks

`wrackline-looks-2.bundle`, branch `wrackline-looks`, on version 6 (`ac2ed8dd`, which it needs).

| Key | |
|---|---|
| L | the next look; its name shows for three seconds |
| O | the one before |
| hold L | back to the game's own look |

The game always starts with its own look; nothing is saved. It works in raids, in the town, on the test grounds and in menus. Text and the HUD stay as they are. On a gamepad no button was free.

Looks, in order: As it is, Warm film, Cold steel, Blockbuster, Bleached, Scorched, Moonlight, Dream, Neon, Bright and clean, Noir, Embers, Two inks, Old film, Miniature, Comic, Cartoon, Oil painting, Storybook, Pencil, Engraving, Pixels, One bit, Video tape, Old television, Night vision, Heat camera, Survey, Letters.

## Where it is
- `games/wrackline/src/PictureLooks.*`: the list, one entry each, and the switch (an `AppLayer`, attached in `main.cpp`).
- `shaders/stylize.frag.hlsl`, `Renderer::passStylize`, `PostProcess::style`: one pass after the tonemapping, before the HUD; skipped while there is no style. `shaders/prebuilt/stylize.frag.spv` is new.
- `Renderer::setPostFilter`: lies over every scene's own grading.
- For pictures: `--picture-look N or NAME`, `--picture-look-named` (with the card), `--every-look FOLDER` together with `--shot`, `--raid-shot`, `--site-shot` or `--view`.

## For the guide
> **L** goes through 29 different looks for the whole picture, **O** goes back one, and holding **L** returns to the normal look. The name is on the screen, so you can say which you like.

## Not checked
- Windows / Direct3D 12: the shader was only compiled for Vulkan here. Look once at any drawn look (Comic) after the first Windows build.
- What it costs on a real graphics card. Cartoon, Comic, Pencil and Engraving read about 50 samples a pixel; Oil painting and Storybook are the engine's painter, the dearest.
- Hatching, dots and letters lie on the screen, not on the world, so they stay put while the picture moves under them.

`wrackline-looks-2.bundle` ends at `fe4fdb2a`: the same as bundle 1 (`d1d4cd28`) plus one line in `stylize.frag.hlsl` and its prebuilt file (larger letters in the Letters look).

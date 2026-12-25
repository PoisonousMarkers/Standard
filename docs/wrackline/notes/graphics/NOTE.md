# WRACKLINE: effects, lighting, sky and full graphics

Safe point of 23 December, paused until the coordinator says it is this part's turn.

- Bundle: `wrackline-graphics-1.bundle`, branch `wrackline-graphics`, on the demo's base 8 (`e59d51d`).
- Pictures: `pictures/before.jpg` (before this work), `pictures/safe-point.jpg` (now). `shots.sh` takes the fixed views again.

## What works

- Sky, weather and wet ground: clouds with shadows, five kinds of weather, rain, puddles, a waterline. The weather follows from the raid's clock and seed.
- Effects: muzzle flashes, hits, blasts, dust, splashes, wakes, damaged machines that smoke, rocket trails, the fog pot's cloud. With Codex's first set of pictures.
- Marks: bullet marks, scorches, footprints, tyre tracks, robot damage.
- Screen: hit, low health, under water, drops, blast, sharper edges in motion. A graphics page in the main menu, the pause menu and the raid's pause page. The choices are kept.
- A measurement of what a frame costs: `--bench-graphics`.

## Checked on the joined state

- Engine tests 570 of 570. Game tests 820 of 820, 5 skipped.
- Played by themselves without a fault: the yard, the raid, and the whole game from the menu through three raids.
- The engine's nine comparison pictures are unchanged.
- 24 fixed views looked at.

## Not checked

- Windows: neither the build nor the shaders there (DXC, D3D12).
- Speed on a real graphics card. All pictures were made without one.
- Ray tracing and DLSS with the new shaders.
- The real places (`wrackline-environments-1.bundle`). This was made on the grey test ground.

## What isn't good yet

Water (first step, see below)
- The tank is swimming-pool blue, and its surface breaks into hard-edged flakes.
- The raid's sea has the same marbled look in dark green, and hardly any foam or shoreline.
- Splashes look like loose white dots.

Lighting and sky
- Puddles are nearly black in walled yards, with a pale line round them that looks drawn. Reflections end in hard edges.
- Rooms with a roof only go dark in staged pictures. The game does not fill `Weather::setRooms` yet.
- Sun shadows end at 70 m, so far walls in halls look sunlit.
- Drizzle and squall look too much alike. Rain under a roof was never looked at.

Effects
- Smoke in front of the sky turns pale cyan. The fog pot's cloud is a smooth white ball.
- Flashes of the Halyard and the Bodkin are mostly hidden behind the body.
- Dust is faint on pale floors, and particles ignore shadows.
- In a raid every flat ground counts as silt, also where it should be concrete.

Marks and screen
- Marks on robots are missing where the model is more than 7 cm off its hit box.
- Mark strengths were set on grey tiles and need setting again on the real ground.
- Lens dirt and halo are hardly visible. There is no heat shimmer.

## When it is this part's turn

1. **Water, before anything else.** Mark-Ryan says it looks weird and wants it improved. Take pictures of it as it is, near, far and at the shoreline, plus the tank and from under water. Find the faults, then fix them.
2. Then the effects and the lighting, on the finished places.
3. **Every part improves in rounds and audits itself:** the same fixed views each time, a score, the weakest thing fixed next, and the frame's cost beside it.

4. **The standard (Mark-Ryan, 23 December, 06:40 UTC):** someone who does this for a living should be impressed. Mark-Ryan is away and wants the creative calls made without asking. No hurry, take the hours it needs.
   - Start by studying references of the real thing: tidal flats, grey North Sea water, wet silt, foam lines, overcast light.
   - Get a rough version working end to end, then spend most of the time looking at it and improving it. Render, zoom in, compare with the references.
   - Check frames back to back for flicker and strange motion. Play it as Mark-Ryan would.
   - Fix whatever looks worst, then look again. What still looks off after a few tweaks may be thrown out and rebuilt. Small things count: one tree, or the water in the background, that looks fake will be noticed.
   - "Done" is the first draft. Then a fresh subagent criticises the frames like a picky expert, and another full pass follows.
   - Quick previews while working, and time left for a really sharp final render. Look that over too, and say what is still weak or could not be checked.

To use then:
- Codex's newer pictures: `/mnt/project-files/art/wrackline/codex-night/effects/` (explosion, smoke, mist, wake, splashes, hits) and the twelve muzzle flashes in `/mnt/project-files/art/wrackline/codex-field-gear/effects/`. None is in the game yet.
- **Start from base 12** (23 December, 12:17 UTC): `../full-run/wrackline-base-12.bundle`, commit `cc55ed55`. It holds this graphics part, the places' version 2 and the guns.
  - Muzzle colours now sit in the pictures: run `tools/flash_warm.py` after `fx_make.py`.
  - A blast's first frame is still a pale ball (guns thread).
  - The demo thread's three weakest points of the graphics: water, too little colour in overcast light, crawling edges of the reflections in pools.
- **The real places after their round 1** (23 December, 09:36 UTC): `../environments/wrackline-environments-2.bundle` (needs version 1, `7efdde4`), report in `../environments/report.md`. For this part, from that report:
  - Everything is too pale. Sun 1.0 and exposure 0.75 in `yardLook()` looked far better there than 2.6 and 1.05 (pictures `round-1/after_overcast-test_*.png`).
  - Halls are as bright inside as outside. `SiteFile::rooms` is the whole list of a site's roofed rooms, in the site's own coordinates, so turn them into the world's before `Weather::setRooms`.
  - Dotted pools: `../environments/ssr-self-reflection.patch` for `shaders/mesh.frag.hlsl`, tested by them and not applied. Try it together with the wet ground here, which changes the same shader.
  - A black oval in the pool at Marigold (`marigold:under`, `marigold:pool`), probably the tide's surface showing through. Belongs to the water step.
  - The fog hides everything beyond about 150 m, and the one reflection probe stands in the middle of the map, so every site reflects that place.
  - `--site-shot all --screenshot DIR/` takes all 87 pictures in one run of 4 minutes.
- The rooms of the real places: `SiteFile::roomAt(p)` from the environments work, into `Weather::setRooms(std::vector<SkyRoom>)` in `games/wrackline/src/Weather.h` (at most six at once). Sky light at about a tenth looked right in their trial. Their ground pictures get darker and wetter by themselves, so do not darken twice.
- The scores and gaps: `/mnt/project-files/wrackline-mechanics/quality-loop/round-1/gaps.md`.

Leave alone: `perturbNormal()` in `mesh.frag.hlsl`. Its fix is commit `50bbfe4c` in the quality loop's round 2 bundle.

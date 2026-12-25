# The Flats closer to mockup 01, and the drawn looks

- File: `immersive-2.bundle`, branch `wrackline-immersive`, commit `b650f3a9`, needs `714fbf26` only. sha256 begins `4ebf7bc937f33984`. (`immersive-1.bundle` is an earlier state: do not use it.)
- Holds the map thread's `c4cc6cdc` (wreck, creek, blocks) and all light, sky, haze, sand and water work.
- Best picture: `mockup-and-game.jpg`; the views are `--site-shot flats:spot --weather 0` and `--flats --raid-shot 165 --weather 0`.

## What it changes
Low sun over the Barrage in every raid, new clouds and haze, all five weathers retuned, darker ground whose creeks carry the shine,
light thrown back onto shaded sides, sky map 2048 on High and Ultra. This is the normal look, so every outdoor place changes.
Drawn looks (Comic, Cartoon, Pencil, Engraving, One bit, Letters): dark places keep their shapes; the Causeway's wagons are no longer black.

## Tests
- Whole suite on `3bd2a623` + this light: 1,917 of 1,918 passed; `wrackline_game` was killed for lack of memory (another program ran beside it).
- After joining `c4cc6cdc` and the last haze changes: `wrackline_game` passed alone, all 9 engine reference pictures passed. The rest of the suite was not run again.
- After the last shader change (reflections in creeks): the two reference pictures `terrain` and `showcase` passed.
- 50 pictures in a row from a still camera at the wreck: steady, only the creek moves.

## Not checked
Windows/D3D12 compile, the ray-traced path, frame rate on a real graphics card, a walking camera at the wreck itself.

## immersive-4.bundle (d88fcc63 on wrackline-immersive, base 714fbf26) - replaces 2 and 3
Light, sand tone, concrete, ship and loose things at all seven sites; prebuilt shaders renewed.
Tests: whole suite on 83293d54, 1,917 of 1,918 passed; the one failure was a clash of temporary folders in test_town_sounds.cpp, fixed. All 18 reference pictures passed there.
On d88fcc63 (only material tones and that test changed since): the Flats raid self-test and 42 weather, site and sound tests passed.
Not checked: Windows / D3D12 compile, ray-traced path, frame rate on a real card.
Not in it: the floor edges (map thread).

## immersive-6-unfinished.bundle (ed8445bc on wrackline-immersive, base 233d5e8a) - PAUSED, not handed over yet
Holds: map's places-2 (e66d2414), the speed cuts (fog, clouds, lighting), the darker runner and machines, muddy tracks at the Causeway.
Tests: all 1,918 passed on this code. Reference pictures: stopped part-way, see below. Left to do: run the 18 reference pictures
(ctest -R "render: |render native"), before and after pictures, then hand over to be measured on the PC.
Times on the software renderer at the Outfall: fog 342 to 143 ms; clouds with lamp shadows about 210 to 177 ms (the sky map is a pass of its own now).
Not checked: Windows / D3D12 compile, real frame rate, ray-traced path. Weak: small blobs in the clouds, white sky round the sun at keelyard:way.

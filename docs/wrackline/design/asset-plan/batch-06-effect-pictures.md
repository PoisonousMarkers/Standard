# Batch 6: Effect pictures

Smoke, flashes, splashes and marks. Read `00-rules.md` first. Draft of 22 December 2026, updated 23 December, 05:50 UTC. A plan, not a request to start.

**Build step:** 1, 3, 5. **Lines:** 10. **Delivered, handed over or started:** 10. **Taken by nobody and waiting for nothing:** none.

## State

Codex has delivered all of these, the muzzle flashes last, with the sparks and the splash corrected once. They are 44 pictures. Claude is putting them in the game.

## How these are used

The game has no effect pictures yet. Nearly every effect is one soft round dot, drawn many times. The engine can play a sheet of frames, left to right and top to bottom, at any speed.

- PNG with a clear background, 8 bits a channel, soft edges. No black or white fringe.
- **Separate versions** are separate files, ending in `_1` to `_4`. In a sheet the engine always plays every frame in turn.
- **Flashes and marks** are plain shapes in code today. Claude adds pictures to them, so they come last.
- Grey or pale, so the game can tint and light them. No baked shadow direction.
- Frames in a sheet are the same size, centred, with an empty edge of 4 pixels.
- **Stays in code:** tracers, the red rail line, red rings on the ground, the closing circles and the glow of pulses. They carry rules, so the game must draw them exactly.

## Done when

- Each sheet loops or fades without a jump. Send a small preview of each.

## The list

Sizes are width x depth x height, or pixels for pictures. Depth is along the barrel or the way the thing faces.

| File | What it is for | Size, m | Parts the game moves, hides or reads | State | Waits for |
|---|---|---|---|---|---|
| `fx_fog_puff.png` | Fog pot cloud. About 100 puffs make one cloud 6 m across, so keep it soft and even | 512 x 512 | None | Codex, delivered | nothing |
| `fx_smoke_sheet.png` | Gun smoke, damage smoke, rocket trail. Grey, so the game can tint it | 1024 x 1024, 4 x 4 frames | None | Codex, delivered | nothing |
| `fx_dust_sheet.png` | Dust and wet silt thrown up by shots, wheels and landings | 1024 x 1024, 4 x 4 frames | None | Codex, delivered | nothing |
| `fx_muzzle_halyard.png`, `_scupper`, `_bodkin` | Muzzle flash of each gun. Pale, near white. Not amber | 512 x 512, four versions as separate files | None | Codex, delivered | nothing |
| `fx_spark.png`, `fx_chip.png` | Sparks from steel, chips from shells and concrete. An amber tint means a weak point was hit. The game adds it | 256 x 256, four versions as separate files | None | Codex, delivered | nothing |
| `fx_splash_sheet.png`, `fx_drops.png` | Shots, steps and falls in water | 1024 x 1024, 4 x 4 frames | None | Codex, delivered | nothing |
| `fx_mark_concrete.png`, `_steel`, `_shell`, `_silt` | Bullet marks on four surfaces. A dark disc 0.075 m across today. Robots show no marks yet | 256 x 256, four versions as separate files | None | Codex, delivered | nothing |
| `fx_scorch.png` | Mark left by a rocket or shell. Drawn 0.30 to 1.2 m across. The limpet leaves no mark today | 512 x 512 | None | Codex, delivered | nothing |
| `fx_footprint.png`, `fx_tyre_track.png` | Tracks in silt. The engine can't draw tracks yet. Wheels are 0.125 (Picker) to 0.88 m (Gantry) in radius. The Drover's tread is 0.13 wide, the Bulwark's 0.22 | 256 x 256, and 256 x 1024 that repeats | None | Codex, delivered | nothing |
| fx_*, 15 effects | Explosion, silt, dust ring, smoke trail, wreck smoke, water rings, wake, splash, mist, spray, hits on three surfaces, two warning marks. Grey for tinting, except the explosion | 512 to 2048 px | None | Codex, delivered | nothing |

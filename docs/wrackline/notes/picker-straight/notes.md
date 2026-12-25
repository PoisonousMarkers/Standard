# The Picker shoots straight

24 December 2026. Branch `picker-straight` in `picker-straight.bundle`, on `15ac705b` (tag `base14-candidate`).

`git fetch picker-straight.bundle picker-straight:picker-straight`

## Why it fanned out
The design had it so: six flat pulses at once in a 40 degree fan, bent down to 0.35 m, gone after 8 m. Its two barrel stacks point straight ahead.

## Now
- One burst of six shots, one every 0.08 s, left and right stack in turn, from the three slots you can see on each. All go where it points and don't
  stop in the air.
- The warning is 0.6 s, as before. In the last 0.2 s and during the burst it turns after you at 40 degrees a second: more than you walk with your gun up,
  less than you jog. A jump, a ledge or cover of 0.6 m still beats it.
- 3 damage a shot instead of 4. All six hit someone who stands still: 18, where the fan did 8 at 5 m and 24 up close.
- Six shots in a row flash less and sound softer than the one flash before.
- Each stack jumps back as it fires, and its slots stay lit until the burst is over.

## The others
Drover, Lark and Picker are now tested to fire along their barrels (`test_fit.cpp`). The others were checked by reading the code. The Locker's row of rockets fits its look, because the pod swings along the row.
The film tool `--fight KIND --film` didn't draw bullets, and knew only the second set of robots. It does both now.

## Joining
`Robots.h` and `Tuning.h` change, so everything builds again. `robots.json` has new numbers for Pulse Damage, Height, Speed and Width.

## Placeholders
0.08 s between shots, 40 degrees a second, 3 damage, 30 m/s.

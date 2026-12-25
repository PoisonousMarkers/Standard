# The new HUD, 24 December 2026

`hud-2.bundle`, branch `wrackline-hud`, commit `563f199c`, needs `15ac705b` (base 14). SHA-256 17bc14befc713f3629ddda8ad4d7b2be13596f413ea4371ff34d51370b8cb052.
It includes `hud-1.bundle` (0cc35fc4). `design.md` says how it is built and how another map adds its own hazard.

## Checked, on Linux without a graphics card
- Game unit tests on this commit: 1152 passed, 12 skipped, 0 failed.
- All seven self-tests ended with exit code 0. They ran just before the last change, which lets the clock's and the flood's alarm show also when health is low.
- Pictures at 1920x1080, 1280x720, 1024x768 and 3440x1440, staged and from real raids; short films of several parts.
- Second critic: 7.5 of 10 against shipped top games, the old HUD about 4 (first critic). The points after that were fixed but not scored again.

## Not checked
Windows, a real graphics card, frame rate, a real gamepad, a person playing. The fade of the noise plate and the reload were not filmed after the last changes.

## Known to be weak
- The blocks still cover more of the screen than in the lightest games.
- The open pack page on 4:3 screens was not seen against the smaller clock.
- Teaching raids, line gun and "needed for" lines are drawn, but the game does not fill them until those threads are joined.

## For the join
Only `games/wrackline/README.md` clashes with `wrackline-base-15` c65ebdd0: keep both texts.

# Robot behaviour: finished, ready to join

24 December 2026. Branch `robot-behaviour` in `robot-behaviour.bundle`, on common base ac9955cd7c4f68798f4bdcde0b59a1acc7dac754.
The older `robot-behaviour-wip-*.bundle` files are steps on the way and are not needed.

`git fetch robot-behaviour.bundle robot-behaviour:robot-behaviour`

## What changed for the player
- Robots go round each other instead of through each other. Larks steer round walls and roofs.
- When they lose you they go where they lost you, then each looks at different places you could have got to unseen. Before, a Lark or a Picker
  went straight back to work, and the others tried two random spots.
- No robot tells another where you are. They only watch what the others do (the design's rule).
- They follow you 20 m out of their area. 45 s after you last hit one it draws back and looks for you less long.
- They take ground with a clear shot, behind something, on a side where no other one fights. Shot at from where they can't get at you, they go
  behind something. They don't shoot through each other, and behind your back they attack one at a time.
- The Gantry hears shots, bells and blasts. It walks along its round to the nearest point and looks round. It never leaves its round.
- Damage, health and warning times are as they were.

## Measured
`wrackline_fight_lab` plays a made-up player on the real map: seven sites, eight ways of playing, several raids each. Before is the base.

| | Before | Now |
|---|---|---|
| Robots inside each other | 312 s | 0 s |
| Larks in walls and roofs | about 953 s | 0.2 s |
| Damage to you, fight in the open | 153 a minute | 133 a minute |
| Damage to you, shooting in from outside their area | 123 a minute | 161 a minute (they no longer stand and take it) |
| Gave up within 70 s while you hide inside their site | 22 of 35 raids | 13 of 35 |
| Gave up within 70 s after you run off | 15 of 35 | 12 of 35 |
| Came to a noise | 19 of 28 | 23 of 28 |
| Standing still for 2.5 s or longer on the way somewhere | 0 | 14 times, all beside another robot or a wreck |
| Time for one step of the whole raid | 1.9 ms | 1.9 ms |

It is a made-up player and not a person. The numbers show that nothing is broken; they don't show that it is fun.

## Joining
- New files: `Crew`, `Search`, `Places`, `Flight`, `RobotWits`, `FightFilm`, `tests/test_wits.cpp`, `tools/fight_lab.cpp`, `tools/fight_film.py`.
- Likely places to meet others: `Robots.h`, `Drover.cpp`, `RobotSave.cpp` (new fields are read with `v.later(...)`, so older saves load),
  `Sim.cpp`, `main.cpp`, `CMakeLists.txt`, `README.md`.
- `mayAttack` now takes the robot's position. New robots must pass theirs.
- `march` and `reassign` of the raid events act only in Working and don't clash.
- After joining, run the test groups "wits", "drover", "robot save" and "raid ground" first.

## Weak, or not checked
- Nobody has played it by hand. Films come from a software renderer, without sound.
- Hiding inside a site full of robots is harder than before: they gave up within 70 s in 13 of 35 raids, against 22 before.
- Two robots that meet in a narrow passage can stand a few seconds before one gives way (at most 5.7 s seen).
- Robots don't avoid the Gantry's legs.
- A robot that drives into another's line during the 0.6 s warning can still be shot past or through.
- Placeholder numbers: 20 m, 45 s, the 25 s it stays wary, how many places each kind looks at.
- The slowest single step was not measured, only the average (about 2 ms, as before).
- Flying with a lost motor belongs to the nine new robots.

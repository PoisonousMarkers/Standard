# Second full pass on nine new robots (WRACKLINE): shared brief

Goal: a professional hard-surface artist should be impressed. Nine enemy robots modelled in Blender Python (bpy 5.3.1, Cycles on CPU), for a robot
extraction shooter on a drained seabed. The client picks the roster from still pictures and short motion clips. Models need not be game-ready.

## Where things are
- `/home/user/w/src/rk.py`: my modelling kit (read its docstrings: hull, limb, beam, prism, lathe, full_ring, arc_shell, barrel, motor, hub, louvres, hatch, groove, pocks,
  ticks, screws, wires, tear, bite, bend, burn, lay, scatter, smoke, reach, spin, pose...). **Do not edit rk.py, shot.py, anim.py, kit.py, real.py, style_c*.py**: other workers use them now.
  If you need a new helper put it in your own robot file. If you find a bug in rk.py, work round it and report it.
- `/home/user/w/src/r_<robot>.py`: one file per robot: `build()`, a hero pose, `hurt(P)` (damaged picture), `move(P, t)` (3 s motion, 24 fps), `SPEC`. Edit only the files of your robots.
- Coordinates: metres, Z up, robots face -Y, their left is +X. In `build()` everything is in rest-pose world coordinates; `part(name, pivot, parent)` starts a separate moving part.
  Names starting `weak_` or using `amber_cell` are weak points, `plate_`/`part_` can be shot off. `r_skua.py` (`_wreck`, `hurt`) is the worked example of torn damage: copy its approach.

## Rendering (4 CPU cores shared by several workers)
- Only render through `/tmp/r.sh <robot> <tag> [--w 900 --h 680 --spp 14 --poses pose|hurt|<other SPEC key> --view=x,y,z --lens 75 --margin 1.12 --only part1,part2]`; it queues for a slot.
  Output: `/home/user/w/out/<robot>_<tag>_0.png` (`--view` may be repeated: _0, _1...). `--only` frames the camera on the named parts: use it for close-ups. Use your robot's name in tags so nothing clashes.
  Drafts: at most 1000 px wide and 16 samples. Do not start renders any other way, do not run more than two at once, no other heavy processes.
- `/tmp/a.sh <robot> <tag> --step 6 --w 360 --h 240 --spp 3 --threads 2` renders a coarse strip of `move()` into `/home/user/w/out/anim/<robot>_<tag>/`;
  `/tmp/bv/bin/python mont.py out.jpg <cols> <width> imgs...` makes a contact sheet. `gait.py <lurcher|bailiff|heron>` prints whether planted feet slide or sink.
- Look at your pictures with the Read tool, zoom in on crops, and keep improving in rounds (look, fix the worst, look again), at least three rounds per robot. If something is still off after a few tweaks, throw that part out and rebuild it.

## House rules
- Style: cream ceramic shells, graphite actuators, slate accents, black glass; faceted, chamfered hulls. Amber only on weak points. Red only for the lamp and warning lights. Blue and violet never. No readable words or numbers.
- Every piston and strut pinned at both ends, nothing floating or cutting through its neighbour, joints that could really turn, guns with a clear line of fire.
- Put detail where it means something (hatches, seams, hinges, cooling, cables), not sprinkled evenly. Vary it between robots; avoid the same slash vents and dot bolts everywhere.
- Keep names of parts used by `hurt`, `move` and SPEC working. Keep `move()` working after your changes and check it with a coarse strip.
- Damage must explain itself in one look: torn shells with a ragged edge, bent metal, cables, soot, a sagging pose, debris on the ground (scatter) where the robot stands on ground.
- Do not touch the web, the project folder /mnt/project-files, git, or any file outside /home/user/w and /tmp. Do not spawn agents. Stop only processes you started.
- Finish with a short report: what changed, what is still weak or unchecked, any rk.py bug. Leave final hero and hurt drafts as `/home/user/w/out/<robot>_p2hero_0.png` and `<robot>_p2hurt_0.png` (1000x750, 16 spp).

## Third pass (now)
rk.py changed: feet no longer stand on raised mud discs (`contacts` now leave a dent in dry mud and nothing in a pool; water and mud close over the soles by 8 mm), and shot.py calls
`settle()` once the ground exists: it drops every unparented mesh named `bit*` on to the mud or water, and shifts parts laid down with `lay()` (custom property `laid`).
Parts you place on the ground with your own code: set `ob["laid"] = 0.` on the unparented root so they are shifted too, and name loose chips `bit...`.
All nine moves were checked as strips and work: do not break them. Keep this pass tight: fix the listed points, two or three look-and-fix rounds, final drafts as
`<robot>_p3hero_0.png` and `<robot>_p3hurt_0.png` (1000x750, 16 spp). The motion clips and final renders start when you report. Use your own folder /tmp/<robot>/ for helper scripts.
The game's first map is a drained seabed, but later maps are other places: do not add more sea or tide ideas to the designs.

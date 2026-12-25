# Nine new robots for the roster

Modelled in Blender by script, no Tripo and no paid tool.

**Decided on 23 December 2026: all nine join the roster.** Conger appears only on the first map, or on others with mud, sand or snow.

| No. | Robot | Job | Attack and its warning | How it comes down | Where it fits |
|---|---|---|---|---|---|
| 1 | **Skua** | Flying gunship, 3.1 m across | Twin cannon and eight small missiles. The gun arm swings on to you and the barrels spin up first (0.8 s). | Four amber motors. On three it leans, sinks and turns slowly, but keeps firing. On two it falls. | Any map |
| 2 | **Gannet** | Flying bomber, 3.7 m across | Drops a line of six bombs. The bay doors open and glow before the first one (0.7 s). | Three amber engines, two fans and a tail jet. One fan out: it can only turn one way. Jet out: a last glide. | Any map with open sky |
| 3 | **Heron** | Perching sniper, 1.75 m tall | Lands on a high place and fires a rail shot. The rail lights up from back to front (1.2 s). | Amber cell by the tail. One leg gone: its shots wobble. One wing gone: it cannot take off. | Any map with high places |
| 4 | **Rookery** | Flying carrier, 3 m across | Throws the six drones that hold it up. A drone's lamp goes bright and it unlocks before it goes (0.7 s). | Each drone thrown or shot off costs it lift; with two left it comes down. Amber ring under the belly for the direct way. | Any map |
| 5 | **Lurcher** | Running gun dog, 1.6 m long | Chases, plants its feet, then fires a burst (0.6 s). Climbs steps that stop the wheeled ones. | Runs on three legs, crawls on two. Amber pack on the rump. | Any map, also indoors |
| 6 | **Urchin** | Rolling ball, 1 m shut, 2 m open | Rolls in, stops, opens and fires six guns all round. The opening is the warning (0.9 s). | Shut, it cannot be hurt. Open, the amber core is bare. Blades you break stay off, so it cannot shut again. | Any map, best on level ground |
| 7 | **Mantlet** | Tracked shield, 2.2 m wide | Walks its fire towards you behind a wall of plates; other robots hide behind it. The gun lines up in its slot first (0.8 s). | Ten plates break off one by one. Six amber cells at the back. The wreck stays as cover. | Any map |
| 8 | **Bailiff** | Two-legged heavy, 3 m tall | Cannon in one arm, pile driver in the other. The arm draws back first (cannon 1 s, driver 0.7 s). | Shoot off either arm to lose that attack. A broken knee makes it kneel. Amber cells on the back. | Any map with 3.5 m headroom |
| 9 | **Conger** | Mud eel, 4.3 m long | Swims through mud and bites with an electric arc. The jaws open and spark first (0.6 s). | Break an amber joint and it splits; the half with the head keeps coming. | **First map only**, or another with mud, sand or snow |

Warning times are my proposals. Nothing here has been balanced or played.

## Game-ready versions: done on 24 December 2026

All nine are in [`game-ready/`](game-ready/README.md): light models with textures, joints, hit shapes, break-off pieces and torn mounts, seen in the engine. Not merged.

Next: the code that makes them move, shoot and take damage. Not started.

To rebuild the designs: `uv venv --python 3.13 /tmp/bv && uv pip install --python /tmp/bv/bin/python bpy==5.3.1 pillow numpy`, copy `src/` to `/home/user/w/src`, then run `pack.py <robot>` there for the model or `shot.py <robot> <tag>` for a picture.

## My suggestion before the pick (kept for the order of work)

Take six: **Skua, Rookery, Lurcher, Mantlet, Bailiff, Heron**.

- Skua is the clearest answer to "fly on with three motors", and the best looking of the nine.
- Rookery is the best idea to play against: it has to give up its own lift to attack.
- Lurcher, Mantlet and Bailiff each do something none of today's robots do: chase over steps, carry a wall, and stand over you.
- Heron gives you a reason to look up at the roofs, and it is the only flyer that lands.

Keep **Gannet** for later: it looks very good, but a bomber needs open sky and asks less of the player than Skua.
Keep **Conger** as a special for the first map only.
**Urchin** is the first reserve: the rolling ball and the opening are strong, but the open shape is the least clear of the nine at a glance.

## What is still weak, or not checked

Weak:

- **Urchin**: open, its head on a column still looks a little like a mushroom from high up. It reads best from player height.
- **Lurcher, Mantlet, Bailiff**: their amber weak points sit at the back by design, so the main pictures do not show them. The take-down sheet has a small view from behind for each.
- **Rookery**: from the front, the nearest drone hides most of the amber ring.
- **Gannet**: it is darkest where it matters, underneath, and the torn wing is hard to read at a distance.
- **Bailiff**: solid, but the most familiar design of the nine.
- **Conger**: in its clip it leaves no furrow and makes no splash. The stills have the furrow.
- **Mantlet**: it stands still in its clip while the shield comes off; there is no driving clip. The broken plate lying furthest right in the damaged picture looks a bit blocky.
- The hit flashes in the Skua and Mantlet clips are painted on top of the frames, and those clips are 848 x 480.

Not checked:

- The designs in this folder have not been in the engine; the versions in `game-ready/` have. The models here are 140,000 to 316,000 triangles each, with no textures, no simpler versions for distance, no collision shapes and no rig: they are designs, not game-ready parts.
- No fight has been played, so the jobs, warning times and take-down rules are on paper only.
- Footing was measured for the walkers (planted feet hold still to a few millimetres); the Lurcher's claws dip up to 3 cm into the ground as it pushes off.
- Everything was looked at in one light and one place, the drained seabed. The robots have not been seen in another map's light.

## Files

- `new-robots-roster.jpg`, `new-robots-take-down.jpg`, `new-robots-true-scale.jpg`: the sheets
- `new-robots-in-motion.mp4`: nine three-second clips in a row; single ones in `clips/`
- `renders/`: the final pictures at full size, intact, damaged and some from behind
- `glb/`: plain-colour models with named, separate, movable parts, in rest pose
- `src/`: the Blender scripts that build everything

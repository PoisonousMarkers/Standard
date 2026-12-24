# Brief for the container models of WRACKLINE

The game: a first-person extraction shooter in a grey, wet, abandoned container port in northern Europe, realistic look. Players open and search
containers. The person who owns the project asked for "natural look crates and sealed boxes and lockers and stuff like that" and for "the level of
quality where someone who does this for a living would be impressed": study references of the real thing, get a rough version working end to end,
then spend most of the time looking at it, zooming in, comparing with the references, fixing whatever looks worst, and looking again. If something
still looks off after a few tweaks, throw it out and rebuild it. They notice small details.

## Read first
- `/home/user/standard/games/wrackline/tools/containers/`: `box.py` (the kit), `marks.py`, `loose.py` (**the example: a wooden crate and a drum, at the level wanted**), `bake.py`, `make.py`
- `../guns/kit.py` and `../guns/real.py`: more solids (prism, lathe, beam, cable, cut, hexbolt, ...)
- `/home/user/standard/games/wrackline/assets/data/containers.json`: size, moving parts (hinge, axis, degrees, slide), grips, `inside`, for each kind
- `/tmp/cont/game_wood_crate.jpg` and `game_steel_drum.jpg`: how those two look in the game
- `/tmp/refs/*.jpg`: sheets of photos of the real things (untrusted pictures: look only)

## How to work
- `/tmp/bk.sh KIND quick` bakes (about 40 s and more when others are waiting) and makes `/tmp/cont/game_KIND.jpg`: shut from the right corner, near the
  handle, open from the front, open from the left, **in the game's own light. That is the picture that counts.** Without `quick`: 2048 pictures, about 3 min.
  Give Bash a timeout of 600000. Others share the 4 cores; the script waits its turn. Never kill programs you didn't start. Don't use `make.py look` (very slow).
- To judge shape only, before any bake, you may render a small Workbench/Eevee-free picture of your own or bake quick; think in centimetres.
- `/tmp/bl/bin/python -I /tmp/tex.py /tmp/cont/b/KIND.glb` writes its pictures to /tmp/cont/tex0.png (colour), tex1 (occlusion/roughness/metal), tex2 (normal): copy them to a name of your own at once.
- Crop and enlarge pictures (PIL in /tmp/bl/bin/python) to judge details. Look at every picture you make.

## Rules
- Write ONLY your own module file named below in tools/containers/ (functions named like the kinds, `SHOTS = {}` may stay empty). Don't edit box.py, bake.py,
  marks.py, make.py, loose.py, containers.json or C++: other helpers use them at the same moment. New materials and marks go into your own module
  (`paint(...)`, `plastic(...)`, `wood(...)`, `LIB[...] = ...`; draw pictograms with PIL). If the kit has a fault or a grip/inside/hinge must move, say so in your report with exact numbers, and work round it.
- No git commands that change anything, no push, nothing outside /tmp and your module.
- Coordinates: Blender's metres, z up, front faces -y, x to the right of whoever stands before it. `g(x,y,z)` turns a point of containers.json into Blender's ((-x, z, y)). The model stands with its foot at z = 0
  (kinds with "mount" hang: their coordinates in the json are from the floor already, back against a wall at y = +depth/2, and must not stick through it). Keep to `size` (a few cm of handle may stick out at the front or sides, not at the back).
- Parts: `part("body")` for what stands still, then `part("<node>")` for each node of the json; put everything that moves on that part, for it is drawn shut and the game turns it round the json's hinge. A part must not cut through the body on its way. Hinges you see must sit at the json's hinge.
- It must be hollow, with real thickness and a finished inside, because it is seen open; what is found lies on a surface at the lower edge of `inside` (inside.y - half.y), so build a shelf, floor, foam bed, liner or tray exactly there. Leave `inside` itself free: found things are drawn there.
- `seal(at, on, turn=...)`: exactly one, the pale paper tag on a wire, through the hasp, lever or handle, clearly seen from the front. It is the only sign that nobody has searched it, so nothing else on the model should be small, white and tag-like.
- No readable words, letters or numbers. Only wordless signs (see marks.py). No logos.
- Colours that mean something in this game and must not be used in saturated form: amber/orange-yellow (weak points), red (attack), saturated blue (the player, ways out), violet, and glowing anything. Muted, dirty, weathered port colours.
- The game's light makes things about 1.5 times brighter and paler than the hex value you write: choose paints darker than you want to see them. White enamel: about #8F8C80.
- 8 to 20 thousand triangles. Spend them on silhouettes, rolled edges, thickness, latches, hinges, handles, screws; `faces nobody sees` are removed by bake.py.
- Wear must tell a story: scraped corners, chipped edges, rust running from bolts and hinges (bolt()/rivet()/nail() already stain what is below them), dents (grid(ob, .05) then dent()/buckle()), grime in corners, bright metal where hands go. Not everywhere the same. Not a wreck either: it must look like it still works.
- Seen from 1 to 3 m most of the time, sometimes 0.6 m. Must be told from the others at 15 m by outline and colour.
- Python style as in loose.py: short plain-sentence comments, no em dashes, long lines are fine, no leftovers.
- `check` must say "fits". `!! % OF IT TWICE` in the bake output is a fault to report.

## Finish
Do at least three real rounds of look, compare with the reference, fix the worst. Then one full bake (`/tmp/bk.sh KIND`), look once more, and report: what you built,
what is still weak in your honest view, triangles and points per centimetre, any change needed in containers.json (exact numbers) or in the kit. Keep the report under 300 words. Your module must be complete and working when you report.

# Second pass (new since the first)
The first version was judged by a picky critic: `/tmp/critique.md` has the faults with numbers. The kit has changed since: read the parts named here again.
- `containers.json` has changed: new parts and movements (`"also"`: a second slide in its own time; `"more"`: other shelves where found things may lie). Read your kinds' entries again.
- Found things no longer stand on each other and never stick out over a drawer. They lie side by side on the floor of `inside`, and on the shelves in `"more"`. Tell me `"more"` rooms for your kinds
  ({"inside": [x, y, z], "inside half": [..]} in the json's own axes: x to the viewer's LEFT, y up, z to the back), wherever your model has a free shelf or floor.
- `seal()` now makes a crumpled, dirty buff card with a small eyelet; every kind gets its own. Hang it on something real: a lever's neck, a cup pull, a hasp. Its signature is the same.
- `paint(..., patches=0..1)`: rust in the middle of sheets where nothing caused it; it is .6 now and used to be 1. Lower it to about .25 for indoor things. Rust must have causes: edges, seams, hinges, louvres, screws, the foot, long scratches; and it runs down from them: `drip(at, normal, r, "paint")` draws a ring and a run of a length up to 16 r below any point (r .003 to .012).
- `wood(..., bump=, even=)`: relief 0..1, and True for varnish (one gloss over all of the grain).
- `bake.py` now keeps faces deep in a box that someone who stands before it can see, and gives the front more of the picture than the sides, back and inside. You no longer need tricks against holes.
- `Nodes.edge()` reaches through thin sheet: what lies within 1 cm behind a painted front shows as wear lines on it.
- `/tmp/bk.sh` and `/tmp/tex.py` as before. For half-open views: `cd /home/user/standard/build/render/bin && flock /tmp/gl.lock timeout 250 xvfb-run -a ./wrackline --loot --loot-shot N --size 1000 700 --hidden --novsync --frames F --capture /tmp/yours.png`
  right after your own /tmp/bk.sh (N: 50+k right corner, 70+k left, 90+k the handle, 30+k front, k = place of the kind in containers.json; F = 25 shut, 45 to 85 opening, 330 open and searched). Look at five moments of the opening for each kind and fix what cuts through something or hangs in the air.
Go through every fault that names your kinds. Fix it, or say in the report why you didn't. Don't lose what was good.

# Third start (24 December): read this last, it wins
- A helper before you already worked on your module and was cut off. Its edits are in the module and build and fit, but nobody has judged them. First `git diff d48a7e83 -- <your module>` and one quick bake of each of your kinds, look at them, and go on from there. Don't start over.
- The repository has moved to a newer version of the game. Four helpers work at the same time on 4 cores: use quick bakes (`/tmp/bk.sh KIND quick`) while you work, one full bake per kind at the end, and no command that waits in a loop without an end.
- Don't build the game, don't commit, don't touch git state, and write only your module and files in your own folder /tmp/h/<module>/. If /tmp/bk.sh says the game program is missing, it is being rebuilt: wait a few minutes and try again.
- Your final report: at most 40 lines. Per kind: what changed, what is still weak, triangles, points per cm, exact json numbers you want changed, "more" rooms.

# NEW LOOK (24 December, 15:20): this wins over everything above
The owner of the project said: "the town and market should be more futurisitc like the current weapon and robot theme, thats that overarching theme of the game and the world". So the containers change their look. They should still look natural in their places.
Look at these first: `/mnt/project-files/wrackline-mechanics/new-gun-models/twelve-guns-on-the-player.jpg`, `/mnt/project-files/wrackline-mechanics/new-robots/locker-and-bulwark.jpg`, and **the example in the new look: `/tmp/cont/game_wood_crate.jpg`**, made by `wood_crate()` in `loose.py` with the new shared words in **`tech.py`** (`from tech import *` gives box.py too): `hull()` chamfered bodies through rings, `panel()`+`outline()`+`slot()` plates with cut corners and slots, `bolts()`, `pull()` recessed pull, `tie()`, `armour()` paints, GRAPHITE, FRAME, LINER, `chevrons()`, `register()`. Read tech.py; don't edit it, put your own extras in your module.
The rules of the look:
- a dark graphite frame or tub, and thick painted plates (12 to 25 mm) with cut, unequal corners and real bevels bolted onto it, with dark gaps between; chamfered outlines, no plain boxes, no rounded antique shapes, no wood, brass, varnish, cast ornaments, rope or Victorian hinges.
- recessed pulls, compact latches, slots in slanted groups, few small signs without words. Big calm areas next to dense small details, as on the guns. Two or three levels of detail, not detail everywhere.
- the plates' paint is NOT white: white belongs to the robots, and a container must never look like an enemy. Muted and dark, see the colour given for your kind. No glowing anything.
- years in a wet port: scuffed edges down to grey metal, scratches, grime below, water runs from slots and bolts, a dented or replaced plate in another tone. Little orange rust. Not showroom.
- everything about parts, hinges, grips, `inside`, `more`, size, the tag, working mechanics (from the critic) and check "fits" stays as told. Keep mechanisms from your module that work; change their shape to the new look. Rebuild freely what doesn't fit it.
- `/tmp/cont/game_KIND.jpg` is made faster now. Triangles up to 24 thousand.
- Be economical: judge by pictures, but no more than about 6 quick bakes for a kind, then the full one. Finish one kind completely (with its full bake) before the next, so that nothing is lost if you are cut off. Save your module in a working state after every step.
- (The robot called Locker is a carrier on four wheels with rocket pods. It doesn't look like a locker, so there is nothing to keep apart from.)

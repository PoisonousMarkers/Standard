# Brief: from Tripo's model to a game-ready WRACKLINE model

WRACKLINE is Mark-Ryan's extraction shooter. Its near-future look ("style C": off-white composite shells over graphite) is fixed.
Tripo (picture to 3D) made dense models from pictures of our own reference geometry. You turn one of them into a file the game can load.

**The bar, in Mark-Ryan's words:** "at the level of quality where someone who does this for a living would be impressed. Take your time.
Get a rough version working end to end. Then spend most of your time looking at what you made and improving it. Render it, zoom in, compare it to your
references. Fix whatever looks worst and then look again. I'll notice small details. If something still looks off after a few tweaks, throw it out and rebuild it."
Mark-Ryan is not there to answer questions. Make the creative calls yourself. Tell me at the end what is still weak or unchecked.

## Rules
- Do NOT call Tripo or any other paid service, and do not message Mark-Ryan or other threads. If a new Tripo model would clearly be better, say in your report what picture it should be made from. I spend the credits.
- Tripo's shapes are what players should see. Model by hand only what Tripo never saw (seats, sockets, caps, dark frame under plates, glow pieces, antennas) or what Tripo got wrong.
- Shared machine: 4 cores, no GPU, three of you work at once. Prefer runs under 2 minutes, test at 1024 pictures and few samples, final at 2048. Only kill processes you started, by id.
- Your own work folder: /root/work/<name>/ . Don't change files in /root/work/gk, /root/work/src, /root/work/rob: copy what you need to alter. Tell me about bugs in gk.py.
- Results go to /mnt/project-files/art/wrackline/tripo-models/<name>/game/ (network folder: trailing slash, never search the whole folder tree). Put the build script there too. Nothing goes into the game's code.
- To look at pictures, save them under /home/user/v/<name>_*.jpg and use Read.

## Read first
- /mnt/project-files/art/wrackline/model-needs/README.md and <name>.json: pieces, joints, boxes, triangle limits, rules for every model. Exact names matter.
- /root/work/gk/gk.py: my tool, runs in python3 with bpy. load, islands, fit, box/prism/lathe/cyl, boo (closed booleans), paint, low, tidy, unwrap (xatlas), bake, skeleton, write.
- /root/work/gk/halyard1.py and halyard2.py: a complete worked example, 40 s to 2.5 min.
- /root/work/rob/sets.py and items.py: how the robots' reference geometry was changed for the game and taken apart for the pictures (which part was moved and turned where). `sets.drover()` / `sets.lark()` after `real.begin()` build the assembled reference, grouped in `real.S.parts[name]["objs"]`: use those objects as fit() targets, so each island ends up in its assembled place and true proportions.
- Space: working space is Blender Z up, facing -Y, model's left is +X. Game file: +Y up, front -Z, right +X. write() converts.

## Tripo's models (already decoded, watertight, one mesh, 4096 colour/ORM/normal)
/root/work/glb/h2.glb (Halyard), droverA.glb (hull + turret), droverB.glb (mast, gun, arm, shin, wheel), larkA.glb (shell standing upright, top towards you), larkB.glb (rotor, stator with motor, twin guns, camera dome, skid).
The pictures Tripo got: /root/work/rob/up_*.png. Its proportions are a few percent off, some up to 25 percent; fit() with a scale for each axis corrects that.

## How to look
- `bash /root/work/sheet.sh NAME [yaw]` renders /root/work/glb/NAME.glb from nine sides in three.js (last three as clay) to /home/user/v/NAME.jpg. Good for quick looks, normal maps and glow included.
- `python3 /mnt/project-files/art/wrackline/reference-match/match.py -- --item NAME --model X.glb --out DIR --tag T --views picture --draft`: reference above, yours below, same camera and light, in Cycles. It crashes at the very end while writing a json; the pictures are saved before that. This is the look to judge by.
- Write your own close-up renders (Cycles, a camera 20 to 60 cm from the surface for guns, about 1 m for robots, soft light plus one low sun). Look at every side, underneath, inside openings, each moving piece at the ends of its travel, and the robot with plates and parts removed.

## What a good file is
- Pieces, joints and names as in the needs; each piece closed; right triangle budget, spent where the player looks; silhouettes round where they should be round (wheels, ducts, domes, barrels).
- Shading clean: no dark blotches, no wobbling highlights on flat panels, no seams of the unwrap visible, no light painted into the colour. Off-white shell albedo about #B4B3AA, graphite about #2E3032 (sRGB): Tripo drifts to cream and bright; correct it in the baked colour picture so all models match.
- Leftovers of the picture background (pale patches where Tripo painted through holes) painted over.
- No readable words, no fake garbled letters.
- 2048 set: albedo, ORM (AO in red), normal; JPEG inside the GLB.
- Check the finished file by loading it again: names, joints, closed pieces, box sizes, triangles, no NaN, normals outward.

## Report to me (short)
File paths, triangle count per piece, what you changed against the reference and why, what is still weak or unchecked, whether a new Tripo picture is worth it, and what Tripo's file still needed (cutting, closing, lightening, joints, pictures), because the other model threads want to know.
Also save in your game/ folder: `<name>.glb`, `<name>_reference_above_game_below.jpg` (full quality match), `<name>_sides.jpg` (sheet of six good views, 2x resolution), `<name>_closeups.jpg`.

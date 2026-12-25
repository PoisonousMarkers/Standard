# WRACKLINE, the whole map: brief for every helper

WRACKLINE is a third-person robot extraction shooter on a drained seabed, in its own C++20 engine. Repo /home/user/standard, branch `env-map`. Read
games/wrackline/ENVIRONMENTS.md first, then the modules you work on in games/wrackline/tools/env.

## The bar
The owner's words: "at the level of quality where someone who does this for a living would be impressed... take your time... spend most of your
time looking at what you made and improving it. Render it, zoom in, compare it to your references... I'll notice small details like if one tree or the
water in the background looks fake. If something still looks off after a few tweaks, throw it out and rebuild it."
Target look: build/env-shots/target.jpg (three pictures: open flats, Cable Halls, Keelyard). Look at it closely before you start and again each round.
What makes it work: big simple masses with fine detail on their edges; weathering that follows gravity and the tide (wrack thick and hanging at the foot,
barnacle crusts at its rim, runs and stains above); black openings with a few small lamps; rails, conduits, brackets, bolts and junction boxes at human
size; bars sticking out where concrete broke; quiet ground between composed groups; a readable horizon.
How it is now: build/env-shots/map1/g_<place>.jpg as sheets (singles in map1/a, b, c), and how it was a round ago: build/env-shots/map0. Large steps were made; now it is
about the last third: what a picky art director still sees. The light (overcast, wet, dark rooms) belongs to another thread, which also owns shaders, sky, fog, water, exposure
and lamps' brightness; colour will come back with its next version. Don't touch those; judge shape, composition, detail and texture.
All checks (check.py for the seven sites, flats.py check) are clean at this state. They must stay so.

## Rules
- Several helpers share this working tree. Change only the files you own. No push, PR, stash, reset, checkout or branch switch. Commit only your own paths
  (`git add <paths>; git commit -m ... -- <paths>`); if git is locked, wait and try again. To see what a shared file (kit.py, dress.py, pieces.py, props.py)
  can do, read it; if you need something in it, put a helper into your own module.
- Colours: never amber, bright red or bright blue. No text, letters, hazard stripes, radiation signs, army marks, people.
- Solid cover looks thick, thin cover thin. Heights: up to 0.4 m is walked over; never 0.4 to 0.6; low cover 1.2; never 2.2 to 2.4; high cover 2.5.
  Things without collision must not look climbable, and don't stick out more than 0.15 m below 2.5 m.
- Don't move buildings, routes, exits, machine posts or loot spots unless a fault makes you; the layout is approved and tested.
- Machine: 4 cores, 15 GB for everybody. Heavy steps in the foreground with a timeout; stop only processes you started.
- No looking up pictures through relay services: the network blocks most sites on purpose. Work from the target picture and from what you know of real
  dry docks, tidal flats, storm surge barriers, pumping stations and settling tanks. Note down in your report which real features you worked in.

## Tools
- Python: /tmp/bv/bin/python. `tools/env/build.py <site>` (names with a hyphen: cable-halls, pumphouse, ...; about 10 s), `check.py <site>` after any change of solids.
- Pictures from the real game, with files as they are now: `/tmp/shot.sh OUTDIR "site:name,site:name" [W H]`. The first takes 15 s, each more 3 s. At most two run
  at once (each takes 5 to 7 GB); others wait. Never start the game in another way. Use 960x540 while working and 1920x1080 to zoom in (crop with Pillow, look with the Read tool). Extra angles: add a shot to the site's data
  while you work; keep only the good ones.
- Look at pictures from where a player stands (eye 1.7 m), walking the main routes, not just at the given shots.
- 109 ready models in assets/models/env (prop_, hall_, old_, site_, trace_), placed with props.put / pieces.stand. New and unused: prop_concrete_a.._f (broken blocks with
  bars; c is tipped, 1.12 m), prop_roof_fall (silt against its long side), prop_stone_a.._e, prop_stones_a/_b, prop_ropes_a.._c (no collision). Pictures of the others:
  /mnt/project-files/art/wrackline/codex-night/review/*.jpg, /mnt/project-files/art/wrackline/codex-seabed/review/*.jpg.
- Budget: a site's own model up to 280,000 triangles (near-only parts included); don't grow beyond what it has now: swap detail that nobody sees for detail that counts. Worst view under 3,000 draw calls and 4.5 million triangles (now up to 3,750 and 6.5).

## How to work
Rounds: list the worst faults you see, fix them, take the same pictures again, compare side by side, keep what is better, throw out what isn't. At least three
rounds. Then look at everything once more like a picky art director who has not seen it before, and do one more round. Take the time it needs, up to about 90
minutes. Commit after each round that is better. Commit messages end with:
Co-Authored-By: Claude Opus 5.6 <noreply@anthropic.com>
Claude-Session: (private page, not reachable)
Final report, short and honest: what changed, results of the checks, paths of before/after pictures (build/env-shots/map2/<place>), your own score from 1 to 10
per view against the target, what is still weak, what you couldn't check.

# Round 3 (24 December): what changed, read this last, it wins over the above
- The branch now holds the newest game: new light, water, fog, reflections; containers (`s.loot("tool_drawers", ...)`, sizes in assets/data/containers.json) that came in from another
  job; raids that vary exits and robots. Compare with the pictures of the state before your round in build/env-shots/map3/before/<site>/ (new light).
- `tools/env/containers_check.py <site>` must say every container is well, besides check.py. Some are not well now because your dressing (drifts, timber, steel) is in their way:
  move the dressing, not the container; only if that can't be done, move the container a little.
- Puddles: the shader lets water lie only on level ground (full below 3.5 degrees, none above 11). `dress.soft_floor(m, x0, x1, z0, z1, y, mat, ends)` ends them softly at a border;
  pools (`heap(..., "deep")`) do it by themselves. No puddle or dark patch may have a straight edge.
- `pieces.lying(m, path, y=)`: a heavy chain on a hard floor. prop_chain_run only where it can sink into sand.
- You may use the approved second versions of the long high cover and the dry sand, if they are in assets.
- Pictures: at most two games at once for everybody, 6 GB each; if one is killed, run it again alone.
- Work in the foreground, about 60 minutes at most, commit after each good round, only your own files.
- Known faults everywhere: hard edge where drifts meet the floor; rooms so dark that nothing can be made out; plain walls longer than 8 m; props that repeat within one view;
  things that float, z-fight or cut into each other; places where a player bumps into something that isn't drawn or walks through what looks solid.
- `heap(..., "deep")` on a cast floor now becomes a wet patch of the floor itself (material "floor"), because black mud on pale concrete ended in a hard line. Where the
  floor is drawn by your own faces (tunnels, pits) write "floor" yourself. Look at every pool in your places: no dark shape with a sharp outline.
- The light is final now (graphics job is done): overcast with some sun, warm lamps inside, colour is back. Judge colour and brightness of your surfaces under it. Shaders stay untouched.
- Budget now is measured in draws: worst views are outfall:out 3,605 draws / 6.7M triangles, marigold:pool 3,320 / 5.7M, keelyard:dock 5.3M. Try to bring each of your views under 3,000 and 5M
  by leaving out what is not seen and by using fewer materials in one 'c' cell; never at the cost of the look.

# Round 4 (24 December, afternoon), wins over all above
- The owner says: "the first map also has a lot of just flat ground, what would make sense to fill in the space, maybe just terrain and rocks but are there plants that make sense";
  "more futuristic, like the current weapon and robot theme, that's the overarching theme of the game and the world"; and "some layer fighting in places in screenshots"
  (/mnt/user-data/uploads/33fd45f1-image.png, 163c751f-image.png). So: things people made look near-future, built, white/grey/graphite shells with clean seams, small cool-white
  or pale cyan lights only where something still runs (see the robots and guns in assets/models and /mnt/project-files/art/wrackline); no old wooden boats, stakes, barrels. Nature stays natural.
- Six helpers work in this one tree. Own files only. Commit only your own paths, often. The game binary at /tmp/game matches the tree. At most two games at once for everybody through /tmp/shot.sh.
- No two surfaces in one plane: a face that lies on another needs at least 12 mm at 2 m, 25 mm on the ground outside, or should be cut out; double walls likewise.
- Finish within 60 to 70 minutes. If something stops you, what you have must be committed and must build.

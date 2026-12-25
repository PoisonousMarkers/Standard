# Brief: attachment mockups, style C

WRACKLINE is an extraction shooter on a tidal flat. We make realistic pictures ("mockups") of its gun attachments, good enough that someone who does
hard-surface weapon concept art for a living would be impressed, and clear enough that an image-to-3D service can copy them.
You build your parts as Python functions with the Blender kit in this folder and look at the renders yourself.

## Work here: /home/user/g/m
- `parts_kit.py` helpers for parts (turned, slots, around, capsule, knurl, bands, bars, seat21). Read it whole. You may add helpers in YOUR module, do not change this file.
- `parts_halyard.py`, `barrel_muffled(tier)`: the finished example. Look at `out/halyard_barrel_muffled_{1,2,3}.png` and `out/halyard_barrel_muffled_3_on.png` first. That is the look and level of detail to match or beat.
- `guns_c.py` the twelve guns in the same kit (helpers at the top; `halyard()`, `scupper()`, `bodkin()` are the guns your parts go on), `real.py` and `style_c.py` materials and machine parts, `kit.py` primitives.
- `../tools/gun_parts.py`: the game's plain versions of all 45 parts, exact geometry (its x, y, z = your x, z, -... careful: game (x, y up, z forward negative) = ours (x, z, y)). `sizes.json`: their bounds in OUR axes.
- `render_parts.py`: `python render_parts.py NAME[,NAME] --draft --out out/<yours>` picture alone; `--on` on its gun with the standard part of that slot removed; `--views right,left,front,back,top` plain grey; `--quick` a bit bigger. It prints bounds against the game's part.
- `sheet_quick.py out.jpg COLS a.png b.png ...` joins renders so you can Read one picture instead of many.

## Coordinates
Metres. x sideways (the main picture shows the -x side, muzzle to the right), y along the gun with the FRONT NEGATIVE, z up. A part's own origin (0,0,0) is its slot; for barrel parts the bore runs along y at z = 0.
Bounds: stay inside the game's part +-4 mm, and hit the muzzle tip (front-most y of barrel parts) exactly. The part has to join its gun: keep the game's back end (spigot, top of the magazine, rail foot, stock mount) so that no gap and no overlap shows with `--on`.
Your module defines `PARTS = {name_1, name_2, name_3: function without arguments}` (names as in the game, but tier 2 gets `_2`; specials have no number), `SLOT` (Blender x, y, z on the gun) and `GUN`, as in parts_halyard.py. Slots:
Halyard barrel (0,-.414,.052) magazine (0,.266,-.045) sight (0,.050,.137); Scupper barrel (0,-.150,.052) magazine (0,-.145,0) stock (0,.441,0); Bodkin barrel (0,-.154,.036) magazine (0,.030,-.115).

## Tiers: one part, three grades. Tell them apart by shape first, also at thumbnail size
1. **Plain**: smaller or simpler, bare machined metal (`bare`, `gunmetal`), hardly any shell, plain joints. Half the effect.
2. **Standard**: the full part. Off-white ceramic shell (`shell`; magazines `shell2`) over `graphite`, black screws, dark hardware.
3. **Light**: same size as 2, but lightened: windows cut through the shell, skeletonised structure behind, `titan` (bare titanium) hardware. Not just a recolour, the outline or openings must differ.
Specials (tier 4, no number): a shape of their own, one clear idea that shows what they do.
Tier count shows as 1, 2 or 3 bright raised `steel` bands (barrels, `bands`) or bars on both sides (others, `bars`). None on specials. Leave out words, numbers, logos.
No blue, amber, red anywhere (the game gives those colours a meaning). Brass only for round heads. A tiny green `led` is allowed on sights.

## What makes it look real
- Every piece needs a reason: how it is mounted, locked, held together, taken off. Show seams where two pieces meet, screws where something has to hold, knurling or finger grooves where a hand turns or pulls it, wrench flats, detents, feed lips, witness holes, a follower, lens recessed in a hood with a black stepped throat.
- Machined edges have small chamfers that catch light (.0006 to .0015 on small parts); no razor edges, no melted edges. Plates have thickness, holes have depth and a dark inside. Nothing may float, z-fight or stick out.
- Big calm surfaces next to small dense areas. Do not cover everything with detail. One or two places where the outline does something.
- Study how the real thing is made from what you know (and WebSearch if it helps; do not try to fetch blocked sites or work around a refused download).

## Kit traps
- Give boolean cutters clean overlap: never let a cutter face lie exactly on a face of the solid, never overlap two cutters with coplanar faces (use `capsule`/`slots` for round-ended slots). Black specks or smeared shading at a cut mean a bad boolean: shift it a little or build the shape differently.
- `finish(ob, bevel)` bevels edges sharper than 32 degrees; build the primitive with `kit.*` (no bevel) before `cut`, then `cut(..., bevel=)`.
- `lathe` profile heights run along the axis; `turned` takes (y, radius) from the back to the front.
- `side(material, pts, w, cuts, ch, deep, bevel, at)` takes a side outline of (y, z) points and gives a body w wide with chamfered long edges: the main tool for flat parts.
- Lamps/`led` need `R.begin()` state; `part()` calls inside your function must use names starting with `attachment`.

## How to work
Rough version of all your parts first, then spend most of the time looking: render, Read the picture, crop and enlarge the busiest places with PIL, write down the worst thing, fix it, render again. At least three full rounds over every part, looking from the main picture, from the plain sides (`right`, `back`, `top`, `front`) and on the gun. If something still looks off after a few tweaks, throw it out and build it differently.
The machine has 4 cores shared by five workers: one render process at a time, `--draft` while working, `--quick` for the last look, never `--final`. Aim for about a minute per command; render a few parts per call rather than all.
Stay in your own module and your own `out/<yours>` folder. Do not touch other files, git, or anything outside this folder, do not publish or send anything.

When done, leave `--quick` pictures of every part (alone) and one `--on` per slot and tier 2 in your out folder. Report in under 250 words: what each part's idea is, what you checked, bounds that differ, and honestly what is still weak.

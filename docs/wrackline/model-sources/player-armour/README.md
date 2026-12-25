# Player in future armour (24 December 2026: number 1, rounder, approved by Mark-Ryan; rigged game model in `game-model/`)

Mark-Ryan, 14:41 UTC: "Change player colours to a mockup with 5 different designs of player options. The current one is
feeling a little out of place in terms of style compared to the weapons and enemies more future armour style. The whole game
isnt actually going to be about the tides that is just the first map. Also the guns still clip on the player models so have
those both be physically aware of each so they look realistic"

## The job (the coordinator's reading)
- One numbered mockup sheet: five clearly different near-future armoured characters, front and back, each holding one of the guns.
- Same design language and same picture quality as the weapon sheet (`../weapon-mockups/weapon-sheet-draft.jpg`) and the robots.
- No divers and no sea gear: the tides are only the first map. Do not rework the six dropped designs in `../player-designs/`.
- A mockup to choose from. Nothing goes into the game before Mark-Ryan picks.
- On the sheet, hands, stocks and straps must really touch the gun and nothing may pass through the body. Clipping in the
  game itself is a separate matter from this mockup; ask the coordinator who has it.
- The quality brief of 06:40 UTC still applies: references first, rough version, many passes, a fresh critic, a second full pass,
  a sharp final render, then say what is weak. Use our own tools, no paid credits.

## Kept from before
`../player-colours/` holds the colour sets and the way the game swaps looks (bundle, tools, note). It replaces nothing and can be used for the chosen design.

## Result
`player-armour-sheet.jpg` is the numbered sheet; `final/` has the 20 single pictures. `older/` holds previews from before the last pass.
1. **Regular**: line infantry, even cover, wide visor, blue shoulder stripe, back pack. Gaff.
2. **Runner**: light and smallest, mostly soft suit, armour on the left arm only, dark glass face. Sprat.
3. **Breacher**: heavy and biggest, thick tiles, slit helmet. Bollard.
4. **Rigger**: carrying frame with motors at the joints, camera face. Donkey.
5. **Longcoat**: tall, armoured green coat, one upright blue eye. Longshore (folded bipod left off).

Checked: the overlap test finds no hand, arm or armour part more than 1 mm inside a gun on any of the five.
Weak: plain cloth at calves and seat from behind; knees, shins and boots are related between designs; wear is even; the left
fingers on 3 stand up beside the thin fore-end. Not checked: movement, other guns in the same hands, anything in the game engine.

## Drawing it again
`src/` holds everything. It needs `bpy`, the MakeHuman body data (CC0, from the `anny` Python package) and the weapon models.
Paths are set to `/tmp/a/`. `run.py NAME VIEWS` draws one design, `final.sh` all pictures, `player_sheet.py DIR OUT.jpg` the sheet.
`designs.py` holds the five designs, `helmets.py` the heads, `pose.py` how the hands and gun are fitted.

## Number 1, rounder (23 December, 19:16 UTC: "Regular is good but feels like too many flat edges")
`regular-rounder-sheet.jpg` shows it beside the first version; `regular-rounder/` has the single pictures and the Blender file.
Every plate is now a spline surface with a rounded outline and a moulded edge (`src/curved.py`), the design is in `src/regular2.py`.
Changed on purpose besides the curves: the blue stripe became a block and a bar, the white groin plate became dark bands, panel lines
follow the guns; this keeps it away from a well-known film soldier. Same pose, same gun.
Build: `OUT=dir KEEP=dir/regular.hands python3 run.py regular2 x --save`, then `python3 look.py regular2 front,back,heads`. The sheet: `compare_sheet.py`.
Checked: no armour or hand more than 1 mm inside the gun, no arm more than 1 mm inside the body. Not checked: movement, other guns, the game engine.
Weak: plain cloth at the back of the legs; the blue block hardly shows from behind.

## The game model (23 December, 21:24 UTC: "Its fine, ready for the tripio model with all the joints that are needed for proper movement")
`game-model/wracker.glb` + `wracker.json` (the file names the game uses) and `game-model/small_pack.glb`, the back pack as a file of its own.
74,920 triangles, 11 draws, one 2048 picture set, 8.3 MB, 1.80 m, 73 joints: the game's 51 at their old places, last finger joints, ring and
little finger, and one joint each for the two shoulder plates and the two hip plates (`plates` in the .json says how they follow).
- **From Tripo** (`tripo/`, about 120 credits): the shape as a check of the whole figure, and the surface of cloth, gloves, straps and boots.
  Its plates, helmet and pouches had small dents up close, so these are drawn clean on the same places, as in the approved pictures.
- **Different from the approved picture**: arms about 16 % longer and legs slightly changed, because the game's animations fix the lengths;
  no small lettering on the chest.
- **Checked**: 15 test poses up close; arms, legs, head and back moved in 90 small steps each, no jumps; all 51 joint names there, pieces closed
  (the thigh straps have 80 open edges).
- **Weak**: with both arms straight up the shoulder plates open and the arm touches their edge; lines and the blue mark look rough when the camera
  is closer than about half a metre; knees bulge a little in a deep crouch; chest and upper arms are thicker than the movement code asked for
  (butt pocket z -0.18, upper arm 8.4 cm).
- **In the game engine** (movement thread, 24 December, on the version just before two small paint repairs; shape and joints are the same): it
  runs with all twelve guns without retuning; deepest overlap left while standing 3 cm (Halyard against the right forearm). Sprint, slide, roll
  and jump had not been looked at in the engine when this was written.
- **Does not fit yet**: the larger packs, vests, holster and
  quiet boots were made for the old body; the holster floats a little off the thigh.
Build, in `src/game-model/` (paths are set to `/tmp/a/`): tpose, snap, fixhigh, lowmake, fixshaft, gaiter, `bakemake.py lining`, cutuv, norms,
`bakemake.py bake 4096`, `final.py OUT.glb 4096 half`. Pictures of it: `game-model/model-sheet.jpg`, `game-model/model-poses.jpg`. `pack/` does the same for the back pack. Pictures: `shots.sh`, `gamelook.py`, `zoom.py`.

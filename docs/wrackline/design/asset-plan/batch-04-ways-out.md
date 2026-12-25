# Batch 4: Ways out

Gate, skip, boat and hatch. Read `00-rules.md` first. Draft of 22 December 2026, updated 23 December, 05:50 UTC. A plan, not a request to start.

**Build step:** 2, 3. **Lines:** 9. **Delivered, handed over or started:** 9. **Taken by nobody and waiting for nothing:** none.

**Ryan's own choices for this batch**

- "yesh make exits", from Mark-Ryan on 23 December, which ended the hold on the ways out and their signs.

## Start here

**Codex has delivered the seven ways out, and all seven passed the check.** They are in `art/wrackline/codex-ways-out/`. Mark-Ryan ended the hold on 23 December with "yesh make exits". The note is `handoff-exits-and-guns/20261223-0312-claude-ways-out-and-guns-v01-part-1-ways-out.md`, and it wins where this page differs. The sizes are agreed with the thread that builds the sites. Claude makes the pylon, its foot, the cable and the clip.

- **Colour.** These are the things allowed to use the player's blue, because they take the player out. The test version uses amber, red and green lamps and a red buoy. Don't copy those: amber means a weak point and red means a hostile machine.
- **Lamps.** Steady neutral white, each its own mesh. The game sets colour and brightness.
- **Water.** The buoy and boat float, so put the origin on the waterline. The other origins are on the ground.
- **Seen from far.** The skip and buoy must read at 100 m in haze, so give them a clear outline.
- 500 to 5,000 triangles for the pylon. For the rest, up to 5,000, and up to 10,000 for the car and boat (proposed).
- The car, boat and lid are moved by the game. No clips.

## Done when

- A 1.8 m player with a pack and two guns fits in the car and boat.
- The bell, drum and lid turn about their own origins without touching anything.

**Look at:** `wrackline-mechanics/raid/skip.png` and `boat.png` show the grey stand-ins.

## The list

Sizes are width x depth x height. Depth is along the barrel or the way the thing faces.

| File | What it is for | Size, m | Parts the game moves, hides or reads | State | Waits for |
|---|---|---|---|---|---|
| `exit_gate.glb` | Causeway gate, always free. An arch 5.4 wide, 1.0 deep and 5.0 high. The towers of the site stand outside it | Opening 4 wide, 4.2 high. Pillars 1.0 x 0.7 | `lamp`. Also `col_` boxes | Codex, delivered | nothing |
| `env_pylon.glb` | Skip pylon, seen from far away. Three on the map. 18 m high, the cable hangs 15 m above the ground you board from. One blue band | 2.4 x 2.4 x 18 | Arm over the car's stop, 3.4 m from the mast. Also `col_` boxes | Claude makes it | nothing |
| `exit_skip_car.glb` | Cable car that takes you home. Open sides. You stand within 1.8 m of its middle | 2.2 x 2.2, roof at 2.4 | `body_car`, `hanger`, `rod` (1 m long, the game stretches it to about 12.5 m), `rod_eye` (moved, not stretched), `lamp` | Codex, delivered | nothing |
| `exit_call_post.glb` | Post that calls the skip | Post 0.35 x 0.35 x 1.3. Button 0.3 x 0.3 x 0.2 on top | `button` with its own glow. Also `col_` boxes | Codex, delivered | nothing |
| `exit_cable_clip.glb` | Holds the skip's cable on a pylon. The cable itself stays in code: 0.08 thick, along the whole shore | About 0.4 x 0.4 x 0.4 (proposed) | None | Claude makes it | nothing |
| `exit_winch.glb` | Winch at the pylon's foot, heard from 120 m. Only a sound today | About 1.6 x 1.0 x 1.2 (proposed) | `drum` turns about X. Also `col_` boxes | Codex, delivered | nothing |
| `exit_bell_buoy.glb` | Bell buoy that calls the boat. 1.2 across, 2.55 above the water and 0.20 below | Float 1.2 across and 0.7 high, light at 2.35 | `bell` (origin where it hangs), `lamp`. Also `col_` boxes | Codex, delivered | nothing |
| `exit_boat.glb` | Boat that takes you home. Nobody is aboard in the test. Whether anyone steers it depends on H, so leave the seat empty | 2.2 x 5.0, sides 0.5, mast 3.0 | `lamp` at 3.3 up. Also `col_` boxes | Codex, delivered | nothing |
| `exit_hatch.glb` | Service hatch, silent and instant. Blue ring on the lid. The post with its lamp can be hidden. One stands in Hall A at Cable Halls | 2.4 x 2.4 x 0.12, lid 1.5 across | `lid` (origin at the hinge), `lock`, `post`, `lamp` | Codex, delivered | nothing |

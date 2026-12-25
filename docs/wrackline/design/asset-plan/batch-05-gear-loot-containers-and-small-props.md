# Batch 5: Gear, loot containers and small props

What you throw, use, open and shoot. Read `00-rules.md` first. Draft of 22 December 2026, updated 23 December, 05:50 UTC. A plan, not a request to start.

**Build step:** 1, 3, 4. **Lines:** 16. **Delivered, handed over or started:** 14. **Taken by nobody and waiting for nothing:** none.

**Ryan's own choices for this batch**

- "I guess ... environment hold, yeah". On hold.
- "That's fine, allow". More environment pieces that don't depend on the layouts may be made.
- "yeah". Supply cases stay.
- "there's a style already ... the future style". Mark-Ryan confirmed that the established style stays exactly as it is, suit included. On 23 December Mark-Ryan said "current is fine", which is the Current column of Astra's comparison.

**Defaults for this batch.** Claude's recommendations, used on Ryan's word "Just go with the recommendation". Ryan did not pick them one by one and may change them. None is tested.

- **Default 3.** One design for the supply case: a low grey-green chest with cut corners on two skids, graphite frame, one steady white lamp.

## Start here

Codex has delivered everything here that waits for nothing: gadgets, bandages, stim, hatch key, rocket, Bulwark shell, supply case, cabinet, large crate and drawer. The crate was corrected once. All of it goes into the next demo, but none is approved piece by piece. **The hanging cable and the tip-over crate are still on hold.** The lost pack is handed over with the player's packs. Open hands are not needed any more, because the new body has fingers.

- **Lamps on gadgets.** The test uses amber, which means a weak point. Export them pale and neutral. The game tints them, and which colour is still open, because blue is kept for the player and the ways out.
- **Supply case.** Grey-green, because off-white is too close to the Locker and amber, red and blue have meanings. Low, with cut corners, on two skids. One lamp, 0.20 x 0.045 m, on the front.
- **Loose pieces.** Lids, latches, tins and cable links fall as objects, so each is a closed mesh of its own.
- **Triangles (proposed).** 1,000 to 3,000 for things you throw or hold, up to 5,000 for containers and props.
- The yard's target boards and steel plates stay grey. They are only for testing guns.

## Done when

- Each gadget is recognisable from above, at 10 m, on wet silt.
- The case still looks right with its lid open and nothing inside.

**Look at:** `wrackline-mechanics/noise-gadgets/` and `loot/opening-a-case.png` show the grey stand-ins.

## The list

Sizes are width x depth x height. Depth is along the barrel or the way the thing faces.

| File | What it is for | Size, m | Parts the game moves, hides or reads | State | Waits for |
|---|---|---|---|---|---|
| `gadget_decoy_bell.glb` | Rings for 12 s, machines go to it. Origin under the base | 0.26 across, 0.29 high | `bell` swings, `lamp` | Astra, made for review | nothing |
| `gadget_fog_pot.glb` | Smoke for 15 s. Origin under the base | 0.22 across, 0.24 high | `lid` | Astra, made for review | nothing |
| `gadget_limpet_charge.glb` | Charge that sticks to a plate. Flat back is the origin, +Y points away from the plate | 0.25 across, 0.08 high | `lamp`, blinks in the test | Astra, made for review | nothing |
| `pickup_bandage.glb` | Bandage tin on the ground. Replaces three boxes in the yard | 0.42 x 0.28 x 0.26 | `lid` | Astra, made for review | nothing |
| `bandage_roll.glb` | Bandage while you use it | Roll 0.075 across, 0.07 long. Wrap 0.165 across, 0.12 long | `roll` in the right hand, `wrap` on the left forearm | Astra, made for review | nothing |
| `item_stim.glb` | Stim, fills stamina. Not in the game yet | About 0.04 x 0.04 x 0.16 (proposed) | None | Codex, delivered | nothing |
| `item_hatch_key.glb` | Key for the service hatch, used up. A gold box today. Must be easy to spot on silt, without gold or amber | About 0.20 x 0.08 x 0.04 (proposed) | None | Codex, delivered | nothing |
| `loot_lost_pack.glb` | Your pack after you go down. The standard pack, lying in the silt with its straps loose | 0.50 x 0.37 x 0.16 | None | Codex, delivered | nothing |
| `loot_case.glb` | Sealed supply case. Low chest with cut corners on two skids, no wheels. Shell grey-green `#7FA396`; frame, latches and skids graphite. Lamp steady neutral white while sealed, off once opened | 1.2 x 0.8 x 0.8 | `body`, `lid` (hinge at 0, 0.58, 0.39, opens 78 degrees), `latch_L`, `latch_R` (x 0.42), `lamp` 0.20 x 0.045 at (0, 0.40, -0.42). Also `col_` boxes | Codex, delivered | nothing |
| `loot_cabinet.glb` | Cabinet in a room. 8 used | 0.8 x 0.5 x 1.8 | `door_L`, `door_R`, shelves inside. Also `col_` boxes | Codex, delivered | nothing |
| `loot_crate.glb` | Large crate. 4 used | 2.0 x 1.2 x 1.2 | `lid`. Also `col_` boxes | Codex, delivered | nothing |
| `loot_drawer.glb` | Drawer in a rack. No layout uses it yet. Make it last | 0.6 x 0.6 x 0.2 | Slides out along -Z. Also `col_` boxes | Codex, delivered | nothing |
| `prop_hanging_cable.glb` | Cut it and a machine comes to look. Cable 0.08 thick | Two posts 2.2 high, 1.6 apart. Cable at 1.95, sags 0.3 | `post_L`, `post_R`, six `link_` pieces that fall. Also `col_` boxes | Missing | the hold |
| `prop_tip_crate.glb` | Tip it and a machine comes to look | 0.8 x 0.8 x 1.5, lid 0.84 | `body`, `lid`, five `tin_` pieces 0.15 to 0.21 high. Also `col_` boxes | Missing | the hold |
| `shot_rocket.glb` | Locker rocket. The glowing tail is an effect | 0.09 across, 0.45 long | None | Codex, delivered | nothing |
| `shot_shell.glb` | Bulwark shell | 0.18 across | None | Astra, made for review | nothing |

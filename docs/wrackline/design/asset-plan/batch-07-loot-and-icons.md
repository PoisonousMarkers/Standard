# Batch 7: Loot and icons

25 things to carry, and the pictures for the pack. Read `00-rules.md` first. Draft of 22 December 2026, updated 23 December, 05:50 UTC. A plan, not a request to start.

**Build step:** 3, 5. **Lines:** 34. **Delivered, handed over or started:** 32. **Claude model or picture stays:** 1. **Taken by nobody and waiting for nothing:** none.

**Ryan's own choices for this batch**

- "yesh make exits", from Mark-Ryan on 23 December, which ended the hold on the ways out and their signs.

## Models

- **Size.** The sizes are what the game uses today for one piece, worked out from its weight. Stay close, because the physics box has the same size.
- **From a machine.** Reuse the real piece where the look says so. Glass, batteries and emitters are unlit: glowing amber always means a weak point.
- **Readable on silt.** You find these on dark ground from 3 to 5 m away.
- 300 to 2,000 triangles each (proposed). One shared picture for all of them if you can.
- Origin at the centre of the underside. One closed mesh, no parts.

## Icons

- Rendered from the model, all with the same camera, light and scale rule, 256 x 256 with a clear background.
- They sit in a slot of 116 x 100 with the name above, the count lower left and the weight lower right. So keep the object in the middle, and check it at 60 pixels.
- No text, frame or background colour. The game adds a colour bar for each kind.
- File name `icon_` plus the item id, for example `icon_wheel_motor.png`.

## Order

1. All 25 loot items and their icons are delivered. The weapon drawing and the rocket motor were corrected once. None is approved piece by piece.
2. Codex has delivered the signs for the four ways out, together with the ways out.
3. Gear icons, when the guns, packs, vests and boots exist. The game uses Claude's pictures until then.

## The list

Sizes are width x depth x height, or pixels for pictures. Depth is along the barrel or the way the thing faces.

| File | What it is for | Size, m | Parts the game moves, hides or reads | State | Waits for |
|---|---|---|---|---|---|
| `item_shell_plate.glb` | Shell plate, 4 kg. From: Everywhere, Drover. A broken piece of off-white armour | 0.38 x 0.30 x 0.14 | None | Astra, made for review | nothing |
| `item_copper_cable.glb` | Copper cable, 2 kg. From: Cases, crates. A coil, cut ends showing copper | 0.30 x 0.24 x 0.11 | None | Astra, made for review | nothing |
| `item_bolts.glb` | Bolts, 1 kg. From: Cases. A handful in a torn bag or tray | 0.24 x 0.19 x 0.09 | None | Astra, made for review | nothing |
| `item_ceramic_plate.glb` | Ceramic plate, 3.5 kg. From: Bulwark. One of its tiles | 0.36 x 0.29 x 0.14 | None | Codex, delivered | nothing |
| `item_wiring.glb` | Wiring, 1 kg. From: Locker. A torn loom | 0.24 x 0.19 x 0.09 | None | Codex, delivered | nothing |
| `item_wheel_motor.glb` | Wheel motor, 3 kg. From: Cases, Drover. The hub of its wheel | 0.26 x 0.26 x 0.23 | None | Astra, made for review | nothing |
| `item_camera_glass.glb` | Camera glass, 0.5 kg. From: Cases, Lark. The Lark's lens, unlit | 0.14 x 0.14 x 0.13 | None | Astra, made for review | nothing |
| `item_gun_coil.glb` | Gun coil, 1.5 kg. From: Cases, Bulwark. Copper coil from the rail gun | 0.21 x 0.21 x 0.18 | None | Astra, made for review | nothing |
| `item_pump_valve.glb` | Pump valve, 2 kg. From: Cases | 0.23 x 0.23 x 0.20 | None | Codex, delivered | nothing |
| `item_fan_motor.glb` | Fan motor, 1 kg. From: Lark. The hub of its fan | 0.18 x 0.18 x 0.16 | None | Codex, delivered | nothing |
| `item_pulse_emitter.glb` | Pulse emitter, 0.8 kg. From: Picker. One of its six emitters, unlit | 0.17 x 0.17 x 0.15 | None | Codex, delivered | nothing |
| `item_battery.glb` | Battery, 1 kg. From: Picker. Its battery, unlit | 0.18 x 0.18 x 0.16 | None | Codex, delivered | nothing |
| `item_gun_barrels.glb` | Gun barrels, 2.5 kg. From: Drover. Its barrel cluster | 0.24 x 0.24 x 0.22 | None | Codex, delivered | nothing |
| `item_rocket_motor.glb` | Rocket motor, 1.5 kg. From: Locker. Back half of `shot_rocket` | 0.21 x 0.21 x 0.18 | None | Codex, delivered | nothing |
| `item_beam_emitter.glb` | Beam emitter, 3 kg. From: Gantry. Part of its emitter, unlit | 0.26 x 0.26 x 0.23 | None | Codex, delivered | nothing |
| `item_power_cell.glb` | Power cell, 3 kg. From: Cases, crates, Bulwark | 0.19 x 0.19 x 0.29 | None | Astra, made for review | nothing |
| `item_capacitor_bank.glb` | Capacitor bank, 6 kg. From: Cases | 0.24 x 0.24 x 0.36 | None | Codex, delivered | nothing |
| `item_master_cell.glb` | Master cell, 6 kg. From: Gantry. The best of the three cells | 0.24 x 0.24 x 0.36 | None | Codex, delivered | nothing |
| `item_medicine.glb` | Medicine, 0.2 kg. From: Cases. No red cross, which is a protected sign | 0.13 x 0.09 x 0.10 | None | Astra, made for review | nothing |
| `item_books.glb` | Books, 0.8 kg. From: Cases. Tied in a bundle, swollen by damp | 0.20 x 0.15 x 0.16 | None | Codex, delivered | nothing |
| `item_tools.glb` | Tools, 2 kg. From: Cases, cabinets. A roll or small box | 0.28 x 0.20 x 0.21 | None | Astra, made for review | nothing |
| `item_tinned_food.glb` | Tinned food, 0.5 kg. From: Cases. Same tins as in `prop_tip_crate` | 0.17 x 0.13 x 0.13 | None | Astra, made for review | nothing |
| `item_weapon_drawing.glb` | Weapon drawing, 0.1 kg. From: Keelyard, Outfall. In a clear sealed sleeve | 0.29 x 0.21 x 0.05 | None | Codex, delivered | nothing |
| `item_workshop_drawing.glb` | Workshop drawing, 0.1 kg. From: Keelyard, Outfall. Sleeve with a different edge | 0.29 x 0.21 x 0.05 | None | Codex, delivered | nothing |
| `item_ledger_page.glb` | Ledger page, 0.1 kg. From: Offices at Keelyard and Outfall. A printed list, no readable story text yet | 0.29 x 0.21 x 0.05 | None | Codex, delivered | nothing |
| `icon_<item id>.png`, first 10 pictures | One picture for each of the ten items found most, for the pack and home screens. `shell_plate`, `copper_cable`, `bolts`, `wheel_motor`, `camera_glass`, `gun_coil`, `power_cell`, `medicine`, `tools`, `tinned_food` | 256 x 256, clear background | None | Astra, made for review | nothing |
| `icon_<item id>.png`, other 15 pictures | One picture for each of the other items in this batch. Follow the look of the first ten | 256 x 256, clear background | None | Codex, delivered | nothing |
| `icon_<part id>.png`, 45 pictures | One picture for each gun part and tier. Claude has made all 45 from its models | 256 x 256, clear background | None | Claude's model stays | nothing |
| `icon_<gear id>.png`, 25 pictures | One picture for each piece of gear. Guns `halyard`, `scupper`, `bodkin`, `sprat`, `longshore`, `donkey`. Their rounds `halyard_round`, `scupper_round`, `bodkin_round`, `sprat_round`, `longshore_round`, `donkey_round`. `bandage`, `stim`, `decoy_bell`, `fog_pot`, `limpet_charge`, `line_gun`, `hatch_key`. `small_pack`, `pack`, `big_pack`. `vest_50`, `vest_75`, `quiet_boots` | 256 x 256, clear background | None | Missing | batch 2, batch 15 |
| `hud_decoy_bell.png`, `hud_fog_pot.png`, `hud_limpet_charge.png`, `hud_bandage.png` | Gadget and bandage signs on the raid display. Shown at 30 x 30, drawn from rectangles today | 128 x 128, one colour, white | None | Astra, made for review | nothing |
| `hud_exit_gate.png`, `_skip`, `_boat`, `_hatch` | The four ways out, for the list on the raid display and a compass if one is made | 128 x 128, one colour, white | None | Codex, delivered | nothing |
| `item_drover_core.glb`, `item_lark_core.glb`, `item_picker_core.glb`, `item_bulwark_core.glb`, `item_locker_core.glb` | Loot that only a robot's wreck gives you, with a picture of each. Mark-Ryan asked for special robot loot. The shapes and the violet are Claude's proposal | 0.12 to 0.36 long | `glow`, violet | Codex, delivered | nothing |
| `wreck_lark.glb` | The Lark after the crash, to search. The Lark breaks up completely, so its wreck needs a model | 0.6 x 0.8 x 0.4 | None | Codex, delivered | nothing |
| `item_halyard_round.glb`, `item_scupper_round.glb`, `item_bodkin_round.glb` | Loose rounds for the three guns, with a picture of each. No rounds for guns that don't exist yet | 0.07 to 0.12 long | None | Codex, delivered | nothing |

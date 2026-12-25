# Batch 15: Later guns, tool and worn gear

The rest of the armoury. Read `00-rules.md` first. Draft of 22 December 2026, updated 23 December, 05:50 UTC. A plan, not a request to start.

**Build step:** 3, 4, 5. **Lines:** 16. **Delivered, handed over or started:** 4. **Taken by nobody and waiting for nothing:** none.

**Ryan's own choices for this batch**

- "there's a style already ... the future style". Mark-Ryan confirmed that the established style stays exactly as it is, suit included. On 23 December Mark-Ryan said "current is fine", which is the Current column of Astra's comparison.

**Not ready to hand over.** On 23 December Mark-Ryan asked for an overhaul of the gun mods and a tiered plan of all weapons. This batch may change, so nothing here starts until Mark-Ryan has accepted those plans. The one exception is the worn gear: packs, vests and boots don't depend on the weapon plan, and they are handed over. The text below is from before that.

## Notes

- **Kinds of gun.** Ryan's words name assault rifles, shotguns and pistols. They don't say if the machine pistol, long rifle and belt gun below stay as designed. Ask before shaping them.
- **Shape first.** The design gives numbers for these guns but no size or shape. Send one picture each before building.
- **Same look.** Off-white shell above, graphite below, as on the first three.
- **When they come in.** One page of the design says these guns come with the full raid (step 3), another puts all guns in step 5. This plan uses step 5.
- **Worn gear** must not cover the shoulder light, and must bend with the suit.
- The three packs come before the vests, because the free kit has a small one.

## The list

Sizes are width x depth x height, or pixels for pictures. Depth is along the barrel or the way the thing faces.

| File | What it is for | Size, m | Parts the game moves, hides or reads | State | Waits for |
|---|---|---|---|---|---|
| `line_gun.glb` | Line gun, the signature tool: strips plates, trips machines, makes a slide. Codex proposes the shape first | Not decided. Line 25 m | `hook`, `reel` turns, line drawn by code | Missing | the new weapon plan |
| `line_anchor.glb` | Fixed end of a line | Not decided | None | Missing | the line gun, the new weapon plan |
| `sprat.glb` | Sprat machine pistol, 32 rounds. 2.5 kg | Not decided | Same parts and markers as batch 2 | Missing | their shapes, the new weapon plan |
| `longshore.glb` | Longshore rifle, 6 rounds. 5.5 kg. For weak points past 60 m | Not decided | Same parts and markers as batch 2 | Missing | their shapes, the new weapon plan |
| `donkey.glb` | Donkey belt gun, 80 rounds. 14 kg. You walk while it is out | Not decided | Same parts and markers as batch 2 | Missing | their shapes, the new weapon plan |
| `item_halyard_round.glb` | Halyard rounds, loose in the world. 0.02 kg each, 60 in a stack. Weights are placeholders | About 0.12 x 0.08 x 0.08 (proposed) | None | Missing | the new weapon plan |
| `item_scupper_round.glb` | Scupper shells, loose in the world. 0.05 kg each, 24 in a stack. Weights are placeholders | About 0.12 x 0.08 x 0.08 (proposed) | None | Missing | the new weapon plan |
| `item_bodkin_round.glb` | Bodkin rounds, loose in the world. 0.01 kg each, 60 in a stack. Weights are placeholders | About 0.12 x 0.08 x 0.08 (proposed) | None | Missing | the new weapon plan |
| `item_sprat_round.glb` | Sprat rounds, loose in the world. 0.01 kg each, 96 in a stack. Weights are placeholders | About 0.12 x 0.08 x 0.08 (proposed) | None | Missing | the new weapon plan |
| `item_longshore_round.glb` | Longshore rounds, loose in the world. 0.04 kg each, 30 in a stack. Weights are placeholders | About 0.12 x 0.08 x 0.08 (proposed) | None | Missing | the new weapon plan |
| `item_donkey_round.glb` | Donkey belt, loose in the world. 0.02 kg each, 160 in a stack. Weights are placeholders | About 0.12 x 0.08 x 0.08 (proposed) | None | Missing | the new weapon plan |
| `small_pack.glb`, `pack.glb`, `big_pack.glb` | Three sizes of pack, worn and lying down. 12, 20 and 25 slots. The lost pack is `loot_lost_pack.glb` | The middle one is today's `body_pack` | On the `pack` joint, hose on its own joint | Codex, delivered | nothing |
| `vest_50.glb`, `vest_75.glb` | Two vests over the suit. Must not stiffen shoulders or hips | To fit `wracker.glb` | Plates on `chest`, pads on `clav_L` and `clav_R` | Codex, delivered | nothing |
| `quiet_boots.glb` | Boots with a soft sole. The sole stays where it is: ankle 0.09 above it | To fit `wracker.glb` | On `foot` and `toe`, both sides | Codex, delivered | nothing |
| `loot_float.glb` | Float that carries 15 kg home on the tide. Not built in the game yet | About 0.6 x 0.4 x 0.3 (proposed) | `line` to the load | Missing | the new weapon plan |
| `line-gun-ideas-v01.png` | Three ideas for the line gun, as one picture. The model waits for the weapon plan | 1920 x 1080 | None | Codex, delivered | nothing |

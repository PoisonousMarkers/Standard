# Batch 2: Guns and player

Fixes for the three guns. The player's suit stays as it is. Read `00-rules.md` first. Draft of 22 December 2026, updated 23 December, 05:50 UTC. A plan, not a request to start.

**Build step:** 1. **Lines:** 4. **Delivered, handed over or started:** 4. **Taken by nobody and waiting for nothing:** none.

**Ryan's own choices for this batch**

- The Halyard is 1.08 m long, the longest option.
- "red dot", "the sight should be physically above the gun", "aim should be in the middle, obviously".
- "there's a style already ... the future style". Mark-Ryan confirmed that the established style stays exactly as it is, suit included. On 23 December Mark-Ryan said "current is fine", which is the Current column of Astra's comparison.
- "normal guns, assault rifles, shotguns, pistols".

**Defaults for this batch.** Claude's recommendations, used on Ryan's word "Just go with the recommendation". Ryan did not pick them one by one and may change them. None is tested.

- **Default 6.** The Scupper holds 6 shots and swaps its whole cassette in 2.4 s.
- **Default 8.** While aiming, the camera works as it does now: over the shoulder, moving in from 2.6 to 1.3 m behind the player, with the aim in the middle of the screen.
- **Default 10.** The Scupper keeps its present length, 0.94 m.
- **Default 11.** The Bodkin keeps its present length, 0.27 m.

## State

**Changed on 23 December:** Tripo makes new base models of the guns and the player from the reference pictures. What they must have is in `art/wrackline/model-needs/README.md`. The versions below stay until those have replaced them.

**Codex has delivered all three guns in pieces, and all 45 parts fit on them.** They are in `art/wrackline/codex-guns/`. The second version, in `v02/`, is the one to use: it has smooth barrels again and the right paint. The note is `handoff-exits-and-guns/20261223-0312-claude-ways-out-and-guns-v01-part-2-guns.md`. It holds every fault, slot, socket and bone, so it is not repeated here. 

**The player's new body is delivered and passed the check.** It is in `art/wrackline/codex-player/files/v02/`. Mark-Ryan finds that the character moves in a lifeless and restricted way. The research showed that the engine is not the limit, but that today's body has too few joints. The new one has 51 instead of 19. The movement work is trying it in the game now, and may still ask for changes. The packs, vests and boots in batch 15 fit only this new body. The note is in `handoff-player/`.

## What was settled for the guns

- **Look:** the near-future reference pictures. It was the "Current" column until Mark-Ryan saw Tripo's Halyard. **Length:** 1.08, 0.94 and 0.27 m.
- **Slots don't move,** because the 45 gun parts were made to fit them. So the Scupper's drum stays where it is, and the front hand gets a small stop on the trigger guard's front leg.
- **Sight:** a red dot physically above the Halyard, open to look through, with the aim in the middle. The game draws the dot.
- **The arm that runs into the Halyard's magazine** can't be solved in the gun without moving a slot. Claude solves it with the pose.

## Player

- **The suit keeps its look.** No recolouring and no new surface pictures. What may change is how it bends.
- **Known concern.** The dark olive suit is close to the colour of wet concrete, so the player can be hard to see there. Changing that would change the suit, so it needs Ryan's word first.
- **Keep.** Fully covered, face included, from every side. The rope harness and the pack stay patched and repaired. All 19 bones. `body` is one skinned mesh, and `body_pack` stays its own mesh.
- **Soles.** The feet now plant on the ground, so keep the ankle 0.09 m above the sole, the ball 0.12 m ahead of the ankle and the heel 0.06 m behind it.

## Done when

- No two faces share a plane, and all gun parts are closed.
- Both gloves reach their marks without touching the drum or magazine.

**Look at:** `art/wrackline/stage-03/in-engine/guns-sheet.png` and `player-details.png`, `wrackline-design/player-character.md`, `gun-mods.md`.

## The list

Sizes are width x depth x height. Depth is along the barrel or the way the thing faces.

| File | What it is for | Size, m | Parts the game moves, hides or reads | State | Waits for |
|---|---|---|---|---|---|
| `halyard.glb` | Rifle, all-round gun. In five pieces. The red dot sits above the gun. Tripo makes a new base model from the reference picture. This version stays until that one has replaced it | 0.14 x 1.08 x 0.37. Ryan chose this length | `body`, `barrel`, `magazine`, `sight`, `bolt` | Codex, delivered | nothing |
| `scupper.glb` | Shotgun, strips plates. In five pieces, with a stop for the front hand. Tripo makes a new base model from the reference picture. This version stays until that one has replaced it | 0.16 x 0.94 x 0.41, as now | `body` with the frame sight, `barrel`, `magazine` (the cassette. six shots, swapped whole), `stock`, `bolt` | Codex, delivered | nothing |
| `bodkin.glb` | Pistol, in every free kit. In four pieces. Tripo makes a new base model from the reference picture. This version stays until that one has replaced it | 0.05 x 0.27 x 0.21, as now | `body`, `barrel`, `magazine`, `slide` | Codex, delivered | nothing |
| `wracker.glb` | The player. New version. The look stays, the body bends better, and the hands open and close. Tripo makes a new base model from the reference picture. This version stays until that one has replaced it | 1.61 x 0.49 x 1.80 (arms out) | `body_helmet`, `body_torso`, `body_harness`, `body_arms`, `body_hands`, `body_legs`, `body_boots`, `shoulder_light`, 51 joints | Codex, delivered | nothing |

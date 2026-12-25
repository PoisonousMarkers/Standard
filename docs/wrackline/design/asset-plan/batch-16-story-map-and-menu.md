# Batch 16: Story, map and menu

What tells the player where they are and why. Read `00-rules.md` first. Draft of 22 December 2026, updated 23 December, 05:50 UTC. A plan, not a request to start.

**Build step:** 3, 4, 5. **Lines:** 8. **Delivered, handed over or started:** 1. **Taken by nobody and waiting for nothing:** 1.

**Open questions this batch depends on**

- **A.** Do the grey layouts feel right once Ryan has walked them? They are the base for planning by default 1, and a base is not an approval.
- **B.** Do the creeks fill first and cut off the straight way home?
- **F.** Does Mr Ames stay?
- **K.** Is WRACKLINE the final name?
- **L.** What are the three endings?

**Defaults for this batch.** Claude's recommendations, used on Ryan's word "Just go with the recommendation". Ryan did not pick them one by one and may change them. None is tested.

- **Default 1.** All three grey layouts are the base for planning and a grey play test. No dressing and no site pieces until Ryan has walked the layout, Cable Halls first.

## Notes

- Most of this waits for words or answers, so it comes last.
- **Map.** It shows ground heights, sites, roads and creeks, so it follows the layouts and the creek decision.
- **Notices.** The story work writes the words first. No radiation signs, and no hazard yellow.
- **Stove, bicycle and child's boat** are ordinary things from a home, clearly not made by the company.
- **Mr Ames** and the control room stay unplanned until their questions are answered.

## The list

Sizes are width x depth x height, or pixels for pictures. Depth is along the barrel or the way the thing faces.

| File | What it is for | Size, m | Parts the game moves, hides or reads | State | Waits for |
|---|---|---|---|---|---|
| `map_flats.png` | Map of the Flats, for planning and for finding your lost pack | 2048 x 2048 | Site names and marks drawn by code | Missing | A, B |
| `title.png` | The game's name on the menu. Plain text today | 2048 wide, clear background | None | Missing | K |
| `menu_background.png` | Picture or scene behind the start page. Can be a render of finished pieces. No name on it | 3840 x 2160 | None | Missing | batch 10 |
| `item_radio_valve.glb` | What you bring back in the first raid. The raid test uses the name. It is not in the item list yet | About 0.10 x 0.10 x 0.16 (proposed) | None | Codex, delivered | nothing |
| `sign_notice_a.glb`, `_b`, `_c`, `sign_site.glb` | Site notices and name signs left by Morrow Tidal. No radiation signs, no hazard yellow. The words come from the story work | About 0.6 x 0.05 x 0.8 (proposed) | Text is its own picture | Missing | the words |
| `story_stove.glb`, `story_bicycle.glb`, `story_child_boat.glb` | Things from High Staithe that turn up on the machines' list. The mystery starts with these three | Real sizes | None | Missing | nothing |
| Control room | Where act 3 is decided. Inside the Barrage | Not decided | Not decided | Missing | L, A |
| Mr Ames | Starts the mystery. A figure, a voice only, or nothing | Not decided | Not decided | Missing | F |

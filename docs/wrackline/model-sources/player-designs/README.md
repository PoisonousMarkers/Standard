# WRACKLINE player designs

**Mark-Ryan, 23 December 2026, 06:03 UTC:** "All the player design look bad just make the current one in different colours".
The six designs below are dropped. Do not refine them or use them for Tripo.

**Next, once the PC demos are done:** one sheet of today's player (`../codex-player/files/wracker.glb`) in about eight clearly
different colour sets, front and back, numbered, all in the same light. Shape, helmet and gear stay exactly as they are.
The blue shoulder light stays. No amber and no red on the suit.

**Added 06:03 UTC:** "Do models for the coulra", read as "for the colours". So each colour set also becomes a real game model:
same shape, joints, names and weights as `wracker.glb`, only the colour pictures differ, so the game can swap them.
Packs, vests and boots match or stay neutral.

---

# Dropped: the six designs

First rough 3D build of all six is done. Paused so that the demos on Mark-Ryan's PC go first. Nothing is chosen.
No credits were spent: everything is built and rendered in Blender with our own scripts.

- `player-designs-first-draft.jpg`: all six beside today's player, front and back, numbered.
- `designs.md`: the six directions in words.
- `draft-1/`: the single draft pictures (`q` = front, `bq` = back).
- `src/`: `figure.py` (shared body, cloth, plates, straps, gloves, boots, studio), `designs.py` (the six), `run_designs.py`.
  Run: `pip install bpy pillow numpy`, then `FIGURE_CACHE=../cloth-cache OUT=out python run_designs.py bell --draft --views q,bq`.
  Leave out `--draft` for full size. Views: front, back, q, bq, head, headback.
- `cloth-cache/`: simulated cloth, so a rebuild takes seconds instead of two minutes. Delete a file to simulate again.

These are design pictures, not game models: 0.4 to 0.9 million triangles, procedural materials, no rig.

## Still to fix, one design after another

- All: boots sit on a thick flat sole that looks separate; feet are a bit big. More mud and wear, less toy-clean paint.
- 1 Bell diver: corselet flange floats off the chest; trousers too plain; weight belt too thin for the idea.
- 2 Shell runner: hard edge on the black seat panel; helmet fin barely shows.
- 3 Scrap knight: helmet too tall and too plain, right shoulder not big enough, more scrap character.
- 4 Hood and mask: coat pleats too regular, like a skirt. Hood seam at the back.
- 5 Deep rig: legs too thin for the body, reads friendly instead of heavy. Colour is close to number 2.
- 6 Tide courier: violet too strong; chest straps hang in front of the pouches.
- Then: clean front and back pictures of the pick at full size on plain grey, as the reference for Tripo.

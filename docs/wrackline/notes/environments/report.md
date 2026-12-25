# The real places: where this stands

Paused after round 1 on 23 December, waiting for its turn in the project's order.

## Version 2

`wrackline-environments-2.bundle`, branch `wrackline-environments`. It needs `7efdde4` (the end of version 1, `wrackline-environments-1.bundle`, which needs `9de83617`).

New since version 1:

- Dark, wet, rippled ground with pools and tide bands instead of dry sand. New weed, concrete, floors, steel and hull. The ground has its own pictures for height and roughness (`<layer>_t.png`, `<layer>_tn.png`).
- About 60 kinds of ready-made pieces and broken or sunk cover at all seven sites, and 16 clusters on the open land: a lost convoy, a boat graveyard, an anchor field, a pipe run, a marked path.
- Loading is about 14 s faster. The worst views went from 8,000 to 12,800 draw calls down to 550 to 2,900 (first frame before, steady frame now, so the real gain is smaller). The worst view has 4.1 million triangles.
- The machines' ways come with the game in `assets/sites/ways`. After any change to solids, ramps, loot or heights: `build/render/bin/wrackline --bake-ways games/wrackline/assets/sites/ways`.
- `--site-shot all --screenshot DIR/` takes all 87 pictures in one run of 4 minutes. `--flats --selftest` plays a scripted raid and uses all nine exits.
- Two faults fixed in the game: long ways across the map came back as "no way", and a swimmer who looked up saw black.

Checked on the final state: 777 of 777 game tests, and all 87 pictures looked at. The engine's 564 tests and the scripted raids passed on the commit before; only one site model and the guide changed after that.
Not checked: a real graphics card, Windows, a person playing a whole raid, pictures one after another for flicker.

Joining: this branch and the robot-loot branch both change `loot.json`, `Items.h`, `Loot.cpp`, `Loot.h` and `main.cpp`. Both the site labels and the wreck cores have to stay.

## My own audit of round 1

Worst first, seen in `round-1/g_<place>.jpg`:

1. Everything is too pale and grey. Sun 2.6 and exposure 1.05 in `yardLook()` bleach it; 1.0 and 0.75 look far better (`round-1/after_overcast-test_*.png`, taken with the patch below too). Belongs to the lighting job.
2. Halls are as bright as outside. `SiteFile::rooms` already is the list of a site's roofed rooms, in the site's own coordinates, for `Weather::setRooms`.
3. Pools are teal patches, or brown spots with a dotted pattern far away. `ssr-self-reflection.patch` (for `shaders/mesh.frag.hlsl`) cures the dots. It touches everything that uses the engine, so it is not applied.
4. `marigold:under` and `marigold:pool`: a black oval in the middle of the pool. Probably the tide's surface showing through the deepest spot; not traced yet.
5. From above, ground and roofs look like leopard skin: the dark patches are too even in size (`*_over`).
6. Fog hides everything beyond about 150 m, so there is hardly a skyline and no far scenery.
7. Too many bare, clean boxes are left: Ponds (`hut`, `walk`), Outfall (`drain`, `gates`), Pumphouse (`tower`), Cable Halls (`yard`, `hall b`).
8. Floors inside are as wet and patchy as outside. Rooms look alike: Causeway `toll`, Keelyard `cabin`, Marigold `shed`.
9. Hull at Keelyard (`dock`): the red band ends in a hard line. Sand heaps on concrete have hard edges (`bay`). The propeller is faceted.
10. The ground close to the camera is soft: 1024 pictures over 6 m.
11. The reflection probe stands in the middle of the map, so every site reflects that place.
12. `hall_tide_board` has raised marks that look like letters or a clock; check against the "no text" rule.
13. Keelyard's Gantry post waits for the machine. Its apron leaves the Bulwark less room to turn.

## When it is this work's turn again: the whole map

Mark-Ryan's words: "add building the whole map to the order", "have all parts hill climb loop and self audit", and the brief for the whole game: a level that impresses someone who does this for a living, start from references of the real thing, rough version from end to end, then most of the time looking and improving, zoom in, look at back-to-back frames for flicker, play it, rebuild what still looks off after a few tweaks, small things such as a tree or the water in the background must not look fake, a fresh critic, another full pass, a sharp final render, and say what is still weak or could not be checked. Settle creative questions without asking. One job at a time, one helper at most.

Order: references (drained harbours, tidal flats, dry docks, dams; photographs) > light and rooms as the lighting job leaves them > audit points 4, 5, 7, 8 > far scenery (bank, skyline, the Barrage, trees) > sites one by one in the order Cable Halls, Keelyard, Outfall, Marigold, Pumphouse Nine, Ponds, Causeway > the land between, routes and ways out > flicker and a played raid > fresh critic > second full pass > final pictures.

Ready and not used yet: `prop_concrete_a` to `_f`, `prop_roof_fall`, `prop_stone_a` to `_e`, `prop_stones_a` and `_b`, `prop_ropes_a` to `_c` with `props_stone_*` textures, in `/mnt/project-files/art/wrackline/codex-seabed/assets/`. Turn the long side of the roof fall away or bank silt against it; stones show flat faces from near.

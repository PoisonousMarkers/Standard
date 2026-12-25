# places-3: fixes for the faults in the 25 December screenshots

Bundle: places-3.bundle, branch env-map, commit c411f69a4bc351a735f867619ac794e59e61e1fd
Stands on: e66d2414 (places-2.bundle in this folder), which stands on version 8 (233d5e8a).

## What it contains
- The cable masts' concrete feet, and every other concrete block on the open land that was solid but not drawn.
- Hollow outlines are filled correctly (the wall with the black side), for every piece.
- Trenches at the border of a place end in a wall with a concrete floor round it; the streaked steep land there is gone (34 m2 before, 0 now).
- Concrete below its foot line no longer shows one stretched row of its picture.
- All eleven kinds of plants, stones and shells keep the same places and sizes at every distance.
- Stones, shells and weed no longer hang over dips (6 cm at most); one net at the Outfall let down.
- Sand painted on the foot of things is lower, ragged and grained. This is in shaders/mesh.frag.hlsl, which the graphics thread owns.
- All eight site files, the land, the walking ways and the chart built again.

## Checked
- Measured: steep land, lying plants, 953 placed objects. Looked at in still pictures, among them ten steps toward one patch of stones.
- The game (target wrackline) builds.

## Not done
- NO tests ran on this commit: not the 1264 game tests, not the 612 engine tests, not flats.py check, containers_check, layers_check or the deal lab.
- Not seen in continuous motion, frame rate not measured. One dense grass view draws about 5.3 million triangles, 4.6 million before.

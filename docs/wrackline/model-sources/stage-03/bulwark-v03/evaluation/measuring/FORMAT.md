# Recording of the Bulwark letting go of its armour (made by the real game code, 60 steps a second)

`NAME.jsonl`: first line is a header `{"model":"v02|v03","release":N,"joints":[39 names in skin order],"frames":N}`.
Every later line is one step:
`{"trial":int,"case":"still|drives|bump|dying|...","tile":"plate_side_L_2","seed":int,"step":int,"since":seconds since the hit (0 = the step of the hit),"hidden":[mesh names no longer drawn on the robot],"loose":[{"mesh":["plate_side_L_2"],"hanging":true|false,"at":K}],"robot":K,"root":K}`
`K` are indices of 4x4 float32 matrices in `NAME.bin` (column-major, 16 floats each, little endian), all "vertex in the GLB's
bind space (POSITION as stored) -> world metres" already:
- `robot` = K of the first of 39 consecutive matrices (one a joint, in header order; skin by JOINTS_0/WEIGHTS_0),
- `loose[i].at` = one matrix for the whole loose piece,
- `root` = the robot's root to world (front is -Z of the root, +X its right, feet on y=0).
World is metres, Y up. A mesh is drawn on the robot unless it is in `hidden`.

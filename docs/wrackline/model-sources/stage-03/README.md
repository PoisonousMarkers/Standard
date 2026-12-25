# WRACKLINE / Style C / Stage 03

For review only. The active baseline is fit 02. Keep the two archives separate. Each archive has lowercase GLB and JSON pairs at its root. Blender sources and review renders are in blender/ and review/. The removal views hide selected parts in Blender. No playtest or engine changes are included.

Source sheet wrackline-robots-style-c-20261222-revised.md (22 December, 06:36 UTC, 17159 bytes)
SHA256 BB5C5E2889AD5B17DD4B69B7D262480D2664C4ED4118B33BAAFB58A4A1A6226D

## game-03.zip

Metres, +Y up, -Z front, +X right. Pivots are absolute rest coordinates. L is negative X. Use procedural animation. White eye_lamp is separate for status control. Amber marks exposed weaknesses. Health, destruction, warning lights and trajectories are gameplay responsibilities.

- Lark keeps the Strike envelope of 1.114 m across and 1.002 m long. Nominal fan radius 0.21 m at X ±0.29. Camera 0.11 m forward. Fixed body_gun and both muzzle bones follow body. Use muzzle_L and muzzle_R at (±0.090, -0.055, -0.585111), replacing the fallback offset.
- Picker separates part_emitter_L and part_emitter_R. Each muzzle follows its matching emitter at (±0.198, 0.451, -0.551). Bend the pulses to 0.35 m in the first metre in code. Keep body_emitter_mount and the lamp when a stack breaks.
- Locker has part_pod_L and part_pod_R on salvo_L and salvo_R. The rest pose is raised 0.36 rad. Rotate local X by -0.36 to level the pods. The turret yaws about Y.
- Gantry has four part_leg_* drives. Each leg has steering and wheel descendants. The main muzzle at (0, 7, 0) fires down along -Y.
- Extra launch points for Locker and Gantry are muzzle_L_1 through muzzle_L_9 and the matching R series. Numbers run from negative to positive X across each bank, bottom row first. These bones mark positions. Use the pod pitch for Locker and forward for Gantry.

## fit-revisions-03.zip

Drover and Bulwark have dark bearing seats joined to body_hull. Drover also has an empty gun socket joined to body_turret. The original joint positions, wheel settings and dimensions remain unchanged. Only triangle totals changed in the sidecars.

## Verification

From games/wrackline/tools use Blender 4.5 in background with -P stage_c.py -- followed by the revised sheet path. Render with -P review_stage.py -- --strike lark picker locker gantry drover bulwark lark-back picker-back locker-back gantry-back drover-seat bulwark-seat drover-bare picker-split. Run python package_stage.py with NumPy and Pillow. It checks GLB skin weights, rest pivots, inverse binds, dimensions, selected joint motions, part assignments, the fit 02 archive and runtime copies, then verifies archive contents. See validation.txt.

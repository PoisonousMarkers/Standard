# Locker, game model

38,269 triangles (limit 40,000), one 2048 paint sheet, 14 pieces and 32 joints with the names and parents of `model-needs/locker.json`. Metres, +Y up, front -Z. Made from the approved picture's own 3D shape, not from Codex's mesh; the piece split and joint findings are Codex's. **Not tried in the game.**

## Joints that moved
| joint | was | now |
|---|---|---|
| `fold_FR` | 0.3542, 0.301, -0.2265 | 0.386, 0.292, -0.088 |
| `wheel_FR` | 0.492, 0.178, -0.338 | 0.502, 0.18, -0.338 |
| `fold_RR` | 0.3542, 0.301, 0.2265 | 0.386, 0.292, 0.088 |
| `wheel_RR` | 0.492, 0.178, 0.338 | 0.502, 0.18, 0.338 |
| `fold_FL` | -0.3542, 0.301, -0.2265 | -0.386, 0.292, -0.088 |
| `wheel_FL` | -0.492, 0.178, -0.338 | -0.502, 0.18, -0.338 |
| `fold_RL` | -0.3542, 0.301, 0.2265 | -0.386, 0.292, 0.088 |
| `wheel_RL` | -0.492, 0.178, 0.338 | -0.502, 0.18, 0.338 |
| `salvo_L` | -0.411, 0.634, 0.0 | -0.411, 0.659, 0.0 |
| `muzzle_L_1` | -0.5657, 0.6335, -0.4378 | -0.5645, 0.6601, -0.421 |
| `muzzle_L_2` | -0.411, 0.6335, -0.4378 | -0.411, 0.6601, -0.421 |
| `muzzle_L_3` | -0.2563, 0.6335, -0.4378 | -0.2575, 0.6601, -0.421 |
| `muzzle_L_4` | -0.5657, 0.7783, -0.3833 | -0.5645, 0.7982, -0.3708 |
| `muzzle_L_5` | -0.411, 0.7783, -0.3833 | -0.411, 0.7982, -0.3708 |
| `muzzle_L_6` | -0.2563, 0.7783, -0.3833 | -0.2575, 0.7982, -0.3708 |
| `muzzle_L_7` | -0.5657, 0.923, -0.3288 | -0.5645, 0.9363, -0.3205 |
| `muzzle_L_8` | -0.411, 0.923, -0.3288 | -0.411, 0.9363, -0.3205 |
| `muzzle_L_9` | -0.2563, 0.923, -0.3288 | -0.2575, 0.9363, -0.3205 |
| `salvo_R` | 0.411, 0.634, 0.0 | 0.411, 0.659, 0.0 |
| `muzzle_R_1` | 0.2563, 0.6335, -0.4378 | 0.2575, 0.6601, -0.421 |
| `muzzle_R_2` | 0.411, 0.6335, -0.4378 | 0.411, 0.6601, -0.421 |
| `muzzle_R_3` | 0.5657, 0.6335, -0.4378 | 0.5645, 0.6601, -0.421 |
| `muzzle_R_4` | 0.2563, 0.7783, -0.3833 | 0.2575, 0.7982, -0.3708 |
| `muzzle_R_5` | 0.411, 0.7783, -0.3833 | 0.411, 0.7982, -0.3708 |
| `muzzle_R_6` | 0.5657, 0.7783, -0.3833 | 0.5645, 0.7982, -0.3708 |
| `muzzle_R_7` | 0.2563, 0.923, -0.3288 | 0.2575, 0.9363, -0.3205 |
| `muzzle_R_8` | 0.411, 0.923, -0.3288 | 0.411, 0.9363, -0.3205 |
| `muzzle_R_9` | 0.5657, 0.923, -0.3288 | 0.5645, 0.9363, -0.3205 |
| `core_cell` | 0.0, 0.594, 0.257 | 0.0, 0.619, 0.257 |

The fold joints sit on the axis of the hip motors, so the motors turn in place.

## Movement
- Turret 60 degrees each way, boxes tipped 0 to -21 degrees: nothing touches with the wheels at rest.
- With a wheel up, the boxes touch the mudguards. The `turret` joint has to rise about as much as the wheel does. Boxes as in the file: up to 2 cm for 6 degrees of fold, 4 cm for 9, 8 cm for 18. Boxes level (-21): 2, 4 and 8 cm, also with the turret straight ahead at 18 degrees. Limiting upward wheel travel works too. `lift.py` gives the table.
- Folds down to 18 degrees either way: the wheel never cuts the body. At 18 degrees up the top coil of the spring shows above its bracket.

## Weak spots
- Bolts on the pale shell and box fronts are paint. Some catch the light more than in the picture.
- Bolts of the turntable and hubs are real.

## Making it again
Same steps as the Picker (`../../../picker/game/scripts/README.md`): `light.py`, `dense.py`, `bake.py 2048` (10 to 30 minutes on 4 cores), `write_out.py`, then `check.py NAME.glb`. `shared/` holds the common tools; put its files beside the scripts, and `kit.py`, `real.py`, `style_c*.py` and `match.py` from the project's `reference-match` folder too. `lowkit.py` has the path `/root/w/k` written in it. `shared/close.py` makes close-up pictures and can pose joints (`POSE=`) or hide pieces (`HIDE=`).

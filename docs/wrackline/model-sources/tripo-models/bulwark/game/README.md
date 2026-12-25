# Bulwark, game model

61,888 triangles (limit 75,000), one 2048 paint sheet, 48 pieces and 39 joints with the names and parents of `model-needs/bulwark.json`. Metres, +Y up, front -Z. Made from the approved picture's own 3D shape. **Not tried in the game.**

## Differences from the approved picture
- Rear and roof louvres are the picture's own grilles, but as large as the amber radiators behind them need (0.79 x 0.38 m). The rear one is clearly bigger than in the picture.
- White ring on the mast lamp (`eye_lamp`), a foot under the sight, and a bar joining the antennas to the mast, so that the mast is one piece.
- Legs stand 5 cm further in, because in the picture the shin runs through the tyre. The wheels are where they were.

## Joints that moved
| joint | was | now |
|---|---|---|
| `lamp` | -0.1, 2.37, 0.42 | 0.1, 2.375, 0.42 |
| `sight` | 0.27, 2.18, -0.24 | -0.27, 2.1, -0.16 |
| `eye` | 0.27, 2.18, -0.34 | -0.24, 2.185, -0.35 |
| `smoke_L` | -0.314, 1.99, 0.13 | -0.45, 1.905, 0.65 |
| `smoke_R` | 0.314, 1.99, 0.13 | 0.45, 1.905, 0.65 |
| `vent` | 0.0, 1.215, 1.6 | 0.0, 1.27, 1.6 |
| `arm_FL` | -0.7791, 1.3398, -0.744 | -0.66, 1.12, -1.02 |
| `shin_FL` | -1.1112, 1.116, -1.1882 | -0.75, 1.0, -1.52 |
| `arm_ML` | -0.7791, 1.3398, -0.0 | -0.66, 1.12, 0.02 |
| `shin_ML` | -1.1112, 1.116, 0.088 | -0.75, 1.0, 0.245 |
| `steer_ML` | -1.1, 0.44, 0.16 | -1.1, 0.44, 0.155 |
| `wheel_ML` | -1.1, 0.44, 0.16 | -1.1, 0.44, 0.155 |
| `arm_RL` | -0.7791, 1.3398, 0.744 | -0.66, 1.12, 1.06 |
| `shin_RL` | -1.1112, 1.116, 1.2102 | -0.75, 1.0, 1.56 |
| `arm_FR` | 0.7791, 1.3398, -0.744 | 0.66, 1.12, -1.02 |
| `shin_FR` | 1.1112, 1.116, -1.1882 | 0.75, 1.0, -1.52 |
| `arm_MR` | 0.7791, 1.3398, 0.0 | 0.66, 1.12, 0.02 |
| `shin_MR` | 1.1112, 1.116, 0.088 | 0.75, 1.0, 0.245 |
| `steer_MR` | 1.1, 0.44, 0.16 | 1.1, 0.44, 0.155 |
| `wheel_MR` | 1.1, 0.44, 0.16 | 1.1, 0.44, 0.155 |
| `arm_RR` | 0.7791, 1.3398, 0.744 | 0.66, 1.12, 1.06 |
| `shin_RR` | 1.1112, 1.116, 1.2102 | 0.75, 1.0, 1.56 |
| `louvre_rear` | 0.0, 1.412, 1.627 | 0.0, 1.468, 1.613 |
| `louvre_roof` | 0.0, 1.635, 0.823 | 0.0, 1.6, 0.7985 |

## Movement
- The ram of each leg is part of `body_shin_*`. Its points follow both `shin_*` (first joint) and `hull`, by their place along the ram, so it stretches and stays joined. All other points follow one joint.
- Front and rear arms 20 degrees either way with the shin 26 against it, middle arm 53 with shin 65: the wheel cuts neither hull, leg nor other wheels.
- Turret all the way round and gun from -8 to +25: nothing touches the hull or tiles, louvres closed.
- **Roof louvre fully open (-80):** the turret touches it from about 15 to 30 degrees to each side, and the gun touches it when pointing back (about 165 to 195). At -40 only the gun does. `roof.py` gives the list.
- Louvres closed: no amber from any side tried. Open: about 90 percent of it is in view.
- Hide `eye_lamp` when the mast is shot off, or the ring floats.
- Steering was not tried, because the game never turns those joints.

## Weak spots
- About 0.3 to 0.45 pixel to the millimetre, so paint goes soft with the camera very close. The ring round the hub is a little ragged there.
- Hoses, tow loops and round drums have visible corners up close.

## Making it again
Same steps as the Picker (`../../../picker/game/scripts/README.md`): `light.py`, `dense.py`, `bake.py 2048` (10 to 30 minutes on 4 cores), `write_out.py`, then `check.py NAME.glb`. `shared/` holds the common tools; put its files beside the scripts, and `kit.py`, `real.py`, `style_c*.py` and `match.py` from the project's `reference-match` folder too. `lowkit.py` has the path `/root/w/k` written in it. `shared/close.py` makes close-up pictures and can pose joints (`POSE=`) or hide pieces (`HIDE=`).

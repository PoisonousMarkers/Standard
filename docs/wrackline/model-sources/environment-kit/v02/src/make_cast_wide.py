"""Make flats_cast_wide_albedo.png: Codex's pilot concrete, 16 m wide instead of 4 m.

  python make_cast_wide.py OUT_DIR        (needs NumPy and Pillow)

The recipe and its numbers are the ones in Codex's build_flats.py, with four times as many
noise cells along the width, so the grain and stains keep their size. 3072 x 1536 covers 16 x 8 m.
"""
from pathlib import Path
import sys
import numpy as np
from PIL import Image

WIDER, H, W = 4, 1536, 768 * 4
rng = np.random.default_rng(652)   # picked from 300 for having no weed patch that stands out


def noise(nx, ny):
    a = rng.standard_normal((ny, nx * WIDER)).astype("f")

    def interp(a, n):
        x = np.arange(n, dtype="f") * a.shape[1] / n
        i = x.astype(int)
        t = x - i
        t = t * t * (3 - 2 * t)
        return (a[:, i] * (1 - t) + a[:, (i + 1) % a.shape[1]] * t).astype("f")
    return interp(interp(a, W).T, H).T


def sat(x):
    return np.clip(x, 0, 1)


z = np.arange(H).reshape(-1, 1) * 8 / H   # metres above the ground, row 0 at the bottom
cloud = noise(6, 11) * .56 + noise(13, 26) * .31 + noise(37, 76) * .16
grit = noise(95, 190) * .51 + noise(257, 514) * .37 + noise(768, H) * .75
drain = sat((noise(58, 4) * .45 + noise(255, 12) * .32 + noise(15, 5) * .33) - .09)
pores = sat((noise(445, 890) - 1.58) * 2)
runoff = drain * (.52 + .48 * sat(1 - z / 6))
weed = sat((1.35 - z) * 1.42 + cloud * .74 + grit * .25 + drain * .31) + .23 * sat(3 - z)
weed = sat(weed)
silt = sat((.275 - z) * 15 + cloud * .77 + grit * .37)
salt = sat((noise(300, 600) - 1.4) * 2) * sat(.35 + cloud + noise(38, 76) * .56) * sat(2.1 - z * .7)
n = cloud * .045 + grit * .026 - runoff * .087 - pores * .089
rgb = np.array((.47, .464, .437), "f") + n[:, :, None]
for tint, mask in (((.135, .154, .118), weed * .83), ((.43, .38, .31), silt * .68), ((.77, .746, .67), salt * .74)):
    rgb += (np.array(tint, "f") - rgb) * mask[:, :, None]
out = Path(sys.argv[1]) / "assets/textures/env"
out.mkdir(parents=True, exist_ok=True)
Image.fromarray((sat(rgb[::-1]) * 255 + .5).astype(np.uint8)).save(out / "flats_cast_wide_albedo.png")

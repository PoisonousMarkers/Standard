#!/usr/bin/env python3
"""Gives the muzzle flames of assets/fx/fx_flashes.png and fx_tongues.png their warm edge, round a core that stays white.
Machines fire cold white and blasts take their colour from the code: the last row of the flashes and the last two
tongues stay without colour for them. The first and the third row come from the Codex pictures of the guns.
Run after tools/fx_make.py:  flash_warm.py <folder with fx_muzzle_halyard_1.png and so on>"""
import os
import sys

import numpy as np
from PIL import Image

FX = os.path.join(os.path.dirname(os.path.abspath(__file__)), "../assets/fx")
EDGE, MIDDLE = np.array([255, 158, 84.]), np.array([255, 226, 184.])


def warm(cell):
    """In what is thin the edge colour, in what is dense white."""
    a = np.asarray(cell.convert("RGBA"), np.float32)
    dense = a[..., 3] / 255 * a[..., :3].mean(2) / 255
    dense /= max(dense.max(), 1e-3)
    t = np.clip(dense / .42, 0, 1)[..., None]
    u = np.clip((dense - .42) / .34, 0, 1)[..., None]
    rgb = (EDGE * (1 - t) + MIDDLE * t) * (1 - u) + 255 * u
    a[..., :3] = rgb * (a[..., :3].mean(2, keepdims=True) / 255)
    return Image.fromarray(np.clip(a, 0, 255).astype(np.uint8))


sheet = Image.open(f"{FX}/fx_flashes.png").convert("RGBA")
n = sheet.width // 4
for row, gun in ((0, "halyard"), (1, None), (2, "bodkin")):
    for i in range(4):
        box = (i * n, row * n, i * n + n, row * n + n)
        if gun:
            cell = Image.new("RGBA", (n, n), (255, 255, 255, 0))
            size = int(n * (.94 if row == 0 else .78))
            cell.paste(Image.open(f"{sys.argv[1]}/fx_muzzle_{gun}_{i + 1}.png").convert("RGBA").resize((size, size), Image.LANCZOS), ((n - size) // 2,) * 2)
        else:
            cell = sheet.crop(box)
        sheet.paste(warm(cell), box)
sheet.save(f"{FX}/fx_flashes.png")
tongues = Image.open(f"{FX}/fx_tongues.png").convert("RGBA")
n = tongues.width // 2
for i in range(2):
    box = (i * n, 0, i * n + n, n)
    tongues.paste(warm(tongues.crop(box)), box)
tongues.save(f"{FX}/fx_tongues.png")

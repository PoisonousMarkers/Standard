#!/usr/bin/env python3
"""Puts the simulated blasts, smoke and spray into sheets: fx_gas.py <folder that fx_sim wrote>

Every cell is one moment. The channels are not colours (ParticleEmitter::gas lights them in the game):
  r  light from the right minus light from the left, 0.5 = as much    g  light from above
  b  heat                                                             a  how thick
"""
import pathlib
import sys

import numpy as np
from PIL import Image

OUT = pathlib.Path(__file__).resolve().parent.parent / "assets" / "fx"
# name: scene, pictures there, columns, rows, pixels of a cell
SHEETS = {
    "fx_gas_blast": ("blast", 48, 8, 6, 256),
    "fx_gas_smoke": ("smoke", 64, 8, 8, 160),
    "fx_gas_dust": ("dust", 64, 8, 4, 160),
    "fx_gas_flame": ("flame", 32, 8, 4, 96),
    "fx_gas_mud": ("mud", 32, 8, 4, 192),
    "fx_gas_crown": ("crown", 32, 8, 4, 160),
    "fx_gas_column": ("column", 32, 8, 4, 192),
}
BLAST_SECONDS = 3.0  # as in fx_sim


def smooth(a, b, v):
    t = np.clip((v - a) / (b - a), 0, 1)
    return t * t * (3 - 2 * t)


def blur(a, wide):
    k = np.exp(-0.5 * (np.arange(-3 * int(wide + 1), 3 * int(wide + 1) + 1) / wide) ** 2)
    k /= k.sum()
    return np.apply_along_axis(np.convolve, 1, np.apply_along_axis(np.convolve, 0, a, k, "same"), k, "same")


def cool(heat, cover, t):
    """The gas stays hot far too evenly in the simulation, and its heat stops at the skin of each curl. Here it goes
    dark from the outside in, as one mass: the heat that is left is wide and has no edges, the curls only show in it as
    darker folds. All of it glows at first, half of it after a fifth of a second, and after half a second nothing."""
    if t > 0.50:
        return np.zeros_like(heat)
    s = heat.shape[0]
    body = np.where(cover > 0.02, heat, 0) * np.clip(cover, 0, 1)
    wide = blur(body, s * 0.035) / np.maximum(blur(np.clip(cover, 0, 1), s * 0.035), 0.05)
    wide = 0.72 * wide / max(np.percentile(wide[cover > 0.5], 95), 1e-4)
    folds = heat / max(np.percentile(heat[cover > 0.5], 95), 1e-4) - 0.5
    glow = np.clip(np.minimum(wide, 0.80) + 0.55 * np.clip(folds, -0.5, 0.45), 0, None)
    # How deep in the cloud: its rim is the first to be soot.
    deep = blur(np.clip(cover, 0, 1), s * 0.05) ** 2
    glow = glow * (0.35 + 0.65 * deep)
    dark = np.interp(t, [0, 0.03, 0.08, 0.16, 0.26, 0.38, 0.50], [-0.6, -0.35, -0.08, 0.16, 0.40, 0.62, 0.85])
    left = np.interp(t, [0, 0.05, 0.12, 0.22, 0.34, 0.50], [1.0, 1.0, 0.95, 0.82, 0.62, 0.35])
    return smooth(dark, dark + 0.75, glow) * left


def shrink(a, n):
    """Averages in premultiplied form."""
    p = a.copy()
    p[..., :3] *= p[..., 3:]
    out = np.stack([np.asarray(Image.fromarray(p[..., k]).resize((n, n), Image.BOX if a.shape[0] % n == 0 else Image.LANCZOS)) for k in range(4)], -1)
    out[..., :3] /= np.maximum(out[..., 3:], 1e-4)
    return out


def spread(a):
    """Gives clear pixels the light of what is next to them: the small mips and the filter read them too."""
    keep = np.clip(a[..., 3:] * 30, 0, 1)
    fill, weight = a[..., :3] * keep, keep.copy()
    out = fill.copy()
    for _ in range(24):
        fill = sum(np.roll(fill, s, ax) for s, ax in ((1, 0), (-1, 0), (1, 1), (-1, 1))) / 4 + fill * 0.5
        weight = sum(np.roll(weight, s, ax) for s, ax in ((1, 0), (-1, 0), (1, 1), (-1, 1))) / 4 + weight * 0.5
        top = np.maximum(weight.max(), 1e-6)
        fill, weight = fill / top, weight / top
    out += (fill / np.maximum(weight, 1e-6)) * (1 - keep)
    out[np.repeat(weight, 3, 2) < 1e-6] = 0.5
    a[..., :3] = out
    a[..., 2] *= keep[..., 0]
    return a


def read(folder, scene, i):
    a = np.fromfile(folder / f"{scene}_{i:02d}.raw", np.float32)
    s = int((a.size / 4) ** 0.5)
    return a.reshape(s, s, 4).copy()


def round_foot(a):
    """A fire has no square foot: it narrows where it comes out of what burns."""
    s = a.shape[0]
    x, up = np.meshgrid(np.abs(np.linspace(-1, 1, s)), 1 - np.linspace(0, 1, s))
    foot = smooth(0.05, 0.22, up + 0.10 * (1 - (x / 0.36) ** 2))
    a[..., 3] *= foot
    a[..., 2] *= 0.55 + 0.45 * smooth(0.05, 0.25, up)
    return a


def round_base(a):
    """The simulated ground is a plane, and the picture would end on a ruled line: its foot is worn away unevenly."""
    s = a.shape[0]
    x, up = np.meshgrid(np.linspace(-1, 1, s), 1 - np.linspace(0, 1, s))
    foot = up[a[..., 3].max(1) > 0.05].min() if (a[..., 3] > 0.05).any() else 0
    worn = 0.020 * (1 + np.sin(23 * x + 1.3) * 0.5 + np.sin(51 * x) * 0.35) + 0.055 * np.clip(np.abs(x) / 0.55, 0, 1) ** 2
    a[..., 3] *= smooth(0, 1, (up - foot - 0.2 * worn) / np.maximum(worn, 1e-3))
    return a


def soften(a):
    """Dust near the ground is thin and has no skin: without this a puff of it looks like cotton wool."""
    s = a.shape[0]
    thin = 1 - (1 - np.clip(a[..., 3], 0, 1)) ** 0.45
    for wide, share in ((s * 0.035, 0.65), (s * 0.09, 0.35)):
        k = np.exp(-0.5 * (np.arange(-3 * int(wide), 3 * int(wide) + 1) / wide) ** 2)
        k /= k.sum()
        b = np.apply_along_axis(np.convolve, 0, thin, k, "same")
        b = np.apply_along_axis(np.convolve, 1, b, k, "same")
        a[..., 3] = share * b + (a[..., 3] if wide > s * 0.05 else 0)
    a[..., 3] *= 0.55 + 0.45 * thin / max(thin.max(), 1e-4)
    return a


def cell(folder, scene, i, count, n):
    a = read(folder, scene, i)
    if scene == "blast":
        a = round_base(a)
    if scene == "flame":  # goes round: the last pictures lead back into the first
        if i < 8:
            t = (i + 1) / 9
            b = read(folder, scene, count + i)
            for p in (a, b):
                p[..., :3] *= p[..., 3:]
            a = a * t + b * (1 - t)
            a[..., :3] /= np.maximum(a[..., 3:], 1e-4)
        a = round_foot(a)
    if scene == "blast":
        a[..., 2] = cool(a[..., 2], a[..., 3], BLAST_SECONDS * ((i + 1) / count) ** 2)
    if scene == "dust":
        a = soften(a)
    a = shrink(a, n)
    # Nothing touches the edge of its cell.
    u = (np.arange(n) + 0.5) / n * 2 - 1
    edge = np.minimum(1 - smooth(0.86, 0.985, np.abs(u))[None, :], 1 - smooth(0.86, 0.985, np.abs(u))[:, None])
    a[..., 3] = np.clip(a[..., 3] * edge, 0, 1)
    return spread(a)


def main():
    folder = pathlib.Path(sys.argv[1])
    for name, (scene, count, columns, rows, n) in SHEETS.items():
        if len(sys.argv) > 2 and scene not in sys.argv[2:]:
            continue
        sheet = np.zeros((rows * n, columns * n, 4), np.float32)
        for k in range(columns * rows):
            i = round(k * (count - 1) / (columns * rows - 1))
            y, x = k // columns * n, k % columns * n
            sheet[y:y + n, x:x + n] = cell(folder, scene, i, count, n)
        Image.fromarray((np.clip(sheet, 0, 1) * 255).round().astype(np.uint8), "RGBA").save(OUT / f"{name}.png", optimize=True)
        print(name, (OUT / f"{name}.png").stat().st_size // 1024, "KB")


if __name__ == "__main__":
    main()

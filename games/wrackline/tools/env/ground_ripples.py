#!/usr/bin/env python3
"""Finishes the ground's pictures. The tide's ripples in the silt as well: they run on from the sand into it, lower and washed out in places.
Takes the silt_t, silt_tn, deep_t and sand_tn.png that the texture tool leaves, and sand_t.png. Run it once after that tool has run.
albedo's alpha: height; normal's alpha: roughness; both tile every 6 m, so that a crest goes on across the border."""
import numpy as np
from PIL import Image
from pathlib import Path

T = Path(__file__).resolve().parents[2] / "assets/textures/env"
SHARE, DARK = 0.72, 0.55  # of the sand's relief and of the shade in its troughs


def read(name): return np.asarray(Image.open(T / name).convert("RGBA")).astype(np.float32) / 255


def patches(n, seed):
    """Soft noise that tiles, 0..1: where the ripples are washed out."""
    r, f = np.random.default_rng(seed), np.zeros((n, n))
    y, x = np.mgrid[0:n, 0:n] / n * 2 * np.pi
    for a in range(-3, 4):
        for b in range(-3, 4):
            if a or b: f += r.normal() / (a * a + b * b) ** .5 * np.cos(a * x + b * y + r.uniform(0, 7))
    return np.clip((f - np.quantile(f, .12)) / (np.quantile(f, .55) - np.quantile(f, .12)), 0, 1)


def calm(rgb, by=.72):
    """Takes most of the broad pale and dark patches out, which look like camouflage from afar, and leaves the grain."""
    n = rgb.shape[0]
    x, y = np.fft.rfftfreq(n) * n, np.fft.fftfreq(n)[:, None] * n
    low = np.fft.irfft2(np.fft.rfft2(np.log(np.clip(rgb.mean(-1), .004, 1))) * np.exp(-(x * x + y * y) / (2 * 14. ** 2)), s=rgb.shape[:2])
    out = rgb * np.exp(-by * (low - low.mean()))[..., None]
    return out * rgb.mean() / out.mean()


sand, sand_n, silt, silt_n = (read(x) for x in ("sand_t.png", "sand_tn.png", "silt_t.png", "silt_tn.png"))
keep = (patches(sand.shape[0], 5) * SHARE)[..., None]
slope = (silt_n[..., :2] - .5) + (sand_n[..., :2] - .5) * keep
silt_n[..., :2] = np.clip(slope + .5, 0, 1)
xy = silt_n[..., :2] * 2 - 1
silt_n[..., 2] = np.sqrt(np.clip(1 - (xy ** 2).sum(-1), 0, 1)) * .5 + .5
shade = sand[..., :3].mean(-1, keepdims=True); shade = shade / shade.mean()
silt[..., :3] *= 1 + (shade - 1) * keep * DARK / SHARE
# No water in the sand's own picture: the weather puts it where the ground holds it (gHolds in shaders/weather.hlsli).
sand_n[..., 3], silt_n[..., 3] = .46 + .40 * sand_n[..., 3], .30 + .62 * silt_n[..., 3]
silt[..., 3:] = silt[..., 3:] * (1 - keep) + sand[..., 3:] * keep
for name, a in (("silt_t.png", silt), ("silt_tn.png", silt_n), ("sand_tn.png", sand_n)): Image.fromarray((np.clip(a, 0, 1) * 255 + .5).astype(np.uint8), "RGBA").save(T / name)
deep = read("deep_t.png").copy()
deep[..., :3] = calm(deep[..., :3])
Image.fromarray((np.clip(deep, 0, 1) * 255 + .5).astype(np.uint8), "RGBA").save(T / "deep_t.png")

"""Make the three Flats ground pictures, dry, for the engine's terrain.

  python make_ground.py OUT_DIR        (needs NumPy and Pillow)

Each ground is 1024 x 1024 and repeats every 4 m.
  <name>_albedo.png  RGB sRGB colour, alpha = height (lets the engine blend grounds by relief)
  <name>_normal.png  RGB tangent normal, green up (OpenGL), alpha = roughness, linear
Everything is built from noise that wraps, so the edges meet.
"""
from pathlib import Path
import sys
import numpy as np
from PIL import Image

N, METRES = 1024, 4.0
FY, FX = np.meshgrid(np.fft.fftfreq(N, 1 / N), np.fft.fftfreq(N, 1 / N), indexing="ij")  # cycles a tile, y down
K = np.hypot(FX, FY)


def spectrum(rng):
    return np.fft.fft2(rng.standard_normal((N, N)))


def unit(a):
    return (a - a.mean()) / a.std()


def noise(rng, low, high, slope=1.0):
    """Wrapping noise with detail between `low` and `high` cycles a tile."""
    keep = np.exp(-(K / high) ** 4) * (1 - np.exp(-(K / low) ** 4))
    return unit(np.fft.ifft2(spectrum(rng) * keep / np.maximum(K, 1) ** slope).real)


def ripples(rng, cycles, spread, wander):
    """Phase and strength of ribbed sand: a narrow band of waves gives crests that wander, fork and end."""
    angle = np.arctan2(FX, np.maximum(FY, 1e-6))
    keep = np.exp(-((K - cycles) / spread) ** 2 - (angle / wander) ** 2) * (FY > 0)
    wave = np.fft.ifft2(spectrum(rng) * keep)
    return np.angle(wave), np.abs(wave) / np.abs(wave).mean()


def smooth(a, low, high):
    t = np.clip((a - low) / (high - low), 0, 1)
    return t * t * (3 - 2 * t)


def to_linear(hexa):
    c = np.array([int(hexa[i:i + 2], 16) for i in (1, 3, 5)]) / 255
    return np.where(c <= 0.04045, c / 12.92, ((c + 0.055) / 1.055) ** 2.4)


def to_srgb(c):
    c = np.clip(c, 0, 1)
    return np.where(c <= 0.0031308, c * 12.92, 1.055 * c ** (1 / 2.4) - 0.055)


def write(folder, name, colour, height, roughness):
    """`height` is in metres and drives the normals, `colour` is linear."""
    step = METRES / N
    dx = (np.roll(height, -1, 1) - np.roll(height, 1, 1)) / (2 * step)
    dy = (np.roll(height, -1, 0) - np.roll(height, 1, 0)) / (2 * step)
    n = np.stack([-dx, dy, np.ones_like(dx)], -1)  # rows run down, green points up
    n /= np.linalg.norm(n, axis=-1, keepdims=True)
    low, high = np.percentile(height, [0.5, 99.5])
    alpha = np.clip((height - low) / (high - low), 0, 1)
    for suffix, rgb, a in (("albedo", to_srgb(colour), alpha), ("normal", n * 0.5 + 0.5, roughness)):
        out = np.dstack([rgb, np.clip(a, 0, 1)])
        Image.fromarray((out * 255 + 0.5).astype(np.uint8), "RGBA").save(folder / f"{name}_{suffix}.png")


def sand_ribbed(folder):
    rng = np.random.default_rng(2201)
    phase, strength = ripples(rng, 21, 3.2, 0.20)
    p = phase + 0.42 * np.sin(phase)                       # one flank steeper than the other
    crest = 0.5 + 0.5 * np.cos(p)
    strength = 0.55 + 0.45 * smooth(strength, 0.25, 1.1)
    broad, fine, grain = noise(rng, 3, 10, 0.5), noise(rng, 20, 150, 0.8), noise(rng, 180, 480, 0.2)
    height = 0.017 * crest ** 1.25 * strength + 0.0022 * broad + 0.0007 * fine + 0.00022 * grain
    trough = smooth(1 - crest, 0.62, 0.98) * strength
    tone = 1 + 0.10 * (crest - 0.5) + 0.035 * broad + 0.045 * fine + 0.05 * grain
    colour = to_linear("#9D917E") * tone[..., None]
    colour += (to_linear("#786C59") - colour) * (0.55 * trough)[..., None]   # silt settles between the ribs
    shell = smooth(noise(rng, 90, 260, 0.3) - 0.5 * trough, 3.05, 3.5)       # broken shell
    colour += (to_linear("#C9C1B2") - colour) * (0.6 * shell)[..., None]
    write(folder, "flats_sand_ribbed", colour, height + 0.0012 * shell, 0.90 - 0.07 * trough + 0.02 * grain)


def silt_smooth(folder):
    rng = np.random.default_rng(2202)
    broad, fine, grain = noise(rng, 3, 14, 0.5), noise(rng, 14, 110, 1.1), noise(rng, 200, 480, 0.2)
    drag, _ = ripples(rng, 9, 4.0, 0.35)                   # faint run-off lines left by the tide
    line = 0.5 + 0.5 * np.cos(drag)
    height = 0.0012 * broad + 0.0011 * line + 0.0006 * fine + 0.00006 * grain
    holes = smooth(noise(rng, 60, 200, 0.3), 3.3, 3.7)     # worm holes
    tone = 1 + 0.030 * broad + 0.03 * (line - 0.5) + 0.035 * fine + 0.018 * grain
    colour = to_linear("#857764") * tone[..., None] * (1 - 0.45 * holes)[..., None]
    write(folder, "flats_silt_smooth", colour, height - 0.002 * holes, 0.66 + 0.04 * fine - 0.03 * broad)


def silt_deep(folder):
    rng = np.random.default_rng(2203)
    broad, lumps = noise(rng, 3, 9, 0.5), noise(rng, 6, 34, 1.3)
    fine, grain = noise(rng, 40, 200, 0.8), noise(rng, 220, 480, 0.2)
    folds = 1 - np.abs(np.tanh(noise(rng, 3, 16, 1.0) * 1.6))   # soft slumped folds
    height = 0.006 * broad + 0.006 * lumps + 0.006 * folds + 0.0004 * fine
    low = smooth(-(broad + lumps) * 0.7, -0.6, 2.2)        # hollows stay soaked
    tone = 1 + 0.07 * lumps + 0.05 * folds + 0.03 * fine + 0.015 * grain
    colour = to_linear("#4B453B") * tone[..., None]
    colour += (to_linear("#353129") - colour) * (0.6 * low)[..., None]
    write(folder, "flats_silt_deep", colour, height, 0.40 - 0.14 * low + 0.03 * fine)


if __name__ == "__main__":
    out = Path(sys.argv[1]) / "assets/textures/env"
    out.mkdir(parents=True, exist_ok=True)
    for make in (sand_ribbed, silt_smooth, silt_deep):
        make(out)

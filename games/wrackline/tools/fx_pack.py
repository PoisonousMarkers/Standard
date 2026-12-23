#!/usr/bin/env python3
"""Puts the effect pictures where the game reads them: fx_pack.py <folder with Codex's pictures>

The sheets are copied as they are. Sparks and chips come as four files each and become one 2 x 2 picture, so an
emitter can pick one for every particle without a draw for each (ParticleEmitter::randomFrame).
"""
import pathlib
import shutil
import sys

from PIL import Image

OUT = pathlib.Path(__file__).resolve().parent.parent / "assets" / "fx"
SHEETS = ["fx_smoke_sheet", "fx_dust_sheet", "fx_splash_sheet", "fx_drops", "fx_fog_puff"]
VERSIONS = {"fx_spark": "fx_sparks", "fx_chip": "fx_chips"}


def grid(pictures):
    """Four pictures of one size, row by row. The colour under clear pixels stays: the small mips need it."""
    w, h = pictures[0].size
    sheet = Image.new("RGBA", (2 * w, 2 * h))
    for i, p in enumerate(pictures):
        sheet.paste(p, (i % 2 * w, i // 2 * h))
    return sheet


def main():
    source = pathlib.Path(sys.argv[1])
    OUT.mkdir(parents=True, exist_ok=True)
    for name in SHEETS:
        shutil.copyfile(source / f"{name}.png", OUT / f"{name}.png")
    for name, out in VERSIONS.items():
        grid([Image.open(source / f"{name}_{i}.png").convert("RGBA") for i in range(1, 5)]).save(OUT / f"{out}.png", optimize=True)


if __name__ == "__main__":
    main()

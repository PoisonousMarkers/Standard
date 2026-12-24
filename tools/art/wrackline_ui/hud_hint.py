"""The mouse on a key cap, white, tinted by the game: all of it, or with the button to press filled.

    python3 hud_hint.py --out ../../../games/wrackline/assets/ui/hud
"""
import numpy as np
from PIL import Image
from fittings import round_box
from hud import make

N, S = 48, 6             # pixels, and how finely each is looked at


def mouse(button):
    y, x = np.mgrid[0:N * S, 0:N * S].astype(np.float32)
    x, y = (x + .5) / S, (y + .5) / S
    c = N / 2
    body = round_box(x, y, c - 16.5, 1, c + 16.5, N - 1, 15)
    rim = np.abs(body + 1.8) - 1.8                                      # all inside
    d = np.minimum(rim, np.maximum(np.abs(y - 24) - 1.5, body))         # and a line under the buttons
    if button: d = np.minimum(d, np.maximum(np.maximum(body, y - 24), c + 1.5 - x if button > 0 else x - c + 1.5))  # one half, solid
    d = np.minimum(d, np.maximum(np.maximum(np.abs(x - c) - 1.5, y - 24), body))
    a = (d < 0).reshape(N, S, N, S).mean(axis=(1, 3))
    return Image.fromarray(np.dstack([np.full((N, N, 3), 255, np.uint8), (a * 255).round().astype(np.uint8)]), "RGBA")


if __name__ == "__main__":
    make(dict(hint_mouse=lambda: mouse(0), hint_mouse_left=lambda: mouse(-1), hint_mouse_right=lambda: mouse(1)), __doc__)

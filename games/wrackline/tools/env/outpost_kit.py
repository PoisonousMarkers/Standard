"""Shared forms of the outlying Uplands sites. Each has a level 52 by 48 m clearing."""
import dress
from kit import MATERIALS
from place import Site

MATERIALS.setdefault("timber", (2, 2))


def clearing(key):
    return Site(key, key.title(), 4, -26, 26, -24, 24, own_ground=False)


def part(m, x, y, z, w, h, d, mat="steel", bevel=.02, near=False):
    m.box((x-w/2, y-h/2, z-d/2), (x+w/2, y+h/2, z+d/2), bevel, mat, skip="", near=near)


@dress.look("outpost_floor")
def slab(m, lo, hi, q):
    m.box(lo, hi, .025, "floor")


@dress.look("outpost_post")
def post(m, lo, hi, q):
    x, _, z = (hi + lo) / 2
    m.box(lo, hi, .03, "timber")
    for y in (lo[1]+.18, hi[1]-.20):
        part(m, x, y, z, hi[0]-lo[0]+.04, .22, hi[2]-lo[2]+.04)
        for sign in (-1, 1):
            bolt = [(sign*(hi[2]-z+.02), .045), (sign*(hi[2]-z+.05), .045), (sign*(hi[2]-z+.05), 0)]
            m.lathe((x, y, z), "z", bolt if sign > 0 else bolt[::-1], 6, "steel", True)

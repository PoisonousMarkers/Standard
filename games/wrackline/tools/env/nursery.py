"""Nursery. Only a few shade panels remain above the propagation beds."""
import math
import dress
from kit import at_random, PLAIN
from outpost_kit import clearing, part

PLAIN.update(seed_leaf=dict(color=(.115, .21, .042), rough=.86),
             seed_tip=dict(color=(.25, .32, .085), rough=.7),
             shade_cloth=dict(color=(.083, .137, .109), rough=.95))
ROWS = (-11, 3)


def layout():
    s = clearing("nursery")
    for x in ROWS:
        for dx in (-5, 5):
            for z in (-12, -8, -4, 0, 4, 8, 12):
                s.at("glass_post", "thin", x+dx, z, .16, .16, 3.35)
            for z in (-7, 7):
                s.at("bed", "concrete", x+dx, z, .34, 10, .76)
        for dx in (-2.4, 2.4):
            for z in (-6, 6):
                s.at("seedbed", "thin", x+dx, z, 1.4, 8, .96)
        for z in (-12, -8, -4, 0, 4, 8, 12):
            s.at("glass_tie", "thin", x, z, 10, .16, .16, 3.19)
        for z in ((-10, -6, 10) if x < 0 else (-10, 6)):
            s.at("shade", "roof", x, z, 10, 3.9, .10, 3.36)
    # The potting room opens onto the cross-aisle and the east trail.
    s.at("outpost_floor", "concrete", 17, 0, 9, 13, .24, -.18)
    for x in (13, 21):
        s.wall("store", x, x, -6, 6, 3.5, [(0, 3, 2.7)], t=.35, foot=-6)
    for z in (-6, 6):
        s.wall("store", 13, 21, z, z, 3.5, [(17, 3, 2.8, 1.4)], t=.35, foot=-6)
    s.at("roof", "roof", 17, 0, 10, 14, .36, 3.5)
    s.turn("seedbed", "thin", 17, -4, 1.4, 7, .96, 90, .06)
    s.lamp(17, 3.4, -1, 6, 10, (.96, 1, .89))
    s.room("Potting room", 13.2, 20.8, -5.8, 5.8, 0, 3.5)
    for x in (-17, -6, 5, 16):
        s.at("bed", "concrete", x, 17, 6, 1, 1.1)
    for z in (-16, -10, 10):
        s.at("bed", "concrete", -21, z, 1, 4, 1.2)
    # PLACEHOLDER patrol and supply rolls.
    s.post("nursery picker", "Picker", 3, .96, route=[(3, 14), (-11, 14), (-11, .96)])
    s.post("nursery west", "Picker", -19, -14, route=[(10, -14), (10, -17), (-19, -17)])
    s.loot("stores_box", 16, 5.32, .06, tier=2, label="medicine")
    s.loot("medicine_box", 20.71, 3, .06, yaw=90, tier=2, label="medicine")
    s.loot("wood_crate", -8.6, -10.7, label="any", supply=True)
    s.loot("steel_drum", 5.4, 11, yaw=180, label="any", supply=True)
    s.shot("approach", (-22, 1.7, 22), (-3, 2.3, 2), 67)
    s.shot("inside", (-11.3, 1.6, 10.5), (-9.7, 1.3, 3), 68)
    return s


@dress.look("shade")
def shade(m, lo, hi, q):
    m.box(lo, hi, .02, "shade_cloth", skip="")


@dress.look("bed")
def bed(m, lo, hi, q):
    m.box(lo, hi, .03, "cast")


@dress.look("seedbed")
def seedlings(m, lo, hi, q):
    x, _, z = (lo+hi)/2
    g = at_random(x, z)
    length = hi[2]-lo[2]
    m.push(x, lo[1], z)
    part(m, 0, .49, 0, 1.31, .93, length, "timber")
    part(m, 0, .96, 0, 1.23, .025, length-.05, "silt")
    for sign in (-1, 1):
        part(m, sign*.66, .9, 0, .08, .22, length)
    for j in range(5):
        part(m, 0, .5, (j-2)*(length-.2)/4, 1.36, 1, .115, "timber")
    for j in range(int(length*4)):
        px, pz = g.uniform(-.44, .44), g.uniform(.1, length-.1)-length/2
        h = g.uniform(.12, .43)
        for i in range(5):
            a = i*math.tau/5 + j
            dx, dz = math.cos(a)*h, math.sin(a)*h
            tip = (px+dx, .98+h*g.uniform(.6, 1.8), pz+dz)
            leaf = [(px,.97,pz), (px+.5*dx+.2*dz,.98+h*.65,pz+.5*dz-.2*dx), tip,
                    (px+.5*dx-.2*dz,.98+h*.65,pz+.5*dz+.2*dx)]
            for sign in (-1, 1):
                m.face(leaf, (0,sign,0), "seed_tip" if i == 0 else "seed_leaf", near=i>2)
    m.pop()


def extras(s, m):
    for x in ROWS:
        for z in range(-12, 13, 4):
            m.tube([(x-5, 3.35, z), (x, 5.9, z), (x+5, 3.35, z)], .095, 8, "steel")
            for dx in (-2.5, 0, 2.5):
                m.tube([(x+dx, 3.35, z), (x+dx, 5.9-abs(dx)*.51, z)], .045, 6, "steel")
        for dx in (-5, -2.5, 0, 2.5, 5):
            part(m, x+dx, 5.9-abs(dx)*.51, 0, .12, .12, 24)
        for dx in (-2.4, 2.4):
            m.tube([(x+dx, 3.16, -12), (x+dx, 3.16, 12)], .045, 6, "cable")
            for z in range(-11, 12, 2):
                m.lathe((x+dx, 3.16, z), "y", [(-.18,0), (-.18,.08), (-.12,.035), (0,.035)], 6, "steel", True)

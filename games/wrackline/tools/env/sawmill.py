"""The Sawmill. A stalled roller feed under two staggered roofs."""
import math
import dress
from kit import at_random, PLAIN
from outpost_kit import clearing, part

PLAIN.setdefault("end_grain", dict(color=(.41, .29, .17), rough=.94))
DECK = .06


def layout():
    s = clearing("sawmill")
    s.at("outpost_floor", "concrete", 0, 0, 31, 19, .32, DECK-.32)
    for z, h in [(-9, 4), (0, 6.5), (9, 6.5)]:
        for x in (-15, -5, 5, 15):
            s.at("outpost_post", "thin", x, z, .44, .44, h)
    s.box("saw_roof", "roof", -16, 16, -10, 0, 4, 4.3)
    s.box("saw_roof", "roof", -16, 16, 0, 10, 6.5, 6.8)
    s.wall("back", -15, 15, -9, -9, 4, [(-10, 4, 3), (10, 4, 3)], .3, kind="hull")
    s.at("roller_bed", "thin", 0, 4, 16, 1.8, 1.02, DECK)
    s.at("saw_head", "thin", 0, 4, 2.1, 1.8, 1.12, DECK+1.02)
    s.at("roller_bed", "thin", 0, -4, 16, 1.8, 1.02, DECK)
    for x, z in [(-12, 15), (10, 17), (-6, -15), (9, -16), (-12, -4), (12, 4)]:
        s.at("cord", "concrete", x, z, 6, 2.4, 1.63, DECK if abs(z) < 9 else 0)
    for x in (-9, 10):
        s.lamp(x, 3.9, -4, 6, 9, (.99, .96, .87))
    # PLACEHOLDER patrol and supply rolls.
    s.post("sawmill picker", "Picker", -10, 1.9, DECK, route=[(10, 1.9), (10, -1.9), (-10, -1.9)])
    s.post("sawmill drover", "Drover", 19, 12, route=[(-19, 12), (-19, -12), (19, -12)])
    s.loot("tool_drawers", -2, -8.6, DECK, yaw=180, tier=2, label="tools")
    s.loot("stores_box", 12, -6, DECK, yaw=175, label="any", supply=True)
    s.loot("wood_crate", -12, 6, DECK, label="tools")
    s.loot("steel_drum", 13, -17, label="any", supply=True)
    s.shot("approach", (22, 1.7, 22), (3, 2.5, 1), 68)
    s.shot("inside", (-4, 1.7, 7.4), (.5, 1.25, 4), 63)
    return s


@dress.look("saw_roof")
def sheet(m, lo, hi, q):
    m.box(lo, hi, .035, "hull", skip="")
    for x in range(-16, 17, 2):
        part(m, x, hi[1], (lo[2]+hi[2])/2, .07, .11, 10)
    for z in (lo[2]+1, hi[2]-1):
        part(m, 0, lo[1]-.13, z, 32, .26, .23, "timber")


@dress.look("cord")
def logs(m, lo, hi, q):
    x, y, z = (lo + hi) / 2
    g = at_random(x, y, z)
    for level in range(3):
        for i in range(4-level):
            p = (x, lo[1]+.3+level*.515, z+(i-(3-level)*.5)*.6)
            a, b = -g.uniform(2.8, 3), g.uniform(2.8, 3)
            m.lathe(p, "x", [(a,.30), (b,.29)], 12, "timber")
            for side, u in [(-1, a), (1, b)]:
                profile = [(u,.30), (u+.01*side,.254), (u+.01*side,0)]
                m.lathe(p, "x", profile if side > 0 else profile[::-1], 12, "end_grain")
                for r in (.06, .14, .21):
                    ring = [(u+.012*side,r), (u+.012*side,r-.007)]
                    m.lathe(p, "x", ring if side > 0 else ring[::-1], 12, "timber", True)
    for dx in (-2, 2):
        m.tube([(x+dx, lo[1]+h, z+t) for t, h in ((-1.2,0), (-1.2,.4), (-.55,1.55),
                                                      (-.35,1.64), (.35,1.64), (.55,1.55), (1.2,.4), (1.2,0))],
               .04, 5, "steel")


@dress.look("roller_bed")
def feed(m, lo, hi, q):
    z = (lo[2]+hi[2])/2
    for sign in (-1, 1):
        part(m, 0, .84, z+sign*.83, 16, .33, .14)
        for x in range(-7, 8, 2):
            part(m, x, .43, z+sign*.77, .19, .77, .21)
    for i in range(32):
        m.lathe((-7.75+.5*i, .93, z), "z", [(-.82,.145), (.82,.145)], 8, "frame")


@dress.look("saw_head")
def saw(m, lo, hi, q):
    m.prism([(.9*math.cos(i*math.pi/24), 1.15+.9*math.sin(i*math.pi/24)) for i in range(25)],
            "z", 3.955, 4.045, "steel")
    m.lathe((0,1.15,4), "z", [(-.8,.13), (.8,.13), (.8,0)], 12, "steel")
    for i in range(24):
        a = math.tau*i/48
        m.prism([(r*math.cos(t), 1.15+r*math.sin(t)) for t,r in [(a,.86), (a+.05,1), (a+.13,.86)]],
                "z", 3.97, 4.03, "steel", near=True)
    for sign in (-1, 1):
        part(m, 0, 1.18, 4+sign*.65, .64, .48, .48, "hull")
        for i in range(6):
            part(m, -.25+.1*i, 1.41, 4+sign*.65, .04, .11, .45, near=True)

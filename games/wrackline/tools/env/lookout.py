"""Lookout. Two long ramps reach a forest observation cabin above a drive-through yard."""
import math
import dress
from outpost_kit import clearing, part

DECK = 5.4


def layout():
    s = clearing("lookout")
    s.at("walkway", "walk", 0, 0, 16, 14, .42, DECK-.42)
    for x in (-7, 0, 7):
        for z in (-6, 6):
            s.at("outpost_post", "concrete", x, z, .62, .62, DECK-.42)
    s.ramp("watch_ramp", -7.5, -4, 7, 21, DECK, 0, "z")
    s.ramp("watch_ramp", 4, 7.5, -21, -7, 0, DECK, "z")
    for sign in (-1, 1):
        s.at("walk_rail", "thin", 7.87*sign, 0, .12, 14, 1.02, DECK)
        s.at("walk_rail", "thin", 2*sign, 6.9*sign, 11.8, .12, 1.02, DECK)
        s.wall("cabin", -4.5, 4.5, 3.75*sign, 3.75*sign, 3.4,
               [(0, 2.3, 2.75), (-2.85, 2.4, 2.75, 1.23), (2.85, 2.4, 2.75, 1.23)],
               t=.25, y=DECK, kind="hull")
        s.wall("cabin", 4.5*sign, 4.5*sign, -3.75, 3.75, 3.4,
               [(0, 5.4, 2.75, 1.23)], t=.25, y=DECK, kind="hull")
    s.at("roof", "roof", 0, 0, 11.5, 10, .38, DECK+3.4)
    s.at("dispatch", "thin", -3.65, 0, 1.3, 4.4, 1.05, DECK)
    s.at("mast", "thin", 3, -2, .51, .51, 8, DECK+3.78)
    s.lamp(0, DECK+3.3, 0, 6, 10, (.96, .97, .88))
    s.room("Watch cabin", -4.3, 4.3, -3.6, 3.6, DECK, DECK+3.4)
    for sign in (-1, 1):
        s.low(14*sign, 12*sign, "x", 6)
        s.low(17*sign, 10*sign, "z", 4)
        s.high(17*sign, -6*sign, "z", 5)
        s.low(3*sign, 4*sign, "x", 5)
        s.low(12*sign, -16*sign, "x", 5)
    # PLACEHOLDER patrol and supply rolls.
    s.post("lookout patrol", "Drover", 11, 0, route=[(-11, 0), (-11, -10), (-20, -10), (-20, 0)])
    s.post("lookout scout", "Picker", 0, -9, route=[(-3, -9), (-3, -17), (0, -17)])
    s.loot("chart_drawers", 3.99, 1.8, DECK, yaw=90, tier=2, label="ledger")
    s.loot("sealed_case", 2.8, -2.7, DECK, yaw=180, tier=3, label="optics", supply=True)
    s.loot("stores_box", 3, 3.3, label="tools")
    s.loot("wood_crate", -5, -5, yaw=180, label="any", supply=True)
    s.shot("approach", (22, 1.7, 21), (0, 5.75, 0), 66)
    s.shot("inside", (1.6, DECK+1.7, 2.4), (-3.6, DECK+1.3, -.2), 68)
    return s


@dress.look("watch_ramp")
def run(m, lo, hi, q):
    _, a, b = q["ramp"]
    m.prism([(lo[2],lo[1]), (hi[2],lo[1]), (hi[2],b), (lo[2],a)], "x", lo[0], hi[0], "cast")
    for i in range(28):
        t = (i+.5)/28
        part(m, (lo[0]+hi[0])/2, a+(b-a)*t, lo[2]+14*t, 3.45, .024, .04, "steel", 0, True)


@dress.look("dispatch")
def desk(m, lo, hi, q):
    m.push(-3.65, DECK, 0, 90)
    part(m, 0, .51, 0, 4.29, 1, 1.17, "steel")
    part(m, 0, 1, 0, 4.4, .1, 1.3, "timber")
    for x in (-1.5, -.5, .5, 1.5):
        for j in range(3):
            part(m, x, .24+.28*j, .59, .96, .254, .044, "timber", .01)
            part(m, x, .29+.28*j, .633, .33, .032, .06, near=True)
    # Long-range receiver, two tuning wheels, cable to the handpiece.
    part(m, 1, 1.33, -.16, 1.24, .56, .69, "rubber", .05)
    part(m, 1, 1.36, .196, 1.12, .42, .044, "steel")
    for x in (.61, .86):
        m.lathe((x,1.36,.216), "z", [(0,.09), (.066,.09), (.066,0)], 10, "seal", True)
    for i in range(6):
        part(m, 1.28, 1.24+i*.05, .226, .43, .02, .016, "seal", 0, True)
    m.tube([(.45,1.24,.23), (.32,1.1,.35), (0,1.08,.4), (-.26,1.11,.24),
            (-.26,1.24,.24)], .025, 6, "cable", True)
    part(m, -.26, 1.22, .19, .12, .34, .11, "rubber", .04, True)
    # Rolled survey sheets, left on the other end.
    for z in (-.19, 0, .19):
        m.lathe((-1.31,1.14,z), "x", [(-.59,.05), (-.59,.09), (.59,.09), (.59,.05)], 10, "floor_in", True)
    m.pop()


@dress.look("mast")
def aerial(m, lo, hi, q):
    m.push(3, DECK+3.78, -2)
    m.lathe((0,0,0), "y", [(0,.4), (.4,.4), (.52,.22), (5,.14), (5,.09), (8,.07), (8,0)], 10)
    for y in (2.7, 5.2, 6.3, 7.4):
        part(m, 0, y, 0, 3, .09, .09)
        for sign in (-1, 1):
            m.tube([(1.4*sign,y-.39,0), (1.4*sign,y+.39,0)], .042, 5, "steel")
    for angle in (0, 2*math.pi/3, 4*math.pi/3):
        m.tube([(0,5,0), (2.45*math.cos(angle),0,2.45*math.sin(angle))], .024, 5, "cable")
    m.pop()

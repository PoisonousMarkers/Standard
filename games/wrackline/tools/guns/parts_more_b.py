"""The Kedge's short muffler, and the shapes some parts have on one gun alone (part@gun): the Fid's long and muffled barrels, long barrels for rifles whose own is
long, short barrels for shotguns with a fixed hand plate, and the Scupper's stocks on a tube of their own (@tube) for guns whose whole stock comes off."""
import bpy

import parts_bodkin
import parts_halyard
import parts_scupper
import parts_scupper_b
from parts_bodkin import across, block, oct8, crown, hole, seat, sides
from parts_kit import *  # noqa: F401,F403


def since(n, fn):
    """Moves what was drawn after the first n pieces: fn changes a point in place."""
    for o in S.parts[S.current]["objs"][n:]:
        for v in o.data.vertices:
            fn(v.co)
        o.data.update()


def drawn():
    return len(S.parts[S.current]["objs"])


# ------------------------------------------------------------------------------------------------ Kedge
def kedge_short(tier):
    """Half as long as the standard muffler and fatter. 1: a plain can. 2 and 3: in front of the frame the body drops down to the frame's lower edge.
    The bore lies 1.5 mm above the slot; the frame's top is 32.5 mm below the bore as far forward as y -.060."""
    n, hw = drawn(), METAL[tier]
    seat(.0040, .0260)
    turned([(.0050, .0190), (.0040, .0200), (-.0030, .0200), (-.0040, .0190)], "gunmetal", bevel=.0004)
    knurl(-.0035, -.0150, .0250, "anodized" if tier < 3 else "titan", 34)
    if tier == 1:
        tip, r = -.1080, .0302
        turned([(-.0140, .0215), (-.0155, .0215), (-.0205, .0285), (-.0215, .0290), (-.0340, .0290), (-.0350, .0280)], "bare", bevel=.0006)
        bands(1, -.0278, .0290, w=.0030)
        pts = [(-.0345, r - .001), (-.0355, r)]
        for y in (-.0580, -.0790):
            pts += [(y + .0009, r), (y + .0009, r - .0012), (y - .0009, r - .0012), (y - .0009, r)]
        turned(pts + [(tip + .0135, r), (tip + .0125, r - .001)], "bare", bevel=.0004)
        turned([(tip + .0128, r - .0018), (tip + .0120, r - .0003), (tip + .0030, r - .0003), (tip, r - .0032)], "bare", cuts=around(6, tip + .0100, tip + .0050, r, .0090, .0020, m="bare") + [crown(tip, .0120, .0022, "bare")], bevel=.0006, bore=.0058, deep=.02)
        disc(V(0, tip + .0195, 0), (0, 1, 0), .0060, .001, "bore", bevel=0)
    else:
        tip, core = -.1330, "graphite" if tier == 2 else "titan"
        turned([(-.0140, .0215), (-.0155, .0215), (-.0200, .0270), (-.0210, .0275), (-.0370, .0275), (-.0380, .0260)], "graphite", bevel=.0006)
        bands(tier, -.0245, .0275, step=.0052, w=.0025)
        w, top, low = .0315, .0310, -.0505
        a, b, c, d = -.0370, -.0630, -.0665, -.1190          # rear shell, step down, front shell
        inner = lambda y0, y1, bot, k, m, cuts=(): block(m, [(y0, w - k, top - k, bot + k, .0120, .0110), (y1, w - k, top - k, bot + k, .0120, .0110)], cuts)  # noqa: E731
        inner(a + .003, c - .002, -.0310, .0040, "graphite" if tier == 2 else "gunmetal")
        lanes = lambda y0, y1, zs, ww: [capsule((s * w, y0 - ww / 2, z), (s * w, y1 + ww / 2, z), (s, 0, 0), ww, .01, .0012, "shell") for z in zs for s in (-1, 1)]  # noqa: E731
        block("shell", [(a, w - .0015, top - .0015, -.0295, .0120, .0110), (a - .0015, w, top, -.0310, .0125, .0115), (b, w, top, -.0310, .0125, .0115)], [])
        # the front half: one body round the bore, the room for the gas below it
        if tier == 2:
            cs = lanes(c - .0085, d + .0085, (.0050,), .0060) + [capsule((s * w, y, -.0390), (s * w, y, -.0190), (s, 0, 0), .0050, .01, .0040, "shell") for y in (-.0790, -.0895, -.1000, -.1105) for s in (-1, 1)]
            cs.append(capsule((0, c - .0120, top), (0, d + .0120, top), (0, 0, 1), .0070, .01, .0012, "shell"))
        else:
            q = [(c - .0070, .0120), (c - .0070, -.0060), (d + .0070, -.0060), (d + .0070, .0120)]
            cs = [parts_scupper_b.tri(q, .0050, m="shell"), parts_scupper_b.tri([(c - .0070, -.0130), (c - .0070, -.0400), (c - .0290, -.0130)], .0035, m="shell"),
                  parts_scupper_b.tri([(c - .0125, -.0420), (d + .0070, -.0420), (d + .0070, -.0130), (c - .0350, -.0130)], .0035, m="shell")]
            cs += [capsule((-.0075, y, top), (.0075, y, top), (0, 0, 1), .0075, .02, .02, "shell") for y in (-.0790, -.0925, -.1060)]
            cs.append(hull([oct8(y, w - .0034, top - .0034, low + .0034, .0112, .0132) for y in (0, -.2)], "shell", bevel=0))
        block("shell", [(c, w - .0012, top - .0012, low + .0012, .0120, .0140), (c - .0012, w, top, low, .0125, .0145), (d, w, top, low, .0125, .0145)], cs, bevel=.0009)
        if tier == 2:
            inner(c + .001, d - .002, low, .0044, "graphite")
        else:                                               # what the windows show: the bore tube with its cone baffles, plates across the gas room
            turned([(c + .003, .0125), (d - .003, .0125)], "gunmetal", bevel=0)
            for i in range(5):
                y = -.0745 - i * .0092
                turned([(y + .0040, .0130), (y - .0006, .0258), (y - .0022, .0258), (y + .0010, .0130)], "titan", bevel=0)
            for y in (-.0815, -.0985):
                box((2 * w - .0140, .0020, .0215), (0, y, -.0320), "titan", rot=(-14, 0, 0), bevel=.0005)
            box((2 * w - .0290, c - d, .0020), (0, (c + d) / 2, low + .0052), "gunmetal", bevel=0)
            block("gunmetal", [(c + .001, w - .004, top - .004, low + .004, .0120, .0130), (c - .0030, w - .004, top - .004, low + .004, .0120, .0130)])
        block(core, [(d + .0006, w - .0014, top - .0014, low + .0014, .0118, .0138), (d - .0022, w - .0014, top - .0014, low + .0014, .0118, .0138)], bevel=0)
        block(core, [(d - .0018, w + .0006, top + .0004, low - .0006, .0125, .0145), (tip + .0035, w + .0006, top + .0004, low - .0006, .0125, .0145), (tip, w - .0032, top - .0034, low + .0032, .0105, .0125)],
              [hole(-.110, tip - .01, .0058, core), crown(tip, .0135, .0026, core)] + [kit.box((.0240, .010, .0060), (0, tip, -.0310), core, bevel=0)], bevel=.0009)
        disc(V(0, tip + .0190, 0), (0, 1, 0), .0060, .001, "bore", bevel=0)
        box((.0245, .0010, .0070), (0, tip + .0046, -.0310), "bore", bevel=0)
        for s in (-1, 1):
            for z in (top - .0145, low + .0160):
                screw((s * (w + .0004), (d + tip) / 2 + .0006, z), (s, 0, 0), .0019, "gunmetal")
            screw((s * (w - .0002), (a + b) / 2, .0050), (s, 0, 0), .0021, "gunmetal")
            for q in (1, -1):
                screw((s * .0215, tip + .0008, q * .0165 if q > 0 else -.0300), (0, -1, 0), .0017, "gunmetal")
    since(n, lambda p: setattr(p, "z", p.z + .0015))


# ------------------------------------------------------------------------------------------------ Fid
def fid_long(tier):
    """The Fid's own square barrel, grown. 1: a bare slab. 2: a longer white sleeve, a brake with four ports, a weight in front of the frame. 3: the sleeve is a truss round a fluted barrel.
    The slide's face is at y .006, its half width .031, its height -.029 to .032; the frame's top is at z -.040 as far forward as y -.050."""
    hw = METAL[tier]
    tip = -.2380 if tier == 1 else -.2780
    turned([(.0300, .0190), (.0290, .0205), (.0190, .0205), (.0190, .0190), (.0150, .0190), (.0150, .0205), (.0030, .0205)], "gunmetal", cuts=[hole(.040, .012, .0092, "gunmetal")] + around(2, .040, .0215, .0205, .0190, .0030, 0, m="gunmetal"), bevel=.0006)
    disc((0, .0125, 0), (0, 1, 0), .0094, .001, "bore", bevel=0)

    def post(y):
        """Front sight on its rib; the slide's rib ends right behind."""
        prism([(y + .0050, .0290), (y + .0040, .0410), (y, .0415), (y - .0120, .0300)], .0052, "graphite", bevel=.0008)
        disc((0, y + .0046, .0380), (0, 1, .1), .0013, .0010, "shell", seg=14, bevel=0)
    if tier == 1:
        box((.0480, .0120, .0460), (0, .0020, 0), "gunmetal", bevel=.0010)
        o = [(-.0015, -.0285), (-.0015, .0285), (tip + .0050, .0285), (tip, .0235), (tip, -.0190), (tip + .0050, -.0240), (-.0790, -.0240), (-.0750, -.0285)]
        cs = [hole(-.10, tip - .01, .0092, "bare"), crown(tip, .0160, .0026, "bare")] + [across(tip + .0200 + i * .0135, -.0120, .0140, .0066, -.12, "bare") for i in range(3)]
        cs += [kit.rod((s * .0325, -.0200, .0030), (s * .0325, -.1550, .0030), .0090, "bare", seg=48) for s in (-1, 1)]      # round flutes
        side("bare", o, .0530, cs, ch=.0070, deep=.0090, bevel=.0024)
        box((.0100, .1650, .0050), (0, -.0890, .0300), "gunmetal", bevel=.0008)
        for y in (-.0160, -.1600):
            screw((0, y, .0323), (0, 0, 1), .0026, "anodized")
        post(tip + .0210)
        pins([(-.0140, -.0170), (-.0640, -.0170)], .0263, .0030)
        bars(1, .0264, -.1650, -.0010, size=(.0034, .0130))
        disc((0, tip + .0750, 0), (0, 1, 0), .0095, .001, "bore", bevel=0)
        return
    ye, yb = -.1880, -.1905                                 # end of the sleeve, back of the brake
    box((.0500, .0140, .0480), (0, .0000, 0), "graphite", bevel=.0010)
    o = [(.0010, -.0295), (.0010, .0295), (ye, .0295), (ye, -.0295)]
    if tier == 2:
        side("shell", o, .0580, [capsule((s * .0290, -.0180, .0030), (s * .0290, -.1480, .0030), (s, 0, 0), .0078, .01, .0048, "shell") for s in (-1, 1)], ch=.008, deep=.010, bevel=.0025)
        box((.0500, ye * -1 + .002, .0480), (0, ye / 2 - .003, 0), "graphite", bevel=0)
    else:
        cs = [parts_scupper_b.tri(q, .0040, m="shell") for q in ([(-.0130, .0170), (-.0130, -.0165), (-.0440, .0170)], [(-.0230, -.0170), (-.0560, .0170), (-.0860, -.0170)], [(-.0650, .0170), (-.0950, -.0170), (-.1250, .0170)],
                                                                 [(-.1040, -.0170), (-.1350, .0170), (-.1650, -.0170)], [(-.1440, .0170), (-.1750, .0170), (-.1750, -.0165)])]
        cs += [capsule((0, y + .0075, .0290), (0, y - .0075, .0290), (0, 0, 1), .0120, .02, .02, "shell") for y in (-.0300, -.0620, -.0940, -.1260, -.1580)]
        cs.append(kit.box((.0480, -.0105 - ye - .0105, .0490), (0, (-.0105 + ye + .0105) / 2, 0), "shell", bevel=0))        # hollow between two end walls
        side("shell", o, .0580, cs, ch=.008, deep=.010, bevel=.0014)
        turned([(.001, .0165), (-.0090, .0165), (-.0100, .0155), (-.1800, .0155), (-.1810, .0165), (-.1920, .0165)], "bare", cuts=slots(8, -.0170, -.1740, .0155, .0056, .0024, math.pi / 8, "bare"), bevel=.0005)
        for y in (-.0125, ye + .0125):                      # rings that centre the barrel
            turned([(y + .0020, .0190), (y + .0015, .0215), (y - .0015, .0215), (y - .0020, .0190)], "titan", bevel=0)
    if tier == 2:
        box((.0100, .1800, .0060), (0, -.0960, .0310), "graphite", bevel=.001)
        for y in (-.0100, -.1500):
            screw((0, y, .0338), (0, 0, 1), .0026, "anodized")
    # weight between the frame and the brake, with a rail under it
    cs = [bit((.05, .0050, .0052), (0, -.0790 - i * .0110, -.0450), hw) for i in range(8)]
    if tier == 3:
        cs += [capsule((0, y + .0060, -.0350), (0, y - .0060, -.0350), (1, 0, 0), .0058, .05, .05, "titan") for y in (-.0800, -.1090, -.1380)]
    side("graphite" if tier == 2 else "titan", [(-.0580, -.0285), (-.0580, -.0390), (-.0640, -.0450), (-.1700, -.0450), (-.1840, -.0340), (-.1840, -.0285)], .0300, cs, ch=.0022, deep=.0028, bevel=.0009)
    # brake
    ports = [across(-.2100 - i * .0143, -.0150, .0170, .0072, -.16, hw) for i in range(4)]
    side(hw, [(yb, -.0300), (yb, .0310), (tip + .0080, .0310), (tip, .0240), (tip, -.0230), (tip + .0080, -.0300)], .0600, [hole(-.180, tip - .01, .0092, hw), crown(tip, .0170, .0030, hw)] + ports
         + ([capsule((-.0085, y, .0300), (.0085, y, .0300), (0, 0, 1), .0070, .02, .012, hw) for y in (-.2170, -.2310)] if tier == 3 else []), ch=.0070, deep=.0090, bevel=.0014)
    turned([(yb + .0040, .0230), (yb - .0010, .0230)], "steel", bevel=0)
    turned([(-.1960, .0118), (tip + .0100, .0118)], "steel", bore=.0090, deep=.06, bevel=0)
    disc((0, tip + .0580, 0), (0, 1, 0), .0092, .001, "bore", bevel=0)
    post(tip + .0230)
    pins([(-.0140, -.0205), (ye + .0110, -.0205)] + ([(-.0140, .0215), (ye + .0110, .0215)] if tier == 2 else []), .0288, .0030)
    pins([(yb - .0112, .0195), (yb - .0112, -.0185)], .0298, .0024)
    pins([(-.0690, -.0365), (-.1700, -.0360)], .0148, .0024)
    bars(tier, .0291, -.1590, .0030, step=(0, -.0070), size=(.0030, .0110)) if tier == 2 else bars(tier, .0298, -.2008, .0070, step=(-.0068, 0), size=(.0046, .0028))


FID_FRONT = .0560


def fid_muffled(tier):
    """The pistols' suppressor on a short square front of the Fid's own slide, so that no thin neck stands in the open slide."""
    ye = -FID_FRONT
    m = "bare" if tier == 1 else "shell"
    box((.0500, .0140, .0480), (0, .0000, 0), "graphite", bevel=.0010)
    cs = []
    if tier == 1:
        cs = [kit.rod((s * .0325, -.0100, .0030), (s * .0325, ye + .0120, .0030), .0090, m, seg=48) for s in (-1, 1)]
    elif tier == 2:
        cs = [capsule((s * .0290, -.0160, .0030), (s * .0290, ye + .0150, .0030), (s, 0, 0), .0078, .01, .0048, m) for s in (-1, 1)]
    else:
        cs = [parts_scupper_b.tri(q, .0040, m=m) for q in ([(-.0120, .0170), (-.0120, -.0165), (-.0400, .0170)], [(-.0200, -.0170), (-.0450, .0130), (-.0450, -.0170)])]
        cs.append(kit.box((.0480, FID_FRONT - .0200, .0490), (0, ye / 2, 0), m, bevel=0))
        turned([(.001, .0165), (ye - .001, .0165)], "titan", bevel=0)
    side(m, [(.0010, -.0295), (.0010, .0295), (ye + .0040, .0295), (ye, .0255), (ye, -.0255), (ye + .0040, -.0295)], .0580, cs, ch=.008, deep=.010, bevel=.0018)
    if tier == 2:
        box((.0500, FID_FRONT - .003, .0480), (0, ye / 2, 0), "graphite", bevel=0)
    box((.0100, FID_FRONT - .010, .0060), (0, ye / 2, .0310), "graphite" if tier > 1 else "gunmetal", bevel=.001)
    turned([(ye + .0020, .0245), (ye - .0040, .0245), (ye - .0055, .0230)], "graphite" if tier < 3 else "titan", bevel=.0006)  # a flange where the suppressor meets it
    pins([(-.0100, -.0225), (ye + .0100, -.0225)], .0288 if tier > 1 else .0263, .0026)
    onto(lambda: parts_bodkin.barrel_muffled(tier), ye - .0030, 0)


# ------------------------------------------------------------------------------------------------ the Halyard's and the Scupper's, longer
def scupper_short(tier, more):
    """The Scupper's fish mouth, pushed forward to the end of a fixed hand plate; between it and the nut a slotted jacket."""
    n = drawn()
    parts_scupper.barrel_short(tier)
    if tier == 1:
        since(n, lambda p: setattr(p, "y", p.y - more if p.y < -.1 else p.y))
        return
    for o in S.parts[S.current]["objs"][n:]:
        if max(v.co.y for v in o.data.vertices) < -.0255:
            o.data.transform(Matrix.Translation((0, -more, 0)))
    y0, y1 = -.0340, -.0300 - more + .0030
    turned([(-.0260, .0310), (y1 - .012, .0310)], "graphite" if tier == 2 else "gunmetal", bevel=0)
    turned([(-.0262, .0360), (-.0280, .0394), (y0 - .0010, .0394), (y0 - .0020, .0380)], "graphite" if tier == 2 else "titan", bevel=.0008)
    k = 3
    step = (y0 - y1 - .0100) / k
    if tier == 2:
        wins = [(TAU * i / 8 + math.pi / 8, y0 - .0070 - j * step, y0 - .0070 - (j + 1) * step + .0080, .0110, 0) for i in range(8) for j in range(k)]
    else:
        wins = [(TAU * i / 6 + math.pi / 6 * (j % 2), y0 - .0060 - j * step, y0 - .0060 - (j + 1) * step + .0010, .0170, math.radians(30) * (1 if j % 2 else -1)) for i in range(6) for j in range(k)]
        for j in range(12):                                 # cooling fins under the skeleton
            y = y0 - .0100 - j * (y0 - y1 - .0200) / 11
            turned([(y + .0012, .0300), (y + .0010, .0342), (y - .0010, .0342), (y - .0012, .0300)], "titan", bevel=0)
    parts_halyard.sleeve(y0, y1, .0385, .0035, "shell", wins, .0009, 64)


def onto(build, dy, dz):
    n = drawn()
    build()
    since(n, lambda p: (setattr(p, "y", p.y + dy), setattr(p, "z", p.z + dz)))


FACE = parts_scupper_b.FACE
PARTS, OF = {}, {}


def add(name, gun, fn):
    PARTS[name], OF[name] = fn, gun


for t_ in (1, 2, 3):
    add(f"kedge_barrel_short_{t_}", "kedge", lambda t=t_: kedge_short(t))
    add(f"bodkin_barrel_long_{t_}@fid", "fid", lambda t=t_: fid_long(t))
    add(f"bodkin_barrel_muffled_{t_}@fid", "fid", lambda t=t_: fid_muffled(t))
    add(f"halyard_barrel_long_{t_}@longshore", "longshore", lambda t=t_: parts_halyard.barrel_long(t, .210 if t == 1 else .170))
    add(f"scupper_barrel_short_{t_}@windlass", "windlass", lambda t=t_: scupper_short(t, .080 if t == 1 else .146))
    # the slot is at the back of the receiver, 40 mm up; the drawings have the Scupper's: its rear face at FACE, heights from the middle of the gun
    add(f"scupper_stock_heavy_{t_}@tube", "scupper", lambda t=t_: onto(lambda: parts_scupper_b.stock_heavy(t, True), -FACE, -.040))
    add(f"scupper_stock_folding_{t_}@tube", "scupper", lambda t=t_: onto(lambda: parts_scupper_b.stock_folding(t, True), -FACE, -.040))
GUN = "scupper"

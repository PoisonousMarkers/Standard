"""Scupper attachments: barrels and magazines."""
import bpy

from parts_kit import *  # noqa: F401,F403
from style_c import _slot

TAU = 2 * math.pi
R.LIB["pit"] = dict(col="#020202", rough=.95, rv=.0)          # bottom of a bore, black even with the light straight in
paint("casing", "#74756E", under="#74756E", rough=.42, wear=.1, dust=.3, streak=.1)      # plastic body of a shell
# room on the gun, seen from the barrel slot: receiver front y -.012, yoke top z -.040 (y -.067 to -.077), hand plate x +-.025, y -.065 to -.224, z -.046 to -.094
# seen from the magazine slot: yokes y -.082 to -.072 and .070 to .080, down to z -.066; receiver underside z .008; hand plate underside z -.042


# ------------------------------------------------------------------------------------------------ helpers
def horn(outer, inner, m, seg=72, cuts=(), bevel=.0008):
    """Closed bell: sections (y, half width, half height), outer from the back to the front, inner from the front to the back."""
    bm = bmesh.new()
    rings = [[bm.verts.new((rx * math.cos(TAU * k / seg), y, rz * math.sin(TAU * k / seg))) for k in range(seg)] for y, rx, rz in list(outer) + list(inner)]
    for a, b in zip(rings, rings[1:]):
        for k in range(seg):
            n = (k + 1) % seg
            bm.faces.new((a[k], a[n], b[n], b[k]))
    bm.faces.new(rings[0])
    bm.faces.new(rings[-1])
    ob = kit._finish(bm, m)
    return cut(ob, *cuts, bevel=bevel) if cuts else finish(ob, bevel)


def sector(c, r0, r1, a0, a1, w=.3, at=0.0, m="shell2", n=14):
    """Cutter through x: a piece of a ring round c = (y, z), from r0 to r1 and a0 to a1."""
    pts = [(c[0] + r1 * math.cos(a0 + (a1 - a0) * k / n), c[1] + r1 * math.sin(a0 + (a1 - a0) * k / n)) for k in range(n + 1)]
    pts += [(c[0] + r0 * math.cos(a1 + (a0 - a1) * k / n), c[1] + r0 * math.sin(a1 + (a0 - a1) * k / n)) for k in range(n + 1)]
    return kit.prism(pts, w, m, at=at, bevel=0)


def polar(c, r, a):
    return (c[0] + r * math.cos(a), c[1] + r * math.sin(a))


def xrod(y, z, r, x0, x1, m="graphite", seg=36, r2=None):
    return kit.rod((x0, y, z), (x1, y, z), r, m, r2=r2, seg=seg)


def head(x, y, z, r, s):
    """Back end of a fat shell looking out to side s: rim, groove, primer."""
    lathe([(r * .88, -.012), (r * .88, -.0032), (r, -.0024), (r, -.0006), (r * .95, 0), (r * .70, 0), (r * .66, -.0006), (r * .60, -.0006), (r * .56, 0), (r * .42, 0), (r * .38, -.0012), (0, -.0012)],
          (x, y, z), (s, 0, 0), "brass", seg=40)
    lathe([(r * .29, -.002), (r * .29, -.0008), (r * .25, -.0004), (r * .10, -.0004), (r * .05, -.0009), (0, -.0009)], (x, y, z), (s, 0, 0), "steel", seg=24)


def mouth(x, y, z, r, s):
    """Front end of a fat shell looking out to side s: the folded mouth of its case."""
    lathe([(r * .96, -.012), (r * .96, -.0022), (r * .86, 0), (r * .52, .0002), (r * .40, -.0018), (0, -.0018)], (x, y, z), (s, 0, 0), "hullcase", seg=40)
    for k in range(3):
        a = math.pi * k / 3
        t = V(0, math.cos(a), math.sin(a)) * r * .74
        c = V(x + s * .0001, y, z)
        beam(c - t, c + t, (.0008, .0008), (.0008, .0008), "bore", up=(1, 0, 0), bevel=0)


# ------------------------------------------------------------------------------------------------ barrels
def _vslot(x, y0, y1, w, m="titan"):
    return capsule(V(x, y0, 0), V(x * 1.12, y1, 0), V(0, 0, 1), w, .1, .1, m)


def spigot(m="gunmetal"):
    """What goes into the receiver: three locking lugs behind a plain seat, then the shoulder and the barrel nut."""
    turned([(.030, .0245), (.0285, .0262), (.018, .0262), (.018, .0235), (.010, .0235), (.010, .0300), (-.004, .0300)], m,
           cuts=[kit.rod((0, .04, 0), (0, .006, 0), .0150, m, seg=40)], bevel=.0008)
    for k in range(3):
        a = TAU * k / 3 + math.pi / 2
        u = V(math.cos(a), 0, math.sin(a))
        beam(u * .0262 + V(0, .0278, 0), u * .0262 + V(0, .0190, 0), (.0190, .0085), (.0190, .0085), m, up=u, bevel=.0010)
    disc((0, .0075, 0), (0, 1, 0), .0149, .001, "pit", bevel=0)
    turned([(-.0020, .0318), (-.0035, .0335), (-.0135, .0335), (-.0150, .0320)], m, bevel=.0008)


def nut(y0, y1, r, m):
    """Barrel nut with spanner notches."""
    turned([(y0, r - .0016), (y0 - .0016, r), (y1 + .0016, r), (y1, r - .0016)], m, cuts=around(12, y0 + .01, y1 - .01, r, .0052, .0022, m=m), bevel=.0006)


def saddle(tier):
    """Handguard that drops over the gun's own hand plate; two cross bolts go through the slots of that plate."""
    m = "bare" if tier == 1 else "graphite"
    if tier == 1:
        pts = [(-.0790, -.0350), (-.0790, -.0740), (-.0830, -.0780), (-.1890, -.0780), (-.1980, -.0700), (-.1980, -.0350)]
    else:                       # finger waves along the lower edge
        low = []
        for k in range(4):
            y = -.0880 - k * .0260
            low += [(y, -.0785), (y - .0065, -.0745), (y - .0130, -.0730), (y - .0195, -.0745)]
        pts = [(-.0790, -.0350), (-.0790, -.0720), (-.0830, -.0785)] + low + [(-.1920, -.0785), (-.2030, -.0700), (-.2110, -.0350)]
    cs = [kit.prism([(-.0600, -.0456), (-.2300, -.0515), (-.2300, -.1200), (-.0600, -.1200)], .0514, m, bevel=0)]
    if tier == 3:
        cs += [kit.prism(p, .2, m, bevel=0) for p in ([(-.0880, -.0520), (-.1200, -.0530), (-.1090, -.0660), (-.0880, -.0660)], [(-.1880, -.0545), (-.1980, -.0545), (-.1920, -.0670), (-.1840, -.0670)],
                                                       [(-.1300, -.0530), (-.1780, -.0540), (-.1640, -.0600), (-.1440, -.0600)])]
    side(m, pts, .068, cs, ch=.004, deep=.0035, bevel=.0012)
    for y in (-.1340, -.1740):
        rod((-.0300, y, -.0660), (.0300, y, -.0660), .0036, "steel", seg=20)
        for s in (-1, 1):
            disc((s * .0342, y, -.0660), (s, 0, 0), .0068, .0016, "gunmetal" if tier < 3 else "titan", bevel=.0005)
            screw((s * .0345, y, -.0660), (s, 0, 0), .0046, "anodized")


def barrel_choke(tier):
    """Long barrel with a variable choke. The scalloped ring drives the cone, the cone squeezes six fingers at the muzzle."""
    tip = -.364 if tier == 1 else -.394
    o = .014 if tier == 1 else 0.0              # the plain one is shorter all over
    spigot()
    nut(-.0150, -.0270, .0365, "anodized" if tier < 3 else "titan")
    saddle(tier)
    if tier == 1:
        turned([(-.026, .0290), (-.220, .0290)], "gunmetal", bevel=0)
        shield = kit.lathe([(.0285, 0), (.0340, 0), (.0340, .174), (.0285, .174), (.0285, 0)], (0, -.0310, 0), (0, -1, 0), "bare", seg=72)
        cut(shield, *slots(6, -.0560, -.0940, .031, .0090, .012, m="bare"), *slots(6, -.1160, -.1620, .031, .0090, .012, m="bare"), bevel=.0008)
        for y in (-.0420, -.1050, -.1730):       # clamps; the front two carry the handguard
            turned([(y + .0055, .0335), (y + .0045, .0356), (y - .0045, .0356), (y - .0055, .0335)], "bare", bevel=.0006)
            if y < -.05:
                box((.0480, .0110, .0160), (0, y, -.0335), "gunmetal", bevel=.0012)
                for q in (-1, 1):
                    screw((q * .0235, y, -.0325), (q, 0, 0), .0036, "steel")
        turned([(-.203, .0290), (-.2050, .0335), (-.2160, .0335), (-.2180, .0315)], "gunmetal")
    else:
        pts = [(-.0300, -.0370), (-.0300, .0320), (-.0420, .0440), (-.2090, .0440), (-.2190, .0340), (-.2190, -.0370)]
        cs = [kit.box((.0660, .3, .0650), (0, -.13, .0030), "shell", bevel=0)]
        if tier == 2:
            cs += [_slot(-.0760 - k * .0250, -.0170, -.0850 - k * .0250, .0230, .0095, m="shell") for k in range(5)]
        else:
            cs += [kit.prism([(a, .0265), (b, .0265), (b + .012, -.0205), (a + .012, -.0205)], .2, "shell", bevel=0) for a, b in ((-.0560, -.1180), (-.1290, -.1960))]
            cs += [capsule(V(0, -.0640, .044), V(0, -.1140, .044), V(0, 0, 1), .0200, .02, .02, "shell"), capsule(V(0, -.1370, .044), V(0, -.1870, .044), V(0, 0, 1), .0200, .02, .02, "shell")]
        side("shell", pts, .084, cs, ch=.011, deep=.012, bevel=.0028)
        for y in (-.0345, -.2150):               # plugs in both ends
            box((.0640, .0060, .0630), (0, y, .0030), "graphite", bevel=.0015)
        turned([(-.026, .0290), (-.240, .0290)], "polymer" if tier == 2 else "gunmetal", bevel=0)
        if tier == 3:
            for k in range(16):
                y = -.0480 - k * .0105
                turned([(y + .0018, .0285), (y + .0016, .0318), (y - .0016, .0318), (y - .0018, .0285)], "titan", bevel=0)
        pins([(-.0480, .0240), (-.0480, -.0230), (-.2040, .0240 if tier == 2 else .0300), (-.2070, -.0260)], .0415, .0036)
    # neck, scalloped ring, collar with the tier bands
    turned([(o - .219, .0320), (o - .2200, .0345), (o - .2300, .0345), (o - .2310, .0370), (o - .2370, .0370)], "gunmetal", bevel=.0006)
    ring_m = {1: "bare", 2: "anodized", 3: "titan"}[tier]
    if tier > 1:
        sc = []
        for k in range(12):
            u = V(math.cos(TAU * k / 12), 0, math.sin(TAU * k / 12)) * .0575
            sc.append(kit.rod(u + V(0, -.2430, 0), u + V(0, -.2900, 0), .0105, ring_m, seg=28))
    else:
        sc = around(16, o - .2440, o - .2780, .0505, .0045, .0022, m=ring_m)
    turned([(o - .2370, .0480), (o - .2390, .0505), (o - .2830, .0505), (o - .2850, .0480)], ring_m, cuts=sc, bevel=.0010, seg=96)
    turned([(o - .2850, .0425), (o - .2880, .0425), (o - .2885, .0455), (o - .2895, .0465), (o - .3140, .0465), (o - .3150, .0455)], "graphite" if tier > 1 else "bare", bevel=.0006)
    bands(tier, o - .2945, .0465)
    # spring detent that clicks into the scallops
    if tier > 1:
        e2 = V(-math.cos(TAU / 6), 0, math.sin(TAU / 6))
        for q in (-1, 1):
            u = V(q * e2.x, 0, e2.z)
            beam(u * .0350 + V(0, -.2205, 0), u * .0350 + V(0, -.2365, 0), (.0120, .0100), (.0090, .0100), "steel", up=u, bevel=.0010)
    # the cone
    e = tip + .027                   # where the cone ends
    if tier < 3:
        turned([(o - .3150, .0445), (o - .3165, .0460), (e + .0015, .0295), (e, .0280)], "bare" if tier == 1 else "shell", bevel=.0008, seg=96, bore=.0155, deep=.014)
    else:                             # skeleton cone over the fingers
        c = kit.lathe([(.0385, 0), (.0460, 0), (.0290, .052), (.0225, .052), (.0385, 0)], (0, -.3150, 0), (0, -1, 0), "titan", seg=96)
        cs = []
        for k in range(8):
            u = V(math.cos(TAU * (k + .5) / 8), 0, math.sin(TAU * (k + .5) / 8))
            cs.append(kit.beam(u * .040 + V(0, -.3225, 0), u * .026 + V(0, -.3590, 0), (.0215, .05), (.0120, .05), "titan", up=u, bevel=0))
        cut(c, *cs, bevel=.0010)
        turned([(-.3140, .0350), (-.3660, .0205)], "steel", cuts=around(6, -.3120, -.3700, .0350, .0028, .0200, start=math.pi / 6, m="steel"), bevel=.0005)
        turned([(-.3130, .0240), (-.3665, .0170)], "pit", bevel=0)
    # fingers and crown
    fm = {1: "gunmetal", 2: "graphite", 3: "titan"}[tier]
    if tier > 1:
        cs = around(6, e + .003, tip - .01, .0290, .0026, .0150, start=math.pi / 6, m=fm)
    else:
        cs = [kit.box((.02, .0130, .08), (q * .0355, tip + .0150, 0), fm, bevel=0) for q in (-1, 1)]
    turned([(e + .002, .0255), (e - .0010, .0255), (e - .0015, .0290), (e - .0030, .0302), (tip + .0030, .0302), (tip, .0285), (tip, .0235), (tip + .0050, .0175), (tip + .0050, .0)], fm, cuts=cs, bevel=.0008, bore=.0152, deep=.040)
    disc((0, tip + .036, 0), (0, 1, 0), .0151, .001, "pit", bevel=0)


def barrel_short(tier):
    """A stub with a fish mouth: open at both sides, so the shot spreads sideways."""
    tip = -.234 if tier == 1 else -.134
    spigot()
    nut(-.0150, -.0270, .0365, "anodized" if tier < 3 else "titan")
    if tier == 1:
        turned([(-.0260, .0300), (-.0280, .0330), (-.0480, .0330), (-.0500, .0310), (-.1680, .0310), (-.1700, .0330), (-.1880, .0330), (-.1890, .0310)], "bare", bevel=.0008, bore=.0142, deep=.030)
        bands(1, -.0380, .0330)
        cs = [kit.prism([(y - .1, z) for y, z in ((-.1500, .0290), (-.1128, .0062), (-.1108, .0046), (-.1098, .0024), (-.1095, 0), (-.1098, -.0024), (-.1108, -.0046), (-.1128, -.0062), (-.1500, -.0290))], .3, "bare", bevel=0)]     # the same open jaws as the other two
        turned([(-.1880, .0300), (-.1900, .0325), (-.2000, .0345), (-.2120, .0400), (-.2220, .0455), (tip + .001, .0455), (tip, .0445), (tip, .0385), (tip + .012, .0285), (tip + .024, .0190), (tip + .030, .0150), (tip + .030, 0)],
               "bare", cuts=cs, bevel=.0007, bore=.0140, deep=.07)
        disc((0, tip + .060, 0), (0, 1, 0), .0139, .001, "pit", bevel=0)
        return
    hw = METAL[tier]
    r = .0500
    flat = lambda z, m: kit.box((.2, .3, .1), (0, -.05, z - .05), m, bevel=0)  # noqa: E731
    # white guard ring, flat underneath where the gun's yoke is
    y0, y1 = -.0300, -.0790
    if tier == 2:
        cs = slots(12, -.0410, -.0680, r, .0080, .0120, 0, "shell")
    else:
        cs = [kit.beam(V(math.cos(a), 0, math.sin(a)) * .050 + V(0, -.0385, 0), V(math.cos(a), 0, math.sin(a)) * .050 + V(0, -.0705, 0), (.0290, .03), (.0290, .03), "shell", up=(math.cos(a), 0, math.sin(a)), bevel=0)
              for a in [math.pi / 2 + math.radians(44) * k for k in (-2, -1, 0, 1, 2)]]
    g = kit.lathe([(.0425, 0), (r - .0030, 0), (r, .0030), (r, y0 - y1 - .0030), (r - .0030, y0 - y1), (.0425, y0 - y1), (.0425, 0)], (0, y0, 0), (0, -1, 0), "shell", seg=96)
    cut(g, *cs, flat(-.0385, "shell"), bevel=.0011)
    turned([(-.0262, .0400), (-.0280, .0440), (-.0330, .0440), (-.0345, .0400)], "graphite", cuts=[flat(-.0382, "graphite")], bevel=.0010)
    turned([(-.0340, .0421 if tier == 2 else .0380), (-.0760, .0421 if tier == 2 else .0380)], "graphite" if tier == 2 else "gunmetal", bevel=0, bore=.0280, deep=.034, cuts=[flat(-.0382, "graphite")])
    if tier == 3:
        for k in range(5):
            y = -.0420 - k * .0062
            turned([(y + .0014, .0355), (y + .0012, .0405), (y - .0012, .0405), (y - .0014, .0355)], "titan", cuts=[flat(-.0380, "titan")], bevel=0)
    # neck with the tier bands
    turned([(-.0745, .0400), (-.0760, .0440), (-.0800, .0440), (-.0810, .0410), (-.1060, .0410)], "graphite", cuts=[kit.box((.2, .0106, .1), (0, -.0747, -.0885), "graphite", bevel=0)], bevel=.0008, bore=.0365, deep=.027)
    for k in range(tier):         # open rings, the bore runs through them
        lathe([(.0330, -.0017), (.0419, -.0017), (.0419, .0017), (.0330, .0017), (.0330, -.0017)], (0, -.0855 - k * .0075, 0), (0, -1, 0), "steel", seg=96, bevel=.0005)
    outer = [(-.0440, .0290, .0290), (-.1015, .0290, .0290), (-.1020, .0400, .0400), (-.1040, .0440, .0425), (-.1070, .0450, .0430), (-.1150, .0480, .0432), (-.1250, .0530, .0436), (-.1270, .0545, .0448), (-.1325, .0545, .0448), (tip, .0530, .0436)]
    inner = [(tip, .0490, .0400), (-.1250, .0450, .0372), (-.1160, .0405, .0350), (-.1080, .0345, .0310), (-.1010, .0250, .0235), (-.0960, .0170, .0168), (-.0940, .0145, .0145), (-.0480, .0145, .0145)]
    fish = [kit.prism([(-.1500, .0290), (-.1128, .0062), (-.1108, .0046), (-.1098, .0024), (-.1095, 0), (-.1098, -.0024), (-.1108, -.0046), (-.1128, -.0062), (-.1500, -.0290)], .3, hw, bevel=0)]
    if tier == 3:                 # slits through both lips
        fish += [_vslot(x, -.1125, -.1205, .0052) for x in (-.0240, 0, .0240)]
    horn(outer, inner, hw, cuts=fish)
    disc((0, -.0490, 0), (0, 1, 0), .0149, .001, "pit", bevel=0)


# ------------------------------------------------------------------------------------------------ magazines
B, BR = (-.0010, -.0680), .0690


def drums(front, fr, g=0.0, n=30):
    """Outline (y, z) round two drums, with a straight belly and the saddle for the front yoke; g: moved inward."""
    dy, dz = front[0] - B[0], front[1] - B[1]
    t = math.atan2(dz, dy) % TAU + math.acos((BR - fr) / math.hypot(dy, dz))        # lower tangent
    rb, rf = BR - g, fr - g
    out = [polar(B, rb, math.pi - (math.pi + TAU - t) * k / n) for k in range(n + 1)]
    wall = -.0838 - g
    e = math.acos((wall - front[0]) / rf)
    out += [polar(front, rf, t - (t - e) * k / n) for k in range(n + 1)]
    return out + [(wall, -.0678 - g), (B[0] - rb - .0002, -.0678 - g)]


def tower(z1=-.030, w=.058):
    """Neck between the yokes: feed lips with the next shell under them, and the steel pins that sit in the yokes."""
    side("graphite", [(-.0520, z1), (-.0520, .0010), (-.0480, .0050), (.0460, .0050), (.0500, .0010), (.0500, z1)], w, [capsule(V(0, -.0400, .005), V(0, .0400, .005), V(0, 0, 1), .0270, .02, .020)], ch=.003, deep=.003, bevel=.0010)
    rod((0, -.0440, -.0025), (0, .0360, -.0025), .0108, "casing", seg=36)
    lathe([(.0110, 0), (.0110, .012), (.0122, .0125), (.0122, .0145), (.0115, .0150), (0, .0150)], (0, .0340, -.0025), (0, 1, 0), "brass", seg=36)
    for s in (-1, 1):
        prism([(s * .0190, -.004), (s * .0190, .0070), (s * .0150, .0110), (s * .0085, .0112), (s * .0085, .0096), (s * .0140, .0090), (s * .0160, .0060), (s * .0160, -.004)], .044, "gunmetal", axis="y", at=.0080, bevel=.0005)


def yokepins(z=-.030):
    for y0, y1, y2 in ((.045, .0690, .0767), (-.045, -.0698, -.0785)):
        beam((0, y0, z), (0, y1, z), (.044, .040), (.036, .034), "graphite", bevel=.0014)
        d = 1 if y1 > 0 else -1
        lathe([(.0100, 0), (.0100, abs(y2 - y1) + .001), (.0085, abs(y2 - y1) + .003)], (0, y1 - d * .003, z), (0, d, 0), "steel", seg=32, bevel=0)


def latch():
    """Spring lever under the back yoke; squeeze it to let the magazine drop."""
    prism([(.0640, -.0690), (.0760, -.0690), (.0770, -.0730), (.0735, -.0980), (.0640, -.1120), (.0560, -.1120), (.0620, -.0900)], .030, "anodized", bevel=.0012)
    for k in range(4):
        z = -.0800 - k * .0055
        box((.0300, .0040, .0022), (0, .0752 - k * .0008, z), "polymer", bevel=.0005)


def magazine_large(tier):
    """Two drums in one case. The front yoke sits in the valley between them."""
    F, fr = ((-.1040, -.0980), .0455) if tier == 1 else ((-.1280, -.1050), .0620)
    core = "gunmetal" if tier == 1 else "graphite"
    skin = "bare" if tier == 1 else "shell2"
    drum = []                                               # centre, radius, radius of the ring of shells, shell radius, angles
    for c, r, n, a0 in ((B, BR, {1: 5, 2: 6, 3: 9}[tier], math.pi / 2), (F, fr, {1: 4, 2: 5, 3: 6}[tier], math.pi if tier == 3 else math.pi / 2)):
        small = tier == 1 and c is F
        drum.append((c, r, r - (.0205 if small else .0240), .0095 if small else .0122, [a0 + TAU * k / n for k in range(n)]))
    # the case, w wide
    cs = []
    if tier == 2:                                           # finger grooves round the front drum
        for k in range(5):
            y, z = polar(F, fr + .0060, math.pi + .30 - k * .24)
            cs.append(xrod(y, z, .0085, -.026, .026))
    if tier == 3:                                           # windows in the rim, the shells lie behind them
        for c, r, q, hr, an in drum:
            for a in an:
                u = V(0, math.cos(a), math.sin(a))
                out = V(0, *polar(c, r, a))
                if (c is F and abs((a - math.pi + math.pi) % TAU - math.pi) < 1.9) or (c is B and -2.2 < (a + math.pi) % TAU - math.pi < -.7):
                    cs.append(capsule(out + V(-.0240, 0, 0), out + V(.0240, 0, 0), u, .0170, .02, .0125))
                    y, z = polar(c, q + .0010, a)
                    rod((-.0330, y, z), (.0330, y, z), hr * .92, "casing", seg=32)
    side(core, drums(F, fr), .080, cs, ch=.004, deep=.004, bevel=.0012)
    tower()
    yokepins()
    latch()
    m = (B[0] + (F[0] - B[0]) * .53, B[1] + (F[1] - B[1]) * .53)
    for s in (-1, 1):
        cs = []
        for c, r, q, hr, an in drum:
            if tier < 3:
                cs.append([xrod(*polar(c, q, a), hr + .0012, s * .030, s * .090, skin) for a in an])
            else:                                           # open wheel with three spokes
                gap_ = [(TAU * k / 3 + .12 + math.pi / 6, TAU * (k + 1) / 3 - .12 + math.pi / 6) for k in range(3)]
                cs.append([sector(c, r - .0415, r - .0100, a, b, w=.060, at=s * .060) for a, b in gap_])
        copies = lambda k: [bpy.data.objects.new("o", o.data.copy()) for o in cs[k]]  # noqa: E731
        both = copies(0) + copies(1)
        for o in both:
            bpy.context.scene.collection.objects.link(o)
        side(skin, drums(F, fr, .0030), .018, both, ch=.0045, deep=.0045, bevel=.0014, at=s * .0490)
        for (c, r, q, hr, an), k in zip(drum, cs):
            d = kit.lathe([(r - .0085, 0), (r - .0085, .0040), (r - .0100, .0055), (0, .0055)], (s * .0560, *c), (s, 0, 0), skin, seg=96)
            cut(d, *k, bevel=.0010)
            if tier == 3:                                   # the rotor behind the spokes
                disc((s * .0425, *c), (1, 0, 0), r - .0088, .0060, "graphite", seg=72, bevel=.0006)
                lathe([(r - .0450, 0), (r - .0450, .0100), (r - .0470, .0120), (0, .0120)], (s * .0420, *c), (s, 0, 0), "titan", seg=48)
            for a in an:
                y, z = polar(c, q, a)
                (head if s < 0 else mouth)(s * (.0588 if tier < 3 else .0525), y, z, hr, s)
            h = .0150 if tier > 1 or c is B else .0125
            lathe([(h, 0), (h, .0030), (h - .0020, .0050), (0, .0050)], (s * .0600, *c), (s, 0, 0), "graphite" if tier < 3 else "titan", seg=48)
            hexbolt((s * .0645, *c), (s, 0, 0), .0066, "steel")
            for k2 in range(3):                             # screws that hold the cover
                a = TAU * k2 / 3 + math.pi / 6 if tier == 3 else an[0] + TAU * (k2 * 2 + 1) / (2 * len(an)) if len(an) == 6 else an[0] + math.pi / len(an) + TAU * k2 / len(an)
                if tier < 3:
                    screw((s * .0612, *polar(c, r - .0165, a)), (s, 0, 0), .0024, "gunmetal")
    m = (-.0600, -.1190) if tier == 1 else (m[0] + .0015, m[1] - .009)
    bars(tier, .0584, *m, step=(-.0085, 0), size=(.0150, .0044))


def slugnose(x, y, z, s, r=.0139):
    """Solid slug sitting in the mouth of its case: a blunt cone with a driving band and three milled flutes."""
    lathe([(r, -.010), (r, 0), (r * .96, .0006), (r * .84, .0006), (r * .84, -.004)], (x, y, z), (s, 0, 0), "brass", seg=48)
    d = kit.lathe([(r * .81, -.006), (r * .81, .0010), (r * .76, .0013), (r * .76, .0023), (r * .79, .0027), (r * .50, .0076), (0, .0076)], (x, y, z), (s, 0, 0), "bare", seg=60)
    cs = [xrod(y, z, r * .22, x + s * .0040, x + s * .02, "bare", seg=24)]
    for k in range(6):
        a = TAU * k / 6
        p, q = polar((y, z), r * .92, a), polar((y, z), r * .50, a)
        u = V(s, 0, 0)
        cs.append(capsule(V(x + s * .0022, *p), V(x + s * .0077, *q), u, .0028, .02, .0012, "bare"))
    cut(d, *cs, bevel=.0004)


def magazine_slug():
    """Four heavy slugs side by side in a flat box; a hook in front takes the front yoke."""
    out = [(.0675, -.0120), (.0675, -.0840), (-.1010, -.0840), (-.1030, -.0780), (-.1000, -.0460), (-.0850, -.0460), (-.0836, -.0676), (-.0686, -.0676), (-.0686, -.0120)]
    side("graphite", out, .070, ch=.003, deep=.003, bevel=.0012)
    tower(-.020)
    yokepins()
    prism([(.0600, -.0692), (.0752, -.0692), (.0765, -.0718), (.0745, -.0796), (.0600, -.0796)], .032, "anodized", bevel=.0010)     # latch under the back yoke
    for z in (-.0735, -.0765):
        box((.0320, .0036, .0016), (0, .0745 + (z + .0765) * .25, z), "polymer", bevel=.0004)
    ys = [.0467 - .0315 * k for k in range(4)]
    for s in (-1, 1):
        side("shell2", inset(out, .0025), .012, [xrod(y, -.0440, .0146, s * .02, s * .09, "shell2", seg=56) for y in ys] + [capsule(V(s * .0420, .0420, z), V(s * .0420, -.0440, z), V(s, 0, 0), .0038, .01, .0022, "shell2") for z in (-.0700,)], ch=.004, deep=.004, bevel=.0014, at=s * .0360)
        for y in ys:
            if s > 0:
                head(.0415, y, -.0440, .0139, s)
            else:
                slugnose(-.0385, y, -.0440, s)
        pins([(.0570, -.0703), (-.0925, -.0610), (-.0590, -.0703)], .0415, .0028)
    prism([(.0690, -.0800), (.0690, -.0880), (.0660, -.0905), (-.1000, -.0905), (-.1040, -.0860), (-.1040, -.0800)], .090, "rubber", bevel=.0020)


PARTS = {**{f"scupper_barrel_choke_{t}": (lambda t=t: barrel_choke(t)) for t in (1, 2, 3)},
         **{f"scupper_barrel_short_{t}": (lambda t=t: barrel_short(t)) for t in (1, 2, 3)},
         **{f"scupper_magazine_large_{t}": (lambda t=t: magazine_large(t)) for t in (1, 2, 3)},
         "scupper_magazine_slug": magazine_slug}
SLOT = {"barrel": (0, -.150, .052), "magazine": (0, -.145, 0)}      # Blender x, y, z on the gun
GUN = "scupper"

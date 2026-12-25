"""Magazines for the guns that came later: Donkey, Windlass, Sprat. OF says whose part each one is."""
import guns_c
from parts_bodkin import at, cartridge, column, mbars, mcap, sec
from parts_kit import *  # noqa: F401,F403
from parts_kit import _slot
from parts_scupper import sector


# ------------------------------------------------------------------------------------------------ Donkey
# Seen from the slot: receiver underside z .013, front grip from y -.103 forward, trigger guard behind y .090, feed tray at x .040 to .092, z .115.
def belt():
    """The rounds on their way from the box up into the tray, as on the standard box."""
    P = [V(.080, 0, .015), V(.092, 0, .045), V(.092, 0, .077), V(.080, 0, .103), V(.060, 0, .114), V(.040, 0, .115)]
    d = [0]
    for a, b in zip(P, P[1:]):
        d.append(d[-1] + (b - a).length)
    for i in range(9):
        t = d[-1] * i / 8
        j = max(k for k in range(len(d) - 1) if d[k] <= t + 1e-9)
        q = P[j].lerp(P[j + 1], (t - d[j]) / (d[j + 1] - d[j]))
        lathe([(.0058, 0), (.0058, .052), (.0036, .058), (.0036, .062)], (q.x, .033, q.z), (0, -1, 0), "brass", seg=18)
        lathe([(.0036, 0), (.0034, .008), (.0012, .020)], (q.x, -.029, q.z), (0, -1, 0), "copper", seg=18)
        for y in (.019, -.005):
            disc((q.x, y, q.z), (0, 1, 0), .0071, .010, "gunmetal", seg=20, bevel=.0008)


def throat(m):
    """What the box hangs on: a neck under the receiver and the mouth the belt runs out of."""
    box((.096, .120, .014), (.052, 0, .0110), m, bevel=.0026)
    for s in (-1, 1):
        box((.0060, .066, .0120), (.080 + s * .0125, .003, .0200), "gunmetal", bevel=.0010)


def latch(x, s, y, z0, z1):
    """Spring latch over the edge of the lid, on side s."""
    t = s * .0016
    box((.0036, .0200, z1 - z0), (x + t, y, (z0 + z1) / 2), "gunmetal", bevel=.0009)
    prism([(x + s * .0010, z0 + .0030), (x + s * .0010, z0 - .0060), (x + s * .0080, z0 - .0085), (x + s * .0088, z0 - .0068), (x + s * .0044, z0 + .0030)], .0170, "steel", axis="y", at=y, bevel=.0006)
    rod((x + s * .0030, y - .0112, z1 - .0030), (x + s * .0030, y + .0112, z1 - .0030), .0026, "steel", seg=16)


def donkey_magazine(tier):
    """Belt box. 1: a pressed steel can. 2: a deep box, its lower half a dark tub that is cut away towards the hands. 3: the same box as an open frame round the folded belt."""
    belt()
    if tier == 1:
        cx, w = .0520, .110
        throat("gunmetal")
        o = [(-.0750, .0000), (-.0750, -.1500), (-.0690, -.1560), (.0690, -.1560), (.0750, -.1500), (.0750, .0000)]
        cs = [_slot(-.0390, -.0340, -.0090, -.0340, .0180, w=.4, m="bare")]
        side("bare", o, w, cs, ch=.0050, deep=.0060, bevel=.0022, at=cx)
        box((w * .8, .056, .030), (cx, -.0240, -.0340), "glass", bevel=0)
        guns_c.ammo([(-.0390 + i * .0150, -.0340) for i in range(3)], .0062, w / 2 - .0030, cx)
        for s in (-1, 1):                                   # ribs pressed out of the sheet
            for y0, y1, z in ((-.0560, .0560, -.0720), (-.0560, .0560, -.1000), (-.0560, .0560, -.1280)):
                ob = capsule(V(cx + s * w / 2, y0, z), V(cx + s * w / 2, y1, z), (s, 0, 0), .0120, .0020, .0030, "bare")
                finish(ob, .0011)
        side("gunmetal", [(-.0790, -.0080), (-.0790, .0030), (-.0760, .0060), (.0760, .0060), (.0790, .0030), (.0790, -.0080)], w + .0080, ch=.0020, deep=.0030, bevel=.0010, at=cx)
        for y in (-.0520, .0520):                           # skids it stands on
            box((w - .012, .0160, .0060), (cx, y, -.1575), "rubber", bevel=.0014)
        for s in (-1, 1):
            latch(cx + s * (w / 2 + .0010), s, .0470, -.0200, .0010)
        bars_at(1, cx, w / 2 + .0002, .0230, -.0340)
        return
    cx, w = .0480, .120
    hw = METAL[tier]
    throat("graphite")
    o = [(-.0750, .0000), (-.0750, -.1480), (-.0500, -.1880), (.0550, -.1880), (.0800, -.1420), (.0800, .0000)]
    zt = -.1060                                             # the white shell ends here, the tub begins
    top = [(-.0750, .0000), (-.0750, zt), (.0800, zt), (.0800, .0000)]
    tub = [(-.0750, zt - .0024), (-.0750, -.1480), (-.0500, -.1880), (.0550, -.1880), (.0800, -.1420), (.0800, zt - .0024)]
    if tier == 2:
        cs = [_slot(-.0480, -.0400, .0480, -.0400, .0220, w=.4, m="shell2")]
        cs += [capsule((cx + s * w / 2, -.0400, z), (cx + s * w / 2, .0420, z), (s, 0, 0), .0040, .01, .0020, "shell2") for z in (-.0710, -.0800, -.0890) for s in (-1, 1)]
    else:                                                   # leaning windows between struts, the belt lies folded behind
        cs = [tri([(y - .0120, -.0940), (y + .0080, -.0940), (y + .0200, -.0150), (y, -.0150)], .0045, m="shell2") for y in (-.0520, -.0215, .0090, .0395)]
    side("shell2", top, w, cs, ch=.0060, deep=.0080, bevel=.0024, at=cx)
    if tier == 2:
        cs = [kit.box((.0090, .0060, .0460), (cx + s * w / 2, -.0220 + k * .0160, -.1470), "graphite", bevel=0) for k in range(4) for s in (-1, 1)]
    else:
        cs = [tri([(-.0600, -.1200), (-.0600, -.1440), (-.0430, -.1720), (-.0130, -.1200)], .0050, m=hw), tri([(-.0290, -.1760), (.0310, -.1760), (.0010, -.1270)], .0050, m=hw),
              tri([(.0150, -.1200), (.0650, -.1200), (.0650, -.1390), (.0460, -.1730)], .0050, m=hw)]
    side("graphite" if tier == 2 else hw, tub, w - .0040, cs, ch=.0070, deep=.0090, bevel=.0024, at=cx)
    side("graphite", inset(o, .0140), w - .0400 if tier == 3 else w - .0200, ch=.0010, deep=.0010, bevel=0, at=cx)         # what holds both together
    if tier == 2:
        for s in (-1, 1):                                   # frame round the window
            c0, c1 = V(cx + s * w / 2, -.0480, -.0400), V(cx + s * w / 2, .0480, -.0400)
            cut(capsule(c0, c1, (s, 0, 0), .0280, .0010, .0040, "graphite"), capsule(c0, c1, (s, 0, 0), .0200, .02, .02, "graphite"), bevel=.0007)
        guns_c.ammo([(-.0480 + i * .0137, -.0400) for i in range(8)], .0061, w / 2 - .0036, cx)
    else:
        for z, dy in ((-.0240, .0035), (-.0430, -.0035), (-.0620, .0035), (-.0810, -.0035), (-.1290, 0), (-.1480, .0035), (-.1670, 0)):
            n = 9 if z > -.14 else 8 if z > -.16 else 6
            guns_c.ammo([((i - (n - 1) / 2) * .0140 + dy + (.0030 if z > -.1 else 0), z) for i in range(n)], .0060, w / 2 - .0130, cx)
    side("graphite" if tier == 2 else hw, [(-.0790, -.0070), (-.0790, .0040), (-.0750, .0070), (.0800, .0070), (.0840, .0040), (.0840, -.0070)], w + .0060, ch=.0024, deep=.0036, bevel=.0010, at=cx)
    side("rubber", [(-.0480, -.1870), (-.0450, -.1930), (.0500, -.1930), (.0530, -.1870)], w - .0160, ch=.0016, deep=.0030, bevel=.0012, at=cx)
    for s in (-1, 1):
        for y in (-.0480, .0530):
            latch(cx + s * (w / 2 + .0006), s, y, -.0140, .0030) if y > 0 or tier == 2 else None
        for y, z in ((-.0650, zt + .0110), (.0700, zt + .0110)) + (((-.0650, -.0150),) if tier == 3 else ()):
            screw((cx + s * (w / 2 - .0002), y, z), (s, 0, 0), .0034, "gunmetal")
        for y, z in ((-.0650, -.1240), (.0690, -.1240)) if tier == 2 else ((-.0680, -.1140), (.0730, -.1140)):
            screw((cx + s * (w / 2 - .0022), y, z), (s, 0, 0), .0034, "gunmetal")
    bars_at(tier, cx, w / 2 - .0018, .0600, -.1230) if tier == 2 else bars_at(tier, cx, w / 2 + .0002, .0662, -.0560, turn=True)


def bars_at(tier, cx, x, y, z, turn=False):
    """bars() for a box that does not hang in the middle of the gun."""
    for k in range(tier):
        for s in (-1, 1):
            box((.0026, .0110 if turn else .0034, .0034 if turn else .0130), (cx + s * x, y - (0 if turn else k * .0075), z - (k * .0075 if turn else 0)), "shell" if tier == 1 else "anodized" if tier == 3 else "shell", bevel=.0006)


def tri(pts, r, w=.4, m="graphite"):
    """Cutter through x with rounded corners of radius r: pts are (y, z)."""
    out, n = [], len(pts)
    for i in range(n):
        a, b, c = V(*pts[i - 1], 0), V(*pts[i], 0), V(*pts[(i + 1) % n], 0)
        u, v = (a - b).normalized(), (c - b).normalized()
        h = math.acos(max(-1, min(1, u.dot(v)))) / 2
        q = b + (u + v).normalized() * r / math.sin(h)
        p0, p1 = b + u * r / math.tan(h) - q, b + v * r / math.tan(h) - q
        a0 = math.atan2(p0.y, p0.x)
        d = (math.atan2(p1.y, p1.x) - a0 + math.pi) % TAU - math.pi
        out += [(q.x + r * math.cos(a0 + d * k / 4), q.y + r * math.sin(a0 + d * k / 4)) for k in range(5)]
    return kit.prism(out, w, m, bevel=0)


# ------------------------------------------------------------------------------------------------ Windlass
# Seen from the slot: receiver underside z .005, the stop for the front hand from y -.137 forward, trigger guard behind y .130.
def saddle(w):
    side("graphite", [(.0630, .004), (-.0650, .004), (-.0710, -.0080), (-.0530, -.0290), (.0510, -.0290), (.0690, -.0080)], w, ch=.006, deep=.009, bevel=.0026)
    side("gunmetal", [(.0660, -.0060), (.0790, -.0100), (.0830, -.0230), (.0790, -.0250), (.0730, -.0160), (.0640, -.0140)], .0300, ch=.0012, deep=.0020, bevel=.0008)      # tab that lets it go


def shellhead(q, r, s, m="polymer"):
    """A shell behind its window: brass foot on the right, closed mouth on the left."""
    if s < 0:
        lathe([(r, -.010), (r, .0010), (r * .89, .0018), (r * .48, .0018), (r * .46, .0008), (0, .0008)], q, (-1, 0, 0), "brass", seg=28)
        disc(q - V(.0009, 0, 0), (-1, 0, 0), r * .38, .0008, "copper", seg=18, bevel=0)
    else:
        lathe([(r, -.010), (r, .0008), (r * .86, .0020), (r * .50, .0021), (r * .39, .0010), (0, .0010)], q, (1, 0, 0), "hullcase", seg=28)


def crank(c, x, hw):
    """The key that winds the follower spring, folded into the hub. On the right side only."""
    q = c - V(x, 0, 0)
    d = V(0, -math.sin(math.radians(35)), math.cos(math.radians(35)))
    lathe([(.0095, 0), (.0095, .0050), (.0080, .0062), (0, .0062)], q, (-1, 0, 0), "steel", seg=28)
    beam(q - V(.0036, 0, 0) - d * .010, q - V(.0036, 0, 0) + d * .0420, (.0150, .0044), (.0115, .0044), hw, up=(1, 0, 0), bevel=.0009)
    lathe([(.0068, 0), (.0080, .0016), (.0080, .0100), (.0068, .0116), (0, .0116)], q - V(.0050, 0, 0) + d * .0370, (-1, 0, 0), "polymer", seg=24)
    screw(q - V(.0062, 0, 0), (-1, 0, 0), .0038, "gunmetal")


def windlass_magazine(tier):
    """1: a deeper steel drum with a few witness holes. 2: two drums on one axle, a gripping rim, a winding key. 3: the same as spoked wheels, all shells to be seen."""
    hw = METAL[tier]
    if tier == 1:
        c, r, h = V(0, -.0010, -.1140), .1020, .0440
        saddle(.0980)
        d = kit.lathe([(r - .0090, -h), (r, -h + .0070), (r, h - .0070), (r - .0090, h)], c, (1, 0, 0), "bare", seg=80)
        an = [math.pi * (1.5 + .19 * k) for k in (-2, -1, 0, 1, 2)]
        qs = [c + V(0, math.cos(a), math.sin(a)) * .0780 for a in an]
        cs = [kit.rod(q - V(.06, 0, 0), q + V(.06, 0, 0), .0104, "bare", seg=28) for q in qs]
        cs += [kit.lathe([(.0360, 0), (.0360, .02)], c + V(s * (h - .0040), 0, 0), (s, 0, 0), "bare", seg=48) for s in (-1, 1)]
        for s in (-1, 1):                                   # beads pressed into the sheet
            for k in range(5):
                a = math.pi * (.5 + .25 * (k - 2))
                u = V(0, math.cos(a), math.sin(a))
                cs.append(capsule(c + u * .0500 + V(s * h, 0, 0), c + u * .0790 + V(s * h, 0, 0), (s, 0, 0), .0100, .01, .0020, "bare"))
        cut(d, *cs, bevel=.0018)
        for q in qs:
            rod(q - V(h - .0055, 0, 0), q + V(h - .0055, 0, 0), .0099, "polymer", seg=24)
            for s in (-1, 1):
                shellhead(q + V(s * (h - .0045), 0, 0), .0092, s)
        for s in (-1, 1):
            lathe([(.0340, 0), (.0340, .0060), (.0310, .0085), (.0130, .0085), (.0110, .0055), (0, .0055)], c + V(s * (h - .0050), 0, 0), (s, 0, 0), "gunmetal", seg=48)
            hexbolt(c + V(s * (h + .0005), 0, 0), (s, 0, 0), .0085, "steel")
        for x in (-.0200, .0200):                           # hoops
            lathe([(r - .002, -.0045), (r + .0016, -.0045), (r + .0016, .0045), (r - .002, .0045)], c + V(x, 0, 0), (1, 0, 0), "gunmetal", seg=80, bevel=.0007)
        bars_at(1, 0, .0492, .0360, -.0125)
        return
    c, r, x0, x1 = V(0, -.0010, -.1170), .1050, .0040, .0560
    saddle(.1160)
    ring_, an = .0800, [math.pi / 6 * i + math.pi / 12 for i in range(12)]
    rod(c - V(x1 - .012, 0, 0), c + V(x1 - .012, 0, 0), .0300, "graphite", seg=48)
    disc(c, (1, 0, 0), r - .0085, .0120, "graphite", seg=80, bevel=0)        # the wall between the two drums
    for s in (-1, 1):
        skin = kit.lathe([(r - .0030, 0), (r, .0030), (r, x1 - x0 - .0090), (r - .0090, x1 - x0)], c + V(s * x0, 0, 0), (s, 0, 0), "shell2", seg=96)
        cs = []
        for k in range(12):                                 # flats between the shells: fingers find a hold, and the outline is a winch wheel
            u = V(0, math.cos(k * math.pi / 6), math.sin(k * math.pi / 6))
            q = c + u * (r + .0130)
            cs.append(kit.rod(q, q + V(s * .08, 0, 0), .0195, "shell2", seg=36))
        if tier == 2:
            for a in an:
                q = c + V(0, math.cos(a), math.sin(a)) * ring_
                cs.append(kit.rod(q + V(s * .010, 0, 0), q + V(s * .08, 0, 0), .0103, "shell2", seg=28))
            cs.append(kit.lathe([(.0480, 0), (.0480, .02)], c + V(s * (x1 - .0040), 0, 0), (s, 0, 0), "shell2", seg=56))
        else:
            cs.append(kit.lathe([(r - .0190, 0), (r - .0190, .0420)], c + V(s * .0060, 0, 0), (s, 0, 0), "shell2", seg=72))       # hollow
            step = math.pi / 3
            cs += [sector((c.y, c.z), .0420, r - .0130, k * step + .085, (k + 1) * step - .085, w=.060, at=s * .0660) for k in range(6)]
            for a in an:                                    # windows in the rim, over every shell
                u = V(0, math.cos(a), math.sin(a))
                cs.append(capsule(c + u * r + V(s * .0170, 0, 0), c + u * r + V(s * .0370, 0, 0), u, .0150, .02, .0260, "shell2"))
        cut(skin, *cs, bevel=.0016)
        for a in an:
            q = c + V(0, math.cos(a), math.sin(a)) * ring_
            if tier == 2:
                rod(q + V(s * .015, 0, 0), q + V(s * (x1 - .0050), 0, 0), .0098, "polymer", seg=24)
                shellhead(q + V(s * (x1 - .0045), 0, 0), .0091, s)
            else:                                           # a whole shell: the case, and the end one sees
                q = c + V(0, math.cos(a), math.sin(a)) * (ring_ - .0050)
                rod(q + V(s * .0100, 0, 0), q + V(s * (x1 - .0100), 0, 0), .0098, "hullcase", seg=28)
                lathe([(.0100, -.0120), (.0104, -.0110), (.0104, .0012), (.0092, .0018), (.0050, .0018), (.0048, .0006), (0, .0006)] if s < 0 else [(.0098, 0), (.0084, .0020), (.0048, .0022), (.0036, .0008), (0, .0008)],
                      q + V(s * (x1 - .0100), 0, 0), (s, 0, 0), "brass" if s < 0 else "hullcase", seg=28)
        if tier == 3:                                       # rotor behind the spokes
            disc(c + V(s * .0290, 0, 0), (1, 0, 0), .0640, .0060, "titan", seg=60, bevel=.0008)
            ring_of(lambda p, ax: disc(p, ax, .0085, .0024, "gunmetal", bevel=0), c + V(s * .0325, 0, 0), (s, 0, 0), .0520, 6, math.pi / 6)
        h = x1 - .0050
        lathe([(.0460, 0), (.0460, .0045), (.0440, .0065), (.0220, .0065), (.0200, .0045), (0, .0045)] if tier == 2 else [(.0400, -.006), (.0400, .0070), (.0380, .0090), (.0220, .0090), (.0200, .0065), (0, .0065)],
              c + V(s * h, 0, 0), (s, 0, 0), "graphite" if tier == 2 else "titan", seg=56)
        ring_of(screw, c + V(s * (h + (.0062 if tier == 2 else .0088)), 0, 0), (s, 0, 0), .0330 if tier == 2 else .0300, 6, math.pi / 6, r=.0032)
    crank(c, x1 - .0008 if tier == 2 else x1 + .0012, "steel" if tier == 2 else "titan")
    hexbolt(c + V(x1 - .0002, 0, 0) if tier == 2 else c + V(x1 + .0012, 0, 0), (1, 0, 0), .0085, "steel")
    bars_at(tier, 0, .0582, .0360, -.0125)


# ------------------------------------------------------------------------------------------------ Sprat
def collar(m):
    hull([sec(.0050, .0200, .0290, .0055), sec(.0032, .0220, .0310, .006), sec(-.0060, .0220, .0310, .006), sec(-.0085, .0190, .0275, .005)], m, bevel=.0008)


def hrow(d, h0, h1, n):
    """Places for n round heads down the magazine, d behind its middle line."""
    return [tuple(at(d, h0 + (h1 - h0) * i / (n - 1)).yz) for i in range(n)]


def sprat_magazine(tier):
    """1: a longer plain stick. 2: below the grip it swells to twice the width and holds four columns. 3: the same as a cage."""
    hw = METAL[tier]
    column({1: "bare", 2: "parkerized", 3: "titan"}[tier], light=tier == 3)
    if tier == 1:
        collar("polymer")
        W, DD, hb = .0158, .0225, -.1820
        cs = [mcap((.0060, h), (.0060, h + .0001), .0066, m="bare") for h in [-.0400 - .0220 * i for i in range(6)]]
        cs += [capsule(at(-.0100, -.0330, s * W), at(-.0100, -.1600, s * W), (s, 0, 0), .0060, .01, .0014, "bare") for s in (-1, 1)]
        hull([sec(-.0070, W, DD, .0045), sec(hb, W, DD, .0045)], "bare", cuts=cs, bevel=.0009)
        for i in range(6):
            for s in (-1, 1):
                disc(at(.0060, -.0400 - .0220 * i, s * (W - .0016)), (1, 0, 0), .0040, .001, "brass", bevel=0)
        mbars(1, W, .0140, -.0220)
        hull([sec(hb + .0030, .0172, .0240, .005), sec(hb + .0015, .0190, .0258, .0055), sec(hb - .0060, .0190, .0258, .0055), sec(hb - .0080, .0172, .0240, .005)], "gunmetal", bevel=.0008)
        return
    collar("graphite" if tier == 2 else hw)
    W, DD, hb = .0265, .0262, -.2060
    body = [sec(-.0075, .0165, .0225, .0045), sec(-.0280, .0165, .0225, .0045), sec(-.0560, W, DD, .0065), sec(hb, W, DD, .0065)]
    if tier == 2:
        d0, w = (-.0075, .0085), .0112
        cs = [mcap((d, -.0680), (d, -.1640), w) for d in d0]
        cs += [capsule(at(-.0120, h, s * W), at(.0120, h, s * W), (s, 0, 0), .0034, .01, .0014, "shell2") for h in (-.1800, -.1890) for s in (-1, 1)]
        hull(body, "shell2", cuts=cs, bevel=.0012)
        hull([sec(-.060, W - .0075, DD - .0060, .003), sec(-.172, W - .0075, DD - .0060, .003)], "graphite", bevel=0)
        for i, d in enumerate(d0):                          # two rows of heads, half a round apart
            guns_c.ammo(hrow(d, -.0690 - i * .0045, -.1585 - i * .0045, 11), .0040, W - .0030)
        for s in (-1, 1):
            screw(at(0, -.0195, s * .0163), (s, 0, 0), .0019)
    else:
        cs = [hull([sec(-.0500, W - .0030, DD - .0030, .0050), sec(hb - .01, W - .0030, DD - .0030, .0050)], "shell2", bevel=0)]
        for i in range(5):                                  # leaning windows, a cage
            h = -.0715 - i * .0262
            cs.append(kit.prism([tuple(p.yz) for p in rnd([at(-.0185, h - .0055), at(.0185, h + .0065), at(.0185, h - .0125), at(-.0185, h - .0245)], .0038)], .2, "shell2", bevel=0))
        for i in range(3):                                  # and through the front edge
            h = -.0840 - i * .0393
            cs.append(kit.beam(at(-.05, h), at(-.0205, h), (.0220, .0240), (.0220, .0240), "shell2", bevel=0))
        hull(body, "shell2", cuts=cs, bevel=.0009)
        for i in range(25):
            for x in (-1, 1):
                cartridge(at(0, -.0640 - i * .0054, x * (.0125 + (.0052 if i % 2 else -.0020))), (0, -1, -.125), .0050, .0400)
        hull([sec(-.058, .0040, .0225, .002), sec(hb, .0040, .0225, .002)], "polymer", bevel=0)
        for s in (-1, 1):
            screw(at(0, -.0195, s * .0163), (s, 0, 0), .0019)
    mbars(tier, .0163, -.0140 if tier == 2 else -.0150, -.0190, step=.0052, size=(.0026, .0090))
    if tier == 2:
        hull([sec(hb + .0030, W + .0005, DD + .0015, .0065), sec(hb + .0010, W + .0025, DD + .0035, .007), sec(hb - .0055, W + .0025, DD + .0035, .007)], "graphite", bevel=.0009)
        hull([sec(hb - .0050, W + .0008, DD + .0020, .007), sec(hb - .0135, W + .0008, DD + .0020, .007), sec(hb - .0165, W - .0020, DD - .0010, .006)], "rubber", bevel=.0012)
        for s in (-1, 1):
            for d in (-.0170, .0170):
                screw(at(d, hb - .0025, s * (W + .0022)), (s, 0, 0), .0017)
    else:
        hull([sec(hb + .0030, W + .0005, DD + .0015, .0065), sec(hb + .0010, W + .0025, DD + .0035, .007), sec(hb - .0140, W + .0025, DD + .0035, .007), sec(hb - .0165, W, DD + .0010, .006)], "titan",
             cuts=[mcap((-.0155, hb - .0078), (.0155, hb - .0078), .0082, m="titan")], bevel=.0009)


def rnd(P, r):
    """Points round a four-cornered outline in the plane of y and z, its corners of radius r."""
    out = []
    for i, p in enumerate(P):
        a, b = (P[i - 1] - p).normalized(), (P[(i + 1) % 4] - p).normalized()
        h = a.angle(b) / 2
        c = p + (a + b).normalized() * r / math.sin(h)
        u, v = p + a * r / math.tan(h) - c, p + b * r / math.tan(h) - c
        out += [c + u.normalized().slerp(v.normalized(), k / 4) * r for k in range(5)]
    return out


PARTS, OF = {}, {}
for n_, g_, f_ in (("donkey_magazine_large", "donkey", donkey_magazine), ("windlass_magazine_large", "windlass", windlass_magazine), ("sprat_magazine_long", "sprat", sprat_magazine)):
    for t_ in (1, 2, 3):
        PARTS[f"{n_}_{t_}"], OF[f"{n_}_{t_}"] = (lambda t=t_, f=f_: f(t)), g_
GUN = "donkey"

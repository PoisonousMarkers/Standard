"""Bodkin attachments: long match barrel, small suppressor, long magazine, breaker magazine. A pistol, so everything is fine: screws of 3 mm, seams of 1 mm."""
from parts_kit import *  # noqa: F401,F403
from style_c import _slot

BORE_R = .0058


# ------------------------------------------------------------------------------------------------ barrels
def seat(front=0.0, back=.026, m="gunmetal"):
    """Bodkin barrel seat: 12.5 mm radius plug with a lead-in, two locking grooves."""
    turned([(back - .0135, 0), (back - .0135, BORE_R), (back - .0030, BORE_R), (back - .0004, BORE_R + .0026), (back, BORE_R + .0032), (back, .0108), (back - .0016, .0125), (.0175, .0125), (.0175, .0114), (.0150, .0114),
            (.0150, .0125), (.0085, .0125), (.0085, .0114), (.0060, .0114), (.0060, .0125), (front, .0125)], m, cuts=around(3, back + .01, .0182, .0125, .0110, .0016, math.pi / 6, m=m), bevel=.0004)
    disc((0, back - .0130, 0), (0, 1, 0), BORE_R + .0002, .001, "bore", bevel=0)


def oct8(y, w, top, bot, ct, cb):
    """Eight-cornered section across the bore: half width w, from bot to top, corners cut by ct and cb."""
    return [(-w + cb, y, bot), (w - cb, y, bot), (w, y, bot + cb), (w, y, top - ct), (w - ct, y, top), (-w + ct, y, top), (-w, y, top - ct), (-w, y, bot + cb)]


def block(m, secs, cuts=(), bevel=.0008):
    return hull([oct8(*s) for s in secs], m, bevel=bevel, cuts=cuts)


def hole(y0, y1, r, m="shell", seg=40):
    return kit.rod((0, y0, 0), (0, y1, 0), r, m, seg=seg)


def across(y, z0, z1, w, lean=0.0, m="shell", x=.05):
    """Round-ended slot through both sides, standing up from z0 to z1 (its outer ends)."""
    return capsule((0, y + lean * (z0 + w / 2), z0 + w / 2), (0, y + lean * (z1 - w / 2), z1 - w / 2), (1, 0, 0), w, x, x, m)


def along(y0, y1, z, w, m="shell", x=.05):
    return capsule((0, y0 - w / 2, z), (0, y1 + w / 2, z), (1, 0, 0), w, x, x, m)


def sides(fn, pts, x, **kw):
    for y, z in pts:
        for s in (-1, 1):
            fn((s * x, y, z), (s, 0, 0), **kw)


def lane(y0, y1, z, w, x, d, m="shell"):
    """Shallow milled lane on both sides."""
    return [capsule((s * x, y0 - w / 2, z), (s * x, y1 + w / 2, z), (s, 0, 0), w, .01, d, m) for s in (-1, 1)]


def crown(tip, r=.0104, d=.0030, m="graphite"):
    """Cutter: dish round the muzzle."""
    return kit.rod((0, tip - .002, 0), (0, tip + d, 0), r + .002, m, r2=r - d * .7, seg=48)


def barrel_long(tier):
    """Compensated match barrel with a weight under it."""
    hw = METAL[tier]
    seat(-.001)
    if tier == 1:
        tip = -.101
        # one bar of steel: heavy barrel, flats for a wrench, a clamped weight, three plain ports
        turned([(-.0004, .0150), (-.0014, .0160), (-.0085, .0160), (-.0095, .0150)], "gunmetal", cuts=[bit((.02, .012, .05), (s * .0238, -.0045, 0), "gunmetal") for s in (-1, 1)], bevel=.0005)
        turned([(-.009, .0122), (tip + .034, .0122)], "bare", bevel=0)
        bands(1, -.0165, .0122, w=.0026)
        ports = [across(tip + .0245 - i * .0070, -.0062, .0062, .0036, m="bare") for i in range(3)]
        turned([(tip + .036, .0122), (tip + .032, .0160), (tip + .0012, .0160), (tip, .0148)], "bare", cuts=[*ports, hole(tip + .034, tip - .01, BORE_R, "bare"), crown(tip, .0088, .0022, "bare")], bevel=.0005)
        disc((0, tip + .0335, 0), (0, 1, 0), BORE_R + .0004, .001, "bore", bevel=0)
        side("bare", [(-.024, -.008), (-.024, -.0190), (-.0265, -.0215), (tip + .043, -.0215), (tip + .037, -.0165), (tip + .037, -.008)], .0150, [bit((.05, .0040, .0044), (0, -.0335 - i * .0080, -.0215), "bare") for i in range(3)] + lane(-.024, tip + .040, -.0135, .0024, .0075, .0010, "bare"), ch=.0012, deep=.0014, bevel=.0005)
        sides(screw, [(-.0275, -.0172), (tip + .0465, -.0172)], .0073, r=.0014)
        return
    tip = -.146
    # flange that stops on the gun, collar with the tier bands
    turned([(-.0004, .0150), (-.0014, .0164), (-.0062, .0164), (-.0070, .0152)], "anodized" if tier == 2 else hw, cuts=around(24, .005, -.012, .0164, .0014, .0007), bevel=.0004)
    turned([(-.006, .0145), (-.034, .0145)], "graphite", bevel=0)
    bands(tier, -.0125, .0145, step=.0056, w=.0026)
    if tier == 2:
        turned([(-.030, .0118), (-.100, .0118)], "graphite", bevel=0)
    else:
        turned([(-.030, .0122), (-.0970, .0122), (-.0980, .0135), (-.1005, .0135)], hw, cuts=slots(10, -.0345, -.0945, .0122, .0040, .0016, math.pi / 10, hw), bevel=.0004)
    a, b, c = -.0310, (-.0985 if tier == 2 else -.0850), -.0995      # tier 3: shorter shroud, the fluted barrel shows before the compensator
    # shroud over the barrel
    if tier == 2:
        cs = lane(-.0410, -.0885, .0018, .0062, .0160, .0013)
    else:
        cs = [along(-.0385, -.0560, .0020, .0110), along(-.0620, -.0795, .0020, .0110), hole(a + .01, b - .01, .0128)]
    cs.append(capsule((0, a - .011, .0175), (0, b + .011, .0175), (0, 0, 1), .0070, .01, .0010, "shell"))
    block("shell", [(a, .0145, .0160, -.0085, .0075, .0030), (a - .0015, .0160, .0175, -.0100, .0080, .0035), (b + .0004, .0160, .0175, -.0100, .0080, .0035)], cs)
    sides(screw, [(-.0362, .0018), (-.0933, .0018)] if tier == 2 else [(-.0348, .0020), (-.0590, .0020), (-.0826, .0020)], .0159, r=.0016)
    # weight on a rail under the shroud
    w = [(-.0330, -.0090), (-.0330, -.0195), (-.0370, -.0235), (-.0890, -.0235), (-.0985, -.0160), (-.0985, -.0090)]
    cs = []
    if tier == 3:
        cs = [_slot(-.0455 - i * .0135, -.0125, -.0490 - i * .0135, -.0165, .0052, m="titan") for i in range(3)] + [bit((.05, .0042, .0032), (0, -.0475 - i * .0090, -.0235), "titan") for i in range(4)]
    else:
        cs = lane(-.0345, -.0960, -.0135, .0026, .0095, .0012, "graphite") + [bit((.05, .0042, .0044), (0, -.0475 - i * .0090, -.0235), "graphite") for i in range(4)]
    side(hw if tier == 3 else "graphite", w, .0190, cs, ch=.0016, deep=.0018, bevel=.0007)
    sides(screw, [(-.0385, -.0165), (-.0905, -.0150)], .0092, r=.0020)
    # compensator: ceramic jacket, metal core with the baffles
    ys = [-.1085, -.1185, -.1285]
    pw = .0060 if tier == 2 else .0072
    cs = [across(y, -.0095, .0095, pw, -.22) for y in ys] + [hole(c + .01, tip - .01, .0100)]
    if tier == 3:
        cs += [capsule((-.0048, y - .0032, .012), (.0048, y - .0032, .012), (0, 0, 1), .0050, .02, .004, "shell") for y in ys]
    block("shell", [(c, .0165, .0165, -.0160, .0075, .0075), (c - .0014, .0180, .0180, -.0175, .0082, .0082), (tip + .0085, .0180, .0180, -.0175, .0082, .0082)], cs)
    disc((0, c - .0030, 0), (0, 1, 0), BORE_R + .0004, .001, "bore", bevel=0)
    ci = [across(y, -.0070, .0070, pw - .0026, -.22, hw) for y in ys] + [hole(c - .002, tip - .01, BORE_R, hw)]
    block(hw, [(c + .003, .0152, .0152, -.0147, .0070, .0070), (tip + .0070, .0152, .0152, -.0147, .0070, .0070)], ci, bevel=.0004)
    block(hw, [(tip + .0078, .0178, .0178, -.0173, .0082, .0082), (tip + .0035, .0178, .0178, -.0173, .0082, .0082), (tip, .0145, .0145, -.0142, .0068, .0068)],
          [hole(tip + .02, tip - .01, BORE_R, hw), crown(tip, m=hw)], bevel=.0006)


def barrel_muffled(tier):
    """Little sister of the Halyard's suppressor: six lanes, not eight, a short booster housing behind a long body."""
    tip = -.126 if tier == 1 else -.196
    seat(-.001)
    turned([(-.0004, .0145), (-.0014, .0155), (-.0045, .0155), (-.0052, .0145)], "gunmetal", bevel=.0005)
    knurl(-.0050, -.0125, .0188, "anodized" if tier < 3 else "titan", 34)
    if tier == 1:
        turned([(-.0125, .0165), (-.0145, .0165), (-.0200, .0235), (-.0215, .0245)], "bare", bevel=.0005)
        r = .0245
        turned([(-.0210, r), (-.0345, r), (-.0352, r - .0010)], "bare", bevel=.0004)
        q, pts = .0264, [(-.0350, .0254), (-.0360, .0264)]          # eight-sided body, so that nobody takes it for the rifle's
        for y in (-.0590, -.0850):
            pts += [(y + .0005, q), (y + .0005, q - .0008), (y - .0005, q - .0008), (y - .0005, q)]
        turned(pts + [(tip + .0145, q), (tip + .0137, q - .001)], "bare", bevel=.0004, seg=8, turn=math.pi / 8)
        bands(1, -.0290, r, w=.0028)
        turned([(tip + .0135, r - .0014), (tip + .0125, r + .0003), (tip + .0030, r + .0003), (tip, r - .0030)], "bare", cuts=around(6, tip + .0105, tip + .0050, r + .0003, .0085, .0016, m="bare") + [crown(tip, .0100, .0018, "bare")], bevel=.0005, bore=BORE_R, deep=.02)
        disc(V(0, tip + .0195, 0), (0, 1, 0), BORE_R, .001, "bore", bevel=0)
        return
    core = METAL[tier]
    turned([(-.0125, .0165), (-.0145, .0165), (-.0195, .0240), (-.0205, .0250), (-.0370, .0250), (-.0376, .0240)], "graphite", bevel=.0005)
    bands(tier, -.0240, .0250, step=.0050, w=.0024)
    r = .0264
    fl = r * math.cos(math.pi / 8)                      # the flats stand here
    turned([(-.037, .0225), (tip + .014, .0225)] if tier == 2 else [(-.037, .0218), (tip + .014, .0218)], "graphite" if tier == 2 else "gunmetal", bevel=0)
    y1, y2, y3, y4 = -.0382, -.0640, -.0662, tip + .0178
    turned([(y1, r - .0010), (y1 - .0010, r), (y2 + .0010, r), (y2, r - .0010)], "shell", bevel=.0006, seg=8, turn=math.pi / 8)
    turned([(y2 - .0004, .0238), (y3 + .0004, .0238)], "steel" if tier == 3 else "gunmetal", bevel=0)
    if tier == 2:
        cs = slots(8, y3 - .0100, y4 + .0100, fl, .0060, .0012, 0, "shell")
    else:
        m = (y3 + y4) / 2
        cs = slots(8, y3 - .0085, m + .0030, fl, .0112, .0100, 0, "shell") + slots(8, m - .0030, y4 + .0085, fl, .0112, .0100, 0, "shell")
        cs.append(hole(y3 + .01, y4 - .01, .0228))
    turned([(y3, r - .0010), (y3 - .0010, r), (y4 + .0010, r), (y4, r - .0010)], "shell", cuts=cs, bevel=.0006, seg=8, turn=math.pi / 8)
    if tier == 3:                    # cone baffles behind the windows
        for i in range(10):
            y = y3 - .0100 - i * .0100
            if y > y4 + .004:
                turned([(y + .0016, .0210), (y + .0012, .0232), (y - .0012, .0232), (y - .0016, .0210)], "titan", bevel=0)
    cs = around(6, tip + .0095, tip - .02, .0260, .0070, .0026, m=core)
    turned([(tip + .0182, .0245), (tip + .0172, .0262), (tip + .0045, .0262), (tip, .0225), (tip, .0168), (tip + .0036, .0135), (tip + .0036, .0)], core, cuts=cs, bevel=.0006, bore=BORE_R, deep=.024)
    disc(V(0, tip + .0235, 0), (0, 1, 0), BORE_R, .001, "bore", bevel=0)
    ring_of(screw, V(0, tip + .0036, 0), (0, -1, 0), .0100, 3, math.pi / 2, r=.0014)
    for y, n, a in ((y2 + .0055, 3, math.pi / 6), (y4 + .0050, 3, math.pi / 6)):
        for k in range(8):
            u = V(math.cos(math.pi / 4 * k), 0, math.sin(math.pi / 4 * k))
            screw(V(0, y, 0) + u * (fl - .0002), u, .0015, "gunmetal")


# ------------------------------------------------------------------------------------------------ magazines
LEAN, SLOPE = -.26, .125       # the grip leans back going up...; its lower edge rises to the back


def at(d, h, x=0.0, s=SLOPE):
    """Point in the leaning magazine: d behind its middle line, h up along it."""
    return V(x, d + LEAN * h, h + s * d)


def sec(h, w, d, cf, cb=None, s=SLOPE, dd=0.0):
    cb = cf if cb is None else cb
    return [at(dd + b, h, a, s) for a, b in ((-w + cf, -d), (w - cf, -d), (w, -d + cf), (w, d - cb), (w - cb, d), (-w + cb, d), (-w, d - cb), (-w, -d + cf))]


def mcap(a, b, w, x=.05, m="shell2", up=None):
    """Slot through both sides from a to b, (d, h) of the centres of its ends."""
    return capsule(at(*a), at(*b), (1, 0, 0), w, x, x if up is None else up, m)


def cartridge(c, n, r, L, tip="gunmetal", ap=False):
    """Round lying along n, c the middle: rim, groove, case, bullet."""
    n = V(*n).normalized()
    k = .62 if not ap else .60
    p = [(r * .55, -.5 * L + r * .10), (r * .60, -.5 * L), (r * .93, -.5 * L), (r, -.5 * L + r * .08), (r, -.5 * L + r * .26), (r * .84, -.5 * L + r * .34), (r * .84, -.5 * L + r * .52), (r, -.5 * L + r * .78),
         (r, -.5 * L + L * k), (r * .90, -.5 * L + L * k + r * .06)]
    lathe(p, c, n, "brass", seg=32)
    z = -.5 * L + L * k
    H = L * (1 - k)
    prof = [(r * .88, z - r * .2)] + [(r * .88 * math.cos(math.radians(t)) ** (.62 if not ap else .9), z + H * (.12 + .88 * math.sin(math.radians(t)))) for t in ((0, 15, 30, 45, 58, 70, 80) if not ap else (0, 15, 30, 45, 60, 72))]
    lathe(prof + [(0, z + H)], c, n, tip, seg=32)


def column(m="parkerized", ap=False, light=False):
    """Tube inside the grip: steel box, narrowing to the feed lips, follower and top round."""
    s0 = -.02
    w = .0128
    hs = [.0110 + i * .0098 for i in range(4)]
    c, n = at(.0005, .0742, s=s0), (0, -1, .03)
    N = V(*n).normalized()
    cs = [mcap((.0120, h), (.0120, h + .0001), .0042, m=m) for h in hs]
    cs += [hull([sec(.052, .0072, .0185, .002, s=s0), sec(.0745, .0072, .0185, .002, s=s0)], m, bevel=0),
           hull([sec(.070, .0043, .0185, .001, s=s0), sec(.095, .0043, .0185, .001, s=s0)], m, bevel=0),
           kit.rod(c + N * .05, c - N * .0185, .0054, m, seg=36),
           kit.beam(at(-.030, .0765, s=s0), at(-.0085, .0765, s=s0), (.06, .0190), (.06, .0190), m, bevel=0),       # open in front of the lips
           kit.beam(at(.0160, .0785, s=s0), at(.030, .0785, s=s0), (.0078, .0110), (.0078, .0110), m, bevel=0)]       # room for the extractor
    if light:
        cs += [mcap((-.0085, .0140), (-.0085, .0245), .0090, m=m), mcap((-.0085, .0355), (-.0085, .0400), .0090, m=m), hull([sec(.004, .0112, .0185, .002), sec(.056, .0072, .0185, .002, s=s0)], m, bevel=0)]
    else:                            # pressed stiffening rib
        for s in (-1, 1):
            cs.append(capsule(at(-.0060, .0120, s * w), at(-.0060, .0400, s * w), (s, 0, 0), .0066, .01, .0007, m))
    hull([sec(-.002, w, .0205, .0045, .0020), sec(.0440, w, .0205, .0045, .0020, s=s0), sec(.0590, .0092, .0205, .0036, .0020, s=s0), sec(.0722, .0092, .0205, .0036, .0020, s=s0),
          sec(.0750, .0086, .0205, .0030, .0018, s=s0), sec(.0766, .0074, .0205, .0024, .0016, s=s0), sec(.0775, .0056, .0205, .0016, .0014, s=s0)], m, cuts=cs, bevel=.0004)
    if light:
        for i in range(8):
            cartridge(at(0, .0080 + i * .0052, (1 if i % 2 else -1) * .0052), (0, -1, 0), .0050, .0340)
    else:
        for h in hs:
            for sx in (-1, 1):
                disc(at(.0120, h, sx * (w - .0014)), (1, 0, 0), .0028, .001, "brass", bevel=0)
    hull([sec(.054, .0068, .0182, .002, s=s0), sec(.0668, .0068, .0182, .002, s=s0)], "polymer", bevel=.0008)
    cartridge(c, n, .0050, .0350, "steel" if ap else "gunmetal", ap)


def mbars(tier, x, d, h, step=.0062, size=(.0030, .0100)):
    """Tier bars, leaning with the magazine."""
    for k in range(tier):
        for s in (-1, 1):
            p, q = at(d + k * step, h - size[1] / 2, s * x), at(d + k * step, h + size[1] / 2, s * x)
            kitbar(p, q, size[0], .0028, "shell" if tier == 1 else "anodized")


def kitbar(p, q, w, t, m="steel"):
    beam(p, q, (t, w), (t, w), m, up=(0, 1, 0), bevel=.0005)


def magazine_long(tier):
    """Leaning column under the grip."""
    hw = METAL[tier]
    column({1: "bare", 2: "parkerized", 3: "titan"}[tier], light=tier == 3)
    if tier == 1:
        hull([sec(.0018, .0185, .0262, .005), sec(-.0010, .0200, .0280, .0055), sec(-.0060, .0200, .0280, .0055), sec(-.0080, .0180, .0260, .005)], "polymer", bevel=.0008)
        cs = [mcap((.0100, h), (.0100, h + .0001), .0058, m="bare") for h in (-.0210, -.0330)]
        hull([sec(-.007, .0150, .0230, .0045), sec(-.054, .0150, .0230, .0045)], "bare", cuts=cs, bevel=.0008)
        for h in (-.0210, -.0330):
            for s in (-1, 1):
                disc(at(.0100, h, s * .0138), (1, 0, 0), .0036, .001, "brass", bevel=0)
        mbars(1, .0150, -.0130, -.0175)
        hull([sec(-.0510, .0165, .0250, .005), sec(-.0525, .0180, .0265, .0055), sec(-.0590, .0180, .0265, .0055), sec(-.0605, .0165, .0250, .005)], "gunmetal", bevel=.0006)
        return
    hull([sec(.0018, .0185, .0272, .005), sec(-.0010, .0200, .0290, .0055), sec(-.0080, .0200, .0290, .0055), sec(-.0105, .0175, .0265, .005)], hw if tier == 3 else "graphite", bevel=.0008)
    W, DD = .0175, .0255
    hs = [-.0220, -.0335, -.0450, -.0565]
    if tier == 2:
        cs = [mcap((.0110, h), (.0110, h + .0001), .0066) for h in hs]
        hull([sec(-.0112, W - .0010, DD - .0010, .0050), sec(-.0122, W, DD, .0055), sec(-.0672, W, DD, .0055)], "shell2", cuts=cs, bevel=.0008)
        for h in hs:
            for s in (-1, 1):
                disc(at(.0110, h, s * (W - .0016)), (1, 0, 0), .0042, .001, "brass", bevel=0)
    else:
        cs = [mcap((-.0090, -.0375), (-.0090, -.0560), .0150), mcap((.0110, -.0220), (.0110, -.0560), .0080),
              hull([sec(.01, W - .0022, DD - .0022, .0050), sec(-.09, W - .0022, DD - .0022, .0050)], "shell2", bevel=0)]
        hull([sec(-.0112, W - .0010, DD - .0010, .0050), sec(-.0122, W, DD, .0055), sec(-.0672, W, DD, .0055)], "shell2", cuts=cs, bevel=.0008)
        for i in range(10):
            cartridge(at(0, -.0150 - i * .0054, (1 if i % 2 else -1) * .0062), (0, -1, -.125), .0052, .040)
        hull([sec(-.011, .003, .0225, .002), sec(-.068, .003, .0225, .002)], "polymer", bevel=0)
    mbars(tier, W, -.0165, -.0205)
    if tier == 2:
        hull([sec(-.0670, .0190, .0280, .0055), sec(-.0685, .0205, .0295, .006), sec(-.0730, .0205, .0295, .006)], "graphite", bevel=.0008)
        hull([sec(-.0725, .0192, .0282, .006), sec(-.0815, .0192, .0282, .006), sec(-.0840, .0170, .0260, .005)], "rubber", bevel=.0012)
        for s in (-1, 1):
            screw(at(-.0190, -.0708, s * .0201), (s, 0, 0), .0014)
    else:                            # open foot: a loop to pull at, no bumper
        hull([sec(-.0670, .0190, .0280, .0055), sec(-.0685, .0205, .0295, .006), sec(-.0825, .0205, .0295, .006), sec(-.0845, .0185, .0275, .005)], "titan",
             cuts=[mcap((-.0170, -.0765), (.0170, -.0765), .0072, m="titan")], bevel=.0008)


def magazine_breaker():
    """Four fat armour-piercing rounds, two on each side, behind one big window."""
    column("parkerized", ap=True)
    hull([sec(.0018, .0185, .0272, .005), sec(-.0010, .0200, .0290, .0055), sec(-.0030, .0200, .0290, .0055), sec(-.0060, .0230, .0350, .007)], "graphite", bevel=.0008)
    W, DD = .0265, .0390
    q = lambda k: (mcap((-.0165, -.0245), (.0165, -.0245), .0295 - k, m="shell2"))  # noqa: E731
    hull([sec(-.0050, W - .003, DD - .0035, .0058), sec(-.0070, W, DD, .0066), sec(-.0420, W, DD, .0066)], "shell2",
         cuts=[q(0), hull([sec(-.0075, W - .003, DD - .003, .0062), sec(-.06, W - .003, DD - .003, .0062)], "shell2", bevel=0)], bevel=.0010)
    hull([sec(-.0070, W - .0032, DD - .0032, .0062), sec(-.0418, W - .0032, DD - .0032, .0062)], "graphite",
         cuts=[capsule(at(-.0165, -.0245, s * W), at(.0165, -.0245, s * W), (s, 0, 0), .0268, .01, W - .0040, "graphite") for s in (-1, 1)], bevel=.0006)
    for h in (-.0177, -.0313):
        for s in (-1, 1):
            cartridge(at(0, h, s * .0152), (0, -1, -.125), .0065, .056, "steel", True)
    for s in (-1, 1):                # strap that keeps the pair in
        kitbar(at(.0085, -.0085, s * .0226), at(.0085, -.0405, s * .0226), .0060, .0018, "anodized")
        for h in (-.0245,):
            screw(at(.0085, h, s * .0234), (s, 0, 0), .0019)
    hull([sec(-.0415, .0260, .0390, .008), sec(-.0430, .0280, .0410, .0085), sec(-.0475, .0280, .0410, .0085), sec(-.0495, .0255, .0385, .008)], "graphite", bevel=.0008)


PARTS = {f"bodkin_{n}_{t}": (lambda t=t, f=f: f(t)) for n, f in (("barrel_long", barrel_long), ("barrel_muffled", barrel_muffled), ("magazine_long", magazine_long)) for t in (1, 2, 3)}
PARTS["bodkin_magazine_breaker"] = magazine_breaker
SLOT = {"barrel": (0, -.154, .036), "magazine": (0, .030, -.115)}      # Blender x, y, z on the gun
GUN = "bodkin"

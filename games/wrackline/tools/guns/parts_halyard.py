"""Halyard attachments."""
from parts_kit import *  # noqa: F401,F403
from parts_kit import kit
import bmesh
import bpy


def barrel_muffled(tier):
    """Suppressor barrel. 1: short, bare, stepped. 2: white shell over graphite. 3: titanium, the shell skeletonised.
    Drawn thicker than it is, and made slimmer at the end: about 60 mm, no thicker than the gun's own front."""
    n, tip = drawn(), -.168 if tier == 1 else -.208
    hw = METAL[tier]
    seat21(-.004)
    # shoulder that stops on the gun, then a knurled quick-release ring
    turned([(.002, .0255), (-.001, .0285), (-.010, .0285), (-.012, .0265)], "gunmetal")
    knurl(-.012, -.026, .0298, "anodized" if tier < 3 else "titan", 44)
    turned([(-.026, .0272), (-.030, .0285), (-.040, .0400), (-.052, .0400)], "graphite" if tier > 1 else "bare")
    y0 = -.052
    if tier == 1:
        # plain tube of stacked cans: every joint is a groove
        pts = [(y0, .0385), (y0 - .0015, .0400)]
        for y in (-.0905, -.1290):
            pts += [(y + .0006, .0400), (y + .0006, .0391), (y - .0006, .0391), (y - .0006, .0400)]
        turned(pts + [(tip + .0220, .0400), (tip + .0205, .0385)], "bare", bevel=.0006)
        turned([(tip + .0220, .0380), (tip + .0205, .0405), (tip + .006, .0405), (tip + .001, .0375), (tip, .0360)], "bare",
               cuts=around(6, tip + .0185, tip + .0095, .0405, .0135, .0026, m="bare"), bevel=.0006, bore=.0118, deep=.03)
        bands(1, -.064, .0400)
    else:
        core = "graphite" if tier == 2 else "titan"
        turned([(y0, .0385), (tip + .020, .0385)] if tier == 2 else [(y0, .0402), (tip + .020, .0402)], "graphite" if tier == 2 else "gunmetal", bevel=0)       # closed tube: no gas gets out through the windows
        r, a = .0432, (-.060, -.082)
        # rear collar with the tier bands
        turned([(-.050, .0405), (-.0515, .0420), (-.0880, .0420), (-.0890, .0405)], "graphite", bevel=.0008)
        bands(tier, -.0600, .0420)
        for y1, y2 in ((-.0910, tip + .026),):
            if tier == 2:            # flat-bottomed grooves along each half
                cs = slots(8, y1 - .014, y2 + .014, r, .0060, .0016, math.pi / 8, "shell")
            else:                    # lightened: long windows show the core
                cs = slots(8, y1 - .013, y2 + .013, r, .0125, .0100, math.pi / 8, "shell")
            turned([(y1, r - .0016), (y1 - .0016, r), (y2 + .0016, r), (y2, r - .0016)], "shell", cuts=cs, bevel=.0011, seg=96)
        if tier == 3:                # finned core behind the windows
            for i in range(6):
                y = -.106 - i * .0119
                turned([(y + .0022, .0395), (y + .0018, .0418), (y - .0018, .0418), (y - .0022, .0395)], "titan", bevel=0)
        # front cap: castellated for a spanner, dished round the bore
        cs = around(8, tip + .013, tip - .02, .0425, .0085, .0040, m=core)
        turned([(tip + .027, .0405), (tip + .0255, .0425), (tip + .006, .0425), (tip, .0385), (tip, .0300), (tip + .006, .0240), (tip + .006, .0)], core, cuts=cs, bevel=.0010, bore=.0118, deep=.04)
        ring_of(screw, V(0, tip + .0062, 0), (0, -1, 0), .0185, 4, math.pi / 4, r=.0024)
        # retaining screws of the shell halves
        for y in (-.0965, tip + .0320):
            ring_of_side(y, r, 4)
    disc(V(0, tip + .024, 0), (0, 1, 0), .0117, .001, "bore", bevel=0)
    slimmer(n, .70, -.026, -.040)


def ring_of_side(y, r, n, start=math.pi / 4, size=.0026):
    for k in range(n):
        a = start + TAU * k / n
        u = V(math.cos(a), 0, math.sin(a))
        screw(V(0, y, 0) + u * (r - .0005), u, size, "gunmetal")


# ------------------------------------------------------------------------------------------------ long barrel
def flutes(n, y0, y1, r, rc, start=0.0, m="graphite"):
    """Cutters for flutes milled with a ball cutter of radius rc whose middle runs at radius r from the bore."""
    L = y0 - y1
    prof = [(0, 0)] + [(rc * math.sin(a), rc - rc * math.cos(a)) for a in [math.pi / 2 * i / 6 for i in range(1, 7)]]
    prof += [(q, L - h) for q, h in reversed(prof)]
    return [kit.lathe(prof, (r * math.cos(start + TAU * k / n), y0, r * math.sin(start + TAU * k / n)), (0, -1, 0), m, seg=24) for k in range(n)]


def sleeve(y0, y1, r, t, m, wins=(), bevel=.0007, n=96):
    """Open tube of wall t with windows, cut and bevelled as a flat sheet and then rolled up: clean edges all round.
    wins: (angle, y from, y to, width, lean), y are the outer ends of a round-ended window."""
    C = TAU * r
    ob = kit.box((C + .06, y0 - y1, t), (0, (y0 + y1) / 2, r - t / 2), m, bevel=0)
    cs = []
    for a, ya, yb, w, lean in wins:
        d = (abs(ya - yb) - w) / 2 * math.tan(lean)
        for k in (-1, 0, 1):
            x = ((a + math.pi) % TAU - math.pi) * r + k * C
            if abs(x) < C / 2 + .028:
                cs.append(capsule((x - d, max(ya, yb) - w / 2, r), (x + d, min(ya, yb) + w / 2, r), (0, 0, 1), w, .02, .02, m))
    if cs:
        cut(ob, *cs, bevel=0)
    finish(ob, bevel)
    if "custom_normal" in ob.data.attributes:
        ob.data.attributes.remove(ob.data.attributes["custom_normal"])
    bm = bmesh.new()
    bm.from_mesh(ob.data)
    for x, lo, hi in ((-C / 2, True, False), (C / 2, False, True)):
        bmesh.ops.bisect_plane(bm, geom=bm.verts[:] + bm.edges[:] + bm.faces[:], plane_co=(x, 0, 0), plane_no=(1, 0, 0), clear_inner=lo, clear_outer=hi)
    for i in range(1, n):
        bmesh.ops.bisect_plane(bm, geom=bm.verts[:] + bm.edges[:] + bm.faces[:], plane_co=(-C / 2 + C * i / n, 0, 0), plane_no=(1, 0, 0), dist=1e-6)
    for v in bm.verts:
        a = v.co.x / r
        v.co = V(v.co.z * math.cos(a), v.co.y, v.co.z * math.sin(a))
    bmesh.ops.remove_doubles(bm, verts=bm.verts, dist=1e-5)
    S.parts[S.current]["objs"].remove(ob)
    bpy.data.objects.remove(ob)
    return kit._finish(bm, m, angle=40)


def barrel_long(tier, more=0.0):
    """Heavy match barrel. 1: short, bare, a plain sleeve at the root. 2: fluted, white heat shield. 3: a skeleton sleeve nearly to the muzzle.
    more: so much longer than drawn, for guns whose own barrel is already long; the Halyard's own is shorter."""
    tip = (-.228 if tier == 1 else -.318) - more
    e, rows = more, round(more * .48 / .041) if tier == 2 else math.floor((more + .0035) / .041)        # the sleeve grows with it, by whole windows, and stops short of the jam nut
    hw = METAL[tier]
    seat21(-.004)
    turned([(.002, .0250), (-.001, .0280), (-.010, .0280), (-.012, .0262)], "gunmetal")
    knurl(-.012, -.025, .0302, "anodized" if tier < 3 else "titan", 40)
    if tier == 1:
        turned([(-.025, .0262), (-.0265, .0277), (-.0500, .0277), (-.0515, .0262), (-.0515, .0240), (-.0540, .0240), (-.0540, .0255), (-.0555, .0265), (-.0820, .0265), (-.0960, .0200)],
               "bare", cuts=around(4, -.0640, -.0780, .0265, .0170, .0022, math.pi / 4, m="bare"), bevel=.0007)
        bands(1, -.038, .0277)
        turned([(-.094, .0197), (-.206 - e, .0172)], "gunmetal", cuts=flutes(6, -.106, -.192 - e, .0225, .0062, math.pi / 6, "gunmetal"), bevel=.0006, seg=96)
        turned([(-.200 - e, .0190), (-.201 - e, .0200), (-.204 - e, .0200), (-.205 - e, .0190)], "steel", bevel=.0004)
        turned([(-.2055 - e, .0195), (-.2070 - e, .0210), (tip + .0020, .0210), (tip, .0190), (tip, .0140), (tip + .0035, .0088), (tip + .0035, 0)], "bare",
               cuts=around(2, -.2100 - e, -.2230 - e, .0210, .0260, .0032, 0, m="bare"), bevel=.0006, bore=.0078, deep=.04)
    else:
        y1 = (-.150 if tier == 2 else -.240) - rows * .041
        turned([(-.025, .0272), (-.0265, .0290), (-.0510, .0290), (-.0525, .0275), (-.0525, .0240)], "graphite", bevel=.0008)
        bands(tier, -.0325, .0290)
        core = "bare"
        turned([(-.050, .0205), (-.180, .0200), (-.262 - e, .0178)], core, cuts=flutes(6, -.062 if tier == 3 else y1 - .016, -.252 - e, .0232, .0066, math.pi / 6, core), bevel=.0006, seg=96)
        if tier == 2:
            sleeve(-.0535, y1, .0290, .0032, "shell", [(math.pi / 6 + k * TAU / 6, ya, yb, .0085, 0) for k in range(6) for ya, yb in [(-.0660 - .041 * i, -.0960 - .041 * i) for i in range(2 + rows)]], n=60 if more else 96)
            for y in (-.0595, y1 + .0060):
                ring_of_side(y, .0290, 6, math.pi / 6, .0022)
        else:
            wins = []
            for i in range(4 + rows):
                ya = -.0670 - i * .0410
                wins += [(math.pi / 6 * (i % 2) + k * TAU / 6, ya, ya - .0400, .0128, math.radians(34) * (1 if i % 2 else -1)) for k in range(6)]
            sleeve(-.0535, y1, .0290, .0032, "shell", wins, n=60 if more else 96)
            ring_of_side(-.0592, .0290, 6, math.pi / 6, .0022)
        turned([(y1 + .0015, .0262), (y1 - .0005, .0275), (y1 - .0060, .0275), (y1 - .0130, .0215), (y1 - .0145, .0195)], "graphite" if tier == 2 else "titan", bevel=.0008)
        # jam nut, then the muzzle device with its ports
        turned([(-.2580 - e, .0195), (-.2590 - e, .0207), (-.2650 - e, .0207), (-.2660 - e, .0195)], "steel" if tier == 3 else "gunmetal", cuts=around(6, -.2500 - e, -.2750 - e, .0207, .0140, .0016, m="gunmetal"), bevel=.0005)
        cs = []
        for i in range(3):
            y = -.2790 - e - i * .0120
            for s in (-1, 1):
                cs.append(capsule((s * .0225, y, -.0049), (s * .0225, y, .0049), (s, .35 if tier == 3 else 0, 0), .0062, .02, .0170, hw))
        turned([(-.2665 - e, .0205), (-.2690 - e, .0228), (tip + .0030, .0228), (tip, .0200), (tip, .0145), (tip + .0040, .0090), (tip + .0040, 0)], hw, cuts=cs, bevel=.0007, seg=96, bore=.0080, deep=.045)
    disc(V(0, tip + .038, 0), (0, 1, 0), .0079, .001, "bore", bevel=0)


# ------------------------------------------------------------------------------------------------ brake
def block(y0, y1, w, zb, zt, c, m, lead=.004, cuts=(), bevel=.0012, k=None):
    """Bar along the bore with an eight-sided section (half width w, from zb to zt, corners c), its ends chamfered by lead."""
    def ring_(y, d):
        a, b, t = w - d, zb + d, zt - d
        return [(a, y, b + c), (a, y, t - c), (a - c, y, t), (-a + c, y, t), (-a, y, t - c), (-a, y, b + c), (-a + c, y, b), (a - c, y, b)]
    ob = hull([ring_(y0, lead), ring_(y0 - lead, 0), ring_(y1 + lead, 0), ring_(y1, lead)], m, bevel=0)
    return cut(ob, *cuts, bevel=bevel) if cuts else finish(ob, bevel)


def swept(y, g, h, lean, m, X=.05, r=.0025, z=0.0, rake=.22):
    """Cutter for one chamber of the brake, open to both sides: g long along the bore, h high, its outlets leaning back."""
    s = lean * X
    ob = kit.prism([(-X, y + g / 2 + s), (0, y + g / 2), (X, y + g / 2 + s), (X, y - g / 2 + s), (0, y - g / 2), (-X, y - g / 2 + s)], h, m, axis="z", at=z, bevel=0)
    if r:
        finish(ob, r, 3)
    for v in ob.data.vertices:                      # the openings lean back as well, seen from the side
        v.co.y += (v.co.z - z) * rake
    return ob


def cover(y0, y1, w, z0, z1, c, s, m, cuts=(), lead=.0045):
    """White cover above (s 1) or below (s -1) the baffles: flat towards them, its outer edges and ends chamfered."""
    def ring_(y, d):
        a, i, o = w - d, (z0 if s > 0 else z1), (z1 - d if s > 0 else z0 + d)
        return [(a, y, i), (a, y, o - s * c), (a - c, y, o), (-a + c, y, o), (-a, y, o - s * c), (-a, y, i)]
    ob = hull([ring_(y0, lead), ring_(y0 - lead, 0), ring_(y1 + lead, 0), ring_(y1, lead)], m, bevel=0)
    return cut(ob, *cuts, bevel=.0011) if cuts else finish(ob, .0011)


def barrel_brake(tier):
    """Muzzle brake: swept baffles that throw the gas back and out. 1: bare block, two chambers. 2: white covers, three. 3: open cage, vents on top."""
    tip = -.168 if tier == 1 else -.198
    hw = METAL[tier]
    seat21(-.004)
    turned([(.002, .0250), (-.001, .0280), (-.010, .0280), (-.012, .0262)], "gunmetal")
    knurl(-.012, -.025, .0302, "anodized" if tier < 3 else "titan", 40)
    turned([(-.025, .0275), (-.0265, .0290), (-.0500, .0290), (-.0515, .0275), (-.0515, .0225), (-.0620, .0225)], "graphite" if tier > 1 else "bare", bevel=.0008)
    bands(tier, -.0325, .0290)
    y0, y1 = -.0580, tip + .0075
    n = 2 if tier == 1 else 3
    pitch = .0385 if tier > 1 else .0440
    g, lean = pitch - .0085, .30
    ys = [y0 - .0290 - i * pitch for i in range(n)]
    drill = kit.rod((0, y0 - .006, 0), (0, y1 - .02, 0), .0092, hw, seg=36)
    if tier == 1:
        block(y0, y1, .0315, -.0305, .0305, .0110, "bare", .005, [swept(y, g, .032, lean, "bare") for y in ys] + [drill])
    else:
        top = .0305 if tier == 2 else .0350
        hz = .0170 if tier == 2 else .0190                          # half height of the opening between the covers
        # cage: the baffles stand between two covers, the end plates are part of it
        block(y0 - .0005, y1, .0350, -hz - .004, hz + .004, .0040, hw, .0040, [swept(y, g, 2 * hz - .003, lean, hw) for y in ys] + [drill] +
              ([capsule((-.0200, y + .001, .03), (.0200, y + .001, .03), (0, 0, 1), .0132, .05, .0200, hw) for y in ys] if tier == 3 else []), bevel=.0008)
        for s in (-1, 1):
            z0, z1 = (hz, top) if s > 0 else (-.0305, -hz)
            cs = []
            if tier == 3:
                cs = [capsule((-.0210, y + .001, s * .03), (.0210, y + .001, s * .03), (0, 0, 1), .0140, .05, .05, "shell") for y in ys]
            cover(y0 + .001, y1 + .0050, .0335, z0, z1, .0085 if s < 0 or tier == 2 else .0120, s, "shell", cs)
            for y in (y0 - .0120, y1 + .0160):
                for q in (-1, 1):
                    screw((q * .0333, y, s * (hz + (.0034 if tier == 2 else .0026))), (q, 0, 0), .0015, "anodized")
    # every baffle has a steel ring round the bore: a cone towards the gas, a flat collar in front
    for y in ys:
        f, q = y - g / 2, y + g / 2
        for p, prof in ((f + .0100, [(.0088, 0), (.0110, 0), (.0125, .0055), (.0165, .0100), (.0165, .0150), (.0088, .0150), (.0088, 0)]),
                        (q + .0040, [(.0088, 0), (.0150, 0), (.0150, .0090), (.0140, .0100), (.0100, .0100), (.0088, .0085), (.0088, 0)])):
            finish(kit.lathe(prof, (0, p, 0), (0, -1, 0), "steel" if tier < 3 else "gunmetal", seg=48), .0005)
    turned([(y1 + .004, .0185), (tip + .002, .0185), (tip, .0165), (tip, .0135), (tip + .003, .0095), (tip + .003, 0)], hw, bevel=.0007, bore=.0085, deep=.012)


PARTS = {f"halyard_barrel_muffled_{t}": (lambda t=t: barrel_muffled(t)) for t in (1, 2, 3)}
PARTS |= {f"halyard_barrel_long_{t}": (lambda t=t: barrel_long(t, -.040 if t == 1 else -.080)) for t in (1, 2, 3)}
PARTS |= {f"halyard_barrel_brake_{t}": (lambda t=t: barrel_brake(t)) for t in (1, 2, 3)}
SLOT = {"barrel": (0, -.414, .052), "magazine": (0, .266, -.045), "sight": (0, .050, .137)}      # Blender x, y, z on the gun
GUN = "halyard"

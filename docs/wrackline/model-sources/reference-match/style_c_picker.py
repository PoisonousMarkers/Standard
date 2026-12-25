"""PICKER in style C: knee-high four-wheel rusher, two triple-slot emitters on a turning head, amber battery at the back."""
import math

import kit
import real as R
import style_c_locker as K                      # let-in details (vent, sunk, plate, spring) come from the Locker
from style_c import *  # noqa: F401,F403
from style_c import hull, mirror, slab, bit, pod, bellows, screws, airless
from style_c_locker import _carve, plate, pocket, spring, sunk, vent

paint("fin", "#26282A", under="#5A5D5F", rough=.5, metal=.5, wear=0, dust=.35, streak=.15, grain=.0012, bump=.03, rv=.10)     # thin ribs, no edge chips
paint("yoke", "#6E706F", under="#8A8B8C", rough=.48, metal=.4, wear=.25, dust=.35, streak=.2, grain=.0012, bump=.03, rv=.12)
paint("visor", "#0A0C0E", rough=.42, wear=0, dust=.15, streak=0, grain=.001, bump=.01, rv=.05)
paint("slot_back", "#3A3432", rough=.35, metal=.8, wear=0, dust=.1, streak=0, rv=.05)
for _m in ("shell", "shell2"):
    LIB[_m]["dust"] = .34                        # less cloud on the flat tops
LIB["cell_glass"] = dict(col="#D9700E", emit=.42)
LIB["slot_red"] = dict(col="#C8180C", emit=.6)
LIB["head_lamp"] = dict(col="#F2F6FF", emit=4)
CELL = (.0405, .286)                             # half height and middle of a battery cell
LAMP = (0, .474)                                 # lamp axis (x, z)

_before = R._build


def _build(m, scale):
    """Three materials that glow with depth: battery cells, emitter bars and the lamp. Bright in the middle, dark at the rim."""
    _before(m, scale)
    if m.name not in ("cell_glass", "slot_red", "head_lamp"):
        return
    nt = m.node_tree
    N, L = nt.nodes.new, nt.links.new
    b = next(n for n in nt.nodes if n.type == "BSDF_PRINCIPLED")
    b.inputs["Roughness"].default_value, b.inputs["Coat Weight"].default_value = .12, 1

    def mth(op, a, c=0.0):
        n = N("ShaderNodeMath")
        n.operation = op
        for i, v in enumerate((a, c)):
            if isinstance(v, (int, float)):
                n.inputs[i].default_value = v
            else:
                L(v, n.inputs[i])
        return n.outputs[0]

    def ramp(v, *stops):
        n = N("ShaderNodeValToRGB")
        L(v, n.inputs[0])
        e = n.color_ramp.elements
        while len(e) < len(stops):
            e.new(.5)
        for q, (t, c) in zip(e, stops):
            q.position, q.color = t, (*(kit.lin(c) if isinstance(c, str) else (c, c, c)), 1)
        return n.outputs[0]
    geo, pos, lw = N("ShaderNodeNewGeometry"), N("ShaderNodeSeparateXYZ"), N("ShaderNodeLayerWeight")
    L(geo.outputs["Position"], pos.inputs[0])
    lw.inputs[0].default_value = .5
    rim = lw.outputs["Facing"]                    # 0 where the glass looks straight at the eye, 1 at its rim
    if m.name == "cell_glass":
        d = mth("DIVIDE", mth("ABSOLUTE", mth("SUBTRACT", pos.outputs[2], CELL[1])), CELL[0])
        ends = ramp(d, (0, 1.0), (.45, .75), (.88, .20))
        L(ramp(rim, (0, "#C8740F"), (.45, "#8A4A08"), (.9, "#241203")), b.inputs["Base Color"])
        L(ramp(rim, (0, "#FFA321"), (.05, "#F78B12"), (.20, "#D06E09"), (.50, "#8A4806")), b.inputs["Emission Color"])
        L(mth("MULTIPLY", ends, ramp(rim, (0, 1.0), (.05, .62), (.20, .30), (.50, .10))), b.inputs["Emission Strength"])
    elif m.name == "slot_red":
        L(ramp(rim, (0, "#B01208"), (.6, "#2A0402")), b.inputs["Base Color"])
        L(ramp(rim, (0, "#FF3A20"), (.10, "#F01A0C"), (.35, "#9A0A05"), (.7, "#2A0201")), b.inputs["Emission Color"])
        u = mth("DIVIDE", mth("ABSOLUTE", mth("SUBTRACT", mth("ABSOLUTE", pos.outputs[0]), .202)), .064)            # 0 in the middle of a tube, 1 at its ends
        L(mth("MULTIPLY", ramp(u, (0, 1.0), (.5, .70), (1.0, .16)), ramp(rim, (0, 1.35), (.12, .80), (.4, .26), (.75, .06))), b.inputs["Emission Strength"])
    else:
        x, z = mth("SUBTRACT", pos.outputs[0], LAMP[0]), mth("SUBTRACT", pos.outputs[2], LAMP[1])
        r = mth("DIVIDE", mth("SQRT", mth("ADD", mth("MULTIPLY", x, x), mth("MULTIPLY", z, z))), .0312)
        ns = N("ShaderNodeSeparateXYZ")
        L(geo.outputs["Normal"], ns.inputs[0])
        tilt = mth("POWER", mth("ABSOLUTE", ns.outputs[1]), 5.0)
        L(ramp(r, (0, "#FFFFFF"), (.45, "#EEF1F6"), (1.0, "#C6CBD2")), b.inputs["Emission Color"])
        b.inputs["Base Color"].default_value = (.22, .23, .24, 1)
        L(mth("MULTIPLY", mth("MULTIPLY", ramp(r, (0, 1.0), (.30, .85), (.46, .26), (.80, .12), (1.0, .045)), tilt), 5.0), b.inputs["Emission Strength"])


R._build = _build


def _oct(cx, y, w, lo, hi, k):
    """Eight-sided section in the x, z plane at y."""
    return [V(cx + x, y, z) for x, z in ((w - k, lo), (w, lo + k), (w, hi - k), (w - k, hi), (-w + k, hi), (-w, hi - k), (-w, lo + k), (-w + k, lo))]


# ------------------------------------------------------------------------------------------------ hull
def _hull():
    part("body")
    # keel: dark tub between the wheels
    half = [(0, .136), (.105, .136), (.146, .168), (.146, .262), (0, .262)]
    keel = hull([[V(x * w, y, .262 - (.262 - z) * h) for x, z in mirror(half)] for y, w, h in ((-.330, .84, .56), (-.262, 1, .92), (-.20, 1, 1), (.22, 1, 1), (.285, 1, .92), (.330, .90, .62))],
                "graphite", .005)
    vent([keel], (0, .02, .136), .150, .070, 4, (0, 0, -1), (0, 1, 0), depth=.012)
    # belly: bolted cover between the runners
    plate((0, -.150, .136), .130, .130, .010, (0, 0, -1), (0, 1, 0), "shell2", lift=.004, bevel=.003)
    screws([(a * .055, -.150 + b * .055, .132) for a in (-1, 1) for b in (-1, 0, 1)], (0, 0, -1), .0046)
    for s in (-1, 1):                              # skid runners
        prism([(-.235, .150), (-.205, .124), (.215, .124), (.250, .150)], .026, "gunmetal", axis="x", at=s * .092, bevel=.004)
        screws([(s * .092, y, .1245) for y in (-.17, 0, .18)], (0, 0, -1), .0052)
    # deck shell: ceramic, its shoulders reach out over the wheels
    prof = [(0, .250), (.150, .250), (.2130, .260), (.2130, .282), (.160, .304), (0, .310)]

    def ring(y, w, z0, z1):
        return [V(x * w, y, z0 + (z - .250) / .060 * (z1 - z0)) for x, z in mirror(prof)]
    deck = hull([ring(-.337, .70, .238, .272), ring(-.300, .84, .240, .288), ring(-.170, 1, .250, .310), ring(.190, 1, .250, .310), ring(.262, 1, .244, .310), ring(.306, .94, .236, .304)],
                "shell", .005, [slab("y", -.150, .0035), slab("y", .150, .0035), bit((1, .30, .011), (0, -.330, .2575))], core="visor", inset=.006)
    # housing in front of the battery
    hull([[V(x, y, z) for x, z in mirror([(0, .296), (.136, .296), (.136, h - .016), (.118, h), (0, h)])] for y, h in ((.196, .318), (.250, .345), (.318, .345))], "shell", .004)
    sunk_top = [V(a * .100, .285, .345) for a in (-1, 1)]
    screws(sunk_top, (0, 0, 1), .0046)
    # front: three small cameras in the dark band, bumper bar with two rubber blocks and tow eyes
    box((.168, .020, .025), (0, -.334, .2560), "graphite", bevel=.003)
    for x in (-.056, 0, .056):
        optic((x, -.3465, .2560), (0, -1, 0), .0088, depth=.008)
    screws([(x, -.344, .2560) for x in (-.076, -.028, .028, .076)], (0, -1, 0), .0034)
    bar = prism([(-.322, .168), (-.350, .176), (-.350, .216), (-.322, .226)], .262, "yoke", bevel=.004)
    for s in (-1, 1):
        box((.052, .016, .040), (s * .100, -.352, .196), "rubber", bevel=.004)
        for k in (-1, 0, 1):
            box((.006, .010, .032), (s * .100 + k * .014, -.3595, .196), "rubber", bevel=.002)
        torus((s * .050, -.352, .196), (1, 0, 0), .0125, .0042, "steel", seg=28)
        box((.020, .012, .022), (s * .050, -.349, .196), "steel", bevel=.003)
    vent([bar], (0, -.350, .196), .050, .020, 3, (0, -1, 0), (0, 0, 1), depth=.010, rim=.004)
    # tail: bolted skid plate with drain holes, two tow eyes
    tn = V(0, .94, -.34).normalized()
    tail = prism([(.292, .136), (.300, .130), (.344, .186), (.344, .216), (.322, .216), (.322, .190)], .190, "yoke", bevel=.003)
    cut(tail, *[kit.rod((x, .28, .158), (x, .40, .158), .0095, "yoke", seg=28) for x in (-.030, .030)], bevel=.0015)
    screws([(a * x, .344, .204) for a in (-1, 1) for x in (.022, .080)], (0, 1, 0), .0046)
    for s in (-1, 1):
        box((.020, .012, .024), (s * .052, .348, .199), "steel", bevel=.003)
        torus((s * .052, .354, .197), (1, 0, 0), .0120, .0040, "steel", seg=28)
    # side sponsons between the wheels: ceramic pod with a hatch and louvres
    for s in (-1, 1):
        n = V(s, 0, 0)
        sp = hull([[V(s * x, y, z) for x, z in ((.140, .158), (.186, .158), (.2085, .180), (.2085, .236), (.196, .249), (.140, .249))] for y in (-.132, .132)], "shell", .004)
        for q in (-1, 1):                          # dark end caps carry the arm motors
            box((.060, .012, .084), (s * .168, q * .136, .204), "graphite", bevel=.003)
        pocket([sp], (s * .2085, -.046, .206), .128, .050, .012, n, (0, 0, 1))
        plate((s * .1965, -.046, .206), .127, .049, .002, n, (0, 0, 1), "soot_floor", lift=.001, bevel=0)
        for q in (-.056, .056):                    # grab rail across the recess
            box((.012, .012, .018), (s * .2025, -.046 + q, .206), "yoke", bevel=.002)
        rod((s * .2045, -.046 - .060, .206), (s * .2045, -.046 + .060, .206), .0052, "yoke", seg=24)
        cap = V(s * .2085, .070, .206)
        disc(cap, n, .0265, .006, "graphite", seg=48)
        disc(cap + n * .003, n, .0185, .006, "yoke", seg=40)
        box((.006, .030, .007), cap + n * .0075, "yoke", bevel=.002)
        ring_of(screw, cap + n * .003, n, .0225, 6, r=.0026)
        screws([(s * .2085, y, z) for y in (.034, .118) for z in (.190, .222)], n, .0042)
        # deck screws and shoulder hatch
        up = V(s * .412, 0, .911)
        sunk(deck, [V(s * .1855, y, .2925) for y in (-.128, -.050, .050, .128, .175, .240)], up, .0048)
        # hoses from the hull to the wheel motors
        for q in (-1, 1):
            R.hose([V(s * .148, q * .152, .182), V(s * .166, q * .182, .172), V(s * .176, q * .225, .182), V(s * .183, q * .262, .165)], r=.0052)
    # nose hatch
    nz = V(0, -.167, .986).normalized()
    sunk(deck, [(s * .070, -.248, .2968) for s in (-1, 1)], nz, .0046)
    pocket([deck], (0, -.236, .2988), .090, .062, .004, nz, (0, .986, .167))
    plate((0, -.236, .2988), .086, .058, .010, nz, (0, .986, .167), "shell2", lift=-.001, bevel=.002)
    screws([V(a * .035, -.236, .3352) + V(0, .986, .167) * b * .020 for a in (-1, 1) for b in (-1, 1)], nz, .0040)


def _corner(sx, sy):
    """Short swing arm with its motor on the hull, coil damper under the deck, wheel with a hub motor."""
    part("arm_%s%s" % ("F" if sy < 0 else "R", "L" if sx > 0 else "R"))
    ax = V(sx, 0, 0)
    hip, hub = V(sx * .180, sy * .1936, .223), V(sx * .180, sy * .289, .125)
    actuator(V(sx * .160, hip.y, hip.z), ax, .040, .036, body="graphite", face="alu", fins=False)
    d = (hub - hip).normalized()
    e = ax.cross(d)
    arc = lambda c, r, a0, a1, k: [c + (d * math.cos(math.radians(t)) + e * math.sin(math.radians(t))) * r for t in [a0 + (a1 - a0) * i / k for i in range(k + 1)]]  # noqa: E731
    line = arc(hub, .036, -100, 100, 14) + arc(hip, .040, 75, 285, 14)
    prism([(p.y, p.z) for p in line], .024, "shell", axis="x", at=sx * .189, bevel=.004)
    beam(hip.lerp(hub, .30) + ax * .0215, hip.lerp(hub, .72) + ax * .0215, (.004, .034), (.004, .030), "graphite", up=e, bevel=.0015)
    disc(hip + ax * .020, ax, .030, .010, "graphite")
    ring_of(screw, hip + ax * .0245, ax, .022, 6, r=.0036)
    disc(hub - ax * .006, ax, .028, .012, "graphite")
    disc(hub - ax * .012, ax, .018, .008, "alu")
    disc(hub + ax * .030, ax, .030, .030, "graphite")
    # coil damper
    lo, hi = V(sx * .166, sy * .286, .152), V(sx * .160, sy * .262, .258)
    u = (hi - lo).normalized()
    disc(lo, ax, .010, .020, "steel", seg=28)
    rod(lo, lo.lerp(hi, .55), .0075, "graphite", seg=24)
    rod(lo.lerp(hi, .5), hi, .0045, "chrome", seg=20)
    for t in (.16, .90):
        disc(lo.lerp(hi, t), u, .0135, .005, "graphite", seg=32)
    spring(lo.lerp(hi, .19), lo.lerp(hi, .87), .0108, .0028, 5, "alu")
    disc(hi, ax, .010, .018, "graphite", seg=28)
    part("wheel_%s%s" % ("F" if sy < 0 else "R", "L" if sx > 0 else "R"))
    c = V(sx * .2535, sy * .289, .125)
    airless(c, sx, .125, .088, spokes=18)
    lathe([(.042, .036), (.042, .052), (.036, .060), (.026, .062), (.026, .0675), (0, .0675)], c, ax, "graphite", seg=48)
    ring_of(R.hexbolt, c + ax * .0595, ax, .031, 6, r=.0040)


# ------------------------------------------------------------------------------------------------ battery
def _battery():
    part("weak_battery")
    y0, (h, zc) = .316, CELL
    box((.236, .040, .098), (0, y0 - .012, zc), "carbon", bevel=.004)
    cage = kit.box((.2736, .058, .1136), (0, y0 + .029, zc), "graphite", bevel=0)
    cut(cage, kit.box((.246, .08, .0870), (0, y0 + .050, zc), "graphite", bevel=0), kit.box((.4, .024, .066), (0, y0 + .038, zc), "graphite", bevel=0), bevel=.004)
    box((.247, .006, .088), (0, y0 + .013, zc), "soot_floor", bevel=0)
    for i in range(6):
        c = V((i - 2.5) * .0405, y0 + .036, zc)
        lathe([(.010, -h + .003), (.0150, -h + .007), (.0163, -h + .012), (.0163, h - .012), (.0150, h - .007), (.010, h - .003)], c, (0, 0, 1), "cell_glass", seg=40, angle=50)
        for q in (-1, 1):
            disc(c + V(0, 0, q * (h - .003)), (0, 0, 1), .0180, .009, "graphite", seg=36, bevel=.0015)
    for q in (-1, 1):                              # guard rails and end posts
        box((.262, .010, .009), (0, y0 + .0605, zc + q * .0165), "gunmetal", bevel=.003)
        for s in (-1, 1):
            box((.012, .026, .012), (s * .1285, y0 + .054, zc + q * .0165), "graphite", bevel=.002)
    sunk(cage, [(s * x, y0 + .058, zc + q * .050) for s in (-1, 1) for x in (.128, .045) for q in (-1, 1)], (0, 1, 0), .0042)
    box((.060, .014, .012), (0, y0 + .040, zc + .0615), "alu", bevel=.003)
    for s in (-1, 1):                              # power leads into the hull
        R.hose([V(s * .118, y0 + .034, zc - .054), V(s * .120, y0 + .030, zc - .078), V(s * .108, y0 + .006, zc - .092), V(s * .096, y0 - .020, zc - .090)], r=.0056)


# ------------------------------------------------------------------------------------------------ turning head
def _head():
    part("head")
    o = V(0, -.031, 0)
    disc(o + V(0, 0, .314), (0, 0, 1), .118, .012, "graphite", seg=72)
    ring_of(screw, o + V(0, 0, .319), (0, 0, 1), .108, 20, r=.0034)
    lathe([(.098, .318), (.098, .328), (.092, .331), (.092, .335), (.098, .338), (.094, .350), (.070, .362), (.070, .390)], o, (0, 0, 1), "yoke", seg=72, angle=28)
    for s in (-1, 1):                              # yoke: forged cheeks from the turntable up to the tilt motors
        prism([(-.092, .346), (.030, .346), (.022, .398), (.006, .428), (-.068, .428), (-.084, .398)], .014, "yoke", axis="x", at=s * .078, bevel=.003)
        beam((s * .050, -.031, .350), (s * .080, -.031, .372), (.090, .022), (.080, .022), "yoke", up=(s * -.6, 0, .8), bevel=.003)
        screws([(s * .085, y, z) for y, z in ((-.070, .360), (.008, .360), (-.031, .372))], (s, 0, 0), .0050)
    prof = [(0, .384), (.058, .384), (.080, .408), (.080, .486), (.052, .530), (0, .532)]

    def ring(y, w, z0, z1):
        return [V(x * w, y, z0 + (z - .384) / .148 * (z1 - z0)) for x, z in mirror(prof)]
    # dark structure with a ceramic back shell
    nose = hull([ring(-.300, .84, .404, .512), ring(-.272, .96, .390, .526), ring(-.110, .96, .390, .526)], "graphite", .004)
    body = hull([ring(-.130, 1, .384, .532), ring(.205, 1, .384, .532), ring(.272, .86, .392, .500), ring(.300, .70, .400, .470)], "shell", .005,
                [slab("y", .062, .0035)], core="graphite", inset=.006)
    vent([body], (0, .010, .5315), .070, .076, 5, (0, 0, 1), (0, 1, 0), depth=.012, rim=.006)
    disc((0, .140, .5325), (0, 0, 1), .030, .006, "graphite", seg=48)
    disc((0, .140, .5350), (0, 0, 1), .021, .006, "yoke", seg=48)
    box((.034, .008, .006), (0, .140, .5390), "yoke", bevel=.002)
    ring_of(screw, (0, .140, .5350), (0, 0, 1), .0255, 8, r=.0026)
    # back: exhaust grille over a connector plate
    b = V(0, 1, 0)
    bp = plate((0, .300, .4350), .100, .056, .012, b, (0, 0, 1), "graphite", lift=.004, bevel=.003)
    vent([bp], (0, .304, .4390), .056, .032, 4, b, (0, 0, 1), depth=.008, rim=.005)
    screws([(a * .044, .3045, .4350 + q * .021) for a in (-1, 1) for q in (-1, 1)], b, .0036)
    # flush range sensors above the lamp, lift eye
    for s in (-1, 1):
        optic((s * .044, -.301, .500), (0, -1, 0), .0095, depth=.02)
        beam((s * .040, -.235, .527), (s * .040, -.150, .527), (.010, .006), (.010, .006), "gunmetal", bevel=.002)
    # lamp in a deep hood
    part("lamp")
    x, z = LAMP
    lathe([(.040, 0), (.052, .003), (.052, .014), (.048, .017), (.048, .022), (.052, .025), (.053, .052), (.050, .057), (.044, .057), (.041, .048), (.041, .034), (.038, 0)],
          (0, -.292, z), (0, -1, 0), "graphite", seg=64, angle=28)
    lathe([(.0415, .042), (.035, .036), (.031, .034), (.031, .028), (.0415, .028), (.0415, .042)], (0, -.292, z), (0, -1, 0), "alu", seg=56, angle=60)
    k = .0312 / .0405
    rings = [(0, .0085), (.006, .0082), (.0115, .0066), (.0150, .0040)]
    for q in (.0150, .0212, .0274, .0336):
        rings += [(q + .0006, .0018), (q + .0014, .0052), (q + .0050, .0040)]
    rings += [(.0400, .0018), (.0405, -.004)]
    lathe([(a * k, b * k) for a, b in rings], (0, -.324, z), (0, -1, 0), "head_lamp", seg=72, angle=25)
    torus((0, -.328, z), (0, 1, 0), .0322, .0026, "anodized", seg=56)
    ring_of(screw, (0, -.3485, z), (0, -1, 0), .0472, 8, start=.39, r=.0024)


ROWS = (.3625, .4375, .5125)                     # middle of the three emitter bars


def _emitter(s):
    part("emitter_L" if s > 0 else "emitter_R")
    cx, W, n = s * .202, .098, V(s, 0, 0)
    X = cx + s * W
    # tilt motor between head and emitter
    c = V(s * .092, -.031, .440)
    disc(V(s * .082, c.y, c.z), n, .058, .008, "yoke", seg=56)
    bellows((s * .084, c.y, c.z), (s * .100, c.y, c.z), .046, 2)
    disc(V(s * .102, c.y, c.z), n, .058, .008, "yoke", seg=56)
    # ceramic sleeve over the power unit
    body = hull([_oct(cx, -.215, W, .328, .556, .034), _oct(cx, .185, W, .328, .556, .034), _oct(cx, .255, W - .010, .334, .532, .034), _oct(cx, .2826, W - .028, .352, .506, .030)],
                "shell", .005, [slab("y", .100, .0035), bit((.4, .30, .0035), (cx, -.06, .386))], core="graphite", inset=.007)
    # neck: dark block with cooling fins, where the bars leave the sleeve
    hull([_oct(cx, y, w, a, b, .024) for y, w, a, b in ((-.235, W - .010, .330, .546), (-.330, W - .010, .330, .546), (-.345, W - .020, .340, .536))], "graphite", .003)
    flange = hull([_oct(cx, y, W, .328, .556, .034) for y in (-.212, -.232)], "yoke", .003)      # collar that bolts the neck to the sleeve
    sunk(flange, [(cx + a * x, -.222, .556) for a in (-1, 1) for x in (.018, .052)], (0, 0, 1), .0040)
    sunk(flange, [(X, -.222, z) for z in (.378, .420, .464, .506)], n, .0040)
    sunk(flange, [(cx + a * x, -.222, .328) for a in (-1, 1) for x in (.018, .052)], (0, 0, -1), .0040)
    for i in range(5):
        y = -.249 - i * .0175
        hull([_oct(cx, y + q, W - .003, .331, .553, .029) for q in (.0036, -.0036)], "fin", .0012)
    # three emitter bars with a deep red slot each
    for z in ROWS:
        bar = hull([_oct(cx, y, w, z - h, z + h, .008) for y, w, h in ((-.335, .076, .026), (-.470, .076, .026))], "graphite", .002)
        for i in range(5):                         # copper windings round the bar
            y = -.366 - i * .019
            hull([_oct(cx, y + q, .0795, z - .0290, z + .0290, .010) for q in (.0055, -.0055)], "coil", .0015)
        head = hull([_oct(cx, y, w, z - h, z + h, .009) for y, w, h in ((-.462, .088, .0335), (-.553, .088, .0335), (-.563, .082, .0285))], "graphite", 0)
        cut(head, kit.box((.136, .060, .026), (cx, -.555, z), "graphite", bevel=0), kit.box((.4, .012, .010), (cx, -.492, z + .034), "graphite", bevel=0), bevel=.0025)
        box((.137, .004, .027), (cx, -.526, z), "slot_back", bevel=0)
        rod((cx - .062, -.542, z), (cx + .062, -.542, z), .0072, "slot_red", seg=32)
        for q in (-1, 1):
            box((.006, .024, .025), (cx + q * .0655, -.540, z), "graphite", bevel=.001)
            rod((cx + q * .064, -.542, z), (cx + q * .050, -.542, z), .0100, "polymer", seg=32)             # ceramic end socket
            rod((cx + q * .051, -.542, z), (cx + q * .048, -.542, z), .0092, "alu", seg=32)
        for q in (-.017, .017):                    # clamps round the tube, held at the back
            rod((cx + q - .0022, -.542, z), (cx + q + .0022, -.542, z), .0092, "polymer", seg=32)
            box((.0044, .014, .010), (cx + q, -.533, z), "polymer", bevel=0)
        screws([(X - s * .010, -.515 + a, z + b) for a in (-.022, .022) for b in (0,)], n, .0045)
    # spine that ties the three heads together
    for q in (-1, 1):
        box((.012, .040, .206), (cx + q * .080, -.440, .4375), "graphite", bevel=.003)
    # outside: louvres in the sleeve, service hatch, screws
    vent([body], (X, -.120, .462), .120, .088, 7, n, (0, 0, 1), depth=.014, rim=.008)
    pocket([body], (X, .035, .462), .104, .096, .005, n, (0, 0, 1))
    plate((X, .035, .462), .100, .092, .010, n, (0, 0, 1), "shell2", lift=-.002, bevel=.003)
    screws([(X - s * .002, .035 + a * .041, .462 + b * .037) for a in (-1, 1) for b in (-1, 1)], n, .0046)
    plate((X, .035, .462), .034, .016, .012, n, (0, 0, 1), "graphite", lift=.002, bevel=.003)
    sunk(body, [(X, y, .366) for y in (-.190, -.090, .010, .080, .125, .170)] + [(X, y, .505) for y in (.125, .170)], n, .0048)
    # top: louvre and lift eye
    pocket([body], (cx, -.020, .556), .040, .060, .010, (0, 0, 1), (0, 1, 0))                             # sunk lift eye
    plate((cx, -.020, .546), .039, .059, .002, (0, 0, 1), (0, 1, 0), "soot_floor", lift=.001, bevel=0)
    rod((cx - .021, -.020, .5500), (cx + .021, -.020, .5500), .0050, "yoke", seg=24)
    _carve(body, bit((.110, .0032, .02), (cx, .062, .556)), bit((.110, .0032, .02), (cx, -.100, .556)), *[bit((.0032, .165, .02), (cx + a * .0545, -.019, .556)) for a in (-1, 1)])
    sunk(body, [(cx + a * .052, y, .556) for a in (-1, 1) for y in (-.195, -.120, .125, .170)], (0, 0, 1), .0048)
    # back: connector plate with two plugs and a loom into the head
    b = V(0, 1, 0)
    plate((cx, .2826, .429), .090, .100, .012, b, (0, 0, 1), "graphite", lift=.005, bevel=.003)
    screws([(cx + a * .037, .2876, .429 + q * .042) for a in (-1, 1) for q in (-1, 1)], b, .0040)
    for q in (-1, 1):
        disc((cx, .292, .429 + q * .021), b, .0135, .012, "alu", seg=32)
    for q in (-1, 1):
        R.hose([V(cx, .296, .429 + q * .021), V(cx, .322, .427 + q * .021), V(cx - s * .034, .334, .418 + q * .016), V(cx - s * .080, .322, .404 + q * .012), V(cx - s * .118, .292, .404 + q * .010), V(cx - s * .132, .262, .410 + q * .010)], r=.0060)


def picker():
    """0.98 m rusher."""
    _hull()
    for sx in (-1, 1):
        for sy in (-1, 1):
            _corner(sx, sy)
    _battery()
    _head()
    for s in (-1, 1):
        _emitter(s)

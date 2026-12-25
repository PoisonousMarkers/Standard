"""LOCKER in style C: low four-wheel rocket carrier, two nine-tube pods on a turning mount, amber core at the back."""
import math

from mathutils import Matrix

import kit
import real as R
import style_c
from style_c import *  # noqa: F401,F403
from style_c import hull, mirror, slab, bit, pod, bellows, screws, airless, drum_sensor

paint("nose", "#8E8B80", under="#8A8B8C", rough=.5, wear=.3, dust=.5, streak=.1, grain=.0012, bump=.03, rv=.12)
paint("soot_floor", "#0B0C0D", rough=.9, wear=0, dust=.12, streak=0, grain=.001, bump=.02, rv=.05)
paint("visor", "#0A0C0E", rough=.42, wear=0, dust=.15, streak=0, grain=.001, bump=.01, rv=.05)
paint("yoke", "#6E706F", under="#8A8B8C", rough=.48, metal=.4, wear=.25, dust=.35, streak=.2, grain=.0012, bump=.03, rv=.12)
for _m in ("shell", "shell2"):
    LIB[_m]["dust"] = .34                        # less cloud on the flat tops
LIB["core_glass"] = dict(col="#D9700E", emit=.42)
LIB["core_deep"] = dict(col="#2A1206", emit=.05)
LIB["lamp"] = dict(col="#F2F6FF", emit=4)
LIFT = .025                                     # air between the rocket boxes and the wheel guards when the mount turns
ROW, CORE_Z, LAMP = .0785, .594 + LIFT, (0, .648 + LIFT)      # height of one row of cells, middle of the core, lamp axis (x, z)

_plain_build = R._build


def _build(m, scale):
    """Kit materials, plus two that glow with depth: amber cells (bright filament, dark rim and ends) and the lamp lens."""
    _plain_build(m, scale)
    if m.name not in ("core_glass", "lamp"):
        return
    nt = m.node_tree
    N, L = nt.nodes.new, nt.links.new
    b = next(n for n in nt.nodes if n.type == "BSDF_PRINCIPLED")
    b.inputs["Roughness"].default_value = .12
    b.inputs["Coat Weight"].default_value = 1

    def mth(op, a, c=0.0):
        n = N("ShaderNodeMath")
        n.operation = op
        for i, v in enumerate((a, c)):
            if isinstance(v, (int, float)):
                n.inputs[i].default_value = v
            else:
                L(v, n.inputs[i])
        return n.outputs[0]

    def ramp(v, stops):
        n = N("ShaderNodeValToRGB")
        L(v, n.inputs[0])
        e = n.color_ramp.elements
        while len(e) < len(stops):
            e.new(.5)
        for q, (t, c) in zip(e, stops):
            q.position, q.color = t, (*(kit.lin(c) if isinstance(c, str) else (c, c, c)), 1)
        return n.outputs[0]
    geo, sep = N("ShaderNodeNewGeometry"), N("ShaderNodeSeparateXYZ")
    L(geo.outputs["Position"], sep.inputs[0])
    if m.name == "core_glass":
        lw = N("ShaderNodeLayerWeight")
        lw.inputs[0].default_value = .5
        d = mth("PINGPONG", mth("ADD", mth("SUBTRACT", sep.outputs[2], CORE_Z), 10 * ROW), ROW / 2)      # 0 in the middle of a cell
        ends = ramp(mth("DIVIDE", d, ROW / 2), ((0, 1.0), (.45, .75), (.85, .22)))
        # facing is 0 where the glass looks straight at the eye, 1 at its rim
        col = ramp(lw.outputs["Facing"], ((0, "#FFA321"), (.05, "#F78B12"), (.20, "#D06E09"), (.50, "#8A4806")))
        L(ramp(lw.outputs["Facing"], ((0, "#C8740F"), (.45, "#8A4A08"), (.9, "#241203"))), b.inputs["Base Color"])
        L(col, b.inputs["Emission Color"])
        L(mth("MULTIPLY", mth("MULTIPLY", ends, 1.0), ramp(lw.outputs["Facing"], ((0, 1.0), (.05, .62), (.20, .30), (.50, .10)))), b.inputs["Emission Strength"])
    else:
        x, z = mth("SUBTRACT", sep.outputs[0], LAMP[0]), mth("SUBTRACT", sep.outputs[2], LAMP[1])
        r = mth("DIVIDE", mth("SQRT", mth("ADD", mth("MULTIPLY", x, x), mth("MULTIPLY", z, z))), .0405)
        ns = N("ShaderNodeSeparateXYZ")
        L(geo.outputs["Normal"], ns.inputs[0])
        tilt = mth("POWER", mth("ABSOLUTE", ns.outputs[1]), 5.0)                                         # the ring grooves go darker
        fall = ramp(r, ((0, 1.0), (.30, .85), (.46, .26), (.80, .12), (1.0, .045)))
        L(ramp(r, ((0, "#FFFFFF"), (.45, "#EEF1F6"), (1.0, "#C6CBD2"))), b.inputs["Emission Color"])
        b.inputs["Base Color"].default_value = (.22, .23, .24, 1)
        L(mth("MULTIPLY", mth("MULTIPLY", fall, tilt), 5.0), b.inputs["Emission Strength"])


R._build = _build


# ------------------------------------------------------------------------------------------------ let-in details
def _turn(normal, up):
    """Euler angles in degrees of a box whose local x, y, z are width, depth (inward) and height on that face."""
    n = V(*normal).normalized()
    x = V(*up).cross(n).normalized()
    m = Matrix((x, -n, n.cross(x))).transposed()
    return n, n.cross(x), x, [math.degrees(a) for a in m.to_euler()]


WAIT = {}       # object name -> cutters: a part listed here is cut once at the end, in _release()


def _release(ob):
    return _carve(ob, *WAIT.pop(ob.name))


def _carve(ob, *cutters):
    """Cut a finished, bevelled part and shade it afresh: big faces stay flat, only the bevels are soft."""
    if ob.name in WAIT:
        WAIT[ob.name] += cutters
        return ob
    cut(ob, *cutters, bevel=0)
    me = ob.data
    if "custom_normal" in me.attributes:
        me.attributes.remove(me.attributes["custom_normal"])
    me.shade_smooth()
    me.set_sharp_from_angle(angle=math.radians(48))
    m = ob.modifiers.new("n", "WEIGHTED_NORMAL")
    m.mode, m.weight, m.keep_sharp = "FACE_AREA", 100, True
    return R._apply(ob)


def plate(at, w, h, t, normal, up, m, lift=0.0, bevel=.003):
    """Plate on a face: its outer side is `lift` above `at`, it goes t deep."""
    n, _, _, e = _turn(normal, up)
    c = V(*at) + n * (lift - t / 2)
    return box((w, t, h), c, m, rot=e, bevel=bevel) if bevel else kit.box((w, t, h), c, m, rot=e, bevel=0)


def pocket(obs, at, w, h, depth, normal, up):
    """Rectangular recess in the first object. The others lie under it and get a slightly larger one."""
    for i, ob in enumerate(obs):
        g = .003 * (i > 0)
        _carve(ob, plate(at, w + g, h + g, depth + g + .02, normal, up, "graphite", lift=.02, bevel=0))


def vent(obs, at, w, h, n, normal, up, depth=.016, lip=.003, rim=.009):
    """Louvre let into a real recess: dark floor, thick frame, thick slats that slope down and out, dark air between."""
    nn, u, x, _ = _turn(normal, up)
    at = V(*at)
    pocket(obs, at, w + rim * 1.2, h + rim * 1.2, depth, normal, up)
    plate(at - nn * (depth - .003), w + rim, h + rim, .002, normal, up, "soot_floor", bevel=0)
    for q in (-1, 1):
        plate(at + x * q * (w + rim) / 2, rim, h + rim * 2, depth + lip, normal, up, "graphite", lift=lip, bevel=.0015)
        plate(at + u * q * (h + rim) / 2, w + .002, rim, depth + lip, normal, up, "graphite", lift=lip, bevel=.0015)
    k, a = h / n, math.radians(35)
    ch = min(k * .60 / math.sin(a), depth * .86 / math.cos(a))
    d = nn * math.cos(a) - u * math.sin(a)
    for i in range(n):
        q = at + u * ((i + .5) * k - h / 2) - nn * (depth * .44)
        beam(q - x * (w / 2 + .001), q + x * (w / 2 + .001), (ch, max(.0028, k * .2)), (ch, max(.0028, k * .2)), "graphite", up=d.cross(x), bevel=.0008)


def sunk(ob, pts, normal, r=.0058, m="anodized"):
    """Cap screws in counterbores: the heads end level with the face, nothing stands out of the outline."""
    n = V(*normal).normalized()
    pts = [V(*p) for p in pts]
    _carve(ob, *[kit.rod(p - n * r * 1.02, p + n * .012, r * 1.42, "graphite", seg=20) for p in pts])
    screws([p - n * r * 1.04 for p in pts], n, r, m)


def spring(a, b, R_, r, turns, m="steel"):
    fr, L_ = kit.frame(a, b), (V(*b) - V(*a)).length
    k = int(turns * 14)
    loft([(fr @ V(R_ * math.cos(i * math.tau / 14), R_ * math.sin(i * math.tau / 14), L_ * i / k), r, r) for i in range(k + 1)], m, seg=8, axis_up=(.13, .21, 1))


TILT = math.radians(20)
PIVOT = V(0, 0, .634)
F, U = V(0, -math.cos(TILT), math.sin(TILT)), V(0, math.sin(TILT), math.cos(TILT))
PX = .411                                       # pod centre, left and right
WHEEL = V(.502, .338, .180)


def _P(x, f, u):
    """Pod space (x, forward, up) to the world, tilted 20 degrees about the trunnion."""
    return PIVOT + V(x, 0, 0) + F * f + U * u


def _pb(size, at, m, cutter=False, bevel=.003, rx=0):
    rot = (-math.degrees(TILT) + rx, 0, 0)
    return kit.box(size, _P(*at), m, rot=rot, bevel=0) if cutter else box(size, _P(*at), m, rot=rot, bevel=bevel)


def _ring(cx, f, w, lo, hi, k):
    return [_P(cx + x, f, u) for x, u in ((w - k, lo), (w, lo + k), (w, hi - k), (w - k, hi), (-w + k, hi), (-w, hi - k), (-w, lo + k), (-w + k, lo))]


# ------------------------------------------------------------------------------------------------ rocket pod
def _rocket_pod(s):
    part("pod_L" if s > 0 else "pod_R")
    cx, W, LO, HI = s * PX, .264, -.222, .240
    n, t = V(s, 0, 0), V(0, 0, 0)
    tubes = [(cx + a * .1535, .004 + b * .1470) for a in (-1, 0, 1) for b in (-1, 0, 1)]
    holes = [kit.rod(_P(x, .185, u), _P(x, .6, u), .0665, "shell", seg=48) for x, u in tubes]
    cuts = [
        _pb((2, .0035, 2), (cx, .175, 0), "shell", True), _pb((2, .0035, 2), (cx, -.215, 0), "shell", True),      # panel gaps round the body
    ]
    body = hull([_ring(cx, -.372, W - .060, -.054, HI - .060, .046), _ring(cx, -.345, W - .034, -.080, HI - .034, .050), _ring(cx, -.215, W, -.147, HI, .050),
          _ring(cx, -.060, W, LO, HI, .050), _ring(cx, .322, W, LO, HI, .050), _ring(cx, .336, W - .012, LO + .012, HI - .012, .046)], "shell", .005, cuts)
    WAIT[body.name] = holes                                       # the shell gets its bores, recesses and counterbores in one cut
    # dark inner body behind the gaps, with the same nine bores
    i = .010
    inner = [_ring(cx, -.360, W - .068, -.044, HI - .068, .046), _ring(cx, -.340, W - .044, -.070, HI - .044, .046), _ring(cx, -.215, W - i, -.147 + i, HI - i, .046), _ring(cx, -.060, W - i, LO + i, HI - i, .046),
             _ring(cx, .322, W - i, LO + i, HI - i, .046)]
    core = hull(inner, "graphite", 0)
    cut(core, *[kit.rod(_P(x, .185, u), _P(x, .6, u), .0665, "graphite", seg=48) for x, u in tubes], bevel=0)
    # muzzle block: dark, bolted into the shell, nine through holes
    front = [_ring(cx, f, W - i, LO + i, HI - i, .042) for f, i in ((.318, .014), (.380, .014), (.396, .024))]
    hull(front, "graphite", .003, [kit.rod(_P(x, .25, u), _P(x, .6, u), .0655, "graphite", seg=48) for x, u in tubes])
    for x, u in tubes:
        c = _P(x, .396, u)
        lathe([(.0595, -.200), (.0595, .002), (.0615, .009), (.0665, .010), (.0695, .006), (.0695, -.004), (.0655, -.006), (.0655, -.200), (.0595, -.200)], c, F, "graphite", seg=56, angle=28)
        torus(c + F * .008, F, .0640, .0032, "gunmetal", seg=56, rseg=8)
        disc(c - F * .198, F, .060, .004, "polymer", bevel=0)
        lathe([(.0455, -.092), (.0590, -.092), (.0590, -.080), (.0455, -.080), (.0455, -.092)], c, F, "yoke", seg=48, angle=30)
        for k in range(3):
            q = kit.frame(c, c + F) @ V(.0525 * math.cos(1.57 + k * 2.094), .0525 * math.sin(1.57 + k * 2.094), -.070)
            rod(q, q + F * .018, .0058, "yoke", seg=16)
        for d in (.030, .150):
            torus(c - F * d, F, .0592, .0022, "polymer", seg=40, rseg=6)
        lathe([(.0475, -.195), (.0475, -.132), (.0452, -.130), (.0452, -.123), (.0475, -.121), (.0462, -.102), (.0420, -.080), (.0345, -.058), (.0245, -.039), (.0165, -.027)], c + F * .012, F, "nose", seg=40, angle=40)
        lathe([(.0180, -.030), (.0180, -.0255), (.0150, -.0235), (.0125, -.0235), (.0095, -.014), (.0050, -.007), (0, -.005)], c + F * .012, F, "gunmetal", seg=28, angle=28)
    screws([_P(cx + a * .0768, .396, .004 + b * .0735) for a in (-1, 1) for b in (-1, 1)], F, .0062)
    screws([_P(cx + a * .0768, .396, u) for a in (-1, 1) for u in (LO + .043, HI - .043)] + [_P(cx + a * .222, .396, .004 + b * .0735) for a in (-1, 1) for b in (-1, 1)], F, .0045)
    # outside: service hatch let into the wall, with a louvre and a flush pull
    X = cx + s * W
    H = _P(X, -.030, .060)
    pocket([body, core], H, .206, .156, .020, n, U)
    plate(H - n * .0165, .204, .154, .003, n, U, "soot_floor", bevel=0)
    door = plate(H, .192, .142, .013, n, U, "shell2", lift=-.001, bevel=.003)
    vent([door], _P(X - s * .001, -.055, .060), .096, .092, 5, n, U, depth=.0148)
    pocket([door], _P(X - s * .001, .034, .060), .034, .074, .008, n, U)
    plate(_P(X - s * .008, .034, .060), .033, .073, .002, n, U, "soot_floor", bevel=0)
    plate(_P(X - s * .001, .034, .060), .012, .076, .005, n, U, "graphite", lift=.0015, bevel=.0015)
    sunk(door, [_P(X - s * .001, -.030 + a * .083, .060 + b * .058) for a in (-1, 1) for b in (-1, 1)], n, .0052)
    # screws that hold the wall panels, in counterbores
    sunk(body, [_P(X, a, b) for a in (.205, .300) for b in (-.150, .165)] + [_P(X, a, .165) for a in (-.190, .150)] + [_P(X, a, -.150) for a in (.150, .020)], n)
    back = (n * .13 + F * -.034).normalized()
    sunk(body, [_P(X - s * .034 * (-.215 - a) / .13, a, b) for a, b in ((-.240, .135), (-.320, .120), (-.240, -.050))], back)
    # toggle latches over the front panel gap
    for b in (-.045, .085):
        plate(_P(X, .175, b), .074, .034, .010, n, U, "graphite", lift=.005, bevel=.002)
        plate(_P(X, .170, b), .046, .018, .008, n, U, "graphite", lift=.0125, bevel=.003)
        kit.rod(_P(X + s * .0065, .200, b - .015), _P(X + s * .0065, .200, b + .015), .0055, "steel", seg=16)
    # flat cover under the box
    lo = _P(cx, .058, LO)
    pocket([body], lo, .250, .150, .006, -U, F)
    cover = plate(lo, .242, .142, .007, -U, F, "shell2", lift=.0005, bevel=.002)
    sunk(cover, [_P(cx + a * .108, .058 + b * .058, LO - .0005) for a in (-1, 1) for b in (-1, 1)], -U, .0050)
    # lift eyes, top screws and top louvre
    for f in (-.170, .245):
        c = _P(cx, f, HI)
        beam(c - F * .020, c + F * .020, (.030, .008), (.030, .008), "graphite", up=U, bevel=.002)
        torus(c + U * .012, V(1, 0, 0), .015, .0045, "steel", seg=24)
    sunk(body, [_P(cx + a * .180, f, HI) for a in (-1, 1) for f in (.205, .300, .145, -.185)], U)
    sunk(body, [_P(cx + a * .165, f, HI - .034 * (-.215 - f) / .13) for a in (-1, 1) for f in (-.245, -.320)], (U * .13 - F * .034).normalized())
    vent([body, core], _P(cx, -.02, HI), .200, .080, 5, U, F, depth=.018)
    _release(body)
    # back: dark blast door with louvres, hinges and the umbilical plug
    B = -F
    blast = hull([_ring(cx, f, w, a, b, .040) for f, w, a, b in ((-.350, .186, -.032, HI - .078), (-.384, .186, -.032, HI - .078), (-.390, .178, -.024, HI - .086))], "graphite", .003)
    for a in (-1, 1):
        vent([blast], _P(cx + a * .080, -.390, .067), .120, .108, 5, B, U, depth=.024, lip=.004, rim=.010)
        _pb((.050, .022, .020), (cx + a * .100, -.386, HI - .076), "alu", bevel=.004)
    sunk(blast, [_P(cx + a, -.390, b) for a in (-.160, 0, .160) for b in (-.006, .140)], B, .0055)


# ------------------------------------------------------------------------------------------------ chassis
def _deck(y):
    """Height of the deck plate at y; its ends slope down."""
    return .262 + .1 * (1 - .24 * max(0, abs(y) - .33) / .118)


def _corner(sx, sy):
    """Forged swing arm on a hip motor, coil damper on a hull tower, mudguard and wheel."""
    part("fold")
    ax = V(sx, 0, 0)
    hip, hub = V(sx * .386, sy * .088, .292), V(sx * .386, sy * WHEEL.y, WHEEL.z)
    disc(hip - ax * .035, ax, .064, .05, "graphite")
    actuator(hip + ax * .088, ax, .066, .120, body="graphite", face="graphite")
    m0 = hip + ax * .044
    lathe([(.0655, -.011), (.0745, -.011), (.0760, -.009), (.0760, .009), (.0745, .011), (.0655, .011), (.0655, -.011)], m0, ax, "yoke", seg=64, angle=30)
    for q in (-1, 1):
        box((.022, .012, .020), m0 + V(0, q * .0085, .080), "yoke", bevel=.002)
    rod(m0 + V(0, -.020, .082), m0 + V(0, .020, .082), .0045, "steel", seg=6)
    d = (hub - hip).normalized()
    e = ax.cross(d)
    arc = lambda c, r, a0, a1, k: [c + (d * math.cos(math.radians(t)) + e * math.sin(math.radians(t))) * r for t in [a0 + (a1 - a0) * i / k for i in range(k + 1)]]  # noqa: E731
    mid = lambda t, o: hip.lerp(hub, t) + e * o  # noqa: E731
    line = arc(hub, .070, -118, 118, 16) + [mid(.56, .040), mid(.38, .040)] + arc(hip, .058, 62, 298, 14) + [mid(.38, -.040), mid(.56, -.040)]
    arm = prism([(p.y, p.z) for p in line], .046, "shell", axis="x", at=sx * .386, bevel=.005)
    # the hub end is a clamp: slot in the nose, dark cap with two bolts across it
    nose = hub + V(0, sy * .062, 0)
    _carve(arm, bit((.10, .060, .006), nose))
    box((.032, .016, .050), hub + V(0, sy * .068, 0), "graphite", bevel=.003)
    for o in (-.0145, .0145):
        R.hexbolt(hub + V(0, sy * .076, o), (0, sy, 0), .0062, "steel")
    # dark inlay along the arm, motor cover on the hub
    for q in (-1, 1):
        beam(mid(.26, 0) + ax * q * .0225, mid(.62, 0) + ax * q * .0225, (.004, .046), (.004, .050), "graphite", up=e, bevel=.0015)
        screws([mid(t, 0) + ax * q * .0245 for t in (.31, .57)], ax * q, .0060)
    disc(hub + ax * .026, ax, .056, .016, "graphite")
    disc(hub - ax * .026, ax, .046, .012, "graphite")
    disc(hub - ax * .031, ax, .030, .010, "alu")
    ring_of(screw, hub - ax * .032, -ax, .038, 6, r=.0040)
    # coil damper between a pin on the arm and the hull tower
    lo, hi = V(sx * .341, sy * .392, .166), V(sx * .341, sy * .392, .347)
    rod(lo - ax * .012, lo + ax * .026, .0105, "steel", seg=24)
    disc(lo, ax, .017, .020, "graphite", seg=32)
    rod(lo + V(0, 0, .012), lo + V(0, 0, .085), .0125, "graphite", seg=28)
    rod(lo + V(0, 0, .080), hi - V(0, 0, .010), .0070, "chrome", seg=24)
    disc(lo + V(0, 0, .030), (0, 0, 1), .0205, .007, "graphite", seg=36)
    disc(hi - V(0, 0, .022), (0, 0, 1), .0205, .007, "graphite", seg=36)
    spring(lo + V(0, 0, .035), hi - V(0, 0, .027), .0160, .0036, 5.5)
    disc(hi, (0, 1, 0), .015, .022, "graphite", seg=32)
    # hose from a gland on the hull to the wheel motor
    rod((sx * .290, sy * .200, .312), (sx * .318, sy * .200, .334), .011, "graphite", seg=6)
    R.hose([V(sx * .316, sy * .200, .332), V(sx * .338, sy * .218, .338), V(sx * .347, sy * .262, .300), V(sx * .345, sy * .300, .245), V(sx * .352, sy * .318, .205)], r=.0062)
    # hull tower: two bolted cheeks that carry the damper pin and the mudguard
    part("case")
    tower = [(.225, .335), (.285, .268), (.318, .292), (.360, .334), (.362, .366), (.352, .376), (.262, .362)]
    for y in (.362, .422):
        cheek = prism([(sx * a, b) for a, b in tower], .012, "graphite", axis="y", at=sy * y, bevel=.002)
        cut(cheek, kit.rod((sx * .306, sy * (y - .02), .334), (sx * .306, sy * (y + .02), .334), .0165, "graphite", seg=28), bevel=0)
    rod((sx * .341, sy * .352, .347), (sx * .341, sy * .432, .347), .0085, "steel", seg=24)
    for y in (.352, .432):
        disc((sx * .341, sy * y, .347), (0, 1, 0), .0135, .006, "graphite", seg=6, bevel=0)
    box((.070, .062, .010), (sx * .325, sy * .392, .374), "graphite", bevel=.002)
    screws([(sx * a, sy * y, .379) for a in (.308, .342) for y in (.380, .404)], (0, 0, 1), .0055)
    part("fold")
    # mudguard: thin ceramic arch that moves with the wheel, on a dark strut from the hub
    path = [(.152, .366), (.190, .396), (.398, .396), (.486, .350), (.520, .290)]
    strut = prism([(sy * q, z) for q, z in ((.300, .172), (.376, .172), (.374, .235), (.430, .376), (.416, .398), (.240, .398), (.230, .378), (.302, .235))], .0085, "graphite", axis="x", at=sx * .4135, bevel=.002)
    cut(strut, kit.prism([(sy * q, z) for q, z in ((.338, .258), (.392, .368), (.280, .368))], .05, "graphite", axis="x", at=sx * .4135, bevel=0), bevel=.0015)
    screws([(sx * .4092, sy * q, .386) for q in (.262, .338, .404)], (-sx, 0, 0), .0052)
    rings = []
    for i, (y, z) in enumerate(path):
        p0, p1 = path[max(0, i - 1)], path[min(len(path) - 1, i + 1)]
        ty, tz = p1[0] - p0[0], p1[1] - p0[1]
        k = math.hypot(ty, tz)
        ny, nz = -tz / k, ty / k
        h = .021 / max(.2, math.cos(math.atan2(tz, ty) - math.atan2(path[i][1] - p0[1], path[i][0] - p0[0])) if i else 1)
        x0, x1, c = .414, .591, .013
        sec = [(x0, 0), (x1, -.016), (x1, h - c), (x1 - c * 1.6, h), (x0 + c, h), (x0, h - c * .7)]
        rings.append([V(sx * x, sy * (y + ny * o), z + nz * o) for x, o in sec])
    guard = hull(rings, "shell", .0035, [bit((.3, .0035, .2), (sx * .5, sy * .345, .40))])
    box((.150, .16, .010), (sx * .505, sy * .32, .393), "graphite", bevel=0)
    sunk(guard, [(sx * x, sy * y, .417) for x in (.445, .556) for y in (.225, .322, .372)], (0, 0, 1), .0050)
    part("wheel_" + ("F" if sy < 0 else "R") + ("L" if sx > 0 else "R"))
    airless((sx * WHEEL.x, sy * WHEEL.y, WHEEL.z), sx, WHEEL.z, .165)


def _case():
    part("case")
    half = [(0, .138), (.235, .138), (.318, .205), (.326, .262), (.318, .300), (.262, .358), (0, .362)]

    def ring(y, sw, zs, zo=0):
        return [V(x * sw, y, .262 + (z - .262) * zs + zo) for x, z in mirror(half)]
    cuts = [slab("z", .268, .026), bit((1.4, .0035, .5), (0, -.300, .52)), bit((1.4, .0035, .5), (0, .300, .52))]
    body = hull([ring(-.478, .74, .52), ring(-.448, .87, .76), ring(-.330, 1, 1), ring(.330, 1, 1), ring(.448, .87, .76), ring(.478, .74, .52)], "shell", .006, cuts,
         core="visor", inset=.007)
    inner = kit.S.parts["case"]["objs"][-2]                       # dark body under the panel gaps
    # belly: skid plate with two runners, a bolted cover and an air intake
    skid = prism([(-.36, .142), (-.30, .112), (.30, .112), (.36, .142)], .34, "graphite", bevel=.005)
    dn = (0, 0, -1)
    pocket([skid], (0, -.110, .112), .200, .230, .007, dn, (0, 1, 0))
    lid = plate((0, -.110, .112), .190, .220, .008, dn, (0, 1, 0), "shell2", lift=-.001, bevel=.002)
    sunk(lid, [(a * .080, -.110 + b * .095, .113) for a in (-1, 1) for b in (-1, 0, 1)], dn, .0062)
    vent([skid], (0, .140, .112), .170, .150, 5, dn, (0, 1, 0), depth=.018)
    for s in (-1, 1):
        prism([(-.345, .136), (-.292, .104), (.292, .104), (.345, .136), (.292, .118), (-.292, .118)], .024, "gunmetal", at=s * .142, bevel=.002)
    # hip carriers: one dark plate per side for both arm motors, with ribs up to the shoulder of the hull
    for s in (-1, 1):
        prism([(-.176, .222), (-.150, .196), (.150, .196), (.176, .222), (.176, .286), (.158, .306), (-.158, .306), (-.176, .286)], .024, "graphite", at=s * .331, bevel=.003)
        for y in (-.165, 0, .165):
            prism([(s * a, b) for a, b in ((.255, .352), (.300, .290), (.343, .290), (.343, .312), (.275, .366))], .014, "graphite", axis="y", at=y, bevel=.002)
        for y, z in ((0, .222), (-.158, .222), (.158, .222), (-.080, .212), (.080, .212)):
            R.hexbolt((s * .343, y, z), (s, 0, 0), .0085, "gunmetal")
    for sy in (-1, 1):
        n = V(0, sy, 0)
        # ends: intake below the glass band, three cameras in it, tow eyes
        nose = box((.300, .030, .044), (0, sy * .471, .2305), "graphite", bevel=.003)
        if sy < 0:
            vent([nose], (0, sy * .486, .2305), .264, .024, 2, n, (0, 0, 1), depth=.018, lip=.002, rim=.007)
        else:                                      # tail: tow hitch and two sockets with caps
            box((.090, .016, .052), (0, .489, .2275), "yoke", bevel=.003)
            screws([(q * .036, .497, .2275 + o) for q in (-1, 1) for o in (-.017, .017)], n, .0048)
            for o in (-.012, .012):
                box((.040, .036, .008), (0, .511, .2275 + o), "yoke", bevel=.003)
            rod((0, .517, .203), (0, .517, .254), .0062, "steel", seg=24)
            disc((0, .517, .255), (0, 0, 1), .0100, .005, "steel", seg=24)
            for q in (-1, 1):
                disc((q * .098, .490, .2305), n, .0185, .012, "yoke", seg=40)
                disc((q * .098, .498, .2305), n, .0135, .010, "graphite", seg=32)
                box((.007, .008, .022), (q * .098, .504, .2305), "graphite", bevel=.002)
        for x in ((-.085, 0, .085) if sy < 0 else (-.085, .085)):
            optic((x, sy * .4835, .268), n, .0115, depth=.014)
        for s in (-1, 1):
            box((.036, .040, .030), (s * .188, sy * .474, .222), "alu", bevel=.004)
            torus((s * .188, sy * .500, .222), (1, 0, 0), .015, .0052, "steel", seg=24)
            sunk(body, [(s * a, sy * .478, .295) for a in (.170, .110)], n, .0050)
        for sx in (-1, 1):
            _corner(sx, sy)
            part("case")
    # deck: battery hatch let into the front slope, two louvres in the rear slope, screws in counterbores
    a, b = V(0, -.2034, 1).normalized(), V(0, .2034, 1).normalized()
    c = V(0, -.388, _deck(.388))
    pocket([body, inner], c, .188, .094, .010, a, (0, 1, 0))
    plate(c - a * .008, .188, .094, .002, a, (0, 1, 0), "soot_floor", bevel=0)
    lid = plate(c, .180, .086, .010, a, (0, 1, 0), "shell2", lift=.001, bevel=.002)
    up = V(0, 1, .2034).normalized()
    sunk(lid, [c + a * .001 + V(x * .078, 0, 0) + up * y * .031 for x in (-1, 1) for y in (-1, 1)], a, .0052)
    pocket([lid], c + a * .001 - up * .016, .062, .030, .006, a, (0, 1, 0))
    plate(c - a * .0042 - up * .016, .061, .029, .002, a, (0, 1, 0), "soot_floor", bevel=0)
    plate(c + a * .001 - up * .016, .064, .010, .004, a, (0, 1, 0), "graphite", lift=.001, bevel=.0015)
    for s in (-1, 1):
        vent([body, inner], (s * .150, .390, _deck(.390)), .110, .056, 4, b, (0, 1, 0), depth=.018)
        sunk(body, [(s * .226, y, .362) for y in (-.270, .270, -.150, .150)], (0, 0, 1), .0052)
        for y, q in ((-.352, a), (-.425, a), (.352, b), (.425, b)):
            sunk(body, [(s * .222, y, _deck(y))], q, .0052)


# ------------------------------------------------------------------------------------------------ mount, lamp and core
def _turret():
    part("turret")
    c = V(0, .0, 0)
    disc((0, 0, .366), (0, 0, 1), .215, .016, "graphite", seg=72)
    ring_of(screw, (0, 0, .3735), (0, 0, 1), .200, 24, r=.0042)
    disc((0, 0, .380), (0, 0, 1), .180, .018, "rubber", seg=72)
    disc((0, 0, .392), (0, 0, 1), .165, .012, "graphite", seg=72)
    # pedestal and head: dark structure, ceramic cap and cheeks
    prism([(-.215, .396), (.165, .396), (.150, .470), (.125, .800), (-.120, .800), (-.225, .745), (-.255, .600)], .150, "graphite", bevel=.008)
    side = [(-.262, .588), (-.205, .470), (-.150, .440), (.060, .440), (.060, .490), (-.110, .505), (-.170, .560), (-.200, .690), (-.240, .700)]
    for s in (-1, 1):
        prism(side, .012, "shell", axis="x", at=s * .080, bevel=.003)
        screws([(s * .086, y, z) for y, z in ((-.222, .585), (-.165, .482), (.035, .465), (-.215, .680))], (s, 0, 0), .0042)
        # trunnion: sealed tilt motor, bellows and mounting plate on the pod
        ax = V(s, 0, 0)
        disc((s * .083, 0, .634), ax, .094, .018, "graphite", seg=56)
        ring_of(screw, V(s * .092, 0, .634), ax, .084, 12, r=.0040)
        bellows((s * .088, 0, .634), (s * .134, 0, .634), .074, 3)
        disc((s * .141, 0, .634), ax, .092, .014, "alu", seg=56)
        # pod harness
        loom([V(s * .070, -.14, .775), V(s * .096, -.165, .800), V(s * .122, -.150, .800), V(s * .140, -.120, .775), V(s * .152, -.10, .745)], n=3, r=.0046, spread=.005, seed=8 + s)
    # pedestal front: louvre, cable run up to the lamp
    n = V(0, -.98, -.19).normalized()
    pf = V(0, -.2365, .505)
    up = V(0, -.19, .98).normalized()
    face = plate(pf, .116, .130, .024, n, up, "graphite", lift=.006, bevel=.003)
    vent([face], pf + n * .006, .076, .084, 5, n, up, depth=.018)
    sunk(face, [pf + n * .006 + V(a * .049, 0, 0) + up * b for a in (-1, 1) for b in (-.057, .057)], n, .0042)
    for s in (-1, 1):
        loom([V(s * .105, -.135, .395), V(s * .100, -.165, .420), V(s * .092, -.205, .455), V(s * .070, -.248, .520), V(s * .058, -.252, .580), V(s * .050, -.235, .610)], n=3, r=.0046, spread=.004, seed=21 + s)
    cap = [(0, .792), (.082, .792), (.086, .812), (.062, .846), (0, .848)]

    def cr(y, sw, z0, z1):
        return [V(x * sw, y, z0 + (z - .792) / .056 * (z1 - z0)) for x, z in mirror(cap)]
    cap_ = hull([cr(-.262, .82, .716, .748), cr(-.235, .95, .736, .782), cr(-.130, 1, .794, .846), cr(.110, 1, .794, .846), cr(.150, .84, .792, .828)], "shell", .004,
         [slab("y", -.055, .0035)], core="graphite", inset=.005)
    sunk(cap_, [(a * .045, y, .846) for a in (-1, 1) for y in (-.105, -.080, -.030)], (0, 0, 1), .0046)
    part("sensor")
    disc((0, .045, .850), (0, 0, 1), .044, .012, "graphite", seg=40)
    drum_sensor((0, .045, .855), .038, .062)
    # round lamp in a deep hood
    part("lamp")
    z = .648
    lathe([(.050, .0), (.066, .004), (.066, .020), (.061, .024), (.061, .032), (.066, .036), (.066, .050), (.061, .054), (.061, .062), (.069, .068), (.070, .104), (.066, .110), (.058, .110),
           (.054, .098), (.054, .080), (.050, 0)], (0, -.238, z), (0, -1, 0), "graphite", seg=64, angle=28)
    lathe([(.0545, .088), (.046, .080), (.040, .078), (.040, .070), (.0545, .070), (.0545, .088)], (0, -.238, z), (0, -1, 0), "alu", seg=56, angle=60)
    # lens: bright bull's-eye, then stepped rings that fall off to the rim
    rings = [(0, .0085), (.006, .0082), (.0115, .0066), (.0150, .0040)]
    for q in (.0150, .0212, .0274, .0336):
        rings += [(q + .0006, .0018), (q + .0014, .0052), (q + .0050, .0040)]
    rings += [(.0400, .0018), (.0405, -.004)]
    lathe(rings, (0, -.312, z), (0, -1, 0), "lamp", seg=72, angle=25)
    torus((0, -.319, z), (0, 1, 0), .0412, .0034, "anodized", seg=56)
    ring_of(screw, (0, -.3475, z), (0, -1, 0), .062, 8, start=.39, r=.0030)

    # power core: amber glass cell in a dark cage, on its own rails behind the mount
    part("core")
    y0, zc = .215, CORE_Z - LIFT
    box((.200, .060, .220), (0, .165, zc), "carbon", bevel=.004)
    frame_ = kit.box((.262, .120, .300), (0, y0 + .035, zc), "graphite", bevel=0)
    cut(frame_, kit.box((.214, .10, .252), (0, y0 + .070, zc), "graphite", bevel=0), kit.box((.4, .050, .205), (0, y0 + .040, zc), "graphite", bevel=0), bevel=.005)
    box((.216, .010, .254), (0, y0 + .017, zc), "core_deep", bevel=0)
    # fifteen glass cells, five columns by three rows, each in its own dark sockets with air between the columns
    for i in range(5):
        x = (i - 2) * .0420
        for j in (-1, 0, 1):
            c, k = V(x, y0 + .050, zc + j * ROW), ROW / 2
            lathe([(.0110, -k + .003), (.0160, -k + .007), (.0172, -k + .012), (.0172, k - .012), (.0160, k - .007), (.0110, k - .003)], c, (0, 0, 1), "core_glass", seg=36, angle=50)
            for q in (-1, 1):
                disc(c + V(0, 0, q * (k - .0055)), (0, 0, 1), .0190, .013, "graphite", seg=36, bevel=.0015)
                disc(c + V(0, 0, q * (k - .0130)), (0, 0, 1), .0182, .003, "alu", seg=36, bevel=0)
    for i in range(4):                                             # fins between the columns keep the gaps dark
        box((.0035, .030, .250), ((i - 1.5) * .0420, y0 + .036, zc), "soot_floor", bevel=0)
    # guard: stepped bezel, two cross bars and their brackets
    for q in (-1, 1):
        box((.014, .016, .254), (q * .1015, y0 + .082, zc), "gunmetal", bevel=.004)
        box((.214, .016, .014), (0, y0 + .082, zc + q * .1205), "gunmetal", bevel=.004)
        box((.236, .016, .015), (0, y0 + .087, zc + q * ROW / 2), "graphite", bevel=.004)
        for s in (-1, 1):
            box((.014, .080, .015), (s * .1265, y0 + .055, zc + q * ROW / 2), "graphite", bevel=.003)
    sunk(frame_, [(s * .1195, y0 + .095, zc + h) for s in (-1, 1) for h in (-.136, -.080, 0, .080, .136)] + [(0, y0 + .095, zc + h) for h in (-.138, .138)], (0, 1, 0), .0058)
    for s in (-1, 1):                                              # feet that stand on the two rails
        box((.040, .070, .020), (s * .070, y0 + .035, .440), "graphite", bevel=.003)
    box((.075, .024, .020), (0, y0 + .070, zc + .158), "alu", bevel=.004)
    for s in (-1, 1):
        beam((s * .070, .10, .425), (s * .070, y0 + .080, .425), (.022, .026), (.022, .020), "graphite", bevel=.003)
        loom([V(s * .085, y0 + .055, .450), V(s * .095, y0 + .075, .425), V(s * .110, y0 + .065, .392), V(s * .130, y0 + .030, .372), V(s * .150, y0 + .0, .360)], n=3, r=.005, spread=.005, seed=14 + s)


def locker():
    """1.36 m rocket carrier."""
    _case()
    _turret()
    for s in (-1, 1):
        _rocket_pod(s)
    for name, p in kit.S.parts.items():            # everything above the turntable goes up, a race ring fills the step
        if name.startswith(("turret", "sensor", "lamp", "core", "pod")):
            for o in p["objs"]:
                o.data.transform(Matrix.Translation((0, 0, LIFT)))
    part("race")
    lathe([(.222, .358), (.222, .368), (.212, .372), (.212, .378), (.222, .382), (.222, .384), (.190, .386)], (0, 0, 0), (0, 0, 1), "yoke", seg=96, angle=28)

"""GANTRY: 14 m four-legged bridge machine, same maker as fighter() and heavy() in style_c.py. Metres, front is -Y."""
import math
import time

import bpy
from mathutils import Matrix

import kit
import real as R
import style_c
from style_c import *  # noqa: F401,F403
from style_c import V, Vector, bellows, drum_sensor, frame, hull, pod, slab, airless, screws  # noqa: F401
from style_c import bit, mirror  # noqa: F401
from real import (LIB, beam, box, cable, cut, cylinder, disc, finish, grille, lathe, optic, paint, part, prism, ring_of, rod, screw, torus)

# lower legs carry silt and rust; everything else is the maker's normal paint
paint("shell_lo", "#B0AEA4", under="#3A3B3B", rough=.55, wear=.7, dust=.8, streak=.7, grain=.0012, bump=.03, rv=.12)
paint("shell2_lo", "#A19F95", under="#3A3B3B", rough=.6, wear=.8, dust=.8, streak=.75, grain=.0012, bump=.04, rv=.14)
paint("graphite_lo", "#2E3032", under="#5A5D5F", rough=.55, wear=.6, dust=.7, streak=.4, grain=.0012, bump=.04, rv=.12)
paint("yoke", "#6E706F", under="#8A8B8C", rough=.48, metal=.4, wear=.25, dust=.35, streak=.3, grain=.0012, bump=.03, rv=.12)
paint("bearing", "#3E4143", under="#8A8B8C", rough=.40, metal=.7, wear=.2, dust=.3, streak=.4, grain=.0012, bump=.03, rv=.14)
for _m in ("shell", "shell2"):
    LIB[_m]["dust"] = .34                               # less cloud on the flat tops
LIB["red_dim"] = dict(col="#E0220F", emit=1.5)
LIB["amber_bar"] = dict(col="#F78B12", emit=.50)
LIB["amber_back"] = dict(col="#8A3204", emit=.30)
LIB["lamp_white"] = dict(col="#F7F6F1", emit=2.6)
LIB["red_bar"] = dict(col="#C80F07", emit=1.35)          # glowing tube: bright middle, dark red edges
LIB["red_deep"] = dict(col="#5A0704", emit=.22)         # back of a slot behind the tube
paint("nose", "#CFCDC2", under="#57534B", rough=.55, wear=.4, dust=.3, streak=.2, grain=.002, bump=.03, rv=.1)
SOILED = {"shell_lo": 1.0, "shell2_lo": 1.0, "graphite_lo": .55}
_plain_build = R._build


def _build(m, scale):
    """The kit's paint, plus a line of rust-brown mud that fades out up the leg."""
    _plain_build(m, scale)
    nt = m.node_tree
    if m.name == "amber_bar":                   # lit from inside, but still polished glass
        b = next(n for n in nt.nodes if n.type == "BSDF_PRINCIPLED")
        b.inputs["Base Color"].default_value = (*kit.lin("#7A3A06"), 1)
        b.inputs["Roughness"].default_value = .10
        b.inputs["Coat Weight"].default_value, b.inputs["Coat Roughness"].default_value = 1, .04
        lw, mr = nt.nodes.new("ShaderNodeLayerWeight"), nt.nodes.new("ShaderNodeMapRange")
        lw.inputs[0].default_value = .5
        nt.links.new(lw.outputs["Facing"], mr.inputs[0])
        for i, q in enumerate((0, .85, LIB[m.name]["emit"] * 1.25, LIB[m.name]["emit"] * .22)):
            mr.inputs[i + 1].default_value = q
        geo, sep = nt.nodes.new("ShaderNodeNewGeometry"), nt.nodes.new("ShaderNodeSeparateXYZ")          # and darker toward the caps
        sub, ab, end, mul = nt.nodes.new("ShaderNodeMath"), nt.nodes.new("ShaderNodeMath"), nt.nodes.new("ShaderNodeMapRange"), nt.nodes.new("ShaderNodeMath")
        sub.operation, ab.operation, mul.operation = "SUBTRACT", "ABSOLUTE", "MULTIPLY"
        sub.inputs[1].default_value = 10.92
        nt.links.new(geo.outputs["Position"], sep.inputs[0])
        nt.links.new(sep.outputs[2], sub.inputs[0])
        nt.links.new(sub.outputs[0], ab.inputs[0])
        nt.links.new(ab.outputs[0], end.inputs[0])
        for i, q in enumerate((.16, .50, 1.0, .22)):
            end.inputs[i + 1].default_value = q
        nt.links.new(mr.outputs[0], mul.inputs[0])
        nt.links.new(end.outputs[0], mul.inputs[1])
        nt.links.new(mul.outputs[0], b.inputs["Emission Strength"])
    if m.name == "red_bar":
        b = next(n for n in nt.nodes if n.type == "BSDF_PRINCIPLED")
        b.inputs["Base Color"].default_value = (*kit.lin("#2A0503"), 1)
        b.inputs["Roughness"].default_value = .15
        lw, mr = nt.nodes.new("ShaderNodeLayerWeight"), nt.nodes.new("ShaderNodeMapRange")
        lw.inputs[0].default_value = .5
        nt.links.new(lw.outputs["Facing"], mr.inputs[0])
        for i, q in enumerate((.02, .60, LIB[m.name]["emit"], LIB[m.name]["emit"] * .05)):
            mr.inputs[i + 1].default_value = q
        nt.links.new(mr.outputs[0], b.inputs["Emission Strength"])
    if m.name == "lamp_white":                  # stepped lens: hot middle, each ring bright inside and dimmer outside, dark step between
        b = next(n for n in nt.nodes if n.type == "BSDF_PRINCIPLED")
        b.inputs["Base Color"].default_value = (.05, .05, .05, 1)
        b.inputs["Roughness"].default_value = .12
        geo, sep = nt.nodes.new("ShaderNodeNewGeometry"), nt.nodes.new("ShaderNodeSeparateXYZ")
        com, ln = nt.nodes.new("ShaderNodeCombineXYZ"), nt.nodes.new("ShaderNodeVectorMath")
        sub, rmp, mul = nt.nodes.new("ShaderNodeMath"), nt.nodes.new("ShaderNodeValToRGB"), nt.nodes.new("ShaderNodeMath")
        sub.operation, ln.operation, mul.operation = "SUBTRACT", "LENGTH", "MULTIPLY"
        sub.inputs[1].default_value, mul.inputs[1].default_value = LAMP_Z, 6.0
        nt.links.new(geo.outputs["Position"], sep.inputs[0])
        nt.links.new(sep.outputs[0], com.inputs[0])
        nt.links.new(sep.outputs[2], sub.inputs[0])
        nt.links.new(sub.outputs[0], com.inputs[2])
        nt.links.new(com.outputs[0], ln.inputs[0])
        nt.links.new(ln.outputs["Value"], rmp.inputs[0])
        stops = [(0, 1.0), (.085, .85), (.100, .10)]
        for r0, r1, a, z in LAMP_RINGS:
            stops += [(r0 + .006, a), (r1 - .006, z), (r1, .035)]
        el = rmp.color_ramp.elements
        for k, (r, v) in enumerate(stops):
            e = el[k] if k < 2 else el.new(r)
            e.position, e.color = r, (v, v, v, 1)
        nt.links.new(rmp.outputs[0], mul.inputs[0])
        nt.links.new(mul.outputs[0], b.inputs["Emission Strength"])
    if m.name not in SOILED:
        return
    N, L = nt.nodes.new, nt.links.new
    b = next(n for n in nt.nodes if n.type == "BSDF_PRINCIPLED")
    src = b.inputs["Base Color"].links[0].from_socket
    geo, sep = N("ShaderNodeNewGeometry"), N("ShaderNodeSeparateXYZ")
    L(geo.outputs["Position"], sep.inputs[0])

    def rng(v, a, z, c=0., d=1.):
        n = N("ShaderNodeMapRange")
        n.interpolation_type = "SMOOTHSTEP"
        L(v, n.inputs[0])
        for i, q in enumerate((a, z, c, d)):
            n.inputs[i + 1].default_value = q
        return n.outputs[0]

    def noise(size, stretch):
        mp, n = N("ShaderNodeMapping"), N("ShaderNodeTexNoise")
        mp.inputs["Scale"].default_value = stretch
        L(geo.outputs["Position"], mp.inputs[0])
        n.inputs["Scale"].default_value, n.inputs["Detail"].default_value, n.inputs["Roughness"].default_value = 1 / size, 8, .65
        L(mp.outputs[0], n.inputs[0])
        return n.outputs[0]

    def mth(op, a, c):
        n = N("ShaderNodeMath")
        n.operation, n.use_clamp = op, True
        for i, v in enumerate((a, c)):
            if isinstance(v, (int, float)):
                n.inputs[i].default_value = v
            else:
                L(v, n.inputs[i])
        return n.outputs[0]
    h = rng(sep.outputs[2], .8, 6.0, .47, 0.)
    n = mth("ADD", mth("MULTIPLY", noise(.42, (1, 1, .20)), .6), mth("MULTIPLY", noise(.10, (1, 1, 1)), .4))
    f = mth("MULTIPLY", rng(mth("ADD", h, mth("SUBTRACT", n, .5)), .24, .56), .80 * SOILED[m.name])
    mx = N("ShaderNodeMix")
    mx.data_type = "RGBA"
    L(f, mx.inputs[0])
    L(src, mx.inputs[6])
    mx.inputs[7].default_value = (*kit.lin("#59432F"), 1)
    L(mx.outputs[2], b.inputs["Base Color"])


R._build = _build
GAP = .034
LAMP_Z = 11.0
LAMP_RINGS = [(.105, .165, .42, .26), (.165, .225, .27, .15), (.225, .285, .15, .07)]        # from, to, light inside, light outside


def hull(rings, material, bevel=.005, cuts=(), core=None, inset=.010, seg=2, deep=()):
    """style_c.hull, plus deep: functions that make cutters which go through the dark core as well, for real recesses."""
    more = [f() for f in deep]
    if not core or not deep:
        return style_c.hull(rings, material, bevel, list(cuts) + more, core, inset, seg)
    before = {o for p in kit.S.parts.values() for o in p["objs"]}
    ob = style_c.hull(rings, material, bevel, list(cuts) + more, core, inset, seg)
    new = [o for p in kit.S.parts.values() for o in p["objs"] if o not in before and o != ob]
    cut(new[0], *[f() for f in deep], bevel=0)
    return ob


# ------------------------------------------------------------------------------------------------ helpers for a big machine
class Limb:
    """Frame along a limb. out: outboard side, fwd: away from the machine's middle, both square to the limb."""

    def __init__(self, a, b, sx, sy):
        self.a, self.b = Vector(a), Vector(b)
        self.d = (self.b - self.a).normalized()
        self.L = (self.b - self.a).length
        self.fwd = (V(0, sy, 0) - self.d * self.d.y * sy).normalized()
        o = self.fwd.cross(self.d)
        self.out = o if o.x * sx > 0 else -o

    def p(self, t, out=0., fwd=0.):
        """t in metres from a."""
        return self.a + self.d * t + self.out * out + self.fwd * fwd

    def shell(self, secs, material, core="graphite", cuts=(), bevel=.03, inset=.055, gaps=(), deep=()):
        """secs: (t, half width, reach fwd, reach back, chamfer in metres)"""
        rings = []
        for t, w, f, k, c in secs:
            rings.append([self.p(t, x, y) for x, y in ((w - c, -k), (w, -k + c), (w, f - c), (w - c, f), (-w + c, f), (-w, f - c), (-w, -k + c), (-w + c, -k))])
        cs = list(cuts)
        for t in gaps:
            cs.append(kit.beam(self.p(t - GAP / 2), self.p(t + GAP / 2), (3, 3), (3, 3), material, up=self.fwd, bevel=0))
        self.secs = secs
        return hull(rings, material, bevel, cs, core, inset, deep=deep)

    def sec(self, t):
        """Half width, reach fwd, reach back, chamfer of the last shell at t."""
        S = self.secs
        for a, b in zip(S, S[1:]):
            if t <= b[0] or b is S[-1]:
                k = min(1, max(0, (t - a[0]) / (b[0] - a[0])))
                return [x + (y - x) * k for x, y in zip(a[1:], b[1:])]

    def face(self, side, t0, t1, off=0.):
        """Flat working plane on one side of the last shell (out, in, fwd or back), following its taper."""
        pick = {"out": (0, self.out), "in": (0, -self.out), "fwd": (1, self.fwd), "back": (2, -self.fwd)}[side]
        n = pick[1]
        e = self.fwd if side in ("out", "in") else self.out
        return Face(self.p(t0) + n * self.sec(t0)[pick[0]] + e * off, self.p(t1) + n * self.sec(t1)[pick[0]] + e * off, n)

    def flange(self, t, material, over=.034, w=.085, n=(2, 2), faces=("out", "in", "fwd"), r=.021):
        """Bolted split flange across a panel gap: one raised band on each side of it."""
        for s in (-1, 1):
            rr = []
            for q in (t + s * GAP / 2, t + s * (GAP / 2 + w)):
                a, f, k, c = self.sec(q)
                a, f, k = a + over, f + over, k + over
                rr.append([self.p(q, x, y) for x, y in ((a - c, -k), (a, -k + c), (a, f - c), (a - c, f), (-a + c, f), (-a, f - c), (-a, -k + c), (-a + c, -k))])
            style_c.hull(rr if s > 0 else rr[::-1], material, .012)
            m = t + s * (GAP + w) / 2
            a, f, k, c = self.sec(m)
            for side in faces:
                fc = self.face(side, m - .01, m + .01)
                lo, hi = (-k + c, f - c) if side in ("out", "in") else (-a + c, a - c)
                cnt = n[0] if side in ("out", "in") else n[1]
                e = self.fwd if side in ("out", "in") else self.out
                for i in range(cnt):
                    v = lo + .05 + (hi - lo - .10) * (i / (cnt - 1) if cnt > 1 else .5)
                    screw(fc.p0 + fc.d * .01 + e * v + fc.n * (over - .002), fc.n, r, "anodized")

    def block(self, t0, t1, w, h, out=0., fwd=0., material="shell", raw=True):
        """Square bar along the limb; w across (outboard), h fore and aft."""
        return kit.beam(self.p(t0, out, fwd), self.p(t1, out, fwd), (w, h), (w, h), material, up=self.fwd, bevel=0)

    def plate(self, t, l, w, n, at, off=0., th=.05, material="shell2", bolts=True, bevel=.012):
        """Hatch on a face: n outward normal, at distance of the face from the axis, off sideways."""
        side = n.cross(self.d)
        c = self.a + self.d * t + n * (at - th * .25) + side * off
        beam(c - self.d * l / 2, c + self.d * l / 2, (w, th), (w, th), material, up=n, bevel=bevel)
        if bolts:
            nx = max(2, int(l / .45) + 1)
            screws([c + n * (th / 2 - .002) + self.d * (i / (nx - 1) - .5) * (l - .11) + side * s * (w / 2 - .055) for i in range(nx) for s in (-1, 1)], n, .017)
        return c


class Face:
    """Plane on a panel: u runs along from p0 to p1, v across, h out of the panel. All in metres."""

    def __init__(self, p0, p1, n):
        self.p0, self.p1 = Vector(p0), Vector(p1)
        self.d = (self.p1 - self.p0).normalized()
        self.L = (self.p1 - self.p0).length
        self.v = Vector(n).cross(self.d).normalized()
        self.n = self.d.cross(self.v).normalized()

    def at(self, u, v=0., h=0.):
        return self.p0 + self.d * u + self.v * v + self.n * h

    def bar(self, u0, u1, w, h0, h1, material, v=0., bevel=.012, w1=None):
        m = (h0 + h1) / 2
        return beam(self.at(u0, v, m), self.at(u1, v, m), (w, h1 - h0), (w1 or w, h1 - h0), material, up=self.n, bevel=bevel)

    def hatch(self, w, material, dark="graphite", hand=1, pull=True):
        """Service hatch the whole length of the face: dark seal, raised lid, two hinges on one side, two latches on the other."""
        L = self.L
        self.bar(0, L, w, -.03, .016, dark, bevel=.004)
        self.bar(.028, L - .028, w - .056, -.02, .052, material, bevel=.014)
        for u in (L * .22, L * .78):
            self.bar(u - .075, u + .075, .10, .0, .062, dark, v=hand * (w / 2 - .02), bevel=.01)
            rod(self.at(u - .085, hand * (w / 2 + .012), .052), self.at(u + .085, hand * (w / 2 + .012), .052), .030, "anodized", seg=20)
            self.bar(u - .045, u + .045, .12, .0, .078, dark, v=-hand * (w / 2 - .03), bevel=.012)
            screw(self.at(u, -hand * (w / 2 - .055), .076), self.n, .022, "steel")
        if pull:
            rung(self.at(L / 2, 0, .052), self.v, self.n, w * .42, .07, .016, "anodized")

    def louvre(self, w, k, material="graphite", back="polymer", stand=.075, slat="graphite"):
        """Framed louvre standing on the panel: k thick slats over a dark back."""
        L, e = self.L, .05
        self.bar(0, L, w, -.03, .012, back, bevel=0)
        for o in (-1, 1):
            self.bar(0, L, e, -.02, stand, material, v=o * (w - e) / 2)
            self.bar(*((0, e) if o < 0 else (L - e, L)), w, -.02, stand, material)
        p = (L - 2 * e) / k
        for i in range(k):
            u = e + (i + .5) * p
            a, b = self.at(u - p * .36, 0, .012), self.at(u + p * .30, 0, stand - .012)
            beam(a, b, (w - 1.6 * e, .018), (w - 1.6 * e, .018), slat, up=self.n, bevel=.004)
        for u in (e / 2, L - e / 2):
            for o in (-1, 1):
                screw(self.at(u, o * (w - e) / 2, stand - .002), self.n, .017, "anodized")

    def pipes(self, n=2, r=.032, gap=.105, clamps=(.2, .5, .8), h=.085, material="alu"):
        """Hard hydraulic lines: out of a union in the panel, along it under clamp blocks, and back in at the other end."""
        L = self.L
        for i in range(n):
            v = (i - (n - 1) / 2) * gap
            cable([self.at(0, v, -.02), self.at(.012, v, h * .7), self.at(.09, v, h), self.at(L / 2, v, h), self.at(L - .09, v, h), self.at(L - .012, v, h * .7), self.at(L, v, -.02)], r, material, res=6)
            for u in (0, L):
                rod(self.at(u, v, -.01), self.at(u, v, .030), r * 1.75, "anodized", seg=6)
        for c in clamps:
            self.bar(c * L - .055, c * L + .055, gap * n + .10, -.01, h + r * 1.25, "graphite", bevel=.014)
            for o in (-1, 1):
                screw(self.at(c * L, o * (gap * n / 2 + .015), h + r * 1.25 - .002), self.n, .020, "steel")


def drum(c, a, r, w, fins=9, body="graphite", face="graphite"):
    """Sealed joint drum: finned motor half, smooth gear half, bolted flanges on both ends."""
    c, a = Vector(c), Vector(a).normalized()
    prof = [(r * .84, -w / 2), (r * .95, -w / 2), (r * .97, -w / 2 + .03), (r * .97, -w * .43), (r * .90, -w * .42)]
    z0, z1 = -w * .40, w * .06
    p = (z1 - z0) / fins
    for i in range(fins):
        z = z0 + i * p
        prof += [(r * .90, z), (r * .985, z + p * .12), (r * .985, z + p * .55), (r * .90, z + p * .67)]
    prof += [(r * .90, w * .08), (r, w * .09), (r, w * .24), (r * .975, w * .245), (r * .975, w * .262), (r, w * .267), (r, w / 2 - .04), (r * .96, w / 2), (r * .84, w / 2)]
    lathe(prof, c, a, body, seg=96, angle=25)
    for s in (-1, 1):
        n, q = a * s, c + a * s * w / 2
        lathe([(r * .86, -.02), (r * .86, .035), (r * .83, .05), (r * .62, .05), (r * .60, .02), (r * .36, .02), (r * .34, .09), (r * .30, .11), (0, .11)], q, n, face, seg=72, angle=25)
        ring_of(screw, q + n * .05, n, r * .725, 24, r=.020)
        ring_of(screw, q + n * .11, n, r * .22, 8, r=.016)
        lathe([(r * .335, .06), (r * .355, .06), (r * .355, .078), (r * .335, .078), (r * .335, .06)], q, n, "bearing", seg=64)


def bearing(c, n, r):
    """Bearing cap: dark steel, stepped, sunk centre with a nut, ring of twelve bolts."""
    lathe([(r, 0), (r, .05), (r * .95, .07), (r * .66, .07), (r * .62, .03), (r * .40, .03), (r * .38, 0)], c, n, "bearing", seg=64, angle=25)
    n = Vector(n).normalized()
    ring_of(screw, Vector(c) + n * .068, n, r * .81, 12, r=r * .075, material="steel")
    disc(Vector(c) + n * .035, n, r * .30, .05, "bearing", seg=6, bevel=.006)
    disc(Vector(c) + n * .062, n, r * .14, .02, "steel", seg=32, bevel=.004)


def rung(c, side, n, w=.34, reach=.12, r=.018, material="steel"):
    c, side, n = Vector(c), Vector(side).normalized(), Vector(n).normalized()
    a, b = c - side * w / 2, c + side * w / 2
    cable([a - n * .02, a + n * reach * .8, a + n * reach + side * .03, c + n * reach, b + n * reach - side * .03, b + n * reach * .8, b - n * .02], r, material, res=4)
    for q in (a, b):
        disc(q + n * .008, n, r * 2.1, .016, "graphite", seg=14, bevel=0)


def hoses(pts, n=3, r=.042, gap=.10, side=(1, 0, 0), clips=()):
    """Parallel thick hoses with crimps at the ends and clamp blocks at the given point numbers."""
    P, sd = [Vector(p) for p in pts], Vector(side).normalized()
    for k in range(n):
        o = sd * (k - (n - 1) / 2) * gap
        Q = [p + o for p in P]
        cable(Q, r * (1 if k % 2 else .82), "cablejacket" if k % 3 else "rubber", res=10)
        for a, b in ((Q[0], Q[1]), (Q[-1], Q[-2])):
            d = (b - a).normalized()
            rod(a - d * .03, a + d * .13, r * 1.28, "anodized", seg=20)
            rod(a - d * .07, a - d * .02, r * 1.6, "steel", seg=6)
    for i in clips:
        d = (P[i + 1] - P[i - 1]).normalized()
        beam(P[i] - d * .035, P[i] + d * .035, (gap * n + .03, r * 2.9), (gap * n + .03, r * 2.9), "graphite", up=d.cross(sd), bevel=.01)


def ngon(r, z, n=12, dy=0.):
    k = r / math.cos(math.pi / n)
    return [V(k * math.cos(2 * math.pi * (i + .5) / n), k * math.sin(2 * math.pi * (i + .5) / n) + dy, z) for i in range(n)]


# ------------------------------------------------------------------------------------------------ legs
def _strut(sx, sy, ladder):
    ax = V(sx, 0, 0)
    H, K = V(sx * 4.98, sy * 2.13, 11.20), V(sx * 4.80, sy * 2.95, 6.36)
    q = Limb(H, K, sx, sy)
    L = q.L
    # hip: collar out of the bridge, drum, dark cheeks that carry the strut
    bellows((sx * 4.36, H.y, H.z), (sx * 4.60, H.y, H.z), .80, 4)
    drum(H, ax, .86, .84)
    saddle = [kit.rod(H - ax * 2, H + ax * 2, .92, "shell", seg=96), kit.rod(K - ax * 2, K + ax * 2, .85, "shell", seg=96)]
    bay = [lambda: q.block(1.95, 2.95, .44, .46, out=.61, fwd=.02)]                       # louvre bay, outboard face
    pocket = [q.block(1.30, 3.10, .52, .16, fwd=-.76)]                                   # hose channel, inner face
    pocket += [q.block(1.25, L - 1.2, .03, .10, out=s * .30, fwd=.86) for s in (-1, 1)]
    q.shell([(.42, .42, .66, .62, .15), (1.05, .60, .84, .72, .22), (3.0, .60, .84, .70, .22), (4.05, .55, .68, .58, .19), (L - .36, .50, .56, .50, .14)], "shell",
            cuts=saddle + pocket, gaps=(1.22, 3.35), deep=bay)
    for i in range(6):                                                                      # thick slats, tilted so that rain runs off
        c, s = q.p(2.035 + i * .166, .515, .02), (q.d * .75 - q.out * .66).normalized()
        beam(c - s * .082, c + s * .082, (.47, .022), (.47, .022), "graphite", up=q.out, bevel=.004)
    q.flange(3.35, "shell2")
    lip = q.face("fwd", 3.98, 4.50)                                                         # scuff guard over the knee drum
    lip.bar(0, lip.L, .70, -.03, .040, "graphite", bevel=.016, w1=.58)
    screws([lip.at(u, v, .038) for u in (.11, lip.L - .11) for v in (-.21, 0, .21)], lip.n, .023, "steel")
    q.face("in", 1.78, 3.02, off=.14).louvre(.50, 6)                                        # heat exchanger, inboard face
    q.face("in", 1.42, 3.80, off=-.33).pipes(2, .034, .11, clamps=(.16, .48, .92))
    for o in (-1, 1):                                                                       # cheeks
        n = q.out * o
        c0 = H + ax * o * .50
        disc(c0, ax, .50, .13, "graphite", seg=64, bevel=.02)
        a, b = q.p(.10, o * .53), q.p(1.52, o * .635)
        beam(a, b, (.10, .86), (.08, .50), "graphite", up=q.fwd, bevel=.02)
        screws([q.p(t, o * .672, f) for t, f in ((1.12, -.20), (1.12, .20), (1.40, -.17), (1.40, .17))], n, .022)
        ring_of(screw, c0 + ax * o * .065, ax * o, .41, 16, r=.018)
        bearing(c0 + ax * o * .06, ax * o, .27)
        a, b = q.p(L - 1.42, o * .60), q.p(L - .02, o * .84)
        m = q.p(L - .74, o * .83)
        beam(a, m, (.10, .44), (.12, .66), "graphite", up=q.fwd, bevel=.02)
        beam(m - q.d * .02, b, (.12, .66), (.12, .84), "graphite", up=q.fwd, bevel=.02)
        screws([q.p(L - 1.28 + dt, o * (.66 + dt * .33), f) for dt, f in ((0, -.13), (0, .13), (.30, -.18), (.30, .18))], n, .022)
        c1 = K + ax * o * .86
        disc(c1, ax, .47, .13, "graphite", seg=64, bevel=.02)
        ring_of(screw, c1 + ax * o * .065, ax * o, .38, 16, r=.018)
        bearing(c1 + ax * o * .06, ax * o, .27)
    # hatches and small fittings
    if ladder:                                                                              # v runs the other way on the left leg
        q.face("fwd", 1.62, 2.86, off=.19).hatch(.36, "shell2", hand=1)
    else:
        q.face("fwd", 1.62, 2.86).hatch(.54, "shell2", hand=-sx)
    q.plate(3.72, .42, .40, q.out, .57, material="shell2")
    screws([q.p(t, .60, f) for t in (1.70, 3.20) for f in (-.32, .36)], q.out, .018)
    for f in (-.36, .40):
        rod(q.p(1.75, .62, f), q.p(3.15, .62, f), .014, "graphite", seg=10)
    if ladder:
        for i in range(10):
            t = .98 + i * .30
            if abs(t - 3.35) < .1:                                                          # the flange itself is the step there
                continue
            rung(q.p(t, -.21, .84 - max(0, t - 3.0) * .15), q.out, q.fwd, .34, .15)
        for o in (-.42, .02):                                                               # grab rails at the hip
            rung(q.p(.60, o, .70), q.d, q.fwd, .44, .26, .020)
    # hoses: hip to knee in the channel, clipped
    hoses([V(sx * 4.30, sy * 1.18, 10.75), V(sx * 4.62, sy * 1.10, 10.40), q.p(1.25, 0, -.88), q.p(1.9, 0, -.76), q.p(2.9, 0, -.76), q.p(3.7, 0, -.80), q.p(4.15, 0, -.98), K + V(-sx * .1, -sy * .93, -.05),
           K + V(-sx * .1, -sy * .72, -.72)], 3, .050, .125, q.out, clips=(3, 4, 5))
    return q


def _lower(sx, sy, ladder):
    ax = V(sx, 0, 0)
    K, F = V(sx * 4.80, sy * 2.95, 6.36), V(sx * 4.78, sy * 3.49, 2.30)
    q = Limb(K, F, sx, sy)
    L = q.L
    drum(K, ax, .78, 1.52, fins=13)
    lathe([(.795, -.20), (.82, -.18), (.82, .18), (.795, .20)], K, ax, "graphite_lo", seg=96)         # yoke band of the lower leg
    saddle = [kit.rod(K - ax * 2, K + ax * 2, .87, "shell", seg=96)]
    # structure: carbon spine and dark side rails, shells in front and behind leave them open
    beam(q.p(.55), q.p(L - .1), (.62, .56), (.50, .46), "carbon", up=q.fwd, bevel=.03)
    for o in (-1, 1):
        beam(q.p(.60, o * .33, -.03), q.p(L - .45, o * .29, -.03), (.12, .24), (.12, .20), "graphite_lo", up=q.fwd, bevel=.015)
    wins = [lambda: q.block(1.52, 2.36, .40, .23, out=.51, fwd=.325)]
    q.shell([(.45, .46, .56, -.10, .11), (1.15, .54, .72, -.08, .18), (2.4, .52, .68, -.08, .18), (L - .50, .45, .54, -.08, .14)], "shell_lo", core="graphite_lo",
            cuts=saddle, gaps=(1.32, 2.62), bevel=.028, deep=wins)
    # accumulator bottle in the side bay, held by two straps
    rod(q.p(1.66, .455, .325), q.p(2.22, .455, .325), .085, "graphite_lo", seg=36)
    for t, e in ((1.66, -1), (2.22, 1)):
        lathe([(.085, 0), (.075, .035), (.045, .055), (.030, .055), (.030, .16), (0, .16)], q.p(t, .455, .325), q.d * e, "alu", seg=36)
    for t in (1.80, 2.08):
        disc(q.p(t, .455, .325), q.d, .096, .05, "alu", seg=36)
    q.flange(2.62, "shell2_lo", over=.030, w=.075, n=(2, 3), r=.020)
    q.face("in", .98, 3.40, off=.33).pipes(2, .032, .10, clamps=(.10, .43, .88))
    w, o = (.34, .18) if ladder else (.54, 0)
    q.face("fwd", .80, 1.24, off=o).louvre(w, 3, "graphite_lo", slat="graphite_lo")
    q.face("fwd", 1.44, 2.42, off=o).hatch(w, "shell2_lo", "graphite_lo", hand=1 if ladder else -sx)
    jack = q.face("fwd", 3.02, 3.46)                                                        # jacking bracket: base plate, two lugs, pin
    jack.bar(0, jack.L, .50, -.03, .042, "graphite_lo", bevel=.014)
    for v in (-.11, .11):
        jack.bar(.09, jack.L - .09, .055, .0, .15, "graphite_lo", v=v, bevel=.02)
    rod(jack.at(jack.L / 2, -.17, .095), jack.at(jack.L / 2, .17, .095), .034, "steel", seg=24)
    screws([jack.at(u, v, .040) for u in (.075, jack.L - .075) for v in (-.19, .19)], jack.n, .024, "steel")
    q.shell([(1.10, .36, -.13, .44, .10), (1.35, .40, -.13, .52, .13), (2.5, .38, -.13, .48, .13), (2.85, .33, -.13, .38, .10)], "shell2_lo", core="graphite_lo", gaps=(1.95,), bevel=.028)
    q.face("back", 1.36, 1.86).louvre(.46, 4, "graphite_lo", slat="graphite_lo")
    q.face("back", 2.04, 2.52).hatch(.44, "shell2_lo", "graphite_lo", hand=sx, pull=False)
    # valve block on the bare spine, with two lines down to the ankle
    beam(q.p(2.98, 0, -.30), q.p(3.30, 0, -.29), (.40, .17), (.40, .17), "graphite_lo", up=q.fwd, bevel=.02)
    screws([q.p(t, o, -.383) for t in (3.03, 3.25) for o in (-.15, .15)], -q.fwd, .020, "steel")
    for o in (-.08, .08):
        disc(q.p(3.14, o, -.40), q.fwd, .052, .06, "alu", seg=28)
        rod(q.p(3.29, o, -.31), q.p(3.37, o, -.33), .052, "steel", seg=6)
        cable([q.p(3.33, o, -.32), q.p(3.45, o, -.42), q.p(3.62, o, -.50), q.p(3.82, o, -.53), q.p(L - .06, o, -.50), q.p(L - .02, o, -.40)], .036, "cablejacket", res=8)
    # knee yoke
    beam(q.p(.62), q.p(1.12), (.80, 1.0), (.72, .74), "graphite_lo", up=q.fwd, bevel=.04)
    screws([q.p(t, .53, f) for t in (1.22, 1.44, 2.44) for f in (.16, .46)], q.out, .018)
    screws([q.p(t, o, .71 - (t - 1.2) * .032) for t in (1.42, 2.48) for o in (-.31, .31)], q.fwd, .018)
    if ladder:
        for i in range(6):
            t = .98 + i * .30
            rung(q.p(t, -.20, .71 - (t - 1.0) * .06), q.out, q.fwd, .32, .15)
        c = K + V(0, sy * .98, .30)                                                         # step plate in front of the knee
        box((.80, .44, .05), c, "graphite_lo", bevel=.012)
        for i in range(5):
            box((.74, .022, .03), c + V(0, (i - 2) * .085, .035), "yoke", bevel=.005)
        for o in (-.32, .32):
            prism([(c.y - sy * .24, c.z - .02), (c.y + sy * .20, c.z - .02), (c.y - sy * .24, c.z - .34)], .06, "graphite_lo", at=c.x + o, bevel=.01)
        for o in (-1, 1):
            box((.10, .34, .30), (K.x + o * .32, K.y + sy * .72, c.z - .16), "graphite_lo", bevel=.015)
    # twin rams at the inner side: from the thigh, past the knee drum, to the shin
    T = Limb(V(sx * 4.98, sy * 2.13, 11.20), K, sx, sy)
    for o in (-1, 1):
        a, b = T.p(T.L - 1.62, 0, -.62), q.p(1.66, 0, -.44)
        a, b = V(K.x + sx * o * .37, a.y, a.z), V(K.x + sx * o * .37, b.y, b.z)
        a1, b1 = a - V(0, sy * .52, 0), b - V(0, sy * .66, 0)
        cylinder(a1, b1, .125, .52, barrel="yoke", rodmat="chrome")
        for foot, pin, m in ((a, a1, "graphite"), (b, b1, "graphite_lo")):                  # two-cheek clevis with a pin on a bolted foot
            for e in (-1, 1):
                x = foot.x + e * .125
                prism([(foot.y + sy * .16, foot.z + .24), (foot.y + sy * .16, foot.z - .24), (pin.y - sy * .10, pin.z - .10), (pin.y - sy * .13, pin.z), (pin.y - sy * .10, pin.z + .10)], .05, m, at=x, bevel=.01)
            rod(pin - V(.19, 0, 0), pin + V(.19, 0, 0), .055, "steel", seg=28)
    # ankle, bellows and steering ring
    q.shell([(L - .62, .36, .40, .40, .10), (L - .30, .44, .46, .46, .12), (L - .02, .44, .46, .46, .12)], "graphite_lo", core=None, bevel=.025)
    F = q.b
    lathe([(.40, .10), (.56, .06), (.58, 0), (.58, -.05), (.52, -.06), (.52, -.11), (.62, -.12), (.62, -.22), (.40, -.24)], F, (0, 0, 1), "graphite_lo", seg=72, angle=25)
    ring_of(screw, F + V(0, 0, .055), (0, 0, 1), .52, 16, r=.018)
    # thin conduit down the outboard side with clips
    hoses([K + V(sx * .52, sy * -.80, -.10), q.p(.75, .60, -.60), q.p(1.25, .60, -.30), q.p(2.0, .56, -.17), q.p(2.9, .53, -.17), q.p(L - .35, .52, -.16), F + V(sx * .56, -sy * .1, -.22), F + V(sx * .30, -sy * .32, -.42)],
          2, .032, .085, q.fwd, clips=(2, 3, 4))


def _foot(sx, sy):
    c = V(sx * 4.80, sy * 3.49, 0)
    ax = V(sx, 0, 0)
    # deck over the wheels: folded cover with turned-down ends
    pr = [(-1.74, 1.52), (-1.62, 1.86), (-1.28, 2.08), (1.28, 2.08), (1.62, 1.86), (1.74, 1.52), (1.63, 1.50), (1.50, 1.74), (1.22, 1.88), (-1.22, 1.88), (-1.50, 1.74), (-1.63, 1.50)]
    ob = kit.prism([(y + c.y, z) for y, z in pr], 1.30, "shell_lo", at=sx * 4.79, bevel=0)
    cut(ob, *[slab("y", c.y + s * y, GAP, size=5) for s in (-1, 1) for y in (.70, 1.36)], bevel=0)
    finish(ob, .03, 2)
    box((1.14, 2.9, .10), (sx * 4.79, c.y, 1.90), "graphite_lo", bevel=.02)
    screws([(sx * (4.79 + o), c.y + y, 2.08) for o in (-.54, .54) for y in (-1.18, -.82, .82, 1.18)], (0, 0, 1), .018)
    for s in (-1, 1):
        box((.52, .34, .03), (sx * 4.79, c.y + s * 1.0, 2.085), "shell2_lo", bevel=.01)
        rung((sx * 4.79, c.y + s * 1.0, 2.10), (1, 0, 0), (0, 0, 1), .22, .07, .014)
    # outer frame: carries the outer ends of both axles, bolted to the deck in the middle
    xo = sx * 5.665
    fr = prism([(c.y + y, z) for y, z in ((-1.17, .72), (-.94, .60), (-.70, .68), (-.30, .80), (.30, .80), (.70, .68), (.94, .60), (1.17, .72), (1.19, .95), (1.02, 1.08), (.62, 1.12),
                                         (.36, 1.30), (.30, 1.72), (-.30, 1.72), (-.36, 1.30), (-.62, 1.12), (-1.02, 1.08), (-1.19, .95))], .10, "shell2_lo", at=xo, bevel=0)
    cut(fr, kit.prism([(c.y + y, z) for y, z in ((-.17, 1.02), (.17, 1.02), (.13, 1.48), (-.13, 1.48))], .4, "graphite_lo", at=xo, bevel=0), bevel=.018)
    beam((sx * 5.36, c.y, 1.80), (sx * 5.70, c.y, 1.62), (.62, .16), (.62, .14), "graphite_lo", bevel=.02)
    screws([(sx * 5.715, c.y + y, z) for y in (-.21, .21) for z in (1.30, 1.42, 1.60)], ax, .030, "steel")
    for s in (-1, 1):
        q = V(sx * 5.70, c.y + s * .945, .836)
        rod(q - ax * .20, q, .15, "graphite_lo", seg=40)
        disc(q, ax, .215, .05, "graphite_lo", seg=56, bevel=.01)
        bearing(q + ax * .015, ax, .165)
    # chassis inboard of the wheels: two swing arms on a central pivot
    xm = sx * 4.46
    prism([(c.y - .52, 1.88), (c.y + .52, 1.88), (c.y + .40, .92), (c.y + .20, .74), (c.y - .20, .74), (c.y - .40, .92)], .62, "graphite_lo", at=xm, bevel=.04)
    disc((xm - sx * .30, c.y, 1.22), ax, .30, .14, "graphite_lo", seg=56, bevel=.02)
    ring_of(screw, (xm - sx * .37, c.y, 1.22), -ax, .235, 12, r=.018)
    bearing((xm - sx * .365, c.y, 1.22), -ax, .15)
    for s in (-1, 1):
        w = V(sx * 5.262, c.y + s * .945, .836)
        i = V(xm, w.y, w.z)
        pod((xm, c.y + s * .22, 1.24), i + V(0, s * .16, -.03), [(0, .22, .30, .4), (.35, .25, .27, .4), (1, .22, .25, .5)], "shell2_lo", gaps=(.52,), core="graphite_lo", bevel=.025, gap=.03, inset=.05)
        disc(i, ax, .40, .52, "graphite_lo", seg=64, bevel=.03)                                # hub motor housing
        rod(i, w, .20, "graphite_lo", seg=40)
        disc(i - ax * .28, ax, .30, .07, "graphite_lo", seg=56, bevel=.01)
        ring_of(screw, i - ax * .315, -ax, .24, 12, r=.017)
        airless(w, sx, .846, .59, spokes=28)
        cylinder(V(xm - sx * .05, c.y + s * .60, 1.80), i + V(-sx * .05, s * .28, .30), .065, .5, barrel="graphite_lo")
        # dark nose on the cover: bumper, tow eye
        beam((sx * 4.79, c.y + s * 1.46, 1.70), (sx * 4.79, c.y + s * 1.70, 1.40), (1.12, .14), (1.12, .10), "graphite_lo", up=(0, 0, 1), bevel=.025)
        torus((sx * 4.46, c.y + s * 1.70, 1.32), ax, .085, .024, "steel", seg=28)
        # flaps behind and in front of the wheel pair
        beam((sx * 5.24, c.y + s * 1.69, 1.58), (sx * 5.24, c.y + s * 1.77, 1.12), (.50, .03), (.46, .02), "rubber", up=(0, 1, 0), bevel=.005)


# ------------------------------------------------------------------------------------------------ bridge
def _side(s):
    """One half of the bridge: tapered wing from the turret ring, and the long box girder that carries two hips."""
    def sec(x, y0, y1, z0, z1, c):
        return [V(s * x, y, z) for y, z in ((y0 + c, z0), (y1 - c, z0), (y1, z0 + c), (y1, z1 - c), (y1 - c, z1), (y0 + c, z1), (y0, z1 - c), (y0, z0 + c))]
    wing = [slab("x", s * 2.28, GAP), slab("z", 11.02, .13)]
    well = [lambda: bit((1.10, 1.70, .5), (s * 2.32, .02, 12.12))]
    hull([sec(1.42, -1.20, 1.20, 10.42, 11.86, .20), sec(2.0, -1.42, 1.36, 10.40, 12.0, .24), sec(3.0, -2.30, 2.16, 10.40, 12.12, .26)], "shell", .03, wing, core="glass", inset=.06, deep=well)
    # walkway grating in the wing
    for i in range(11):
        box((1.09, .035, .07), (s * 2.32, -.75 + i * .154, 11.945), "graphite", bevel=.006)
    for i in range(4):
        box((.035, 1.69, .06), (s * (1.90 + i * .28), .02, 11.93), "graphite", bevel=0)
    # girder
    c = V(s * 3.68, 0, 11.43)
    band = [bit((3, 8, .13), (s * 4.6, 0, 11.02))]
    wells = [lambda: bit((.40, 1.70, .44), (s * 4.50, 0, 11.60)), lambda: bit((.98, 3.4, .50), (s * 3.68, .10, 12.36))]
    _girder(c, band, wells)
    # keel under the girder with cross beams to the turret
    pod((c.x, -2.50, 10.36), (c.x, 2.45, 10.36), [(0, .46, .22, .5), (.10, .60, .36, .5), (.90, .60, .36, .5), (1, .46, .22, .5)], "graphite", bevel=.03)
    for y in (-1.0, 1.0):
        beam((s * 1.2, y * .75, 10.34), (s * 3.3, y * 1.35, 10.30), (.42, .30), (.48, .40), "graphite", bevel=.03)
        p, e = V(s * 1.2, y * .75, 10.34), (V(s * 3.3, y * 1.35, 10.30) - V(s * 1.2, y * .75, 10.34)).normalized()
        beam(p + e * .42, p + e * .54, (.60, .44), (.60, .44), "graphite", bevel=.02)                                     # bolted foot against the turret
        screws([p + e * .54 + e.cross(V(0, 0, 1)) * o + V(0, 0, h) for o in (-.255, .255) for h in (-.16, .0)], e, .024, "steel")
    screws([(s * x, y, 9.995) for x in (3.42, 3.94) for y in (-1.8, -.9, 0, .9, 1.8)], (0, 0, -1), .022)
    # top grating over the radiator
    for k in range(3):                                                                    # three radiator cassettes with thick slats
        y0 = .10 + (k - 1) * 1.115
        for y in (y0 - .515, y0 + .515):
            box((.96, .07, .16), (s * 3.68, y, 12.26), "graphite", bevel=.01)
        for x in (3.225, 3.68, 4.135):
            box((.06, 1.09, .15), (s * x, y0, 12.255), "graphite", bevel=.01)
        for i in range(6):
            y = y0 + (i - 2.5) * .16
            beam((s * 3.24, y, 12.255), (s * 4.12, y, 12.255), (.022, .15), (.022, .15), "graphite", up=(0, .75, .66), bevel=.004)
    # louvre bay between the hips, pipes under it
    for i in range(5):
        beam((s * 4.40, -.84, 11.44 + i * .082), (s * 4.40, .84, 11.44 + i * .082), (.12, .018), (.12, .018), "graphite", up=(s * .6, 0, .8), bevel=.004)
    for y in (-.42, 0, .42):
        box((.05, .035, .44), (s * 4.44, y, 11.60), "graphite", bevel=.005)
    for z, r in ((10.80, .055), (10.66, .038)):
        rod((s * 4.40, -1.15, z), (s * 4.40, 1.15, z), r, "anodized", seg=24)
    for y in (-.7, 0, .7):
        box((.16, .08, .32), (s * 4.36, y, 10.74), "graphite", bevel=.012)
    screws([(s * 4.485, y, z) for y in (-1.02, 1.02) for z in (11.34, 11.86)], (s, 0, 0), .020)
    screws([(s * (3.68 + o), y, 12.343) for o in (-.53, .53) for y in (-1.5, -.7, .1, .9, 1.7)], (0, 0, 1), .018)
    for y in (-2.0, 2.05):                                                                                                # lifting eyes
        disc((s * 3.12, y, 12.30), (0, 0, 1), .09, .06, "graphite", seg=24)
        torus((s * 3.12, y, 12.40), (0, 1, 0), .075, .022, "steel", seg=28)
    _tubes(s)
    # rear end: graphite cap with exhaust louvres
    box((1.44, .30, 1.56), (c.x, 2.52, 11.42), "graphite", bevel=.05)
    Face((c.x, 2.665, 11.38), (c.x, 2.665, 12.06), (0, 1, 0)).louvre(1.12, 5, stand=.05)
    box((1.10, .05, .40), (c.x, 2.68, 11.02), "shell2", bevel=.012)
    screws([(c.x + a, 2.703, 11.02 + b) for a in (-.48, 0, .48) for b in (-.14, .14)], (0, 1, 0), .018)
    # shoulder hoses from the turret ring over the wing
    hoses([V(s * 1.60, -.62, 12.35), V(s * 1.90, -.90, 12.26), V(s * 2.30, -1.20, 12.12), V(s * 2.70, -1.50, 12.17), V(s * 2.98, -1.70, 12.12)], 3, .045, .12, (.55, .83 * s, 0), clips=(2,))


def _girder(c, cuts, deep=()):
    s = 1 if c.x > 0 else -1

    def sec(y, w, z0, z1, k):
        return [V(c.x + x, y, z) for x, z in ((-w + k, z0), (w - k, z0), (w, z0 + k), (w, z1 - k), (w - k, z1), (-w + k, z1), (-w, z1 - k), (-w, z0 + k))]
    cuts = cuts + [slab("y", y, GAP) for y in (-1.72, -1.05, 1.05, 1.80)]
    hull([sec(-2.66, .77, 10.62, 12.30, .16), sec(-2.42, .80, 10.52, 12.35, .20), sec(2.10, .80, 10.52, 12.35, .20), sec(2.42, .74, 10.62, 12.24, .18)], "shell", .03, cuts, core="glass", inset=.07, deep=deep)
    return s


def _tubes(s):
    x0, z0, y0 = s * 3.696, 11.58, -3.16
    ob = kit.box((1.50, .60, 1.50), (x0, y0 + .30, z0), "graphite", bevel=0)
    pts = [(x0 + i * .469, z0 + j * .469) for i in (-1, 0, 1) for j in (-1, 0, 1)]
    cut(ob, *[kit.rod((x, y0 - .2, z), (x, y0 + .52, z), .186, "graphite", seg=48) for x, z in pts],
        *[bit((.018, .10, 2), (x0 + o, y0, z0)) for o in (-.2345, .2345)], *[bit((2, .10, .018), (x0, y0, z0 + o)) for o in (-.2345, .2345)], bevel=.012)
    for x, z in pts:
        lathe([(.162, .03), (.186, .03), (.198, .012), (.198, -.03), (.180, -.05), (.180, -.50), (.162, -.50), (.162, .03)], (x, y0 - .012, z), (0, -1, 0), "graphite", seg=48, angle=25)
        lathe([(.140, -.50), (.140, -.21), (.134, -.145), (.115, -.09), (.083, -.052), (.045, -.036), (0, -.036)], (x, y0, z), (0, -1, 0), "nose", seg=40, angle=50)
        lathe([(.142, -.33), (.147, -.33), (.147, -.29), (.142, -.29)], (x, y0, z), (0, -1, 0), "coil", seg=36)
        lathe([(.040, -.05), (.040, -.028), (.031, -.012), (0, -.008)], (x, y0, z), (0, -1, 0), "graphite", seg=28, angle=50)
    screws([(x0 + a * .70, y0, z0 + b) for a in (-1, 1) for b in (-.70, -.235, .235, .70)], (0, -1, 0), .017)
    # ceramic hood and cheek round the block
    hull([[V(x0 + a * w, y, z) for a, z in ((-1, z1), (1, z1), (1, z2), (-1, z2))] for y, w, z1, z2 in ((y0 + .07, .72, 12.335, 12.40), (y0 + .30, .76, 12.335, 12.44), (y0 + .62, .76, 12.335, 12.44))], "shell", .02)
    for a in (-1, 1):
        box((.07, .46, 1.30), (x0 + a * .775, y0 + .33, z0), "shell", bevel=.02)
        screws([(x0 + a * .81, y0 + .33 + b, z0 + d) for b in (-.16, .16) for d in (-.56, 0, .56)], (a, 0, 0), .017)
    box((1.40, .44, .10), (x0, y0 + .34, 10.80), "graphite", bevel=.02)


# ------------------------------------------------------------------------------------------------ turret column
def _turret():
    front = [bit((1.62, 1.0, 1.30), (0, -1.98, 11.0)), bit((2.54, 1.0, 1.62), (0, 2.05, 10.92))]
    radial = []
    for a in (30, 90, 150):
        radial.append(kit.box((6, GAP, 4), (0, 0, 13.72), "shell", rot=(0, 0, a), bevel=0))
    hull([ngon(1.50, 9.98), ngon(1.80, 10.28), ngon(1.80, 12.22), ngon(1.46, 12.80), ngon(1.30, 12.92)], "shell", .035,
         front + radial + [slab("z", 12.14, GAP), slab("z", 10.36, GAP)], core="graphite", inset=.07)
    for k in range(12):
        t = 2 * math.pi * k / 12
        n = V(math.cos(t), math.sin(t), 0)
        side = V(-n.y, n.x, 0)
        screws([n * 1.80 + side * o + V(0, 0, 11.98) for o in (-.30, .30)], n, .018)
    # dark bay behind lamp and core
    box((1.56, .5, 1.24), (0, -1.50, 11.0), "graphite", bevel=.04)
    # crown: bolted ring, sealed collar, panoramic sensor
    lathe([(1.22, 0), (1.22, .10), (1.16, .13), (1.02, .13), (1.00, .30), (.94, .34), (.70, .34)], (0, 0, 12.90), (0, 0, 1), "graphite", seg=96, angle=25)
    ring_of(screw, (0, 0, 13.03), (0, 0, 1), 1.10, 32, r=.018)
    bellows((0, 0, 13.20), (0, 0, 13.36), .80, 2)
    drum_sensor((0, 0, 13.33), .60, .62)
    for a in (35, 145, 215, 325):
        t = math.radians(a)
        torus((1.30 * math.cos(t), 1.30 * math.sin(t), 12.99), (-math.sin(t), math.cos(t), 0), .075, .022, "steel", seg=28)
    # lamp
    part("eye")
    hull([[V(x, y, z) for x, z in ((-w, 11 - h + c), (-w + c, 11 - h), (w - c, 11 - h), (w, 11 - h + c), (w, 11 + h - c), (w - c, 11 + h), (-w + c, 11 + h), (-w, 11 + h - c))]
          for y, w, h, c in ((-1.66, .72, .56, .16), (-1.80, .68, .52, .18), (-1.86, .56, .44, .20))], "graphite", .02)
    lathe([(.30, .02), (.30, .10), (.335, .13), (.40, .13), (.43, .10), (.43, -.10), (.30, -.10), (.30, .02)], (0, -1.86, 11.0), (0, -1, 0), "anodized", seg=72, angle=25)
    ring_of(screw, (0, -1.99, 11.0), (0, -1, 0), .368, 12, r=.014)
    prof = []                                                                               # stepped lens: outer rings lean out, the middle is a dome
    for r0, r1, _a, _z in reversed(LAMP_RINGS):
        prof += [(r1, .02), (r1 - .004, .045), (r0 + .004, .075), (r0, .055)]
    lathe([(.296, .015)] + prof + [(.100, .05), (.092, .085), (.06, .105), (0, .112)], (0, -1.86, LAMP_Z), (0, -1, 0), "lamp_white", seg=72, angle=30)
    lathe([(.286, .02), (.305, .02), (.305, .098), (.296, .098), (.286, .02)], (0, -1.86, LAMP_Z), (0, -1, 0), "chrome", seg=72, angle=30)
    for s in (-1, 1):
        optic((s * .54, -1.875, 11.24), (0, -1, 0), .065, depth=.10)
        box((.13, .05, .30), (s * .545, -1.84, 10.86), "shell2", bevel=.012)
    # core: amber glass bars in a deep dark frame
    part("core")
    fr = kit.box((2.42, .52, 1.50), (0, 1.72, 10.92), "graphite", bevel=0)
    cut(fr, bit((2.0, .8, 1.10), (0, 2.12, 10.92)), bevel=.03)
    box((1.98, .03, 1.08), (0, 1.745, 10.92), "amber_back", bevel=0)
    for i in range(6):
        x = (i - 2.5) * .325
        rod((x, 1.83, 10.40), (x, 1.83, 11.44), .115, "amber_bar", seg=28)
        for z in (10.42, 11.42):
            disc((x, 1.83, z), (0, 0, 1), .135, .11, "anodized", seg=28)
    for i in range(7):
        box((.035, .12, 1.10), ((i - 3) * .325, 1.90, 10.92), "graphite", bevel=.006)
    for i in range(6):
        for z in (10.70, 11.14):
            lathe([(.116, -.02), (.126, -.02), (.126, .02), (.116, .02), (.116, -.02)], ((i - 2.5) * .325, 1.83, z), (0, 0, 1), "anodized", seg=28)
    hull([[V(-1.27, y, z) for y, z in p] for p in [((1.62, 11.66), (2.10, 11.60), (2.12, 11.66), (1.62, 11.78))]] + [[V(1.27, y, z) for y, z in p] for p in [((1.62, 11.66), (2.10, 11.60), (2.12, 11.66), (1.62, 11.78))]],
         "shell", .015)
    screws([(x, 1.98, z) for x in (-1.10, -.55, 0, .55, 1.10) for z in (10.27, 11.57)] + [(s * 1.10, 1.98, z) for s in (-1, 1) for z in (10.70, 11.14)], (0, 1, 0), .018)

    # emitter head
    part("head")
    lathe([(1.30, 0), (1.46, -.03), (1.46, -.12), (1.24, -.15)], (0, 0, 10.0), (0, 0, 1), "graphite", seg=96, angle=25)
    bellows((0, 0, 9.90), (0, 0, 9.70), 1.30, 2)
    hull([ngon(1.46, 9.74, 16), ngon(1.58, 9.64, 16), ngon(1.58, 9.42, 16), ngon(1.40, 9.32, 16)], "shell", .03,
         [kit.box((6, GAP, 3), (0, 0, 9.5), "shell", rot=(0, 0, a), bevel=0) for a in (22.5, 67.5, 112.5, 157.5)], core="graphite", inset=.07)
    # inner body with cooling fins, then the mouth
    prof = [(.80, 9.4), (1.0, 9.35), (1.0, 8.95)]
    for i in range(12):
        z = 8.90 - i * .115
        prof += [(1.02, z), (1.02, z - .045), (.90, z - .055), (.90, z - .11)]
    prof += [(1.04, 7.45), (1.08, 7.40), (1.08, 7.02), (1.02, 6.92), (.80, 6.92), (.76, 6.98), (.62, 7.45), (.50, 7.52), (.50, 7.9), (.3, 7.9), (.3, 9.0), (.80, 9.0)]
    lathe(prof, (0, 0, 0), (0, 0, 1), "graphite", seg=96, angle=25)
    disc((0, 0, 7.80), (0, 0, 1), .51, .03, "red_deep", seg=64, bevel=0)
    for r in (.37, .23):
        torus((0, 0, 7.755), (0, 0, 1), r, .038, "red_bar", seg=72, rseg=16)
    for z, r in ((7.115, .725), (7.305, .672)):                                            # two glowing rings in the wall of the big mouth, dark ribs beside them
        torus((0, 0, z), (0, 0, 1), r - .012, .048, "red_bar", seg=96, rseg=20)
    for z, r in ((7.02, .748), (7.21, .695), (7.40, .640)):
        lathe([(r + .04, z - .032), (r - .055, z - .022), (r - .055, z + .022), (r + .04, z + .032), (r + .04, z - .032)], (0, 0, 0), (0, 0, 1), "anodized", seg=96, angle=25)
    for k in range(8):
        t = math.radians(k * 45 + 22.5)
        n = V(math.cos(t), math.sin(t), 0)
        beam(n * .755 + V(0, 0, 7.00), n * .640 + V(0, 0, 7.42), (.075, .085), (.075, .085), "anodized", up=n, bevel=.008)
    for r in (.42, .28, .14):
        lathe([(r, 7.60), (r + .035, 7.60), (r + .035, 7.77), (r, 7.77), (r, 7.60)], (0, 0, 0), (0, 0, 1), "anodized", seg=64)
    for a in range(0, 180, 60):
        t = math.radians(a)
        beam((.5 * math.cos(t), .5 * math.sin(t), 7.66), (-.5 * math.cos(t), -.5 * math.sin(t), 7.66), (.035, .10), (.035, .10), "anodized", bevel=0)
    ring_of(screw, (0, 0, 6.92), (0, 0, -1), .91, 24, r=.017)
    for z in (8.12, 7.30):
        lathe([(1.02, z), (1.22, z), (1.22, z - .10), (1.02, z - .10), (1.02, z)], (0, 0, 0), (0, 0, 1), "alu" if z > 8 else "graphite", seg=96)
    for k in range(8):
        t = math.pi * (k / 4 - .5)
        n = V(math.cos(t), math.sin(t), 0)
        e = V(-n.y, n.x, 0)
        A = lambda z, o=0., r=1.40: n * r + e * o + V(0, 0, z)  # noqa: E731
        # local frame of pod: half width across, half height along n
        pod(A(9.52), A(8.02), [(0, .24, .22, .5), (.12, .31, .31, .45), (.80, .31, .31, .45), (1, .27, .27, .45)], "shell", up=n, gaps=(.34,), core="graphite", bevel=.025, gap=.03, inset=.05)
        screws([A(z, o, 1.71) for z in (9.18, 8.85, 8.30) for o in (-.12, .12)], n, .016)
        rod(A(8.1), A(7.4), .17, "carbon", seg=32)
        for i in range(4):
            c = A(7.96 - i * .085)
            pod(c, c - V(0, 0, .055), [(0, .245, .245, .5), (1, .245, .245, .5)], "coil", up=n, bevel=.01)
        m = pod(A(7.64), A(6.62), [(0, .23, .23, .5), (.10, .29, .29, .45), (.80, .29, .29, .45), (1, .24, .24, .45)], "graphite", up=n, bevel=0)
        cut(m, kit.beam(A(7.42, 0, 1.66), A(6.88, 0, 1.66), (.19, .26), (.19, .26), "graphite", up=n, bevel=0), kit.rod(A(6.4), A(6.80), .185, "graphite", seg=48), bevel=.016)
        beam(A(7.41, 0, 1.535), A(6.89, 0, 1.535), (.18, .012), (.18, .012), "red_deep", up=n, bevel=0)
        rod(A(7.41, 0, 1.605), A(6.89, 0, 1.605), .066, "red_bar", seg=32)
        for i in range(3):
            c = A(7.285 - i * .135, 0, 1.655)
            beam(c - e * .10, c + e * .10, (.026, .05), (.026, .05), "graphite", up=n, bevel=.004)
        # round mouth: dark lip, glowing ring just inside, dark cone in the middle
        disc(A(6.79), (0, 0, 1), .184, .02, "red_deep", seg=40, bevel=0)
        torus(A(6.645), (0, 0, 1), .132, .042, "red_bar", seg=56, rseg=18)
        lathe([(.080, -.16), (.080, 0), (.055, .035), (0, .035)], A(6.63), (0, 0, -1), "anodized", seg=36, angle=25)
        lathe([(.180, -.01), (.225, -.01), (.225, .035), (.205, .05), (.185, .05), (.180, -.01)], A(6.62), (0, 0, -1), "anodized", seg=48, angle=25)
        screws([A(z, o, 1.69) for z in (7.44, 6.80) for o in (-.12, .12)], n, .015)
        # supply line between emitters
        u = math.pi * (k / 4 - .375)
        w = V(math.cos(u), math.sin(u), 0)
        cable([w * 1.42 + V(0, 0, 9.36), w * 1.36 + V(0, 0, 9.1), w * 1.16 + V(0, 0, 8.7), w * 1.12 + V(0, 0, 7.8), w * 1.16 + V(0, 0, 7.2)], .045, "cablejacket", res=8)


def _seal(name):
    """Joins a finished part and takes it out of the scene, so that later booleans stay quick."""
    p, col = kit.S.parts[name], bpy.context.scene.collection
    obs = p["objs"]
    with bpy.context.temp_override(active_object=obs[0], object=obs[0], selected_objects=obs, selected_editable_objects=obs):
        bpy.ops.object.join()
    p["objs"] = [obs[0]]
    col.objects.unlink(obs[0])


def _mirror(src, name, mx, my):
    part(name)
    for o in kit.S.parts[src]["objs"]:
        c = bpy.data.objects.new("o", o.data)
        c.matrix_world = Matrix.Diagonal((mx, my, 1, 1))
        kit.S.parts[name]["objs"].append(c)


def gantry():
    """14 m bridge walker on eight wheels; the beam head hangs straight down."""
    t = time.time()

    def seal(*names):
        for n in names:
            _seal(n)
        print(names, f"{time.time() - t:.0f}s", flush=True)
    part("body")
    _side(-1)
    seal("body")
    _mirror("body", "body_r", -1, 1)
    part("turret")
    _turret()
    seal("turret", "eye", "core", "head")
    for sx, ladder in ((-1, True), (1, False)):                   # one leg with rungs, one without; the rear pair mirrors the plain one
        for kind, fn in (("strut", _strut), ("leg", _lower)):
            part(f"{kind}{sx}")
            fn(sx, -1, ladder)
            seal(f"{kind}{sx}")
    part("foot1")
    _foot(1, -1)
    seal("foot1")
    for kind in ("strut", "leg", "foot"):
        for mx, my in ((1, -1), (-1, -1)) + (((-1, 1),) if kind == "foot" else ()):
            _mirror(kind + "1", f"{kind}1{mx}{my}", mx, my)
    for p in kit.S.parts.values():
        for o in p["objs"]:
            bpy.context.scene.collection.objects.link(o)
    bpy.context.view_layer.update()

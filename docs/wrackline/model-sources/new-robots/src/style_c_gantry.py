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
LIB["red_dim"] = dict(col="#E0220F", emit=1.5)
LIB["amber_bar"] = dict(col="#FF9420", emit=.62)
LIB["amber_back"] = dict(col="#8A3204", emit=.30)
LIB["lamp_white"] = dict(col="#EAF2FF", emit=2.6)
SOILED = {"shell_lo": 1.0, "shell2_lo": 1.0, "graphite_lo": .55}
_plain_build = R._build


def _build(m, scale):
    """The kit's paint, plus a tide line of rust-brown silt that fades out up the leg."""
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
        nt.links.new(mr.outputs[0], b.inputs["Emission Strength"])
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

    def shell(self, secs, material, core="graphite", cuts=(), bevel=.03, inset=.055, gaps=()):
        """secs: (t, half width, reach fwd, reach back, chamfer in metres)"""
        rings = []
        for t, w, f, k, c in secs:
            rings.append([self.p(t, x, y) for x, y in ((w - c, -k), (w, -k + c), (w, f - c), (w - c, f), (-w + c, f), (-w, f - c), (-w, -k + c), (-w + c, -k))])
        cs = list(cuts)
        for t in gaps:
            cs.append(kit.beam(self.p(t - GAP / 2), self.p(t + GAP / 2), (3, 3), (3, 3), material, up=self.fwd, bevel=0))
        return hull(rings, material, bevel, cs, core, inset)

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
        lathe([(r * .335, .06), (r * .355, .06), (r * .355, .078), (r * .335, .078), (r * .335, .06)], q, n, "alu", seg=64)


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
    pocket = [q.block(1.95, 2.95, .20, .46, out=.61, fwd=.02)]                            # louvre bay, outboard face
    pocket += [q.block(1.30, 3.10, .52, .16, fwd=-.76)]                                   # hose channel, inner face
    pocket += [q.block(1.25, L - 1.2, .03, .10, out=s * .30, fwd=.86) for s in (-1, 1)]
    q.shell([(.42, .42, .66, .62, .15), (1.05, .60, .84, .72, .22), (3.0, .60, .84, .70, .22), (4.05, .55, .68, .58, .19), (L - .36, .50, .56, .50, .14)], "shell",
            cuts=saddle + pocket, gaps=(1.22, 3.35))
    for i in range(8):
        c = q.p(2.02 + i * .122, .535, .02)
        beam(c - q.d * .05, c + q.d * .05, (.44, .012), (.44, .012), "gunmetal", up=(q.out + q.d * .7), bevel=0)
    for o in (-1, 1):                                                                       # cheeks
        n = q.out * o
        c0 = H + ax * o * .50
        disc(c0, ax, .50, .13, "graphite", seg=64, bevel=.02)
        a, b = q.p(.10, o * .53), q.p(1.52, o * .635)
        beam(a, b, (.10, .86), (.08, .50), "graphite", up=q.fwd, bevel=.02)
        screws([q.p(t, o * .672, f) for t, f in ((1.12, -.20), (1.12, .20), (1.40, -.17), (1.40, .17))], n, .022)
        ring_of(screw, c0 + ax * o * .065, ax * o, .41, 16, r=.018)
        disc(c0 + ax * o * .07, ax, .24, .06, "alu", seg=48)
        a, b = q.p(L - 1.42, o * .60), q.p(L - .02, o * .84)
        m = q.p(L - .74, o * .83)
        beam(a, m, (.10, .44), (.12, .66), "graphite", up=q.fwd, bevel=.02)
        beam(m - q.d * .02, b, (.12, .66), (.12, .84), "graphite", up=q.fwd, bevel=.02)
        screws([q.p(L - 1.28 + dt, o * (.66 + dt * .33), f) for dt, f in ((0, -.13), (0, .13), (.30, -.18), (.30, .18))], n, .022)
        c1 = K + ax * o * .86
        disc(c1, ax, .47, .13, "graphite", seg=64, bevel=.02)
        ring_of(screw, c1 + ax * o * .065, ax * o, .38, 16, r=.018)
        lathe([(.25, 0), (.25, .05), (.21, .07), (0, .07)], c1 + ax * o * .06, ax * o, "alu", seg=48)
    # hatches and small fittings
    q.plate(2.30, .95, .50, q.fwd, .84, material="shell2") if not ladder else None
    q.plate(3.72, .42, .40, q.out, .57, material="shell2")
    screws([q.p(t, .60, f) for t in (1.70, 3.20) for f in (-.32, .36)], q.out, .018)
    for f in (-.36, .40):
        rod(q.p(1.75, .62, f), q.p(3.15, .62, f), .014, "graphite", seg=10)
    if ladder:
        for i in range(8):
            rung(q.p(1.02 + i * .37, 0, .84 if i < 6 else .84 - (i - 5) * .055), q.out, q.fwd, .42, .15)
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
    wins = [q.block(1.55, 2.35, .16, .30, out=.51, fwd=.20)]
    q.shell([(.45, .46, .56, -.10, .11), (1.15, .54, .72, -.08, .18), (2.4, .52, .68, -.08, .18), (L - .50, .45, .54, -.08, .14)], "shell_lo", core="graphite_lo",
            cuts=saddle + wins, gaps=(1.32, 2.62), bevel=.028)
    q.shell([(1.10, .36, -.13, .44, .10), (1.35, .40, -.13, .52, .13), (2.5, .38, -.13, .48, .13), (2.85, .33, -.13, .38, .10)], "shell2_lo", core="graphite_lo", gaps=(1.95,), bevel=.028)
    # knee yoke
    beam(q.p(.62), q.p(1.12), (.80, 1.0), (.72, .74), "graphite_lo", up=q.fwd, bevel=.04)
    q.plate(1.95, .72, .42, q.fwd, .69, material="shell2_lo") if not ladder else None
    screws([q.p(t, .53, f) for t in (1.22, 1.44, 2.50, 2.74) for f in (.10, .42)], q.out, .018)
    screws([q.p(t, o, .71 - (t - 1.2) * .032) for t in (1.42, 2.52) for o in (-.22, .22)], q.fwd, .018)
    if ladder:
        for i in range(6):
            rung(q.p(1.02 + i * .37, 0, .71 - i * .022), q.out, q.fwd, .42, .15, )
    # twin rams at the inner side, from the knee cheek to the ankle
    for o in (-1, 1):
        cylinder(q.p(.50, o * .62, -.62), q.p(L - .62, o * .42, -.40), .095, .50, barrel="graphite_lo", rodmat="chrome")
        beam(q.p(L - .62, o * .20, -.40), q.p(L - .62, o * .50, -.40), (.20, .22), (.20, .22), "graphite_lo", up=q.d, bevel=.02)
        beam(q.p(.32, o * .62, -.52), q.p(.60, o * .62, -.64), (.10, .26), (.10, .20), "graphite", up=q.fwd, bevel=.02)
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
    # chassis inboard of the wheels: two swing arms on a central pivot
    xm = sx * 4.46
    prism([(c.y - .52, 1.88), (c.y + .52, 1.88), (c.y + .40, .92), (c.y + .20, .74), (c.y - .20, .74), (c.y - .40, .92)], .62, "graphite_lo", at=xm, bevel=.04)
    disc((xm - sx * .30, c.y, 1.22), ax, .30, .14, "graphite_lo", seg=56, bevel=.02)
    ring_of(screw, (xm - sx * .37, c.y, 1.22), -ax, .235, 12, r=.018)
    disc((xm - sx * .38, c.y, 1.22), ax, .13, .05, "alu", seg=40)
    for s in (-1, 1):
        w = V(sx * 5.272, c.y + s * .938, .878)
        i = V(xm, w.y, w.z)
        pod((xm, c.y + s * .22, 1.24), i + V(0, s * .16, -.03), [(0, .22, .30, .4), (.35, .25, .27, .4), (1, .22, .25, .5)], "shell2_lo", gaps=(.52,), core="graphite_lo", bevel=.025, gap=.03, inset=.05)
        disc(i, ax, .40, .52, "graphite_lo", seg=64, bevel=.03)                                # hub motor housing
        rod(i, w, .20, "graphite_lo", seg=40)
        disc(i - ax * .28, ax, .30, .07, "graphite_lo", seg=56, bevel=.01)
        ring_of(screw, i - ax * .315, -ax, .24, 12, r=.017)
        airless(w, sx, .888, .61, spokes=28)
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
    wing += [bit((1.10, 1.70, .5), (s * 2.32, .02, 12.12))]
    hull([sec(1.42, -1.20, 1.20, 10.42, 11.86, .20), sec(2.0, -1.42, 1.36, 10.40, 12.0, .24), sec(3.0, -2.30, 2.16, 10.40, 12.12, .26)], "shell", .03, wing, core="glass", inset=.06)
    # walkway grating in the wing
    for i in range(22):
        box((1.06, .016, .05), (s * 2.32, -.80 + i * .078, 11.93), "gunmetal", bevel=0)
    for i in range(6):
        box((.016, 1.66, .035), (s * (1.84 + i * .19), .02, 11.93), "gunmetal", bevel=0)
    # girder
    c = V(s * 3.68, 0, 11.43)
    band = [bit((3, 8, .13), (s * 4.6, 0, 11.02)), bit((.30, 1.70, .44), (s * 4.50, 0, 11.60))]
    band += [bit((.98, 3.4, .30), (s * 3.68, .10, 12.36))]
    pod((c.x, -2.62, c.z), (c.x, 2.40, c.z), [(0, .76, .86, .22), (.05, .80, .91, .28), (.93, .80, .91, .28), (1, .74, .84, .24)], "shell", gaps=(.17, .40, .62, .86), core="glass", bevel=.03,
        gap=GAP, inset=.06) if False else _girder(c, band)
    # keel under the girder with cross beams to the turret
    pod((c.x, -2.50, 10.36), (c.x, 2.45, 10.36), [(0, .46, .22, .5), (.10, .60, .36, .5), (.90, .60, .36, .5), (1, .46, .22, .5)], "graphite", bevel=.03)
    for y in (-1.0, 1.0):
        beam((s * 1.2, y * .75, 10.34), (s * 3.3, y * 1.35, 10.30), (.42, .30), (.48, .40), "graphite", bevel=.03)
    screws([(s * x, y, 9.995) for x in (3.42, 3.94) for y in (-1.8, -.9, 0, .9, 1.8)], (0, 0, -1), .022)
    # top grating over the radiator
    for i in range(42):
        box((.95, .016, .05), (s * 3.68, -1.56 + i * .081, 12.27), "gunmetal", bevel=0)
    for i in range(5):
        box((.018, 3.36, .035), (s * (3.32 + i * .18), .10, 12.27), "gunmetal", bevel=0)
    # louvre bay between the hips, pipes under it
    for i in range(7):
        beam((s * 4.40, -.82, 11.43 + i * .058), (s * 4.40, .82, 11.43 + i * .058), (.10, .010), (.10, .010), "gunmetal", up=(s * .6, 0, .8), bevel=0)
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
    grille((c.x, 2.70, 11.72), 1.06, .62, 9, normal=(0, 1, 0), depth=.09)
    box((1.10, .05, .40), (c.x, 2.68, 11.02), "shell2", bevel=.012)
    screws([(c.x + a, 2.703, 11.02 + b) for a in (-.48, 0, .48) for b in (-.14, .14)], (0, 1, 0), .018)
    # shoulder hoses from the turret ring over the wing
    hoses([V(s * 1.60, -.62, 12.35), V(s * 1.90, -.90, 12.26), V(s * 2.30, -1.20, 12.12), V(s * 2.70, -1.50, 12.17), V(s * 2.98, -1.70, 12.12)], 3, .045, .12, (.55, .83 * s, 0), clips=(2,))


def _girder(c, cuts):
    s = 1 if c.x > 0 else -1

    def sec(y, w, z0, z1, k):
        return [V(c.x + x, y, z) for x, z in ((-w + k, z0), (w - k, z0), (w, z0 + k), (w, z1 - k), (w - k, z1), (-w + k, z1), (-w, z1 - k), (-w, z0 + k))]
    cuts = cuts + [slab("y", y, GAP) for y in (-1.72, -1.05, 1.05, 1.80)]
    hull([sec(-2.66, .77, 10.62, 12.30, .16), sec(-2.42, .80, 10.52, 12.35, .20), sec(2.10, .80, 10.52, 12.35, .20), sec(2.42, .74, 10.62, 12.24, .18)], "shell", .03, cuts, core="glass", inset=.07)
    return s


def _tubes(s):
    x0, z0, y0 = s * 3.696, 11.58, -3.16
    ob = kit.box((1.50, .60, 1.50), (x0, y0 + .30, z0), "graphite", bevel=0)
    pts = [(x0 + i * .469, z0 + j * .469) for i in (-1, 0, 1) for j in (-1, 0, 1)]
    cut(ob, *[kit.rod((x, y0 - .2, z), (x, y0 + .52, z), .186, "graphite", seg=48) for x, z in pts],
        *[bit((.018, .10, 2), (x0 + o, y0, z0)) for o in (-.2345, .2345)], *[bit((2, .10, .018), (x0, y0, z0 + o)) for o in (-.2345, .2345)], bevel=.012)
    for x, z in pts:
        lathe([(.162, .03), (.186, .03), (.198, .012), (.198, -.03), (.180, -.05), (.180, -.50), (.162, -.50), (.162, .03)], (x, y0 - .012, z), (0, -1, 0), "anodized", seg=48, angle=25)
        lathe([(.150, -.50), (.150, -.40), (.128, -.30), (.082, -.22), (.035, -.185), (0, -.18)], (x, y0, z), (0, -1, 0), "tile", seg=36, angle=60)
        lathe([(.151, -.42), (.153, -.42), (.153, -.385), (.148, -.385)], (x, y0, z), (0, -1, 0), "coil", seg=36)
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
    lathe([(.285, 0), (.285, .035), (.20, .075), (.10, .095), (0, .10)], (0, -1.86, 11.0), (0, -1, 0), "lamp_white", seg=56, angle=80)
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
    disc((0, 0, 7.80), (0, 0, 1), .51, .03, "red_dim", seg=64, bevel=0)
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
        cut(m, kit.beam(A(7.40, 0, 1.70), A(6.86, 0, 1.70), (.13, .20), (.13, .20), "graphite", up=n, bevel=0), kit.rod(A(6.4), A(6.95), .15, "graphite", seg=36), bevel=.02)
        beam(A(7.38, 0, 1.605), A(6.88, 0, 1.605), (.115, .02), (.115, .02), "red_dim", up=n, bevel=0)
        for i in range(3):
            c = A(7.25 - i * .12, 0, 1.655)
            beam(c - e * .062, c + e * .062, (.018, .03), (.018, .03), "anodized", up=n, bevel=0)
        disc(A(6.90), (0, 0, 1), .15, .02, "red_dim", seg=36, bevel=0)
        lathe([(.13, 0), (.175, 0), (.175, .05), (.13, .05), (.13, 0)], A(6.62), (0, 0, -1), "anodized", seg=36)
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

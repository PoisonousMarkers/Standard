"""Low-polygon mode for the robot kit. Import this BEFORE the robot's own module, then call on(): the same build() then
makes a light version of the machine with the same parts and pivots. What it leaves out (screws, seams, small bevels,
louvre blades, cable bundles) is meant to come from the detailed version through the baked pictures.

DEV: how far a round edge may be off, in metres. EPS: detail along a turned profile smaller than this goes.
THIN: cuts narrower than this are left to the normal map."""
import math

import bpy  # noqa: F401  (must load before bmesh)
import bmesh
from mathutils import Matrix, Vector

import kit
import real
import rk
import style_c

CFG = dict(DEV=.0009, EPS=.0028, THIN=.014, SMALL=.022, EDGE=.10, PLAIN=.16)
_K = {n: getattr(kit, n) for n in ("rod", "lathe", "torus", "ball", "cable", "box", "beam", "prism", "_finish", "loft")}


def segs(r, most, least=5):
    r = max(r, 1e-4)
    k = 1 - min(.9, CFG["DEV"] / r)
    n = max(least, min(most, math.ceil(math.pi / math.acos(k))))
    return n if n < 9 else n + n % 2


def thin(pts, eps):
    """Douglas-Peucker on (radius, height) points."""
    if len(pts) < 3:
        return list(pts)
    a, b = Vector(pts[0]), Vector(pts[-1])
    d = b - a
    best, k = 0, 0
    for i in range(1, len(pts) - 1):
        p = Vector(pts[i])
        t = 0 if d.length < 1e-9 else max(0, min(1, (p - a).dot(d) / d.length_squared))
        q = (p - a - d * t).length
        if q > best:
            best, k = q, i
    if best < eps:
        return [pts[0], pts[-1]]
    return thin(pts[:k + 1], eps)[:-1] + thin(pts[k:], eps)


def lathe(profile, loc, axis, material, seg=32, bevel=0.0, angle=35):
    pr = [tuple(p) for p in profile]
    big = max(p[0] for p in pr)
    e = min(CFG["EPS"], big * .16)
    if pr[0] == pr[-1]:                                     # closed ring: keep two far points fixed
        k = max(range(len(pr)), key=lambda i: math.dist(pr[i], pr[0]))
        q = thin(pr[:k + 1], e)[:-1] + thin(pr[k:], e)
        if len(q) < 4:
            q = pr
        pr = q
    else:
        pr = thin(pr, e)
        if len(pr) < 2:
            pr = [tuple(p) for p in profile]
    return _K["lathe"](pr, loc, axis, material, seg=segs(big, seg), bevel=0, angle=angle)


def rod(p1, p2, r, material, r2=None, seg=20, bevel=0.0):
    return _K["rod"](p1, p2, r, material, r2=r2, seg=segs(max(r, r2 or r), seg, min(seg, 5)), bevel=0)


def disc(loc, axis, r, w, material, seg=40, bevel=0):
    a = Vector(axis).normalized() * w / 2
    return rod(Vector(loc) - a, Vector(loc) + a, r, material, seg=seg)


def torus(loc, axis, R, r, material, seg=40, rseg=10, squash=1.0):
    return _K["torus"](loc, axis, R, r, material, seg=segs(R, seg), rseg=min(rseg, 4 if r < .012 else 6), squash=squash)


def ball(loc, r, material, scale=(1, 1, 1), rot=(0, 0, 0), seg=20):
    return _K["ball"](loc, r, material, scale=scale, rot=rot, seg=segs(r, seg, 6))


def loft(sections, material, seg=20, axis_up=(0, 1, 0), power=2.0):
    return _K["loft"](sections, material, seg=segs(max(max(s[1], s[2]) for s in sections), seg, 5), axis_up=axis_up, power=power)


def cable(pts, r, material="rubber", res=6):
    ob = _K["cable"](pts, r, material, res=3 if len(pts) < 5 else 2)
    if ob is not None and r < .0018:                        # a lone hair in the light version, without the fittings that hold it
        ob["drop"] = 1
    return ob


def loom(pts, n=5, r=.004, spread=.007, ties=True, seed=1):
    return cable(pts, r + spread * .85, "cablejacket")


def hose(pts, r=.009, material="cablejacket", crimp="steel"):
    P = [Vector(p) for p in pts]
    cable(P, r, material)
    for a, b in ((P[0], P[1]), (P[-1], P[-2])):
        d = (b - a).normalized()
        rod(a - d * r * 1.6, a + d * r * 3.2, r * 1.4, crimp, seg=6)


def none(*a, **k):
    return None


def ring_of(fn, loc, axis, R, n, start=0.0, **kw):
    if fn is not none:
        real_ring(fn, loc, axis, R, n, start, **kw)


real_ring = real.ring_of


real_finish = real.finish


def finish(ob, bevel=.003, seg=2, angle=32):
    bm = bmesh.new()                                        # a folded plate pinched to a point at one end turns inside out unless that end is welded
    bm.from_mesh(ob.data)
    n = len(bm.verts)
    bmesh.ops.remove_doubles(bm, verts=bm.verts, dist=1e-5)
    if len(bm.verts) < n:
        bmesh.ops.dissolve_degenerate(bm, edges=bm.edges, dist=1e-5)
        bmesh.ops.recalc_face_normals(bm, faces=bm.faces)
        bm.to_mesh(ob.data)
    bm.free()
    return real._apply(ob) if ob.modifiers else ob


def chamfer(ob, bevel, least):
    """One flat strip along the hard edges of what is big enough to show it, with the normals of the big faces."""
    if not bevel or ob is None:
        return ob
    co = [v.co for v in ob.data.vertices]
    if not co or max(max(c[i] for c in co) - min(c[i] for c in co) for i in range(3)) < least or narrow(ob) < bevel * 3:
        return ob
    return real_finish(ob, bevel * .8, 1, 28)


def narrow(ob):
    """The smallest thickness of a cutter along any of its face normals."""
    co = [v.co for v in ob.data.vertices]
    best = 1e9
    for f in ob.data.polygons:
        d = [f.normal.dot(c) for c in co]
        best = min(best, max(d) - min(d))
    return best


def cut(ob, *cutters, bevel=0, op="DIFFERENCE"):
    keep = []
    for c in cutters:
        if narrow(c) >= CFG["THIN"]:
            keep.append(c)
            continue
        for p in kit.S.parts.values():
            if c in p["objs"]:
                p["objs"].remove(c)
        bpy.data.objects.remove(c)
    return real_cut(ob, *keep, bevel=0, op=op) if keep else ob


real_cut = real.cut


def box(size, loc, material, rot=(0, 0, 0), bevel=0, seg=1):
    return chamfer(_K["box"](size, loc, material, rot=rot, bevel=0), bevel, CFG["PLAIN"])


def beam(p1, p2, s1, s2, material, up=(0, 0, 1), bevel=0):
    return chamfer(_K["beam"](p1, p2, s1, s2, material, up=up, bevel=0), bevel, CFG["PLAIN"])


def prism(profile, width, material, axis="x", at=0.0, bevel=0, taper=1.0):
    return chamfer(_K["prism"](profile, width, material, axis=axis, at=at, bevel=0, taper=taper), bevel, CFG["PLAIN"])


def louvres(c, n, up, w, h, k, depth=.03, blade="graphite", back="polymer", frame_="graphite", tilt=40, rim=.012):
    """The bay as a shallow box; its blades are baked on. An amber one keeps its opening."""
    n, up = Vector(n).normalized(), Vector(up)
    up = (up - n * up.dot(n)).normalized()
    c = Vector(c)
    if "amber" in back:
        return _louvres(c, n, up, w, h, k, depth, blade, back, frame_, tilt, rim)
    return beam(c - n * depth, c + n * .001, (w + rim * 2, h + rim * 2), (w + rim * 2, h + rim * 2), blade, up=up)


_louvres = rk.louvres


def grille(loc, w, h, n, normal=(0, -1, 0), up=(0, 0, 1), depth=.02, material="gunmetal", back="polymer"):
    return louvres(loc, normal, up, w, h, n, depth=depth, blade=material)


def optic(loc, direction, r, depth=None, material="anodized"):
    d = Vector(direction).normalized()
    rod(Vector(loc) - d * (depth or r * 1.6), Vector(loc) - d * r * .02, r, material, seg=10)


def blades(c, r, n=5, r0=.16, chord=.20, sweep=.35, pitch=.5, axis=(0, 0, 1), material="carbon", thick=.07, tip="shell2", cw=1, seg=16):
    """One lens-shaped sheet for each blade, tip band included."""
    c = Vector(c)
    m = kit.frame(c, c + Vector(axis))
    for b in range(n):
        bm = bmesh.new()
        rings = []
        for i in range(7):
            t = i / 6
            q = r * (r0 + (1 - r0) * t)
            ch = r * chord * (.72 + 1.1 * t - 1.35 * t ** 2.6)
            sw, tw = -cw * sweep * (t ** 2.2 - .28 * t), pitch * (1.15 - .78 * t)
            ring = []
            for u in (0, 1.75, math.pi, 2 * math.pi - 1.75):
                x = math.cos(u) * ch * .5
                z = math.sin(u) * ch * thick * (1 + .5 * math.cos(u)) * (1.25 - .7 * t)
                y, h = (x * math.cos(tw) - z * math.sin(tw)) * cw, x * math.sin(tw) + z * math.cos(tw)
                a = 2 * math.pi * b / n + sw + y / q
                ring.append(bm.verts.new(m @ Vector((q * math.cos(a), q * math.sin(a), h))))
            rings.append(ring)
        for p, q in zip(rings, rings[1:]):
            for j in range(4):
                bm.faces.new((p[j], p[(j + 1) % 4], q[(j + 1) % 4], q[j]))
        bm.faces.new(rings[0])
        bm.faces.new(rings[-1])
        kit._finish(bm, material, angle=60)


def arc_shell(c, axis, prof, a0, a1, material, seg=64, bevel=0, core=None, inset=.006, gaps=(), gap=.005, ref=(1, 0, 0), cuts=(), shape=None):
    k = segs(max(p[0] for p in prof), seg, 8)
    ob = _arc(c, axis, prof, a0, a1, material, seg=max(k, math.ceil(3 * 360 / abs(a1 - a0))), bevel=0, core=None, inset=inset,
                gaps=gaps if gap >= CFG["THIN"] else (), gap=gap, ref=ref, cuts=cuts, shape=shape)
    return chamfer(ob, bevel, CFG["EDGE"])


_arc = rk.arc_shell


def hull(rings, material, bevel=0, cuts=(), core=None, inset=.010, seg=2):
    wide = any(narrow(c) >= CFG["THIN"] for c in cuts)
    return chamfer(_hull(rings, material, 0, cuts, core if wide else None, inset, seg), bevel, CFG["EDGE"])


_hull = style_c.hull


def aerial(p, h, lean=(0, 0), r=.003):
    p = Vector(p)
    t = p + Vector((lean[0], lean[1], h))
    rod(p, p.lerp(t, .2), r * 3.4, "polymer", r2=r * 2, seg=6)
    ob = rod(p.lerp(t, .2), t, r, "polymer", r2=r * .55, seg=3)
    ob["keep"] = 1


def on(**cfg):
    """Swaps the kit's builders for the light ones, in every module that uses them."""
    CFG.update(cfg)
    new = dict(lathe=lathe, rod=rod, disc=disc, torus=torus, ball=ball, loft=loft, cable=cable, loom=loom, hose=hose, screw=none, screws=none, hexbolt=none,
               tick=none, ticks=none, led=none, weld=none, ring_of=ring_of, finish=finish, cut=cut, box=box, beam=beam, prism=prism, louvres=louvres, grille=grille,
               optic=optic, blades=blades, arc_shell=arc_shell, hull=hull, aerial=aerial)
    for mod in (kit, real, style_c, rk):
        for n, f in new.items():
            if hasattr(mod, n):
                setattr(mod, n, f)


def right_way():
    """Pinched plates come out of the kit inside out: turns them. For the detailed machine too, or their backs would be baked. Only closed shapes have a volume to go by."""
    n = 0
    for p in kit.S.parts.values():
        for o in p["objs"]:
            if o.type != "MESH" or not o.data.polygons:
                continue
            c = o.data.polygons[0].center.copy()
            if sum((f.center - c).dot(f.normal) * f.area for f in o.data.polygons) > -3e-8:
                continue
            use = {}
            for f in o.data.polygons:
                for e in f.edge_keys:
                    use[e] = use.get(e, 0) + 1
            if all(k % 2 == 0 for k in use.values()):
                o.data.flip_normals()
                n += 1
    return n


def tidy():
    """Drops what is too small to be worth triangles. Call it between build() and assemble()."""
    n = 0
    for p in kit.S.parts.values():
        for o in list(p["objs"]):
            co = [v.co for v in o.data.vertices]
            if not co:
                small = True
            else:
                m = sum(co, Vector()) / len(co)
                far = max((c - m).length for c in co) * 2
                small = o.get("drop") or far < CFG["SMALL"] or (narrow(o) < .0025 and far < .12)
            if small and not o.get("keep") and not any("amber" in s.name or "lamp" in s.name for s in o.data.materials):
                p["objs"].remove(o)
                bpy.data.objects.remove(o)
                n += 1
                continue
    right_way()
    return n

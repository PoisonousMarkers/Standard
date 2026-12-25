"""The wearer under the armour: undersuit, gloves, boots, the pose, and hands that close on the gun until they touch it."""
import math
import os

import bmesh
import bpy
import numpy as np
from mathutils import Matrix, Vector

import human
import kit
import real as R
from armour import *  # noqa: F401,F403
from armour import _mat, BVHTree
from human import rot

FING = [f"finger{i}-{j}" for i in range(1, 6) for j in (1, 2, 3)]


def unit(v):
    v = np.asarray(v, float)
    return v / np.linalg.norm(v)


# ------------------------------------------------------------------------------------------------ guns
def gun(name):
    """Build a gun from the weapon sheet as part 'gun' (its own size, muzzle to -y). Returns its closed pieces."""
    import guns_c as G
    import style_c as SC
    keep, keep2 = kit.part, G.part
    names = set(S.parts)
    if name in ("halyard", "scupper"):
        SC.part = lambda *a, **k: None
        kit.part("gun")
        (SC.rifle if name == "halyard" else SC.shotgun)()
        M = Matrix.Translation((0, .124, -.0317)) @ Matrix.Scale(1.35, 4)
        for o in S.parts["gun"]["objs"]:
            o.data.transform(M)
    else:
        G.GUNS[name][0]()
        kit.part("gun")
        for n in list(S.parts):
            if (n not in names or n == "body") and n != "gun":
                S.parts["gun"]["objs"] += S.parts[n]["objs"]
                S.parts[n] = dict(S.parts[n], objs=[]) if n == "body" else None
                if S.parts[n] is None:
                    del S.parts[n]
    del keep, keep2
    if name == "longshore":           # the folded rest under the fore end is left off here: the hand goes there
        for o in list(S.parts["gun"]["objs"]):
            v = np.array([q.co[:] for q in o.data.vertices])
            c = (v.min(0) + v.max(0)) / 2
            if (abs(abs(c[0]) - .021) < .003 and c[1] < -.38 and -.02 < c[2] < .01) or (abs(c[1] + .330) < .004 and abs(c[2] + .006) < .004):
                S.parts["gun"]["objs"].remove(o)
                bpy.data.objects.remove(o)
    return S.parts["gun"]["objs"]


# ------------------------------------------------------------------------------------------------ pose
class Hand:
    """Rest-pose frame of a hand: f along the palm to the knuckles, n out of the palm, k from index to little finger."""

    def __init__(self, h, s):
        self.h, self.s = h, s
        J = lambda n: h.J[n + s]  # noqa: E731
        self.w = J("wrist")
        kn = (J("finger2-1") + J("finger3-1") + J("finger4-1") + J("finger5-1")) / 4
        self.f = unit(kn - self.w)
        k = J("finger5-1") - J("finger2-1")
        self.k = unit(k - self.f * (k @ self.f))
        n = np.cross(self.f, self.k)
        cur = (J("finger3-3") - J("finger3-1"))
        self.n = n if cur @ n > 0 else -n
        self.B = np.stack([self.f, self.n, self.k], 1)
        cols = [h.col[c] for c in h.order if c.endswith(s) and c.startswith(("wrist", "metacarpal", "finger"))]
        self.vid = np.array([i for i in np.unique([i for f in h.groups["body"] for i in f]) if h.W[i, cols].sum() > .5])
        W = h.W[self.vid]
        nm = _vnormals(h)[self.vid]
        self.rest = h.v[self.vid] + nm * .0022
        self.W = W
        self.seg = {}
        for i in range(1, 6):
            for j in (1, 2, 3):
                sel = W[:, h.col[f"finger{i}-{j}{s}"]] > .5
                self.seg[i, j] = np.where(sel)[0]
        npalm = len(self.vid)
        for i in range(1, 6):            # the little plates on the backs of the fingers count as finger
            for j in (1, 2, 3):
                n = f"f{i}{j}{s}"
                if n in S.parts and S.parts[n]["objs"]:
                    v = np.concatenate([np.array([q.co[:] for q in o.data.vertices]) for o in S.parts[n]["objs"]])[::2]
                    w1 = np.zeros((len(v), W.shape[1]))
                    w1[:, h.col[f"finger{i}-{j}{s}"]] = 1
                    self.seg[i, j] = np.concatenate([self.seg[i, j], len(self.rest) + np.arange(len(v))])
                    self.rest = np.concatenate([self.rest, v])
                    self.W = np.concatenate([self.W, w1])
        fc = [h.col[f + s] for f in FING]
        self.palm = np.where((W[:, fc].sum(1) < .25) & ((self.rest[:npalm] - self.w) @ self.f > .012))[0][::2]
        self.center = kn * .55 + self.w * .45 + self.n * .012

    def axis(self, i, j):
        """Flexing axis of a finger joint, in the rest pose."""
        s, h = self.s, self.h
        d = unit(h.T[f"finger{i}-{j}{s}"] - h.J[f"finger{i}-{j}{s}"])
        if i == 1:
            q = unit(self.n * .55 + self.k * .85)
            return unit(np.cross(d, q))
        return unit(np.cross(d, self.n))


def _vnormals(h):
    if hasattr(h, "vn"):
        return h.vn
    n = np.zeros_like(h.v)
    for f in h.groups["body"]:
        p = h.v[f]
        c = np.cross(p[2] - p[0], p[3] - p[1]) if len(f) == 4 else np.cross(p[1] - p[0], p[2] - p[0])
        for i in f:
            n[i] += c
    h.vn = n / np.maximum(np.linalg.norm(n, axis=1, keepdims=True), 1e-12)
    return h.vn


def reach(p, hand, B, center, pole, twist=.6):
    """Put the hand so that its frame is B (columns f, n, k) and its palm centre is at `center`; the arm follows."""
    s, h = hand.s, hand.h
    Rw = B @ hand.B.T
    wrist = np.asarray(center) - Rw @ (hand.center - hand.w)
    ax = unit(h.J["wrist" + s] - h.J["lowerarm01" + s])
    T = wrist.copy()
    for turn in range(3):        # turning the forearm moves the wrist a few millimetres; put it back
        _, r = human.ik(p, "upperarm01" + s, "upperarm02" + s, "lowerarm01" + s, "lowerarm02" + s, "wrist" + s, T, np.asarray(pole, float))
        # share the turn of the wrist along the forearm
        Rf = p.M["lowerarm01" + s][0]
        rel = Rf.T @ Rw
        q = Matrix(rel.tolist()).to_quaternion()
        tw = 2 * math.atan2(Vector((q.x, q.y, q.z)).dot(Vector(ax)), q.w)
        tw = (tw + math.pi) % (2 * math.pi) - math.pi
        p.local["lowerarm02" + s] = rot(ax, math.degrees(tw) * twist)
        p.solve()
        err = wrist - p.joint("wrist" + s)
        if np.linalg.norm(err) < .0002 or r > 1:
            break
        T = T + err
    p.set_world("wrist" + s, Rw)
    p.solve()
    return dict(reach=round(r, 3), twist=round(math.degrees(tw)), bend=round(math.degrees(math.acos(max(-1, min(1, (Rf @ ax) @ (Rw @ ax)))))))


def palm_depth(p, hand, solid, sel=None):
    v = p.skin(hand.rest if sel is None else hand.rest[sel], hand.W if sel is None else hand.W[sel])
    return -solid.signed(v).min()


def close(p, hand, solid, fingers, spread=None, **kw):
    """close1 for each finger; a finger with several spreads to choose from keeps the best."""
    out = {}
    for i in fingers:
        sp = (spread or {}).get(i, 0)
        sp = sp if isinstance(sp, (tuple, list)) else (sp,)
        best = None
        for q in sp:
            r = close1(p, hand, solid, (i,), spread={i: q}, **kw)
            if best is None or r[i][2] < best[0]:
                best = (r[i][2], r[i][:2], {f"finger{i}-{j}{hand.s}": p.local[f"finger{i}-{j}{hand.s}"] for j in (1, 2, 3)})
        p.local.update(best[2])
        p.solve()
        out[i] = best[1]
    return out


def close1(p, hand, solid, fingers, limits=(85, 100), low=(-12, 0), start=None, spread=None, tol=.0007, step=9, dip=.65, bias=None):
    """Curl each finger round the gun: of all bends that do not enter the metal, take the one that lies closest along it."""
    h, s = hand.h, hand.s
    out = {}
    p.solve()
    for i in fingers:
        ax = [hand.axis(i, j) for j in (1, 2, 3)]
        bn = [f"finger{i}-{j}{s}" for j in (1, 2, 3)]
        base = np.eye(3)
        if spread and i in spread:
            q = spread[i]
            base = rot(hand.f, q[1]) @ rot(hand.n, q[0]) if isinstance(q, tuple) else rot(hand.n, q)
        sel = np.concatenate([hand.seg[i, j] for j in (1, 2, 3)])
        tag = np.concatenate([[j] * len(hand.seg[i, j]) for j in (1, 2, 3)])
        W, V = hand.W[sel], hand.rest[sel]
        cols = [h.col[b] for b in bn]
        Rs = np.stack([p.M[n][0] for n in h.order])
        ts = np.stack([p.M[n][1] for n in h.order])
        W0 = W.copy()
        W0[:, cols] = 0
        fixed = np.einsum("vij,vj->vi", np.einsum("vb,bij->vij", W0, Rs), V) + W0 @ ts
        Rp, tp = p.M[h.parent[bn[0]]]

        def fk(a):
            R_, t_ = Rp, tp
            pts = fixed.copy()
            loc = []
            for j in range(3):
                q = rot(ax[j], a[j]) @ base if j == 0 else rot(ax[j], a[j])
                loc.append(q)
                Rn = R_ @ q
                J = R_ @ h.J[bn[j]] + t_
                t_ = J - Rn @ h.J[bn[j]]
                R_ = Rn
                pts += W[:, cols[j]][:, None] * (V @ R_.T + t_)
            return pts, loc

        def cost(a):
            pts, _ = fk(a)
            d = solid.signed(pts)
            if d.min() < -tol:
                return 9.0 - d.min() * 100
            c = sum(abs(d[tag == j].min()) * w for j, w in ((1, .5), (2, 1.0), (3, 1.6))) + 1e-5 * a[0]
            if bias is not None:         # a wish about where the finger lies, in the gun's own axes
                c = c * bias[0] + bias[1]([(pts[tag == j].mean(0) - solid.M[:3, 3]) @ solid.M[:3, :3] for j in (1, 2, 3)])
            return c
        best = (1e9, None)
        for a1 in np.arange(low[0], limits[0] + 1, step):
            for a2 in np.arange(low[1], limits[1] + 1, step):
                a = (a1, a2, a2 * dip)
                c = cost(a)
                if c < best[0]:
                    best = (c, a)
        if best[1] is None:
            out[i] = "stuck"
            continue
        a, st = list(best[1]), step / 2
        while st > .4:
            better = False
            for j in range(3):
                for d in (st, -st):
                    b = list(a)
                    b[j] += d
                    if b[2] < -5 or b[1] < low[1] - 3 or b[2] > 80 or not low[0] - 5 <= b[0] <= limits[0] + 5 or b[1] > limits[1] + 5:
                        continue
                    c = cost(b)
                    if c < best[0] - 1e-6:
                        best, a, better = (c, b), b, True
            if not better:
                st /= 2
        for n, q in zip(bn, fk(a)[1]):
            p.local[n] = q
        pts = fk(a)[0]
        out[i] = ([int(x) for x in a], [round(float(solid.signed(pts)[tag == j].min()) * 1000, 1) for j in (1, 2, 3)], best[0])
        p.solve()
    return out


# ------------------------------------------------------------------------------------------------ undersuit and gloves
def _suitmat(name="suit", col="#26292B", panel="#1A1C1D", flex="#101112", weave=.0016):
    m = bpy.data.materials.new(name)
    m.use_nodes = True
    nt = m.node_tree
    N, L = nt.nodes.new, nt.links.new
    b = nt.nodes["Principled BSDF"]

    def at(n):
        a = N("ShaderNodeAttribute")
        a.attribute_name = n
        return a
    rest = at("rest").outputs["Vector"]

    def mix(f, a, c):
        n = N("ShaderNodeMix")
        n.data_type = "RGBA"
        for s, v in zip((n.inputs[0], n.inputs[6], n.inputs[7]), (f, a, c)):
            if isinstance(v, (int, float, tuple)):
                s.default_value = v
            else:
                L(v, s)
        return n.outputs[2]

    def mth(op, a, c=0.0, clamp=False):
        n = N("ShaderNodeMath")
        n.operation, n.use_clamp = op, clamp
        for i, v in enumerate((a, c)):
            if isinstance(v, (int, float)):
                n.inputs[i].default_value = v
            else:
                L(v, n.inputs[i])
        return n.outputs[0]

    def noise(size, det=4, stretch=(1, 1, 1)):
        mp, n = N("ShaderNodeMapping"), N("ShaderNodeTexNoise")
        mp.inputs["Scale"].default_value = stretch
        L(rest, mp.inputs[0])
        n.inputs["Scale"].default_value, n.inputs["Detail"].default_value = 1 / size, det
        L(mp.outputs[0], n.inputs[0])
        return n.outputs[0]
    lin = lambda c: (*kit.lin(c), 1)  # noqa: E731
    big = noise(.10, 5)
    c = mix(mth("MULTIPLY", big, .8), lin(col), tuple(v * .62 for v in kit.lin(col)) + (1,))
    def edge(v, a_, b_):             # a cut edge, not a fade
        n = N("ShaderNodeMapRange")
        n.interpolation_type = "SMOOTHSTEP"
        L(v, n.inputs[0])
        n.inputs[1].default_value, n.inputs[2].default_value = a_, b_
        return n.outputs[0]
    pan0, fx0 = at("panel").outputs["Fac"], at("flex").outputs["Fac"]
    pan, fx = edge(pan0, .46, .54), edge(fx0, .46, .54)
    c = mix(pan, c, lin(panel))
    c = mix(fx, c, lin(flex))
    # a stitched seam wherever two cloths meet
    pipe = mth("MULTIPLY", edge(pan0, .30, .46), mth("SUBTRACT", 1.0, edge(pan0, .54, .70)))
    pipe2 = mth("MULTIPLY", edge(fx0, .22, .40), mth("SUBTRACT", 1.0, edge(fx0, .60, .78)))
    seam = mth("MAXIMUM", at("seam").outputs["Fac"], mth("MAXIMUM", mth("MULTIPLY", pipe, .8), mth("MULTIPLY", pipe2, .8)))
    c = mix(mth("MULTIPLY", seam, .7), c, (.003, .003, .003, 1))
    # mud on the lower legs and a little pale dust everywhere
    sp = N("ShaderNodeSeparateXYZ")
    L(rest, sp.inputs[0])
    low = N("ShaderNodeMapRange")
    low.interpolation_type = "SMOOTHSTEP"
    L(sp.outputs[2], low.inputs[0])
    low.inputs[1].default_value, low.inputs[2].default_value, low.inputs[3].default_value, low.inputs[4].default_value = .15, .75, .55, .07
    c = mix(mth("MULTIPLY", low.outputs[0], noise(.05, 8), True), c, lin("#6E6250"))
    L(c, b.inputs["Base Color"])
    b.inputs["Roughness"].default_value = .82
    b.inputs["Sheen Weight"].default_value = .12
    b.inputs["Sheen Roughness"].default_value = .5
    # twill, elastic ribs, stitched seams
    w = N("ShaderNodeTexWave")
    w.wave_type, w.bands_direction = "BANDS", "DIAGONAL"
    w.inputs["Scale"].default_value = .32 / weave
    L(rest, w.inputs[0])
    rt = at("ribt").outputs["Fac"]
    rib = mth("ABSOLUTE", mth("SINE", mth("MULTIPLY", rt, math.pi / .0085)))
    hgt = mth("ADD", mth("MULTIPLY", w.outputs["Fac"], .00022), mth("MULTIPLY", mth("MULTIPLY", rib, fx), .0030))
    hgt = mth("ADD", hgt, mth("MULTIPLY", seam, -.0018))
    hgt = mth("ADD", hgt, mth("MULTIPLY", noise(.02, 4), .0012))
    bp = N("ShaderNodeBump")
    bp.inputs["Strength"].default_value, bp.inputs["Distance"].default_value = .9, 1
    L(hgt, bp.inputs["Height"])
    L(bp.outputs[0], b.inputs["Normal"])
    return m


def bump01(x, lo, hi):
    t = np.clip((x - lo) / (hi - lo), 0, 1)
    return t * t * (3 - 2 * t)


def bvh_of(objs):
    vs, fs = [], []
    for o in objs:
        n = len(vs)
        M = o.matrix_basis
        vs += [M @ v.co for v in o.data.vertices]
        fs += [tuple(i + n for i in f.vertices) for f in o.data.polygons]
    return BVHTree.FromPolygons(vs, fs)


def _hang(ob, colliders, pin, loose, grow, frames=36, stiff=12.0, bend=.12, mass=.35, gravity=1.0, gap=.0035, quality=6, selfcol=False):
    """Blender cloth: the fabric is up to `grow` too large where loose is 1, and held where pin is 1."""
    sc = bpy.context.scene
    for o in colliders:
        o.modifiers.new("col", "COLLISION")
        o.collision.thickness_outer = gap
        o.collision.cloth_friction = 14
    for nme, w in (("pin", pin), ("loose", loose)):
        g = ob.vertex_groups.new(name=nme)
        for i, x in enumerate(w):
            if x > .001:
                g.add([i], float(min(1, x)), "REPLACE")
    m = ob.modifiers.new("cloth", "CLOTH")
    st = m.settings
    st.quality, st.mass = quality, mass
    st.tension_stiffness = st.compression_stiffness = stiff
    st.shear_stiffness, st.bending_stiffness = stiff * .5, bend
    st.tension_damping = st.compression_damping = st.shear_damping = 10
    st.bending_damping, st.air_damping = 1.5, 4
    st.vertex_group_shrink = "loose"
    st.shrink_min, st.shrink_max = 0, -grow
    st.vertex_group_mass = "pin"
    st.effector_weights.gravity = gravity
    c = m.collision_settings
    c.distance_min, c.collision_quality = gap, 3
    c.use_self_collision, c.self_distance_min = selfcol, .003
    m.point_cache.frame_start, m.point_cache.frame_end = 1, frames
    sc.frame_start, sc.frame_end = 1, frames
    for f in range(1, frames + 1):
        sc.frame_set(f)
        bpy.context.view_layer.update()
    R._apply(ob)
    ob.vertex_groups.clear()
    sc.frame_set(1)
    for o in colliders:
        o.modifiers.clear()


def _mesh(name, v, faces, rest=None):
    used = np.unique([i for f in faces for i in f])
    ix = -np.ones(len(v), int)
    ix[used] = np.arange(len(used))
    me = bpy.data.meshes.new(name)
    me.from_pydata(v[used].tolist(), [], [[int(ix[i]) for i in f] for f in faces])
    if rest is not None:
        me.attributes.new("rest", "FLOAT_VECTOR", "POINT").data.foreach_set("vector", rest[used].ravel())
    ob = bpy.data.objects.new(name, me)
    bpy.context.scene.collection.objects.link(ob)
    return ob


def _sub(ob, n):
    m = ob.modifiers.new("s", "SUBSURF")
    m.levels = m.render_levels = n
    R._apply(ob)
    return ob


def _get(ob, what="co"):
    n = len(ob.data.vertices)
    a = np.zeros(n * 3)
    if what == "rest":
        ob.data.attributes["rest"].data.foreach_get("vector", a)
    else:
        ob.data.vertices.foreach_get(what, a)
    return a.reshape(-1, 3)


def limb_t(h, r):
    """For rest points: where along arm (0 shoulder, 1 elbow, 2 wrist) and leg (0 hip, 1 knee, 2 ankle) they lie, else nan."""
    J = h.J
    m = r * [1, 1, 1]
    m[:, 0] = np.abs(r[:, 0])
    out = []
    for a, b, c, arm in (("upperarm01", "lowerarm01", "wrist", True), ("upperleg01", "lowerleg01", "foot", False)):
        A, B, C_ = (J[k + ".L"] for k in (a, b, c))
        t1 = (m - A) @ (B - A) / ((B - A) @ (B - A))
        t2 = (m - B) @ (C_ - B) / ((C_ - B) @ (C_ - B))
        bis = unit(unit(B - A) + unit(C_ - B))
        t = np.where((m - B) @ bis < 0, np.minimum(t1, 1), 1 + np.maximum(t2, 0))
        on = (m[:, 0] > A[0] - .03) if arm else (m[:, 2] < A[2] + .02)
        if arm:
            on &= np.linalg.norm(m - (A + np.clip(t1, 0, 1)[:, None] * (B - A)), axis=1) < .5
            on &= m[:, 2] > .9
        else:
            on &= m[:, 0] < .33
        out.append(np.where(on, t, np.nan))
    return out


def _seat(ob, p):
    """Cloth spans from one buttock to the other; it does not go in between."""
    co, r = _get(ob), _get(ob, "rest")
    Rm, t = p.M["root"]
    q = (co - t) @ Rm                       # in the pelvis' own axes
    z = r[:, 2]
    w = bump01(z, .83, .88) * (1 - bump01(z, 1.02, 1.07)) * (1 - bump01(np.abs(r[:, 0]), .075, .11)) * (r[:, 1] > .0)
    zs = np.arange(.80, 1.10, .010)
    side = [[np.max(q[(np.abs(z - a) < .010) & (np.abs(r[:, 0] - s * .085) < .014) & (r[:, 1] > 0), 1], initial=0) for a in zs] for s in (1, -1)]
    k = np.clip((r[:, 0] + .085) / .17, 0, 1)
    y = np.interp(z, zs, side[0]) * k + np.interp(z, zs, side[1]) * (1 - k)
    q[:, 1] += np.maximum(y + .004 - q[:, 1], 0) * w * .92
    ob.data.vertices.foreach_set("co", (q @ Rm.T + t).ravel())
    ob.data.update()


def suit(F, p, col="#26292B", panel="#1A1C1D", flex="#101112", thick=None, folds=.5, seed=1, legs=.06, arms=.05, torso=.03, baggy=(.022, .014, .006), ribs=True, straps_arm=(.55,), straps_leg=(.45, 1.62), plates=(), key=None, jacket=None):
    """The clothes under the armour: cut too large, hung on the posed body by cloth simulation, held at cuffs, belt and straps, and
    pressed in by the plates that lie on them. Elastic ribs, seams and mud are in the material."""
    h, th = getattr(F.h, "orig", F.h), F.suit if thick is None else thick       # patterns are laid out on the unchanged figure
    hc = [h.col[c] for c in h.order if c.startswith(("wrist", "metacarpal", "finger"))]
    fc = [h.col[c] for c in h.order if c.startswith(("foot", "toe"))]
    hw, fw = h.W[:, hc].sum(1), h.W[:, fc].sum(1)
    top = h.J["head"][2] + .012
    body = [f for f in h.groups["body"] if not all(h.v[i, 2] > top for i in f) and not all(fw[i] > .9 for i in f) and not all(hw[i] > .8 for i in f)]
    v = p.skin()
    ob = _sub(_mesh("suit", v, body, h.v), 1)
    r = _get(ob, "rest")
    ta, tl = limb_t(h, r)
    ta0, tl0 = np.nan_to_num(ta, nan=-1), np.nan_to_num(tl, nan=-1)
    J = h.J
    arm_, leg_ = ta0 > .05, (tl0 > .0) & ~(ta0 > .05)
    beltz = 1.03
    pin = np.zeros(len(r))
    pin = np.maximum(pin, bump01(r[:, 2], 1.49, 1.52) * (np.abs(r[:, 0]) < .11))
    pin = np.maximum(pin, (1 - bump01(np.abs(r[:, 2] - beltz), .012, .035)) * (~arm_))
    pin = np.maximum(pin, bump01(ta0, 1.86, 1.93) * arm_)
    pin = np.maximum(pin, bump01(tl0, 1.78, 1.86) * leg_)
    for t in straps_arm:
        pin = np.maximum(pin, (1 - bump01(np.abs(ta0 - t), .03, .09)) * arm_ * .95)
    for t in straps_leg:
        pin = np.maximum(pin, (1 - bump01(np.abs(tl0 - t), .025, .07)) * leg_ * .95)
    loose = np.where(arm_, arms, np.where(leg_, legs, torso))
    g = max(arms, legs, torso)
    ob.data.vertices.foreach_set("co", (_get(ob) + _get(ob, "normal") * (th + .001 + (1 - pin) * np.where(arm_, baggy[1], np.where(leg_, baggy[0], baggy[2])))[:, None]).ravel())
    ob.data.update()
    cf = f"/tmp/a/out/{key}.cloth.npz" if key else None
    import hashlib
    sig = hashlib.md5(repr((np.round(v[::97], 4).tolist(), legs, arms, torso, baggy, straps_arm, straps_leg, th)).encode()).hexdigest()
    if cf and os.path.exists(cf) and str(np.load(cf)["sig"]) == sig:
        ob.data.vertices.foreach_set("co", np.load(cf)["co"].ravel())
        ob.data.update()
    else:
        col_ = _mesh("bodycol", v, h.groups["body"])
        ks = _get(ob)
        _hang(ob, [col_], pin, loose / g, g)
        if not np.isfinite(_get(ob)).all():
            print("CLOTH FAILED", flush=True)
            ob.data.vertices.foreach_set("co", ks.ravel())
        bpy.data.objects.remove(col_)
        if cf:
            np.savez(cf, co=_get(ob), sig=sig)
    # plates press the cloth in: along the line from the skin outwards nothing may come past the inside of a plate
    if plates:
        t = bvh_of(plates)
        bt = BVHTree.FromPolygons([Vector(q) for q in v], h.groups["body"])
        co = _get(ob)
        for it in range(3):
            for i, q in enumerate(co):
                b0, n0, _, d = bt.find_nearest(Vector(q))
                if b0 is None:
                    continue
                n1 = (Vector(q) - b0)
                n1 = n1.normalized() if n1.length > 1e-4 and n1.dot(n0) > 0 else n0
                hit = t.ray_cast(b0 + n1 * .0005, n1, d + .004)
                if hit[0] is not None:
                    co[i] = np.array(b0 + n1 * max(.0012, hit[3] - .0035))
        ob.data.vertices.foreach_set("co", co.ravel())
        ob.data.update()
    _seat(ob, p)
    _sub(ob, 2)
    me = ob.data
    P, r, nm = _get(ob), _get(ob, "rest"), _get(ob, "normal")
    n = len(P)
    ax = np.abs(r[:, 0])
    m_ = r * [1, 1, 1]
    m_[:, 0] = ax
    flexm, ribt, dis, seam = np.zeros(n), np.zeros(n), np.zeros(n), np.zeros(n)
    rng = np.random.default_rng(seed)

    def limb(a0, b0, z0, z1, soft, sigma, amp, inner, arm):
        """Ribs and small folds around the joint at b0 along a line a0-b0."""
        d = unit(b0 - a0)
        q = m_ - b0
        t = q @ d
        rad = np.linalg.norm(q - t[:, None] * d, axis=1)
        near = rad < (.09 if arm else .13)
        side = unit(np.cross(d, inner))
        ang = np.arctan2((q @ side), (q @ unit(inner)))
        if ribs:
            mask = bump01(t, z0 - soft, z0) * (1 - bump01(t, z1, z1 + soft)) * near
            flexm[:] = np.maximum(flexm, mask * (np.cos(ang) > -.35 if not arm else 1))
            ribt[:] = np.where(mask > 0, t, ribt)
        for s in (-1, 1):
            sd = (np.sign(r[:, 0]) == s) & near
            ph = rng.uniform(0, 6.28, 4)
            y = t / .030 + .55 * np.sin(ang + ph[0]) + .25 * np.sin(2 * ang + ph[1]) + .5 * np.sin(t * 40 + ph[2])
            fold = (1 - np.abs(np.sin(math.pi * y))) ** 1.6 - .35
            dis[sd] += (fold * np.exp(-(t / sigma) ** 2) * amp * (.55 + .45 * np.cos(ang)))[sd]
    e, sh, k, an, hp = (J[c + ".L"] for c in ("lowerarm01", "upperarm01", "lowerleg01", "foot", "upperleg01"))
    limb(sh, e, -.030, .035, .012, .075, .0035 * folds, -arr([0, 1, 0]), True)
    limb(hp, k, -.035, .045, .015, .10, .0045 * folds, arr([0, 1, 0]), False)
    nk = bump01(r[:, 2], J["neck01"][2] - .035, J["neck01"][2] - .025) * (ax < .10)
    if ribs:
        zc = J["spine04"][2]
        wm = bump01(r[:, 2], zc - .075, zc - .055) * (1 - bump01(r[:, 2], zc + .055, zc + .075)) * (ax < .20) * bump01(ax, .055, .070)
        nk = np.maximum(nk, wm)
    flexm = np.maximum(flexm, nk)
    ribt = np.where(nk > 0, r[:, 2], ribt)

    def line(dist, on):
        seam[:] = np.maximum(seam, np.exp(-(dist / .0013) ** 2) * on)
    line(np.abs(r[:, 0]), r[:, 2] > hp[2] - .1)
    leg = (r[:, 2] < hp[2] + .02) & (r[:, 2] > .1)
    cx = np.interp(r[:, 2], [an[2], k[2], hp[2]], [an[1], k[1], hp[1]])
    lx = np.interp(r[:, 2], [an[2], k[2], hp[2]], [an[0], k[0], hp[0]])
    line(np.abs(r[:, 1] - cx - .012), leg & (ax > lx))
    line(np.abs(r[:, 1] - cx - .012), leg & (ax < lx))
    line(np.abs(r[:, 2] - 1.41 + (ax - .1) * .35), (ax < .24) & (r[:, 1] > .02))
    pan = leg * bump01(cx - .012 - r[:, 1], -.007, .007) * bump01(hp[2] - .12 - r[:, 2], -.007, .007)
    pan = np.maximum(pan, bump01(r[:, 2] - 1.41 + (ax - .1) * .35, -.007, .007) * (ax < .25))
    P = P + nm * (dis * (1 - .8 * flexm))[:, None]
    me.vertices.foreach_set("co", P.ravel())
    for nme, d in (("flex", flexm), ("ribt", ribt), ("seam", seam), ("panel", pan)):
        me.attributes.new(nme, "FLOAT", "POINT").data.foreach_set("value", d)
    me.materials.clear()
    me.materials.append(_suitmat(col=col, panel=panel, flex=flex))
    for f in me.polygons:
        f.use_smooth = True
    if jacket:          # a coat: its cloth above the belt, trousers below
        me.materials.append(_suitmat("coattop", col=jacket, panel=jacket, flex=flex, weave=.0022))
        for f in me.polygons:
            if r[f.vertices[0], 2] > beltz:
                f.material_index = 1
    kit.part("suit")
    S.parts["suit"]["objs"].append(ob)
    F.bone["suit"] = None
    gloves(F, p)
    return ob


def band(F, name, group, a, b, t, w, bone, k=1.0, m="webbing", buckle=None, front=(0, -1, 0)):
    """Strap right round a limb at t along a-b, w wide."""
    F.on(name, bone)
    L = np.linalg.norm(np.asarray(b) - np.asarray(a))
    n = 16
    cols = [(math.sin(2 * math.pi * i / n), math.cos(2 * math.pi * i / n)) for i in range(n + 1)]
    pl = F.shell(group, a, b, front, cols, [(t - w / 2 / L, k, k), (t, k * 1.01, k * 1.01), (t + w / 2 / L, k, k)], material=m, gap=.001, th=.003, bevel=.0008, liner=None)
    if buckle is not None:
        on_plate(pl, 1, buckle, lambda: (prism(rect(w * 1.25, w * 1.05, .2), .007, "polymer", axis="y", bevel=.0015), prism(rect(w * .5, w * .7, .2), .010, "graphite", axis="y", bevel=.0012)))
    return [name]


def _clear(P, axis, field, gap, inward=True):
    """Move points that lie in or too near the gun: towards the body axis, or straight out of the metal."""
    P = P.copy()
    for _ in range(60):
        d = field.signed(P)
        bad = np.where(d < gap)[0]
        if not len(bad):
            break
        if inward:
            u = axis[bad] - P[bad]
            u[:, 2] = 0
        else:
            u = np.stack([field.signed(P[bad] + e) - field.signed(P[bad] - e) for e in np.eye(3) * .003], 1)
        P[bad] += u / np.maximum(np.linalg.norm(u, axis=1, keepdims=True), 1e-9) * .002
    return P


def coat(F, p, key=None, col="#1E2124", z0=1.045, z1=.42, zf=None, flare=.10, open_=.10, objs=(), field=None):
    """Coat tails from the belt to below the knee, open in front and split behind, hung over legs and plates."""
    h = F.h
    n, m = 64, 44
    a0 = math.radians(16)
    P0, R0 = [], []
    Mr, tr = p.M["root"]
    legs = [(p.joint("upperleg01" + s), p.joint("lowerleg01" + s), p.joint("foot" + s)) for s in (".L", ".R")]
    gap_back = math.radians(1.2)
    ang = np.linspace(a0, 2 * math.pi - a0, n)
    ang = np.where(abs(ang - math.pi) < gap_back, math.pi, ang)
    zf = z1 if zf is None else zf        # the hem: zf in front, z1 behind
    low = lambda a: zf + (z1 - zf) * bump01(np.abs(np.sin(a / 2)), .55, .95)  # noqa: E731
    for u in np.linspace(0, 1, m):
        row = []
        for a in ang:
            z = z0 + (low(a) - z0) * u
            s = (z0 - z) / (z0 - z1)
            rx, ry = .182 + flare * 1.15 * s ** .8, .160 + flare * s ** .8
            cy = -.018 + .02 * s
            q = arr([rx * math.sin(a), cy - ry * math.cos(a), z])
            # follow the hips at the top and the stance below
            q = F.shape.trunk(q) if getattr(F, "shape", None) else q
            c = Mr @ q + tr
            z = q[2]
            t = min(1, s * 1.6)
            k = [np.array([np.interp(z, [l[2][2], l[1][2], l[0][2]], [l[2][i], l[1][i], l[0][i]]) for i in (0, 1)]) for l in legs]
            w = .5 + .5 * math.sin(a)
            mid = k[0] * w + k[1] * (1 - w)
            rest = np.array([.11 * (2 * w - 1), .005])
            c[:2] += (mid - rest) * t * .75
            row.append(c)
        P0.append(row)
        R0.append([[.3 * math.sin(a), a * .2, z0 + (low(a) - z0) * u] for a in ang])
    P0, R0 = np.array(P0), np.array(R0)
    if field is not None:
        ax_ = np.repeat(P0.mean(1, keepdims=True), n, 1)
        P0 = _clear(P0.reshape(-1, 3), ax_.reshape(-1, 3), field, .014).reshape(P0.shape)
    faces = [[i * n + j, i * n + j + 1, (i + 1) * n + j + 1, (i + 1) * n + j] for i in range(m - 1) for j in range(n - 1) if not (j == n // 2 - 1 and i > 12)]
    V = P0.reshape(-1, 3)
    me = bpy.data.meshes.new("coat")
    me.from_pydata(V.tolist(), [], faces)
    me.attributes.new("rest", "FLOAT_VECTOR", "POINT").data.foreach_set("vector", R0.reshape(-1, 3).ravel())
    ob = bpy.data.objects.new("coat", me)
    bpy.context.scene.collection.objects.link(ob)
    # start outside everything: push out from the leg axis until clear of body and plates
    trousers = bpy.data.objects.new("bodycol", S.parts["suit"]["objs"][0].data.copy())     # the coat hangs over the clothes, not over the bare body
    bpy.context.scene.collection.objects.link(trousers)
    q = trousers.modifiers.new("d", "DECIMATE")
    q.ratio = .08
    R._apply(trousers)
    solids = [trousers]
    for nme in F.bone:
        if nme.startswith(("knee", "shin", "boot", "shaft", "thigh", "sleg", "gun", "f", "hand", "gloves")) and nme in S.parts and not nme.startswith("fore"):
            for o in S.parts[nme]["objs"]:
                if len(o.data.vertices) < 6000 or nme == "gun":
                    q = bpy.data.objects.new("c", o.data.copy())
                    q.matrix_world = o.matrix_basis
                    bpy.context.scene.collection.objects.link(q)
                    solids.append(q)
    zz = V[:, 2]
    pin = np.zeros(len(V))
    pin[:n * 2] = 1
    cf = f"/tmp/a/out/{key}.coat.npz"
    import hashlib
    sig = hashlib.md5(repr((np.round(V[::37], 4).tolist(), z1, zf, flare, 4)).encode()).hexdigest()
    if os.path.exists(cf) and str(np.load(cf)["sig"]) == sig:
        me.vertices.foreach_set("co", np.load(cf)["co"].ravel())
    else:
        _sub(ob, 0) if False else None
        _hang(ob, solids, pin, np.clip((z0 - zz) / .25, 0, 1) * bump01(R0[:, :, 2].ravel() - low(R0[:, :, 1].ravel() / .2), 0, .2), .02, frames=70, stiff=18, bend=2.2, mass=.8, gap=.006, quality=8)
        np.savez(cf, co=_get(ob), sig=sig)
    for o in solids:
        bpy.data.objects.remove(o)
    me = ob.data
    n_ = len(me.vertices)
    r = _get(ob, "rest")
    e = np.minimum(np.abs(r[:, 1] / .2 - a0), np.abs(r[:, 1] / .2 - (2 * math.pi - a0)))
    hem = np.minimum(r[:, 2] - low(r[:, 1] / .2), .3)
    sm = np.maximum(np.exp(-((e * .25 - .022) / .003) ** 2), np.exp(-((hem - .030) / .004) ** 2))
    me.attributes.new("seam", "FLOAT", "POINT").data.foreach_set("value", sm)
    me.attributes.new("panel", "FLOAT", "POINT").data.foreach_set("value", np.where((e * .25 < .022) | (hem < .030), 1.0, 0.0))
    for nme in ("flex", "ribt"):
        me.attributes.new(nme, "FLOAT", "POINT").data.foreach_set("value", np.zeros(n_))
    _sub(ob, 2)
    if field is not None:
        ob.data.vertices.foreach_set("co", _clear(_get(ob), None, field, .0055, inward=False).ravel())
        ob.data.update()
    q = ob.modifiers.new("t", "SOLIDIFY")
    q.thickness, q.offset = .0045, 1
    R._apply(ob)
    ob.data.materials.clear()
    ob.data.materials.append(_suitmat("coatcloth", col=col, panel="#17191B", weave=.0022))
    for f in ob.data.polygons:
        f.use_smooth = True
    kit.part("coat")
    S.parts["coat"]["objs"].append(ob)
    F.bone["coat"] = None
    return ob


def relax(p, s, target, f, n, pole, curl=(18, 28, 18), thumb=(8, 10, 8)):
    """A free hand: palm centre at target, fingers along f, palm towards n, loosely bent."""
    H = Hand(p.h, s)
    f = unit(f)
    n = np.asarray(n, float)
    n = unit(n - f * (n @ f))
    k = np.cross(f, n)
    B = np.stack([f, n, k], 1)
    if np.linalg.det(B) * np.linalg.det(H.B) < 0:
        B[:, 2] *= -1
    r = reach(p, H, B, target, pole)
    for i in range(1, 6):
        for j in (1, 2, 3):
            a = (thumb if i == 1 else curl)[j - 1] * (1 + .10 * (i - 2) if i > 1 else 1)
            p.local[f"finger{i}-{j}{s}"] = rot(H.axis(i, j), a)
    p.solve()
    return H, B, np.asarray(target, float), np.asarray(pole, float), r


def gloves(F, p, mat="glove"):
    h = F.h
    hc = [h.col[c] for c in h.order if c.startswith(("wrist", "metacarpal", "finger"))]
    hw = h.W[:, hc].sum(1)
    v = p.skin(h.v + _vnormals(h) * .0022)
    fs = [f for f in h.groups["body"] if all(hw[i] > .35 for i in f)]
    used = np.unique([i for f in fs for i in f])
    ix = -np.ones(len(v), int)
    ix[used] = np.arange(len(used))
    me = bpy.data.meshes.new("glove")
    me.from_pydata(v[used].tolist(), [], [[int(ix[i]) for i in f] for f in fs])
    me.materials.append(kit.mat(mat))
    ob = bpy.data.objects.new("glove", me)
    bpy.context.scene.collection.objects.link(ob)
    m = ob.modifiers.new("s", "SUBSURF")
    m.levels = m.render_levels = 2
    R._apply(ob)
    for f in ob.data.polygons:
        f.use_smooth = True
    kit.part("gloves")
    S.parts["gloves"]["objs"].append(ob)
    F.bone["gloves"] = None


def _soft(on):
    """hull, or the same rings as one flowing body."""
    if not on:
        return hull
    from curved import shull
    return lambda rr, m, bevel=0: shull(rr, m)


def hand_plates(F, material="shell", back="shell", fingers=True, smooth=False):
    """Knuckle and finger plates, on the left hand; mirror them after."""
    h, H = F.h, Hand(F.h, ".L")
    names = []
    body = _soft(smooth)
    J, T = h.J, h.T
    n = -H.n
    F.on("handplate.L", "wrist.L")
    names.append("handplate.L")
    o = H.w + (J["finger3-1.L"] - H.w) * .56 + n * .0215
    M = Matrix(np.stack([H.k, H.f, n], 1).tolist()).to_4x4()
    M.translation = Vector(o.tolist())
    rings = []
    for y, w, z, c in ((-.036, .020, .002, .004), (-.022, .030, .009, .006), (.020, .036, .009, .006), (.034, .035, .003, .004)):
        rings.append([(-w, y, -.012), (w, y, -.012), (w, y, z - c), (w - c * 1.6, y, z), (-w + c * 1.6, y, z), (-w, y, z - c)])
    if smooth:                      # one curved plate with a firm edge and a cut across it
        import curved as K_
        pl = K_.fillet([(-.020, -.037), (.020, -.037), (.033, -.018), (.038, .022), (.034, .036), (-.034, .036), (-.038, .022), (-.033, -.018)], [.008, .008, .03, .03, .010, .010, .03, .03], 6)
        turn = Matrix(((1, 0, 0, 0), (0, 0, 1, 0), (0, -1, 0, 0), (0, 0, 0, 1)))
        a_ = K_.dome(pl, .0215, back, .003, .0022, chamfer=.0045)
        c_ = kit.prism([(-.05, .0145), (.05, .0145), (.05, .0162), (-.05, .0162)], .007, back, axis="y", at=-.0215, bevel=0)
        for q_ in (a_, c_):
            q_.data.transform(turn)
        K_.carve(a_, [c_], .0005)
        b_ = K_.dome([(x * 1.07, z * 1.08) for x, z in pl], .0150, "trim", .003, .002)
        b_.data.transform(turn)
        for q_ in (a_, b_):
            q_.data.transform(Matrix.Translation((0, 0, -.012)))
            q_.data.transform(M)
    for m_, s_ in () if smooth else ((back, 1), ("trim", 1.07)):
        ob = body([[(x * s_, y * s_ * (1.03 if s_ > 1 else 1), z - (.004 if s_ > 1 else 0)) for x, y, z in r] for r in rings], m_, bevel=.0014)
        ob.data.transform(M)
    if fingers:
        for i in range(1, 6):
            for j in (1, 2, 3):
                if i == 1 and j == 1:
                    continue
                b = f"finger{i}-{j}.L"
                a, e = J[b], T[b]
                d = unit(e - a)
                out = n if i > 1 else -unit(np.cross(H.axis(1, j), d)) * -1
                if i == 1:
                    out = -unit(H.n * .55 + H.k * .85)
                out = unit(out - d * (out @ d))
                # height of the finger's back above its bone line
                q = H.rest[H.seg[i, j]] - a
                hgt = np.percentile(q @ out, 96)
                w = np.percentile(np.abs(q @ np.cross(d, out)), 90)
                L = np.linalg.norm(e - a)
                F.on(f"f{i}{j}.L", b)
                names.append(f"f{i}{j}.L")
                p1, p2 = a + d * L * (.16 if j > 1 else .30) + out * (hgt - .0008), a + d * L * (.86 if j < 3 else .70) + out * (hgt - .0014)
                pod(p1, p2, [(0, w * .66, .0022, .5), (.25, w * .80, .0034, .5), (.75, w * .78, .0034, .5), (1, w * .62, .002, .5)], material, up=out.tolist(), bevel=.0008)
    return names


# ------------------------------------------------------------------------------------------------ boots
def boot(F, shell="shell", sole="rubber", upper="trim", shaft=.17, toe=True, k=1.0, smooth=False):
    """Left boot around the real foot: treaded sole, tough upper, toe cap, heel cup, strap and shaft."""
    h = F.h
    P = F.gv["foot.L"]
    heel, tip = P[np.argmax(P[:, 1])], P[np.argmin(P[:, 1])]
    d = arr([J := (h.J["toe3-1.L"][0] - heel[0]), h.J["toe3-1.L"][1] - heel[1], 0])
    del J, tip
    d = unit(d)
    lat = np.cross(d, [0, 0, 1])
    lat = lat if lat[0] > 0 else -lat
    y = (P - heel) @ d
    x0 = heel[0] + 0
    del x0
    L = y.max() - y.min()
    y0 = y.min() - .012
    L = L + .030
    o = heel + d * y0
    o[2] = 0
    M = Matrix(np.stack([lat, -d, [0, 0, 1]], 1).tolist()).to_4x4()      # local -y runs to the toe
    M.translation = Vector(o.tolist())
    q = (P - o) @ np.stack([lat, -d, [0, 0, 1]], 1)

    def width(t, z0=0, z1=.09):
        s = q[(abs(-q[:, 1] - t * L) < .018) & (q[:, 2] >= z0) & (q[:, 2] < z1)]
        return (s[:, 0].min() - .009, s[:, 0].max() + .009) if len(s) else (-.03, .03)

    def topz(t):
        s = q[abs(-q[:, 1] - t * L) < .016]
        return s[:, 2].max() if len(s) else .05
    lift = .026
    F.on("boot.L", "foot.L")
    first = len(S.parts["boot.L"]["objs"])
    ts = (0.0, .06, .20, .38, .55, .72, .86, .96, 1.0)
    pinch = (.62, .92, 1, 1, 1, 1, .96, .74, .50) if not smooth else (.72, .95, 1, 1, 1, 1.02, 1.02, .90, .72)
    out = []
    for t, c in zip(ts, pinch):
        a, b = width(min(max(t, .07), .90))
        m = (a + b) / 2
        out.append((m, (b - a) / 2 * c * k + .002, -t * L))
    # plan outline of the sole, lateral side then back along the medial side
    plan = [(m + w, y_) for m, w, y_ in out] + [(m - w, y_) for m, w, y_ in reversed(out)]

    def layer(z0, z1, grow0, grow1, material, bevel, y0=0.0, y1=-9.0):
        cx, cy = 0.0, -L / 2
        r = []
        for z, g in ((z0, grow0), (z1, grow1)):
            r.append([(x + math.copysign(g, x - cx) if abs(x - cx) > .01 else x, yy + math.copysign(g, yy - cy), z) for x, yy in plan])
        return hull(r, material, bevel=bevel)
    layer(.010, lift, .003, .007, sole, .003)
    layer(lift - .001, lift + .008, .0045, .002, "graphite", .0016)
    n = 11
    for i in range(n):
        t = (i + .5) / n
        if .40 < t < .50:
            continue
        a, b = np.interp(t, ts, [m - w for m, w, _ in out]), np.interp(t, ts, [m + w for m, w, _ in out])
        for s in (-1, 1):
            x = a if s < 0 else b
            box((abs(b - a) * .40, L / n * .62, .016), (x - s * abs(b - a) * .20 + s * .004, -t * L, .008), sole, rot=(0, 0, s * 9), bevel=.0025)
    # upper: rings along the foot
    rings = []
    zz = (.075, .100, .120, .122, .108, .090, .074, .058, .040)
    for (m, w, y_), t, zt in zip(out, ts, zz):
        zt = max(zt, topz(min(max(t, .08), .93)) + .012) if t < .97 else zt
        zt = min(zt, .15) + lift * .4
        w = w - .002
        rings.append([(m - w, y_, lift), (m + w, y_, lift), (m + w * 1.02, y_, lift + (zt - lift) * .45), (m + w * .68, y_, lift + (zt - lift) * .88), (m + w * .28, y_, zt),
                      (m - w * .28, y_, zt), (m - w * .68, y_, lift + (zt - lift) * .88), (m - w * 1.02, y_, lift + (zt - lift) * .45)])
    ob = kit._finish(_rings(rings), upper, angle=50)
    s_ = ob.modifiers.new("s", "SUBSURF")
    s_.levels = 2
    R._apply(ob)
    for f in ob.data.polygons:
        f.use_smooth = True

    def cap(i0, i1, grow, material, lowz, bevel=.0025):
        rr = []
        for r in rings[i0:i1]:
            c = Vector((sum(q_[0] for q_ in r) / 8, r[0][1], lift))
            rr.append([(c.x + (x - c.x) * (1 + grow / .045), yy + (0 if 0 < i0 else 0), max(lowz, z + (grow if z > lift + .01 else 0))) for x, yy, z in r])
        return rr
    if toe:
        rr = cap(5, 9, .006, shell, lift + .006)
        rr[-1] = [(x, yy - .007, z) for x, yy, z in rr[-1]]
        _soft(smooth)(rr, shell, bevel=.0025)
        rr = cap(0, 3, .006, shell, lift + .006)
        rr[0] = [(x, yy + .007, z) for x, yy, z in rr[0]]
        _soft(smooth)(rr, shell, bevel=.0025)
    # instep plate and strap
    a, b = rings[3], rings[5]
    rr = []
    for t, g in ((0, .010), (.5, .013), (1, .009)):
        r = [tuple(p1 + (p2 - p1) * t for p1, p2 in zip(u, w)) for u, w in zip(a, b)]
        r = [r[3], r[4], r[5], r[6]]
        c = Vector((sum(q_[0] for q_ in r) / 4, r[0][1], lift))
        rr.append([(c.x + (x - c.x) * 1.08, yy, z + g) for x, yy, z in r] + [(c.x + (x - c.x) * .9, yy, z - .006) for x, yy, z in reversed(r)])
    _soft(smooth)(rr, "graphite", bevel=.002)
    for ob in S.parts["boot.L"]["objs"][first:]:
        ob.data.transform(M)
    F.boot_lift = .012
    # shaft: soft ribbed cuff around the ankle
    F.on("shaft.L", "lowerleg02.L")
    A = h.J["foot.L"]
    d2 = unit(h.J["lowerleg01.L"] - A)
    secs = []
    for t in np.linspace(-.012, shaft, 8):
        c = A + d2 * t
        win = .012
        while (abs((F.gv["shin.L"] - A) @ d2 - max(t, .085)) < win).sum() < 8:
            win *= 1.3
        s = F.gv["shin.L"][abs((F.gv["shin.L"] - A) @ d2 - max(t, .085)) < win]
        c2 = s.mean(0)
        c = arr([c2[0], c2[1], c[2]])
        m_ = np.interp(t, (.0, .05, .085), (.020, .015, .0065))        # tucks in under the shin plate
        rx, ry = (np.ptp(s[:, 0]) / 2 + m_, np.ptp(s[:, 1]) / 2 + m_)
        secs.append((c, rx, ry))
    fine = []
    for i in range(len(secs) - 1):
        for u in (0, .35, .5, .85):
            c = secs[i][0] * (1 - u) + secs[i + 1][0] * u
            g = -.004 if u in (.85,) or u == 0 else 0
            fine.append((c, secs[i][1] * (1 - u) + secs[i + 1][1] * u + g, secs[i][2] * (1 - u) + secs[i + 1][2] * u + g))
    loft([(tuple(c), rx, ry) for c, rx, ry in fine], upper, seg=36)
    return ["boot.L", "shaft.L"]


def _rings(rr):
    bm = bmesh.new()
    vs = [[bm.verts.new(q) for q in r] for r in rr]
    n = len(vs[0])
    bm.faces.new(vs[0])
    bm.faces.new(vs[-1])
    for a, b in zip(vs, vs[1:]):
        for i in range(n):
            bm.faces.new((a[i], a[(i + 1) % n], b[(i + 1) % n], b[i]))
    return bm


# ------------------------------------------------------------------------------------------------ picture
def stage(size=2.3, scale=.40):
    for m in list(bpy.data.materials):
        if m.name in LIB:
            m["low"] = 1
            m.use_nodes = True
            _b(m, scale)
    R._stage(size, Vector((0, 0, 0)), False)
    for m in bpy.data.materials:
        if m.name in ("shell", "shell2", "tile", "darkshell", "trim", "graphite", "rubber", "webbing", "anodized"):
            _mud(m)
    l = bpy.data.lights.new("rim", "SUN")       # thin cloud behind the figure is brighter than the ground
    l.energy, l.color, l.angle = 1.1, (.86, .93, 1.0), math.radians(12)
    o = bpy.data.objects.new("rim", l)
    o.visible_glossy = False                    # no glare on the puddles
    bpy.context.scene.collection.objects.link(o)


def _mud(m):
    """Splashed from the ground up: wet silt on the boots, spots to the knee."""
    if not m.use_nodes or "mud" in m:
        return
    m["mud"] = 1
    nt = m.node_tree
    N, L = nt.nodes.new, nt.links.new
    b = next((n for n in nt.nodes if n.type == "BSDF_PRINCIPLED"), None)
    if b is None:
        return
    geo, sp, tx, rg, gt, mx = (N(k) for k in ("ShaderNodeNewGeometry", "ShaderNodeSeparateXYZ", "ShaderNodeTexNoise", "ShaderNodeMapRange", "ShaderNodeMapRange", "ShaderNodeMix"))
    L(geo.outputs["Position"], sp.inputs[0])
    L(geo.outputs["Position"], tx.inputs[0])
    tx.inputs["Scale"].default_value, tx.inputs["Detail"].default_value, tx.inputs["Roughness"].default_value = 26, 9, .68
    L(sp.outputs[2], rg.inputs[0])                     # height -> how much noise is needed to show mud
    for i, v in enumerate((.0, .50, .40, .74)):
        rg.inputs[i + 1].default_value = v
    sb = N("ShaderNodeMath")
    sb.operation = "SUBTRACT"
    L(tx.outputs[0], sb.inputs[0])
    L(rg.outputs[0], sb.inputs[1])
    gt.interpolation_type = "SMOOTHSTEP"
    L(sb.outputs[0], gt.inputs[0])
    for i, v in enumerate((-.03, .10, 0, .72)):
        gt.inputs[i + 1].default_value = v
    mx.data_type = "RGBA"
    L(gt.outputs[0], mx.inputs[0])
    k = b.inputs["Base Color"]
    if k.links:
        L(k.links[0].from_socket, mx.inputs[6])
    else:
        mx.inputs[6].default_value = k.default_value
    mx.inputs[7].default_value = (*kit.lin("#3B3327"), 1)
    L(mx.outputs[2], k)


def _b(m, scale):
    R._build(m, .27 if m.name.endswith("_gun") else scale)


def shot(path, view, size, samples, centre, span, lens=75, fstop=None):
    """view points from the figure to the camera; span is the height shown in metres."""
    sc = bpy.context.scene
    d = Vector(view).normalized()
    cam = bpy.data.cameras.new("cam")
    cam.lens, cam.sensor_width, cam.sensor_fit = lens, 36, "VERTICAL"
    cam.sensor_height = 24
    co = bpy.data.objects.new("cam", cam)
    sc.collection.objects.link(co)
    dist = span / 24 * lens
    co.location = Vector(centre) + d * dist
    co.rotation_euler = d.to_track_quat("Z", "Y").to_euler()
    cam.clip_start, cam.clip_end = .05, 300
    if fstop:
        cam.dof.use_dof = True
        cam.dof.focus_distance = dist - .15
        cam.dof.aperture_fstop = fstop
    sc.camera = co
    sc.render.resolution_x, sc.render.resolution_y = size
    sc.cycles.samples = samples
    sc.render.filepath = path
    bpy.ops.render.render(write_still=True)
    bpy.data.objects.remove(co)

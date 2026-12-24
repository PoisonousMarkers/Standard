"""The other armour the player can put on, drawn with the approved player's own kit (curved.py): four helmets, and a light and
a heavy set for the arms and for the legs. Fitted to the suit of the game's model as it stands in its file.
Metres, z up, front -y, the wearer's left at +x."""
import json
import struct

import kit
import curved as K
import helmets as HM
from armour import *  # noqa: F401,F403
from curved import *  # noqa: F401,F403
from regular2 import rect_at, stripe
from designs import frame_at
from wearer import unit

R_, OY, SOLE = 1.0144805, .008, -.0038397                   # rig.py: from the drawing's place to the game's


def to_game(ob):
    M = Matrix.Diagonal((1 / R_, 1 / R_, 1 / R_, 1)) @ Matrix.Translation((0, OY, -SOLE))
    ob.data.transform(M)


def read_glb(path):
    d = open(path, "rb").read()
    n = struct.unpack("<I", d[12:16])[0]
    return json.loads(d[20:20 + n]), d[28 + n:]


def acc(j, b, i):
    a = j["accessors"][i]
    v = j["bufferViews"][a["bufferView"]]
    t = {5120: np.int8, 5121: np.uint8, 5122: np.int16, 5123: np.uint16, 5125: np.uint32, 5126: np.float32}[a["componentType"]]
    w = {"SCALAR": 1, "VEC2": 2, "VEC3": 3, "VEC4": 4, "MAT4": 16}[a["type"]]
    o = v.get("byteOffset", 0) + a.get("byteOffset", 0)
    s = v.get("byteStride", 0) or w * t().nbytes
    q = np.lib.stride_tricks.as_strided(np.frombuffer(b, np.uint8, offset=o)[:], (a["count"], w * t().nbytes), (s, 1))
    return np.frombuffer(q.tobytes(), t).reshape(a["count"], w)


class GameFig(K.CFig):
    """Fig whose body is the suit of wracker.glb."""

    def __init__(self, glb, meta):
        self.suit = .001
        self.bone, self.held, self.gv, self.gb = {}, {}, {}, {}
        j, b = read_glb(glb)
        self.J = {q["name"]: arr([-q["at"][0], q["at"][2], q["at"][1]]) for q in json.load(open(meta))["joints"]}
        mesh = next(m for m in j["meshes"] if m["name"] == "body_suit")["primitives"][0]
        P = acc(j, b, mesh["attributes"]["POSITION"]).astype(float)
        P = np.stack([-P[:, 0], P[:, 2], P[:, 1]], 1)
        ji, w = acc(j, b, mesh["attributes"]["JOINTS_0"]), acc(j, b, mesh["attributes"]["WEIGHTS_0"]).astype(float)
        if w.max() > 1:
            w /= w.sum(1, keepdims=True)
        f = acc(j, b, mesh["indices"]).reshape(-1, 3).astype(int)
        names = [j["nodes"][n]["name"] for n in j["skins"][0]["joints"]]
        for s in "LR":
            for g, keys in dict(upper=("arm_", "arm_twist_", "elbow_"), fore=("fore_", "fore_twist_"), thigh=("thigh_", "thigh_twist_", "knee_"), shin=("shin_",)).items():
                m = np.isin(ji, [i for i, n in enumerate(names) if n in [k + s for k in keys]])
                keep = (w * m).sum(1) > .45
                t = f[keep[f].all(1)]                             # points spread over the faces: the mesh is too coarse to measure by its corners
                u = arr([(a, b, 6 - a - b) for a in range(7) for b in range(7 - a)]) / 6
                self.gv[g + "." + s] = np.einsum("kc,tcx->tkx", u, P[t]).reshape(-1, 3)
                self.gb[g + "." + s] = BVHTree.FromPolygons([Vector(p) for p in P], f[keep[f].all(1)].tolist())
        self.body = BVHTree.FromPolygons([Vector(p) for p in P], f.tolist())

    def limb(self):
        return [self.J[k + "_L"] for k in ("arm", "fore", "hand", "thigh", "shin", "foot")]


def head_to_game():
    for o in S.parts["helmet"]["objs"]:
        to_game(o)


def ring_bolts(top, spots):
    for s in (-1, 1):
        for y, z in spots:
            screw(*stick([top], (s * .3, y, z), (-s, 0, 0), .0020), .0032, "anodized")


def away(poly, x, z):
    """How far each place lies outside the closed outline, seen from behind; inside is negative."""
    p, a = np.stack([np.asarray(x, float), np.asarray(z, float)], -1), arr(poly)
    best, inside = np.full(p.shape[:-1], 1e9), np.zeros(p.shape[:-1], bool)
    for u, v in zip(a, np.roll(a, -1, 0)):
        e, w = v - u, p - u
        t = np.clip((w @ e) / (e @ e), 0, 1)
        best = np.minimum(best, np.linalg.norm(w - t[..., None] * e, axis=-1))
        up = (u[1] <= p[..., 1]) != (v[1] <= p[..., 1])
        with np.errstate(divide="ignore", invalid="ignore"):
            inside ^= up & (p[..., 0] < u[0] + (p[..., 1] - u[1]) * e[0] / e[1])
    return np.where(inside, -best, best)


def rim(poly, high, wide, soft=.003):
    """Relief for a shell: a raised border round an opening at the back."""
    def f(x, y, z):
        return high * ramp((wide - away(poly, x, z)) / soft + .5) * smooth((y - .012) / .02) * smooth((z - 1.560) / .025)
    return f


def fins(z0, step, high):
    """Relief for a dark inner layer: overlapping slats, each leaning out towards its lower edge."""
    def f(x, y, z):
        q = ((np.asarray(z) - z0) / step) % 1.0
        return high * np.where(q < .16, q / .16, (1 - q) / .84)
    return f


def behind(poly, y0=.012):                                      # a cutter through the back only
    return HM.front(poly, y0, .40)


def inner(H, under, material, poly, off, rel=None, grow=1.10, nz=300, na=560):
    """The layer that shows through an opening at the back: only as much of it as can be seen, and a little under the edge.
    What lies under the shell all round the head makes room for it, so that no two layers share a place."""
    c = arr(poly).mean(0)
    for o in under:
        cut(o, HM.front([tuple(c + (arr(q) - c) * (grow + .01)) for q in poly], .003, .40), bevel=0)
    o = H.mesh(material, off, rel, nz=nz, na=na)
    return cut(o, HM.front([tuple(c + (arr(q) - c) * grow) for q in poly], .006, .40), bevel=0, op="INTERSECT")


def on_back(objs, x, z, sink=0.0):
    """The place and the outward direction on the back of these pieces."""
    return stick(objs, (x, .5, z), (0, -1, 0), sink)


def tree(o):
    return BVHTree.FromPolygons([v.co for v in o.data.vertices], [tuple(f.vertices) for f in o.data.polygons])


def plain(H, off):
    """The head's own smooth surface at this depth, to lay plates over slats without following every slat."""
    o = H.mesh("trim", off)
    t = tree(o)
    S.parts[S.current]["objs"].remove(o)
    bpy.data.objects.remove(o)
    return t


def tile(objs, outline, high, material, at=(0, 0), sink=.004, crown=.002, chamfer=.0):
    """A plate lying on the back, following it: outline (x, z) as seen from behind."""
    o = dome([(-x, z) for x, z in outline], high, material, .0024, crown, base=-.006, chamfer=chamfer)
    trees = [q if isinstance(q, BVHTree) else tree(q) for q in objs]
    for v in o.data.vertices:
        hits = [h for h in (t.ray_cast(Vector((-v.co.x + at[0], .5, v.co.z + at[1])), Vector((0, -1, 0))) for t in trees) if h[0] is not None]
        d, n = min(hits, key=lambda h: h[3])[:2]
        v.co = d + (n if n.y > 0 else -n) * -v.co.y
    o.data.update()
    return o


def strip(objs, a, b, wide, high=.0022, material="led_blue"):
    """A lit strip let into the back, between two (x, z) places, bent to the shell. Few corners, so that the light model keeps them all."""
    a, b = arr(a), arr(b)
    d = (b - a) / np.linalg.norm(b - a)
    side = arr([-d[1], d[0]])
    trees = [q if isinstance(q, BVHTree) else tree(q) for q in objs]

    def bar(p, q, w, top, m):
        bm, rings = bmesh.new(), []
        for f in np.linspace(0, 1, 6):
            tip = .72 if f in (0, 1) else 1.0
            r = []
            for u, h in ((-.5, -.004), (-.5, top - .0012), (-.36, top), (.36, top), (.5, top - .0012), (.5, -.004)):
                x, z = p + (q - p) * f + side * u * w * tip
                hit = min((h_ for h_ in (t.ray_cast(Vector((x, .5, z)), Vector((0, -1, 0))) for t in trees) if h_[0] is not None), key=lambda h_: h_[3])
                r.append(bm.verts.new(hit[0] + (hit[1] if hit[1].y > 0 else -hit[1]) * h))
            rings.append(r)
        for r1, r2 in zip(rings, rings[1:]):
            for i in range(6):
                bm.faces.new((r1[i], r1[(i + 1) % 6], r2[(i + 1) % 6], r2[i]))
        bm.faces.new(rings[0])
        bm.faces.new(rings[-1][::-1])
        bmesh.ops.recalc_face_normals(bm, faces=bm.faces)
        kit._finish(bm, m)
    bar(a, b, wide, high, "trim")
    bar(a + d * wide * .22, b - d * wide * .22, wide * .60, high + .0014, material)


def half(x):                                                    # an outline from its right half, bottom to top
    return x + [(-a, b) for a, b in reversed(x) if a > 1e-6]


# ---------------------------------------------------------------------------------------------------------------- helmets
def regular(F):
    """The approved helmet, drawn as it was (curved.py), with a back worth looking at: the shell opens over a dark slatted spine from
    the nape to the crown, with a pale keel down it, a slanting light on either side and a collar plate below."""
    F.on("helmet", "head")
    K_ = Skull([(1.548, .058, -.128, .034), (1.580, .083, -.172, .058), (1.630, .104, -.191, .078), (1.690, .1145, -.189, .090), (1.745, .1125, -.172, .089), (1.792, .094, -.138, .072), (1.822, .062, -.092, .044), (1.836, 0, -.022, -.022)])
    vis = [(0, 1.655), (.040, 1.657), (.078, 1.672), (.128, 1.690), (.150, 1.712), (.150, 1.716), (.128, 1.744), (.090, 1.752), (0, 1.758)]
    vis = vis + [(-x, z) for x, z in reversed(vis[1:-1])]
    VR = [.05, .05, .06, .03, .003, .003, .03, .10, .2, .10, .03, .003, .003, .03, .06, .05]
    V = fillet(vis, VR, 8)
    mouth = fillet(HM.sym([(.040, 1.50), (.0455, 1.594), (.034, 1.648)]), [.001, .03, .014, .014, .03, .001], 10)

    def rel(x, y, z):
        f = smooth((-.02 - y) / .05)                                                       # only on the front half
        zz = 1.756 - .014 * np.clip(abs(x) / .11, 0, 1) ** 2
        brow = .0050 * ramp((z - zz + .004) / .003) * (1 - smooth((z - zz - .006) / .030)) * f
        band = .0036 * ramp((.027 + .10 * (z - 1.80) - abs(x)) / .0030 + .5) * ramp((z - 1.774) / .0030)
        cz = 1.628 + .30 * np.clip(-y - .02, -.05, .20) * -.25
        cheek = -.0034 * ramp((cz - z) / .0030 + .5) * (abs(x) > .02) * smooth((-y + .040) / .02)
        return brow + band + cheek + lip(x, y, z)
    spine = fillet(half([(.026, 1.500), (.030, 1.590), (.053, 1.640), (.053, 1.692), (.027, 1.754), (.020, 1.762)]), [0, .03, .012, .02, .008, .006, .006, .008, .02, .012, .03, 0], 6)
    lip = rim(spine, .0032, .0085)
    top = K_.mesh("shell", 0, rel, nz=300, na=560)
    split = [(-.0480, 1.50), (-.0458, 1.50), (-.0040, 1.676), (-.0062, 1.676)]
    def eye(z, half, y1, r):
        """The glass opening: its outline from the front, ended at the sides by a swept, rounded point instead of a square corner."""
        o = HM.front(fillet([(x, z + (q - z) * half) for x, q in vis], VR, 8), -.40, .02)
        return cut(o, HM.sideways(fillet([(-.5, 1.45), (-.115, 1.655), (y1 - .012, 1.694), (y1, 1.724), (y1 - .020, 1.757), (-.115, 1.80), (-.5, 1.95)], [0, .05, .012, .012, .012, .05, 0], 8)), bevel=0, op="INTERSECT")
    carve(top, [eye(1.706, 1, -.016, 0), HM.front(mouth, -.40, -.092), HM.sideways([(.030, 1.50), (.0322, 1.50), (.0322, 1.86), (.030, 1.86)]), HM.sideways(split), behind(spine)], .0011)
    under = [carve(K_.mesh("trim", -.0050), [eye(1.706, .90, -.022, 0)], .0010)]
    under.append(K_.mesh("visor", -.0095))
    # breathing piece, one soft wedge with slots let in
    M = Skull([(1.553, .020, -.150, -.06), (1.575, .033, -.182, -.06), (1.604, .040, -.199, -.06), (1.630, .034, -.200, -.06), (1.646, .022, -.190, -.06), (1.651, 0, -.13, -.13)], e=2.8, k=.8)
    m = M.mesh("graphite", 0, lambda x, y, z: .0030 * ramp((.0235 - .10 * (z - 1.612) - abs(x)) / .003 + .5) * ramp((z - 1.588) / .003) * ramp((1.640 - z) / .003) * (y < -.12), nz=110, na=300)
    carve(m, [kit.prism(fillet([(-.017 + k * .0006, 1.5975 + k * .0095), (.017 - k * .0006, 1.5975 + k * .0095), (.017 - k * .0006, 1.6015 + k * .0095), (-.017 + k * .0006, 1.6015 + k * .0095)], .0018, 5), .016, "trim", axis="y", at=-.203, bevel=0) for k in range(4)], .0006)
    HM.ears(.1125, .002, 1.678, .031, .018)
    # crown inlay and rear housing
    for s in (-1, 1):
        HM.light(top, (s * .3, -.052, 1.768), (-s, 0, 0), .044, .0075)
        [screw(*stick([top], (s * .3, y, z), (-s, 0, 0), .0020), .0032, "anodized") for y, z in ((.054, 1.728), (.050, 1.645), (-.085, 1.632))]
    inner(K_, under, "graphite", spine, -.0095, fins(1.5925, .0125, .0050))
    bed = plain(K_, -.0075)
    for a, b, c, d in ((.0085, 1.603, .0125, 1.6465), (.0130, 1.6505, .0130, 1.7015), (.0125, 1.7055, .0080, 1.7510)):
        tile([bed], fillet(half([(a, b), (c, d)]), .0035, 5), .0085, "shell", crown=.0008, chamfer=.0015)
    for s in (-1, 1):
        strip([top], (s * .0675, 1.6985), (s * .0445, 1.7530), .0078)
        for x, z in ((.0615, 1.652), (.0400, 1.606)):
            screw(*on_back([top], s * x, z, .0020), .0032, "anodized")
    d, n = stick([top], (.5, .050, 1.785), (-1, 0, 0), -.0014)
    stencil("07", tuple(d), .016, "mark", normal=tuple(n))
    head_to_game()
    for o in S.parts["helmet"]["objs"]:                         # the approved player wears it this much smaller (measured on the game's model)
        o.data.transform(Matrix.Translation((0, -.0019, .1454)) @ Matrix.Scale(.9105, 4))


def runner(F):
    """One dark glass from chin to brow, under a light shell swept to the back, with two short sensor fins."""
    F.on("helmet", "head")
    H = Skull([(1.552, .050, -.126, .030), (1.584, .074, -.168, .052), (1.634, .095, -.188, .076), (1.694, .1040, -.187, .096), (1.748, .1020, -.170, .102), (1.792, .084, -.136, .086), (1.818, .054, -.090, .052), (1.829, 0, -.018, -.018)], e=2.15)

    def rel(x, y, z):
        fin = .0055 * ramp((.0125 - abs(x)) / .004 + .5) * smooth((y + .10) / .05) * ramp((z - 1.72) / .02)      # a low keel over the crown
        tail = .0030 * ramp((y - .034 - .25 * (1.70 - z)) / .003 + .5) * ramp((1.79 - z) / .004)
        return fin + tail + lip(x, y, z)
    tail_ = fillet(half([(0, 1.606), (.016, 1.612), (.070, 1.700), (.074, 1.730), (.056, 1.738), (.016, 1.688), (0, 1.682)])[:13], .005, 4)
    lip = rim(tail_, .0028, .0070)
    top = H.mesh("shell", 0, rel, nz=300, na=560)
    face = fillet([(-.42, 1.560), (-.128, 1.574), (-.080, 1.622), (-.040, 1.690), (-.058, 1.742), (-.108, 1.786), (-.42, 1.812)], [0, .02, .06, .022, .030, .03, 0], 10)
    opening = fillet([(-.42, 1.566), (-.131, 1.580), (-.084, 1.626), (-.046, 1.690), (-.063, 1.738), (-.111, 1.780), (-.42, 1.806)], [0, .02, .06, .022, .030, .03, 0], 10)
    carve(top, [HM.sideways(face), HM.sideways([(.030, 1.5), (.0322, 1.5), (.0322, 1.742), (.030, 1.742)]), behind(tail_)], .0011)
    under = [carve(H.mesh("trim", -.0042), [HM.sideways(opening)], .0010), H.mesh("visor", -.0078)]
    chin = Skull([(1.549, .038, -.124, -.03), (1.564, .058, -.151, -.03), (1.584, .071, -.1665, -.03), (1.602, .073, -.1725, -.03), (1.612, .066, -.1700, -.03), (1.614, 0, -.10, -.10)], e=2.2, k=.7)
    c = chin.mesh("graphite", 0, nz=80, na=300)
    carve(c, [kit.prism(fillet(rect_at(s * .022, 1.588, .022, .0042), .0018, 5), .03, "trim", axis="y", at=-.171, bevel=0) for s in (-1, 1)], .0006)
    for s in (-1, 1):                                           # the fins: rooted in the shell, sweeping up and back
        p, n = stick([top], (s * .3, .020, 1.700), (-s, 0, 0), 0)
        yaw = Matrix.Translation((p.x, 0, 0)) @ Matrix.Rotation(s * .10, 4, "Z")
        o = kit.prism(fillet([(-.040, 1.694), (.004, 1.676), (.074, 1.712), (.092, 1.738), (.052, 1.734), (-.024, 1.716)], [.010, .02, .02, .005, .03, .012], 6), .022, "graphite", axis="x", at=0, bevel=0)
        finish(o, .0045, 4, 30).data.transform(Matrix.Translation((s * -.001, 0, 0)) @ yaw)
        o = kit.prism(fillet([(-.010, 1.7015), (-.006, 1.6945), (.042, 1.7175), (.038, 1.7245)], .002, 4), .0232, "led_blue", axis="x", at=0, bevel=0)
        o.data.transform(Matrix.Translation((s * -.001, 0, 0)) @ yaw)
    ring_bolts(top, ((.050, 1.640), (.055, 1.772)))
    inner(H, under, "graphite", tail_, -.0085, fins(1.604, .0110, .0036))
    for s in (-1, 1):                                           # a lit chevron under the swallow tail
        strip([plain(H, -.0065)], (s * .0035, 1.6460), (s * .0600, 1.7180), .0072, .0030)
    head_to_game()


def breacher(F):
    """Thick and closed, with one slit: a heavy brow tile over it, a jaw tile below."""
    F.on("helmet", "head")
    H = Skull([(1.546, .072, -.140, .040), (1.580, .095, -.180, .064), (1.635, .1130, -.197, .084), (1.695, .1200, -.193, .094), (1.748, .1175, -.177, .093), (1.794, .100, -.143, .076), (1.824, .068, -.098, .046), (1.838, 0, -.022, -.022)], e=2.55)

    def rel(x, y, z):
        f = smooth((.020 - y) / .02)
        zz = 1.728 - .006 * np.clip(abs(x) / .11, 0, 1) ** 2
        brow = .0085 * ramp((z - zz) / .004) * ramp((1.796 - z) / .005) * f
        jaw = .0050 * ramp((1.690 - z) / .004) * ramp((z - 1.566) / .005) * smooth((-.028 - y) / .012)
        crown = .0040 * ramp((.034 - abs(x)) / .003 + .5) * ramp((z - 1.802) / .003)
        nape = .0045 * ramp((y - .036) / .004 + .5) * ramp((z - 1.605) / .004) * ramp((1.772 - z) / .004)
        return brow + jaw + crown + nape
    cells = [fillet([(s * x, z) for x, z in ((.0150, 1.640), (.0560, 1.632), (.0700, 1.648), (.0700, 1.716), (.0560, 1.736), (.0150, 1.736))], .005, 5) for s in (-1, 1)]
    top = H.mesh("shell", 0, rel, nz=320, na=600)
    slit = fillet(half([(0, 1.698), (.060, 1.699), (.150, 1.706), (.150, 1.722), (.060, 1.723), (0, 1.723)][:6]), .0012, 4)
    front_ = HM.front(slit, -.40, -.040)
    carve(top, [front_, HM.front([(-.0014, 1.50), (.0014, 1.50), (.0014, 1.60), (-.0014, 1.60)], -.40, -.10), HM.sideways([(.0240, 1.50), (.0268, 1.50), (.0268, 1.86), (.0240, 1.86)]), *[behind(c) for c in cells]], .0013)
    under = [carve(H.mesh("trim", -.0060), [HM.front(fillet(half([(0, 1.7015), (.060, 1.7025), (.150, 1.709), (.150, 1.719), (.060, 1.7195), (0, 1.7195)]), .001, 4), -.40, -.046)], .0010), H.mesh("visor", -.0130)]
    for k in range(5):                                          # breathing holes let into the jaw
        for s in (-1, 1):
            o = kit.prism(fillet(rect_at(0, 0, .026, .0042), .0019, 5), .010, "trim", axis="y", at=0, bevel=0)
            p, n = stick([top], (s * .036, -.5, 1.600 + k * .0095), (0, 1, 0), .0042)
            o.data.transform(facing(p, n))
    HM.ears(.1205, .000, 1.672, .026, .013)
    for s in (-1, 1):
        for x, z in ((.030, 1.762), (.086, 1.758), (.060, 1.590)):
            screw(*stick([top], (s * x, -.5, z), (0, 1, 0), .0020), .0042, "anodized")
        HM.light(top, (s * .3, -.052, 1.760), (-s, 0, 0), .038, .0070)
    ring_bolts(top, ((.056, 1.735), (.052, 1.640)))
    for s, c in zip((-1, 1), cells):                            # two armoured gratings either side of a bolted post
        inner(H, under, "graphite", c, -.0125)
        for k in range(4):
            tile([plain(H, -.0125)], fillet([(s * x, 1.6540 + k * .0205 + z) for x, z in ((.0120, -.0060), (.0720, -.0060), (.0720, .0060), (.0120, .0060))], .002, 3), .0105, "darkshell", crown=.0008, chamfer=.0008)
        strip([top], (s * .0815, 1.6620), (s * .0815, 1.7060), .0100)
    for z in (1.652, 1.688, 1.724):
        screw(*on_back([top], 0, z, .0020), .0052, "anodized")
    collar = tile([plain(H, .0030)], fillet(half([(.050, 1.570), (.062, 1.582), (.062, 1.606), (.046, 1.618)]), .005, 5), .0075, "darkshell", chamfer=.0025)
    for s in (-1, 1):
        screw(*on_back([collar], s * .048, 1.594, .0020), .0046, "anodized")
    head_to_game()


def rigger(F):
    """No window: a dark face with cameras under a short brim, and a lamp at the left temple."""
    F.on("helmet", "head")
    H = Skull([(1.548, .056, -.130, .034), (1.580, .080, -.166, .058), (1.632, .101, -.186, .080), (1.692, .1115, -.186, .092), (1.748, .1095, -.170, .090), (1.794, .092, -.134, .073), (1.822, .060, -.086, .044), (1.835, 0, -.020, -.020)], e=2.3)

    def rel(x, y, z):
        r = 1.7600 - .010 * np.clip(abs(x) / .11, 0, 1) ** 2
        rib = sum(.0042 * ramp((.0055 - abs(abs(x) - q)) / .003 + .5) for q in (0, .034)) * ramp((z - 1.776) / .006)
        return .0036 * ramp((z - r) / .003) * (1 - smooth((z - r - .010) / .020)) * smooth((.02 - y) / .03) + rib + lip(x, y, z)
    bay = fillet(half([(.034, 1.596), (.060, 1.628), (.064, 1.700), (.046, 1.744)]), .012, 6)
    lip = rim(bay, .0026, .0070)
    top = H.mesh("shell", 0, rel, nz=300, na=560)
    face = fillet([(-.40, 1.50), (-.066, 1.50), (-.050, 1.600), (-.044, 1.722), (-.060, 1.748), (-.40, 1.758)], [0, 0, .04, .020, .014, 0], 8)
    carve(top, [HM.sideways(face), HM.sideways([(.030, 1.5), (.0322, 1.5), (.0322, 1.86), (.030, 1.86)]), behind(bay)], .0011)
    under = [H.mesh("graphite", -.0055)]
    # the brim: a rounded peak
    pts = [(math.sin(a) * .1115, -.052 - .150 * abs(math.cos(a)) ** .8) for a in np.linspace(-math.pi / 2, math.pi / 2, 41)]
    o = kit.prism([(x, y) for x, y in pts], .0075, "shell", axis="z", at=0, bevel=0)
    o = finish(o, .0026, 3, 40)
    o.data.transform(Matrix.Translation((0, 0, 1.757)) @ Matrix.Rotation(math.radians(5), 4, "X"))
    for x, z, r, d in ((.030, 1.703, .0245, .026), (-.032, 1.712, .0155, .022), (-.034, 1.674, .0125, .021), (.030, 1.654, .0105, .020)):
        y0 = stick([S.parts["helmet"]["objs"][1]], (x, -.5, z), (0, 1, 0), .003)[0].y
        lathe([(r * 1.0, 0), (r * 1.28, .002), (r * 1.28, d * .8), (r * 1.16, d), (r * .96, d), (r * .90, d - .004), (0, d - .004)], (x, y0, z), (0, -1, 0), "graphite", seg=48, bevel=.0007)
        ball((x, y0 - d + .006, z), r * .86, "visor", scale=(1, .45, 1), seg=36)
    o = kit.prism(fillet(rect_at(0, 0, .007, .0035), .0014, 4), .004, "led_blue", axis="y", at=0, bevel=0)
    p, n = stick([S.parts["helmet"]["objs"][1]], (-.062, -.5, 1.692), (0, 1, 0), .001)
    o.data.transform(facing(p, n))
    M = Skull([(1.552, .026, -.144, -.05), (1.574, .042, -.180, -.05), (1.600, .048, -.198, -.05), (1.624, .042, -.198, -.05), (1.638, .028, -.188, -.05), (1.645, 0, -.12, -.12)], e=2.8, k=.8)
    M.mesh("darkshell", 0, nz=90, na=280)
    for s in (-1, 1):
        lathe([(.019, 0), (.022, .003), (.022, .014), (.018, .018), (0, .018)], (s * .042, -.158, 1.596), (s * .8, -.6, 0), "graphite", seg=36, bevel=.001)
    HM.ears(.1090, .000, 1.682, .028, .015)
    lathe([(0, 0), (.013, 0), (.0155, .003), (.0155, .034), (.0175, .038), (.0175, .046), (.0145, .046), (.0140, .042), (0, .042)], (.1165, -.048, 1.752), (0, -1, 0), "graphite", seg=40, bevel=.0008)
    disc((.1165, -.0905, 1.752), (0, -1, 0), .0135, .002, "led_blue", seg=32, bevel=0)
    ring_bolts(top, ((.054, 1.732), (.050, 1.645)))
    # the works at the back: a lens that looks behind, two cells under it, and leads run round to the ears
    bed = inner(H, under, "darkshell", bay, -.0085)
    pod = tile([bed], fillet(half([(.022, 1.672), (.030, 1.682), (.030, 1.722), (.020, 1.734)]), .005, 5), .0150, "graphite", chamfer=.0030)
    p, n = on_back([pod], 0, 1.7030, .001)
    lathe([(.0150, 0), (.0180, .0015), (.0180, .0050), (.0160, .0065), (.0125, .0065), (.0118, .0040), (0, .0040)], p, n, "darkshell", seg=44, bevel=.0006)
    ring = lathe([(.0122, .0030), (.0122, .0072), (.0100, .0072), (.0100, .0030)], p, n, "led_blue", seg=40, bevel=0)
    ball(p + n * .0030, .0100, "visor", scale=(1, .42, 1), seg=32)
    for s in (-1, 1):
        a, n = on_back([bed], s * .0050, 1.6400, -.0050)
        b, _ = on_back([bed], s * .0400, 1.6400, -.0050)
        rod(a, b, .0098, "graphite", bevel=.0020)
        for f in (.22, .78):
            rod(a.lerp(b, f - .05), a.lerp(b, f + .05), .0108, "steel")
        q = [on_back([bed], s * .026, 1.7120, -.0020)[0], on_back([bed], s * .0420, 1.7200, -.0060)[0], on_back([top], s * .0640, 1.7250, -.0040)[0], on_back([top], s * .0860, 1.7150, -.0036)[0], stick([top], (s * .4, .038, 1.702), (-s, 0, 0), -.0040)[0], stick([top], (s * .4, .020, 1.692), (-s, 0, 0), -.0010)[0]]
        cable(q, .0038)
    head_to_game()


def watcher(F):
    """A smooth shut face in two tones, split off the middle, with one upright eye."""
    F.on("helmet", "head")
    lv = [(1.548, .044, -.130, .032), (1.582, .072, -.178, .054), (1.636, .095, -.200, .080), (1.696, .1055, -.198, .096), (1.750, .1030, -.180, .097), (1.796, .086, -.143, .080), (1.824, .055, -.094, .048), (1.837, 0, -.020, -.020)]
    H = Skull(lv, e=2.05)
    eye = fillet([(.0215, 1.640), (.0345, 1.640), (.0345, 1.748), (.0215, 1.748)], .0062, 8)
    hollow = fillet([(.0235, 1.6425), (.0325, 1.6425), (.0325, 1.7455), (.0235, 1.7455)], .0045, 8)
    line = [(.0006, 1.45), (.24, 1.45), (.24, 1.95), (.0006, 1.95)]

    def rel(x, y, z):
        return .0026 * ramp((y + .040 - .30 * (z - 1.70)) / .003 + .5) * ramp((z - 1.575) / .004)
    face = HM.front(line, -.40, -.0445)
    turned = fillet([(.0006, 1.500), (.032, 1.500), (.066, 1.632), (.074, 1.712), (.050, 1.768), (.0006, 1.786)], [0, .0, .04, .02, .02, .002], 6)
    lip = rim(turned, .0024, .0060)
    top = H.mesh("shell", 0, lambda x, y, z: rel(x, y, z) + lip(x, y, z), nz=300, na=560)
    carve(top, [behind(turned), face, HM.sideways([(-.0440, 1.5), (-.0418, 1.5), (-.0418, 1.9), (-.0440, 1.9)]), HM.sideways([(.036, 1.5), (.0382, 1.5), (.0382, 1.9), (.036, 1.9)])], .0011)
    dark = H.mesh("darkshell", -.0002, nz=300, na=560)
    carve(dark, [HM.front(eye, -.40, -.10), HM.front([(-.24, 1.45), (-.0006, 1.45), (-.0006, 1.95), (-.24, 1.95)], -.40, .40), HM.front([(-.01, 1.45), (.24, 1.45), (.24, 1.95), (-.01, 1.95)], -.0462, .40)], .0011)
    under = [carve(H.mesh("trim", -.0046), [HM.front(hollow, -.40, -.10)], .0008), H.mesh("visor", -.0092)]
    p, n = stick([S.parts["helmet"]["objs"][-1]], (.028, -.5, 1.694), (0, 1, 0), -.0005)
    o = kit.prism(fillet(rect_at(0, 0, .0042, .080), .0020, 5), .0024, "led_blue", axis="y", at=0, bevel=0)
    o.data.transform(facing(p, n))
    for z in (1.655, 1.678, 1.701, 1.724):                      # gills on the pale cheek
        o = kit.prism(fillet(rect_at(0, 0, .030, .0046), .0021, 5), .004, "trim", axis="y", at=0, bevel=0)
        q, n = stick([top], (-.5, -.092, z), (1, 0, 0), .0012)
        o.data.transform(facing(q, n))
    HM.ears(.1035, .000, 1.700, .022, .011)
    ring_bolts(top, ((.056, 1.640), (.058, 1.765)))
    back = inner(H, under, "darkshell", turned, -.0040)                 # the split carried round: dark on the same side, and the eye again
    strip([back], (.0300, 1.6480), (.0300, 1.7440), .0110)
    for z in (1.655, 1.678, 1.701, 1.724):
        tile([top], fillet(rect_at(-.0400, z, .038, .0064), .0028, 5), .0016, "trim", crown=.0004)
    head_to_game()


# ---------------------------------------------------------------------------------------------------------------- arms
def arms_light(F):
    """A small cap on the shoulder, and a cuff with a screen instead of the long forearm shell."""
    sh, el, wr = F.limb()[:3]
    F.on("pad.L")
    cols = K.arc(4, 176, 11, 2.15)
    s = F.shell("upper.L", el, sh, (0, -1, 0), cols, [(.74, 1.03, 1.03), (.84, 1.10, 1.07), (.96, 1.11, 1.07), (1.06, .98, .98), (1.15, .72, .78), (1.20, .46, .58)], material="shell", gap=.017, th=.007, rim=.0032, lip=.003, clear=False,
                out=dict(r=(.034, .034, .040, .040), bot=lambda b: -.010 * (1 - b * b)), relief=[step(.010, .0026, .0028)])
    bolts_on(s, [(.8, 1.4), (.8, 8.6)], .0040)
    lamp(s, 2.35, 5, .034, .0065)
    stripe(s, .018, .036, t0=.070, t1=.100, lean=.25)
    F.on("fore.L")
    a = F.shell("fore.L", wr, el, (0, -.3, 1), K.arc(-96, 96, 11, 2.15), [(.14, 1.06, 1.06), (.26, 1.08, 1.09), (.40, 1.07, 1.08), (.52, 1.04, 1.05)], material="shell", gap=.008, th=.0055, rim=.0026, lip=.003, clear=False,
                out=dict(r=(.020, .020, .024, .024), top=lambda b: .010 * (1 - b * b)), relief=[step(.009, .0022, .0026)])

    def screen():
        dome(fillet(rect_at(0, 0, .036, .050), .007), .006, "graphite", .0016, .0004, base=-.003)
        dome(fillet(rect_at(0, 0, .029, .042), .004), .0068, "visor", .0008, .0004, base=-.002)
        dome(fillet(rect_at(-.007, .013, .012, .0030), .0012), .0074, "led_blue", .0004, .0001, base=0)
    on_plate(a, 1.45, 5, screen)
    bolts_on(a, [(.4, 2.0), (.4, 8.0)], .0032)
    F.on("cuff.L")
    F.shell("fore.L", wr, el, (0, -.3, 1), K.arc(-170, 170, 15, 2.15), [(.63, .97, .98), (.67, .98, .99), (.72, .97, .98)], material="graphite", gap=.0040, th=.0045, liner=None, clear=False, rim=.0018, out=dict(r=.008))
    return {"pad.L": "plate_shoulder", "fore.L": "fore", "cuff.L": "fore"}


def arms_heavy(F):
    """Three thick lames over the shoulder, and a forearm in two tiles. Thicker only away from the gun."""
    sh, el, wr = F.limb()[:3]
    F.on("pad.L")
    cols = K.arc(0, 180, 11, 2.35)
    for rows, g in (([(.40, 1.08, 1.05), (.48, 1.14, 1.08), (.60, 1.16, 1.08)], .019), ([(.54, 1.12, 1.07), (.64, 1.20, 1.11), (.78, 1.21, 1.11)], .024)):
        q = F.shell("upper.L", el, sh, (0, -1, 0), cols, rows, material="shell", gap=g, th=.008, rim=.0034, lip=.003, clear=False, out=dict(r=(.026, .026, .006, .006), bot=lambda b: -.012 * (1 - b * b)))
        bolts_on(q, [(.55, 1.2), (.55, 8.8)], .0042)
    s = F.shell("upper.L", el, sh, (0, -1, 0), cols, [(.72, 1.18, 1.10), (.86, 1.28, 1.15), (1.00, 1.24, 1.13), (1.12, 1.02, 1.0), (1.21, .72, .78), (1.26, .42, .52)], material="shell", gap=.029, th=.010, rim=.0045, lip=.003, clear=False,
                out=dict(r=(.034, .034, .044, .044), bot=lambda b: -.012 * (1 - b * b)),
                relief=[field(lambda P: np.minimum(P.d - .012, abs(P.t - P.W * .5) - .0045), .0042, .0032)])
    bolts_on(s, [(i, j) for i in (.55, 2.2) for j in (1.9, 8.1)], .0052)
    lamp(s, .9, 7.0, .036, .0075)
    stripe(s, .024, .046, t0=.050, t1=.082, lean=.15)
    F.on("fore.L")
    a = F.shell("fore.L", wr, el, (0, -.3, 1), K.arc(-150, 150, 13, 2.3), [(.09, 1.10, 1.10), (.22, 1.12, 1.13), (.42, 1.11, 1.12), (.64, 1.08, 1.10), (.86, 1.02, 1.03)], material="shell", gap=.009, th=.0065, rim=.003, lip=.003, clear=False,
                out=dict(r=(.012, .012, .024, .024)), lines=[["poly", (1.9, -.6), (1.9, 3.6), (2.35, 4.4), (2.35, 7.6), (1.9, 8.4), (1.9, 12.6)]])
    bolts_on(a, [(.35, 4.6), (.35, 7.4), (3.45, 4.8), (3.45, 7.2)], .0040)
    t = F.shell("fore.L", wr, el, (0, -.3, 1), K.arc(-62, 62, 9, 2.4), [(.16, 1.12, 1.16), (.28, 1.14, 1.22), (.52, 1.13, 1.22), (.74, 1.08, 1.12)], material="shell", gap=.014, th=.009, rim=.004, lip=.002, clear=False, out=dict(r=.016),
                relief=[step(.011, .0030, .003)], cuts=lambda q: slots(q, 1.75, 4, 3, .0055, .030, .012))
    bolts_on(t, [(.4, .9), (.4, 7.1), (2.6, .9), (2.6, 7.1)], .0040)
    return {"pad.L": "plate_shoulder", "fore.L": "fore"}


# ---------------------------------------------------------------------------------------------------------------- legs
def legs_light(F):
    """A slim greave and knee, a small plate on the outside of the thigh, nothing on the hip."""
    hp, kn, an = F.limb()[3:]
    F.on("thigh.L")
    t = F.shell("thigh.L", kn, hp, (0, -1, 0), K.arc(24, 108, 9, 2.2), [(.32, .98, 1.0), (.40, 1.02, 1.03), (.52, 1.02, 1.03), (.62, .98, 1.0)], material="shell", gap=.009, th=.006, lip=.003, clear=False,
                out=dict(r=(.030, .024, .024, .030)), relief=[step(.010, .0026, .0028)], cuts=lambda q: slots(q, 1.5, 4.6, 3, .0055, .036, .012, lean=-.3))
    bolts_on(t, [(.35, 1.2), (2.65, 6.8)], .0036)
    F.on("knee.L")
    k = F.shell("thigh.L+shin.L", an, kn, (0, -1, 0), K.arc(-60, 60, 9, 2.3), [(.905, .82, .97), (.955, .94, 1.05, {"all": (0, .005, 0)}), (1.0, .96, 1.07, {"all": (0, .006, 0)}), (1.045, .92, 1.05, {"all": (0, .005, 0)}), (1.092, .76, .95)], material="shell", gap=.013, th=.007, clear=False, lip=.003, rim=.003,
                out=dict(r=.030, bot=lambda b: -.008 * (1 - b * b)), relief=[step(.010, .0026, .0028)])
    bolts_on(k, [(2, 1.0), (2, 7.0)], .0036)
    F.on("shin.L")
    s = F.shell("shin.L", an, kn, (0, -1, 0), K.arc(-78, 78, 11, 2.15), [(.26, .96, 1.0), (.38, .95, 1.0), (.52, .95, 1.0), (.68, .96, 1.01), (.84, .90, .97)], material="shell", gap=.006, th=.0055, lip=.003,
                out=dict(r=(.034, .034, .030, .030), bot=lambda b: .030 * np.clip(abs(b) - .1, 0, 1) ** 1.5, top=lambda b: -.030 * np.clip(abs(b) - .15, 0, 1) ** 1.4),
                relief=[crease(lambda a: .5, .0060, .020, .003)], cuts=lambda q: slots(q, 2.2, 5, 1, .008, .100, .015))
    bolts_on(s, [(.35, 3.6), (.35, 6.4)], .0036)
    F.shell("shin.L", an, kn, (0, -1, 0), K.arc(-172, 172, 21, 2.1), [(.135, 1.0, 1.0), (.20, 1.0, 1.0), (.27, 1.0, 1.0), (.33, .99, .99)], material="graphite", gap=.0035, th=.0045, lip=.002, rim=.002, clear=False,
            out=dict(r=.006), relief=[step(.007, .0016, .002)])       # a cuff over the torn upper end of the boot's bellows, which the long greave hid
    return {"thigh.L": "thigh", "knee.L": "knee", "shin.L": "shin"}


def legs_heavy(F):
    """Tiles from hip to ankle: two on the hip, a wide cuisse, a big knee, a greave in two layers."""
    hp, kn, an = F.limb()[3:]
    F.on("hip.L")
    hipc = K.arc(14, 148, 9, 2.3)
    q = F.shell("thigh.L", kn, hp, (0, -1, 0), hipc, [(.55, 1.0, 1.02), (.62, 1.03, 1.05), (.74, 1.04, 1.06)], material="shell", gap=.016, th=.0075, lip=.003, clear=False, out=dict(r=(.034, .030, .006, .006), bot=lambda b: .008 * b), relief=[step(.010, .0026, .003)])
    bolts_on(q, [(.8, 1.0), (.8, 7.0)], .0042)
    q = F.shell("thigh.L", kn, hp, (0, -1, 0), hipc, [(.69, 1.02, 1.04), (.78, 1.05, 1.06), (.88, 1.05, 1.06), (.97, 1.01, 1.02)], material="shell", gap=.0225, th=.008, lip=.003, rim=.004, clear=False, out=dict(r=(.022, .022, .020, .020), bot=lambda b: .008 * b), relief=[step(.012, .0034, .003)])
    bolts_on(q, [(.5, 1.0), (.5, 7.0), (2.5, 1.6), (2.5, 5.4)], .0048)
    F.on("thigh.L")
    t = F.shell("thigh.L", kn, hp, (0, -1, 0), K.arc(-52, 104, 11, 2.3), [(.145, .97, 1.01), (.25, 1.01, 1.06), (.37, 1.02, 1.08), (.47, 1.01, 1.07), (.56, .98, 1.02)], material="shell", gap=.012, th=.0085, lip=.003, rim=.004, clear=False,
                out=dict(r=(.024, .024, .034, .020), bot=lambda b: .008 * (1 - b * b), top=lambda b: -.022 * smooth(-b)), relief=[step(.012, .0034, .003)], lines=[["poly", (2.0, -.6), (2.0, 10.6)], ["poly", (2.0, 5.0), (4.6, 5.0)]])
    bolts_on(t, [(.45, 1.2), (.45, 8.8), (1.7, 1.2), (1.7, 8.8), (3.3, 6.2), (3.3, 9.0)], .0046)
    F.on("knee.L")
    k = F.shell("thigh.L+shin.L", an, kn, (0, -1, 0), K.arc(-82, 82, 9, 2.4), [(.875, .86, 1.0), (.935, 1.0, 1.10, {"all": (0, .007, 0)}), (1.0, 1.02, 1.14, {"all": (0, .009, 0)}), (1.060, .98, 1.10, {"all": (0, .007, 0)}), (1.122, .80, .98)], material="shell", gap=.018, th=.010, clear=False, lip=.003, rim=.0045,
                out=dict(r=.030, bot=lambda b: -.010 * (1 - b * b)), relief=[field(lambda P: np.minimum(P.d - .012, abs(P.s - P.H * .5) - .0040), .0040, .003)])
    bolts_on(k, [(1.0, 1.2), (1.0, 6.8), (3.0, 1.2), (3.0, 6.8)], .0044)
    F.on("shin.L")
    F.shell("shin.L", an, kn, (0, -1, 0), K.arc(-146, 146, 13, 2.25), [(.205, .98, 1.01), (.34, .97, 1.01), (.50, .97, 1.01), (.68, .98, 1.02), (.865, .92, .98)], material="shell", gap=.007, th=.0065, lip=.003, rim=.003,
            out=dict(r=(.026, .026, .034, .034), bot=lambda b: .022 * np.clip(abs(b) - .1, 0, 1) ** 1.6 + .004, top=lambda b: .004 - .050 * np.clip(abs(b) - .15, 0, 1) ** 1.4))
    s = F.shell("shin.L", an, kn, (0, -1, 0), K.arc(-84, 84, 11, 2.35), [(.27, 1.0, 1.04), (.38, 1.0, 1.06), (.52, 1.0, 1.06), (.68, 1.0, 1.06), (.80, .96, 1.02)], material="shell", gap=.014, th=.009, lip=.002, rim=.004,
                out=dict(r=.022, top=lambda b: -.012 * b * b), relief=[step(.012, .0032, .003)], lines=[["poly", (1.55, -.6), (1.55, 3.4), (1.2, 4.2), (1.2, 5.8), (1.55, 6.6), (1.55, 10.6)]], cuts=lambda q_: slots(q_, 2.7, 5, 3, .0065, .040, .014))
    bolts_on(s, [(.4, 1.2), (.4, 8.8), (3.5, 1.4), (3.5, 8.6)], .0046)
    return {"hip.L": "plate_hip", "thigh.L": "thigh", "knee.L": "knee", "shin.L": "shin"}


ALL = {"helmet_regular": regular, "helmet_runner": runner, "helmet_breacher": breacher, "helmet_rigger": rigger, "helmet_watcher": watcher,
       "arms_light": arms_light, "arms_heavy": arms_heavy, "legs_light": legs_light, "legs_heavy": legs_heavy}

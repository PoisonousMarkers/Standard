"""The keepers of Sallow Reach (and the newcomer).

The house burns its keepers down like candles, so each one is a stage of
that: the newcomer is a whole person; Wick (212 nights) is a person going
waxen, his features softening; Tallow (3,000 nights) has slumped like a
guttered candle, one arm gone, face nearly smoothed away; Snuff is what is
left at the bottom of the candlestick.

Blender coords: Z up, front +Y (glTF -Z), origin between the feet.
Bodies are skin-modifier skeletons (organic forms), heads are spheres
sculpted by analytic falloffs (sculpt()), all baked to one atlas.
"""
import math

import bmesh
import bpy
from mathutils import Vector

from core import _link, _place, box, cyl, lathe, mat, rng, sphere, subsurf, tube, displace_noise
from props import asset, ring, turned

ASSETS = {}


def keeper(name, **opts):
    opts.setdefault("atlas", 2048)
    opts.setdefault("view", {"yaw": 25})
    opts.setdefault("smooth", 70)
    opts.setdefault("max_tris", 9000)

    def deco(fn):
        ASSETS[name] = (fn, opts)
        return fn
    return deco


# ---------------------------------------------------------------- builders

def skin_body(name, nodes, edges, m, levels=1, part="root", noise=0.0):
    """nodes: [(x, y, z, rx, ry)], edges: [(i, j)]. Skin modifier + subsurf."""
    me = bpy.data.meshes.new(name)
    me.from_pydata([n[:3] for n in nodes], edges, [])
    o = _link(bpy.data.objects.new(name, me))
    me.materials.append(m)
    sk = o.modifiers.new("skin", "SKIN")
    sk.use_smooth_shade = True
    sk.branch_smoothing = 0.6
    sv = me.skin_vertices[0].data
    for i, n in enumerate(nodes):
        sv[i].radius = (n[3], n[4])
    sv[0].use_root = True
    subsurf(o, levels)
    if noise:
        displace_noise(o, strength=noise, scale=0.06)
    return _place(o, (0, 0, 0), (0, 0, 0), part)


def chain(nodes, start_index=0):
    return [(start_index + i, start_index + i + 1) for i in range(len(nodes) - 1)]


def sculpt_head(name, m, loc, feat=1.0, scale=(0.145, 0.19, 0.225), melt=0.0, tilt=0.0, part="root",
                age=0.5):
    """Head sculpted from a sphere. feat 0 = smooth egg, 1 = full features.
    melt drags the lower face down and sideways like guttering wax."""
    bm = bmesh.new()
    bmesh.ops.create_uvsphere(bm, u_segments=28, v_segments=20, radius=0.5)
    r = rng()

    def g(p, c, s):  # gaussian falloff
        d = (p - c)
        return math.exp(-(d.x * d.x / (s[0] * s[0]) + d.y * d.y / (s[1] * s[1]) + d.z * d.z / (s[2] * s[2])))

    for v in bm.verts:
        p = v.co.copy()  # unit-ish sphere coords, front = +Y
        nrm = p.normalized()
        off = 0.0
        # jaw and chin: narrow the lower half, push the chin forward
        if p.z < 0:
            p.x *= 1 - 0.28 * (-p.z / 0.5)
            p.y *= 1 - 0.05 * (-p.z / 0.5)
        # back of skull fuller
        if p.y < 0:
            p.y *= 1.06
        f = feat
        off += -0.07 * f * (g(p, Vector((0.17, 0.45, 0.05)), (0.09, 0.12, 0.06)) +
                            g(p, Vector((-0.17, 0.45, 0.05)), (0.09, 0.12, 0.06)))          # eye sockets
        off += 0.035 * f * g(p, Vector((0, 0.47, 0.12)), (0.30, 0.1, 0.035))               # brow ridge
        off += 0.12 * f * g(p, Vector((0, 0.5, -0.06)), (0.04, 0.1, 0.13))                  # nose bridge+tip
        off += 0.05 * f * g(p, Vector((0, 0.5, -0.17)), (0.06, 0.1, 0.03))                  # nose tip ball
        off += 0.03 * f * (g(p, Vector((0.25, 0.38, -0.05)), (0.08, 0.1, 0.06)) +
                           g(p, Vector((-0.25, 0.38, -0.05)), (0.08, 0.1, 0.06)))           # cheekbones
        off += -0.02 * f * g(p, Vector((0, 0.45, -0.27)), (0.13, 0.1, 0.012))               # mouth line
        off += 0.025 * f * g(p, Vector((0, 0.42, -0.25)), (0.10, 0.1, 0.03))                # lips
        off += 0.05 * f * g(p, Vector((0, 0.38, -0.40)), (0.10, 0.1, 0.06))                 # chin
        off += 0.07 * f * (g(p, Vector((0.5, 0.0, 0.0)), (0.03, 0.09, 0.12)) +
                           g(p, Vector((-0.5, 0.0, 0.0)), (0.03, 0.09, 0.12)))              # ears
        off += 0.02 * f * (g(p, Vector((0.17, 0.48, 0.07)), (0.06, 0.08, 0.035)) +
                           g(p, Vector((-0.17, 0.48, 0.07)), (0.06, 0.08, 0.035)))          # closed lids
        # age: sunken temples and cheeks
        off += -0.03 * age * (g(p, Vector((0.38, 0.25, 0.15)), (0.08, 0.1, 0.1)) +
                              g(p, Vector((-0.38, 0.25, 0.15)), (0.08, 0.1, 0.1)))
        off += -0.025 * age * (g(p, Vector((0.25, 0.35, -0.2)), (0.08, 0.1, 0.08)) +
                               g(p, Vector((-0.25, 0.35, -0.2)), (0.08, 0.1, 0.08)))
        p += nrm * off
        if melt:
            # guttering: lower face sags and slides to one side, with drip lobes
            sag = max(0.0, -p.z + 0.1) * melt
            p.z -= sag * 0.35
            p.x += sag * 0.12
            p.y += sag * 0.06 * (1 if p.y > 0 else -0.5)
            for k in range(4):
                c = Vector((-0.3 + 0.2 * k, 0.4, -0.3))
                p.z -= melt * 0.1 * g(p, c, (0.05, 0.3, 0.2))
        v.co = Vector((p.x * scale[0] * 2, p.y * scale[1] * 2, p.z * scale[2] * 2))
    me = bpy.data.meshes.new(name)
    bm.to_mesh(me)
    bm.free()
    o = _link(bpy.data.objects.new(name, me))
    me.materials.append(m)
    subsurf(o, 1)
    _place(o, loc, (tilt, 0, 0), part)
    return o


def hand(prefix, wrist, m, side, spread=1.0, curl=0.3, down=Vector((0, 0.02, -1)), scale=1.0, part="root"):
    """Skin-modifier hand hanging from the wrist: palm, four fingers, thumb.
    side: +1 right hand, -1 left. Fingers hang down and curl forward (+Y)."""
    s = scale
    W = Vector(wrist)
    palm = W + Vector((0, 0.005, -0.085 * s))
    nodes = [(*W, 0.026 * s, 0.018 * s), (*(W + Vector((0, 0.003, -0.04 * s))), 0.04 * s, 0.016 * s),
             (*palm, 0.042 * s, 0.015 * s)]
    edges = [(0, 1), (1, 2)]
    for k in range(4):
        dx = (-0.027 + 0.018 * k) * s * side * spread
        base = palm + Vector((dx * side, 0, -0.005))
        L = (0.045, 0.05, 0.048, 0.038)[k] * s
        prev = 2
        pts = [base + Vector((dx * 0.1, 0, -0.005)),
               base + Vector((dx * 0.15, curl * 0.3 * L, -L * 0.55)),
               base + Vector((dx * 0.2, curl * 0.9 * L, -L * 0.95))]
        for i, p in enumerate(pts):
            nodes.append((*p, (0.0085 - 0.0012 * i) * s, (0.0085 - 0.0012 * i) * s))
            edges.append((prev, len(nodes) - 1))
            prev = len(nodes) - 1
    # thumb from the palm side toward the front
    tb = W + Vector((0.025 * s * -side * -1, 0.018 * s, -0.05 * s))
    tpts = [tb, tb + Vector((0.008 * side * -1, 0.025 * s, -0.025 * s)), tb + Vector((0.006 * side * -1, 0.04 * s, -0.05 * s))]
    prev = 1
    for i, p in enumerate(tpts):
        nodes.append((*p, (0.012 - 0.002 * i) * s, (0.011 - 0.002 * i) * s))
        edges.append((prev, len(nodes) - 1))
        prev = len(nodes) - 1
    return skin_body(prefix, nodes, edges, m, levels=1, part=part)


def boot(prefix, x, m, part="root"):
    nodes = [(x, -0.02, 0.18, 0.055, 0.055), (x, -0.01, 0.10, 0.052, 0.058), (x, 0.0, 0.05, 0.05, 0.07),
             (x, 0.07, 0.035, 0.047, 0.04), (x, 0.13, 0.03, 0.042, 0.032)]
    o = skin_body(prefix, nodes, chain(nodes), m, levels=1, part=part)
    return o


def chest_lantern(cz, cy, m_brass, m_glass):
    """Brass lantern housing worn on the chest (flame drawn by the game at
    (0, cy, cz - 0.01))."""
    box("cl_base", (0.11, 0.11, 0.014), (0, cy, cz - 0.07), mat=m_brass, bev=0.003)
    lathe("cl_cap", [(0.06, cz + 0.068), (0.062, cz + 0.074), (0.035, cz + 0.095), (0.012, cz + 0.105),
                     (0, cz + 0.106)], mat=m_brass, seg=16)
    for px in (-0.048, 0.048):
        for py in (-0.048, 0.048):
            cyl(f"cl_post{px}{py}", 0.005, 0.14, (px, cy + py, cz), mat=m_brass, verts=6, bev=0)
    box("cl_bracket", (0.05, 0.06, 0.04), (0, cy - 0.07, cz - 0.04), mat=m_brass, bev=0.004)
    for sx in (-1, 1):
        tube(f"cl_strap{sx}", [(0.18 * sx, cy - 0.11, cz + 0.25), (0.08 * sx, cy - 0.04, cz + 0.12),
                                (0.045 * sx, cy - 0.03, cz + 0.09)], 0.006, m_brass)
    cyl("cl_glass", 0.045, 0.13, (0, cy, cz), mat=m_glass, verts=12, bev=0, part="glass")


# ---------------------------------------------------------------- figures

def _keeper_coat_body(coat, trousers, boots_m, skin_m, height=1.75, arms=(True, True), hem=0.55,
                      coat_open=0.0, slump=0.0):
    k = height / 1.75
    # legs (trousers) from hip to boot top
    for sx in (-1, 1):
        x = 0.1 * sx
        legs = [(x, 0.0, 0.95 * k, 0.085, 0.085), (x, 0.01, 0.52 * k, 0.065, 0.068),
                (x, -0.01, 0.17 * k, 0.05, 0.05)]
        skin_body(f"leg{sx}", legs, chain(legs), trousers, levels=1)
        boot(f"boot{sx}", x, boots_m)
    # coat: torso + skirt, one skeleton up the middle with wide radii
    sl = slump
    torso = [(0, 0.0, hem * k, 0.27, 0.19), (0, 0.0, 0.75 * k, 0.24, 0.165),
             (0, 0.0, 0.98 * k, 0.21, 0.15), (0, 0.01 - sl * 0.02, 1.18 * k, 0.215, 0.15),
             (0, 0.0 + sl * 0.03, 1.36 * k, 0.21, 0.13), (0, sl * 0.05, 1.44 * k, 0.12, 0.10),
             (0, sl * 0.06, 1.50 * k, 0.075, 0.07)]
    edges = chain(torso)
    # shoulders as a branch so the yoke is broad and sloped
    torso += [(0.2, sl * 0.03, 1.38 * k, 0.07, 0.075), (-0.2, sl * 0.03, 1.38 * k, 0.07, 0.075)]
    edges += [(4, 7), (4, 8)]
    skin_body("coat", torso, edges, coat, levels=1, noise=0.006)
    # neck
    cyl("neck", 0.05, 0.12, (0, sl * 0.06, 1.51 * k), mat=skin_m, verts=10, bev=0)
    # turned-up collar
    lathe("collar", [(0.085, 1.43 * k), (0.095, 1.50 * k), (0.105, 1.57 * k), (0.11, 1.58 * k)], mat=coat, seg=16,
          ).location = (0, sl * 0.06, 0)
    # coat front opening and buttons
    for i in range(5):
        cyl(f"btn{i}", 0.011, 0.008, (0.03, 0.19 - 0.012 * (i > 2), (1.30 - 0.14 * i) * k), (80, 0, 0),
            mat=mat("iron", rust=0.3), verts=10, bev=0.002)
    box("placket", (0.012, 0.012, (1.35 - hem) * k), (0.0, 0.192, (1.35 + hem) / 2 * k), (4, 0, 0),
        mat=trousers, bev=0.003)
    # arms
    for sx, on in zip((-1, 1), arms):
        sh = Vector((0.235 * sx, sl * 0.03, 1.36 * k))
        el = Vector((0.27 * sx, 0.04, 1.06 * k))
        wr = Vector((0.27 * sx, 0.09, 0.80 * k))
        if on:
            nodes = [(*sh, 0.075, 0.075), (*el, 0.062, 0.062), (*wr, 0.058, 0.058),
                     (*(wr + Vector((0, 0.005, -0.03))), 0.06, 0.06)]
            skin_body(f"sleeve{sx}", nodes, chain(nodes), coat, levels=1, noise=0.003)
            hand(f"hand{sx}", wr + Vector((0, 0.0, -0.02)), skin_m, sx)
        else:
            # empty sleeve, folded up and pinned to the coat
            nodes = [(*sh, 0.07, 0.065), (*(sh + Vector((0.03 * sx, 0.04, -0.2))), 0.04, 0.03),
                     (*(sh + Vector((0.0, 0.08, -0.32))), 0.035, 0.02)]
            skin_body(f"sleeve{sx}", nodes, chain(nodes), coat, levels=1)
            cyl("pin", 0.008, 0.02, (sh.x * 0.6, 0.17, sh.z - 0.3), (80, 0, 0), mat=mat("brass", tarnish=0.8),
                verts=8, bev=0.001)


@keeper("wick")
def wick():
    """Wick, newest keeper (212 nights). Long oilskin coat, chest lantern at
    (0, 0.19, 1.17) Blender, flame drawn by the game. Features softening."""
    coat = mat("wool", color=(0.11, 0.13, 0.16), age=1.0)
    trousers = mat("wool", color=(0.08, 0.085, 0.09), age=0.6)
    boots_m = mat("leather", color=(0.08, 0.06, 0.05))
    skin_m = mat("skin", color=(0.74, 0.66, 0.56), pallor=0.45)
    _keeper_coat_body(coat, trousers, boots_m, skin_m)
    sculpt_head("head", skin_m, (0, 0.012, 1.655), feat=0.75, age=0.7, tilt=-4)
    # thin grey hair cap
    h = sculpt_head("hair", mat("hair", color=(0.42, 0.40, 0.37)), (0, -0.008, 1.68), feat=0.0,
                    scale=(0.152, 0.19, 0.2))
    h.scale = (1.0, 1.0, 0.85)
    chest_lantern(1.17, 0.27, mat("brass", tarnish=0.6), mat("glass", alpha=0.3))


@keeper("wick_onearm")
def wick_onearm():
    """Wick after he gives up his arm: left sleeve empty and pinned."""
    coat = mat("wool", color=(0.11, 0.13, 0.16), age=1.0)
    trousers = mat("wool", color=(0.08, 0.085, 0.09), age=0.6)
    boots_m = mat("leather", color=(0.08, 0.06, 0.05))
    skin_m = mat("skin", color=(0.74, 0.66, 0.56), pallor=0.55)
    _keeper_coat_body(coat, trousers, boots_m, skin_m, arms=(False, True))
    sculpt_head("head", skin_m, (0, 0.012, 1.655), feat=0.7, age=0.8, tilt=-6)
    h = sculpt_head("hair", mat("hair", color=(0.42, 0.40, 0.37)), (0, -0.008, 1.68), feat=0.0,
                    scale=(0.152, 0.19, 0.2))
    h.scale = (1.0, 1.0, 0.85)
    chest_lantern(1.17, 0.27, mat("brass", tarnish=0.6), mat("glass", alpha=0.3))


@keeper("tallow")
def tallow():
    """Tallow (3,000 nights): a tall slumped shape in a rendered-fat-stained
    apron and shawl, one arm (separate tallow_arm, shoulder at Blender
    (0.22, 0, 1.36)), a waxen face guttering down one side. Chest niche at
    (0, 0.215, 1.14) where the game draws her flame."""
    robe = mat("wool", color=(0.33, 0.29, 0.20), age=1.6)
    apron = mat("linen", color=(0.62, 0.56, 0.42), stain=1.0)
    wax_skin = mat("skin", color=(0.70, 0.64, 0.50), pallor=0.6)
    tallow_wax = mat("wax", color=(0.78, 0.72, 0.55))
    body = [(0, 0, 0.0, 0.30, 0.25), (0.0, 0, 0.18, 0.29, 0.24), (0.01, 0, 0.75, 0.255, 0.21),
            (0.0, 0.01, 1.22, 0.235, 0.19), (-0.01, 0.02, 1.38, 0.17, 0.14), (-0.005, 0.03, 1.45, 0.08, 0.075)]
    edges = chain(body)
    body += [(-0.19, 0.0, 1.30, 0.10, 0.12), (0.2, 0.0, 1.34, 0.07, 0.075)]
    edges += [(3, 6), (4, 7)]
    skin_body("body", body, edges, robe, levels=1, noise=0.012)
    # apron front
    o = box("apron", (0.44, 0.02, 0.95), (0.0, 0.245, 0.68), (5, 0, 0), mat=apron, bev=0.005, cuts=4)
    m = o.modifiers.new("bend", "SIMPLE_DEFORM")
    m.deform_method = "BEND"
    m.deform_axis = "Z"
    m.angle = math.radians(-40)
    o.modifiers.move(1, 0)
    # shawl over the shoulders
    sh = lathe("shawl", [(0.09, 1.49), (0.16, 1.44), (0.24, 1.36), (0.27, 1.24), (0.26, 1.16)], mat=robe, seg=20)
    sh.scale = (1.0, 0.85, 1.0)
    displace_noise(sh, 0.012, 0.08)
    # tallow drips run down from the shoulders and the stump
    for k in range(9):
        a = rng().uniform(-2.6, 2.6)
        x0, y0 = 0.25 * math.sin(a), 0.2 * math.cos(a)
        L = rng().uniform(0.15, 0.55)
        tube(f"drip{k}", [(x0, y0, 1.34), (x0 * 1.06, y0 * 1.08, 1.34 - L * 0.5), (x0 * 1.08, y0 * 1.1, 1.34 - L)],
             rng().uniform(0.008, 0.016), tallow_wax, taper=(1.0, 0.8, 1.3))
    # niche around the chest flame
    cyl("niche", 0.055, 0.05, (0, 0.215, 1.14), (90, 0, 0), mat=mat("iron", rust=0.4), verts=12, bev=0.004)
    cyl("niche_cup", 0.035, 0.02, (0, 0.235, 1.10), mat=mat("brass", tarnish=1.0), verts=12, bev=0.003)
    cyl("neck", 0.055, 0.1, (0, 0.03, 1.48), mat=wax_skin, verts=10, bev=0)
    sculpt_head("head", wax_skin, (0.0, 0.035, 1.56), feat=0.35, melt=0.6, age=1.0,
                scale=(0.15, 0.18, 0.21), tilt=10)
    # cap over her hair
    c = sculpt_head("cap", mat("linen", color=(0.55, 0.50, 0.40), stain=1.0), (0, 0.0, 1.61), feat=0.0,
                    scale=(0.17, 0.2, 0.16))


@keeper("tallow_arm", atlas=1024)
def tallow_arm():
    """Tallow's one arm with a ladle. Origin = shoulder pivot (placed at
    glTF (0.22, 1.36, 0) on tallow); the arm reaches forward and down into
    the pot ~0.5 m in front of her."""
    robe = mat("wool", color=(0.33, 0.29, 0.20), age=1.6)
    skin_m = mat("skin", color=(0.70, 0.64, 0.50), pallor=0.6)
    iron = mat("iron", rust=0.4)
    sh = Vector((0, 0, 0))
    el = Vector((-0.03, 0.22, -0.20))
    wr = Vector((-0.10, 0.40, -0.10))
    nodes = [(*sh, 0.075, 0.075), (*el, 0.06, 0.06), (*wr, 0.05, 0.048)]
    skin_body("arm", nodes, chain(nodes), robe, levels=1, noise=0.004)
    # fist around the ladle
    fist = wr + Vector((-0.02, 0.05, -0.01))
    skin_body("fist", [(*wr, 0.035, 0.03), (*fist, 0.045, 0.035), (*(fist + Vector((0, 0.02, -0.03))), 0.03, 0.03)],
              [(0, 1), (1, 2)], skin_m, levels=1)
    top = fist + Vector((0.0, -0.03, 0.08))
    bowl = Vector((-0.22, 0.52, -0.34))
    tube("ladle_handle", [top, fist, bowl + Vector((0, 0, 0.04))], 0.008, iron)
    lathe("ladle_bowl", [(0.0, -0.045), (0.03, -0.04), (0.045, -0.015), (0.048, 0.0), (0.044, 0.0),
                         (0.04, -0.012), (0.0, -0.02)], loc=bowl, mat=iron, seg=16)


@keeper("snuff", atlas=1024, view={"yaw": 25, "pitch": 25})
def snuff():
    """Snuff: what is left at the bottom of the candlestick. A guttered heap
    of soot-black wax still roughly the shape of someone sitting hunched,
    ~0.36 high, origin at its base (sits on chair 1's seat). The game draws a
    seed of red flame at Blender (0, 0, 0.17), inside a split in its chest."""
    wax = mat("wax", color=(0.045, 0.04, 0.036))
    ash = mat("ash")
    nodes = [(0, -0.02, 0.0, 0.2, 0.17), (0, -0.01, 0.08, 0.18, 0.15), (0, 0.02, 0.18, 0.14, 0.12),
             (0.01, 0.07, 0.27, 0.10, 0.09), (0.02, 0.12, 0.30, 0.075, 0.07)]
    edges = chain(nodes)
    # knees forward, one slumped arm
    nodes += [(-0.08, 0.14, 0.06, 0.07, 0.06), (0.08, 0.13, 0.05, 0.07, 0.06),
              (0.15, 0.08, 0.14, 0.05, 0.045), (0.12, 0.17, 0.07, 0.04, 0.035)]
    edges += [(1, 5), (1, 6), (2, 7), (7, 8)]
    skin_body("heap", nodes, edges, wax, levels=2, noise=0.018)
    # pooled wax around the base
    p = lathe("pool", [(0.0, 0.0), (0.3, 0.0), (0.29, 0.012), (0.22, 0.025), (0.0, 0.03)], mat=wax, seg=24)
    p.scale = (1.0, 0.85, 1.0)
    displace_noise(p, 0.012, 0.05)
    for k in range(7):
        a = rng().uniform(0, 2 * math.pi)
        tube(f"drip{k}", [(0.15 * math.cos(a), 0.13 * math.sin(a), 0.2), (0.2 * math.cos(a), 0.17 * math.sin(a), 0.1),
                          (0.24 * math.cos(a), 0.2 * math.sin(a), 0.02)], 0.012, wax, taper=(0.6, 1.0, 1.4))
    # flaked ash on the shoulders
    for k in range(5):
        a = rng().uniform(-1.5, 1.5)
        sphere(f"ash{k}", 0.025, (0.1 * math.sin(a), 0.03 + 0.05 * math.cos(a), 0.24 + rng().uniform(-0.02, 0.03)),
               mat=ash, seg=8, rings=5, scale=(1.4, 1.0, 0.4))


@keeper("newcomer")
def newcomer():
    """The traveller in the ending: a whole, ordinary person, 1.85 m, damp
    travelling coat, scarf, satchel, a face with every feature. No lantern."""
    coat = mat("wool", color=(0.24, 0.20, 0.15), age=0.4)
    trousers = mat("wool", color=(0.13, 0.13, 0.12), age=0.3)
    boots_m = mat("leather", color=(0.16, 0.10, 0.07))
    skin_m = mat("skin", color=(0.78, 0.60, 0.50), pallor=0.05)
    _keeper_coat_body(coat, trousers, boots_m, skin_m, height=1.85, hem=0.62)
    sculpt_head("head", skin_m, (0, 0.012, 1.75), feat=1.0, age=0.2)
    h = sculpt_head("hair", mat("hair", color=(0.16, 0.11, 0.08)), (0, -0.012, 1.785), feat=0.0,
                    scale=(0.155, 0.195, 0.19))
    h.scale = (1.0, 1.0, 0.85)
    scarf = mat("wool", color=(0.35, 0.10, 0.08), age=0.3)
    ring("scarf", 0.085, 0.035, (0, 0.03, 1.56), scarf, seg=16)
    tube("scarf_end", [(0.05, 0.11, 1.55), (0.07, 0.17, 1.42), (0.06, 0.2, 1.22)], 0.028, scarf)
    leather = mat("leather", color=(0.28, 0.17, 0.09))
    tube("strap", [(0.16, 0.13, 1.47), (0.0, 0.2, 1.25), (-0.18, 0.15, 1.02), (-0.27, 0.0, 0.92)], 0.012, leather)
    box("satchel", (0.08, 0.28, 0.22), (-0.29, 0.0, 0.85), (0, 0, 0), mat=leather, bev=0.02)

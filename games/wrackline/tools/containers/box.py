"""The kit for the containers: solids, worn surfaces, what the game's file needs, and quick looks at them.

Builds on ../guns/kit.py and real.py. Blender's metres, z up, the front of a model faces -y, x is to the right of
whoever stands in front of it. The game's x is the other way round: g(x, y, z) takes a point of containers.json.

    from box import *
    def steel_drum():
        part("body") ...; part("lid") ...; seal(at, "lid")

Surfaces are made here with nodes in Cycles, looked at like that, and baked into colour, normal and
occlusion/roughness/metal pictures at the end. A point keeps where it was with everything shut ("rest"), so rust and dirt
stay where they are when a part is moved away to see behind it.
"""
import json
import math
import os
import random
import re
import sys

import bpy  # first: the next two come with it
import bmesh
import numpy as np
from mathutils import Matrix, Vector, noise as mnoise

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.join(HERE, "../guns"))
import kit  # noqa: E402
import real as R  # noqa: E402
from kit import S, cable, lathe, part, rod, torus  # noqa: E402,F401
from real import V, beam, box, cut, disc, finish, prism, ring_of  # noqa: E402,F401

C, D = bpy.context, bpy.data
GAME = os.path.normpath(os.path.join(HERE, "../.."))
KINDS = json.loads(re.sub(r"^\s*//.*$", "", open(os.path.join(GAME, "assets/data/containers.json")).read(), flags=re.M))


def g(x, y, z):
    """A point of the game's model space in Blender's."""
    return Vector((-x, z, y))


# ------------------------------------------------------------------------------------------------ surfaces
# kind: paint (on steel), bare (metal), wood, plastic, soft (rubber, foam, cloth, paper), glow
# patches 0..1: rust in the middle of a sheet, where nothing caused it. The rest is at edges, in corners, at the foot. wear 0..1 chips at the edges; rust 0..1 how much of it; dirt 0..1; fade 0..1 on what faces up
LIB = {
    "rubber": dict(kind="soft", col="#1A1A19", rough=.82, dirt=.5),
    "foam": dict(kind="soft", col="#26282A", rough=.97, grain=.004, bump=.5, dirt=.25),
    "straw": dict(kind="soft", col="#A08A5C", rough=.95, dirt=.4),
    "paper": dict(kind="soft", col="#C9C1AB", rough=.9, dirt=.35),
    "cord": dict(kind="soft", col="#6E624A", rough=.95, grain=.003, bump=.6, dirt=.7),
    "zinc": dict(kind="bare", col="#6F7371", rough=.5, rust=.42, dirt=.6),        # galvanised fittings
    "iron": dict(kind="bare", col="#4A4745", rough=.6, rust=.6, dirt=.5),           # hinges, bolts, bars
    "steel": dict(kind="bare", col="#8B8D8D", rough=.36, rust=.15, dirt=.3),        # what hands keep bright
    "brass": dict(kind="bare", col="#8C7443", rough=.42, rust=0, dirt=.5),
    "tag": dict(kind="soft", col="#B7AC90", rough=.75, dirt=.30, grain=.003),
    "lamp": dict(kind="glow", col="#F4F7FA"),
}
DRIPS = []                                                               # (at, normal, radius of what rusts, "wood" or "paint")
DECALS = {}                                                              # material: [dict(img, at, normal, up, size, col)]


def paint(name, col, **kw):
    LIB[name] = {**dict(kind="paint", col=col, rough=.55, wear=.5, rust=.4, dirt=.5, fade=.4, primer="#33200F", patches=.6), **kw}
    return name


def wood(name, col, **kw):
    LIB[name] = {**dict(kind="wood", col=col, rough=.86, wear=.4, dirt=.55, grey=.5, bump=1.0, even=False), **kw}
    return name


def plastic(name, col, **kw):
    LIB[name] = {**dict(kind="plastic", col=col, rough=.62, wear=.4, dirt=.45, fade=.3), **kw}
    return name


def decal(material, picture, at, normal, up, size, col, worn=.5):
    """A mark painted on a material: `picture` is a grey PIL image (white: paint), `at` its middle, size (w, h) in metres."""
    a = np.asarray(picture.convert("L"), np.float32) / 255
    img = D.images.new("decal", a.shape[1], a.shape[0], float_buffer=True)
    img.colorspace_settings.name = "Non-Color"
    px = np.ones((*a.shape, 4), np.float32)
    px[..., :3] = a[::-1, :, None]
    img.pixels.foreach_set(px.ravel())
    img.pack()
    DECALS.setdefault(material, []).append(dict(img=img, at=Vector(at), n=Vector(normal).normalized(), up=Vector(up).normalized(), size=size, col=col, worn=worn))


class Nodes:
    """A few words for building a material out of nodes."""

    def __init__(s, m):
        s.nt = m.node_tree
        s.nt.nodes.clear()
        s.pos = s.attr("rest")
        s.geo = s.new("NewGeometry")
        sep = s.new("SeparateXYZ")
        s.link(s.geo.outputs["Normal"], sep.inputs[0])
        s.nz = sep.outputs[2]
        s.k = 0

    def new(s, kind): return s.nt.nodes.new("ShaderNode" + kind)
    def link(s, a, b): s.nt.links.new(a, b)

    def put(s, sock, v):
        if isinstance(v, (int, float)):
            try:
                sock.default_value = v
            except TypeError:
                sock.default_value = (v, v, v, 1)
        elif isinstance(v, (tuple, list)):
            sock.default_value = v
        elif isinstance(v, str):
            sock.default_value = (*kit.lin(v), 1)
        else:
            s.link(v, sock)

    def attr(s, name):
        n = s.new("Attribute")
        n.attribute_name = name
        return n.outputs["Vector"]

    def m(s, op, a, b=None, clamp=False):
        n = s.new("Math")
        n.operation, n.use_clamp = op, clamp
        s.put(n.inputs[0], a)
        if b is not None:
            s.put(n.inputs[1], b)
        return n.outputs[0]

    def mul(s, *v):
        out = v[0]
        for q in v[1:]:
            out = s.m("MULTIPLY", out, q)
        return out

    def max(s, *v):
        out = v[0]
        for q in v[1:]:
            out = s.m("MAXIMUM", out, q)
        return out

    def add(s, a, b): return s.m("ADD", a, b)
    def inv(s, a): return s.m("SUBTRACT", 1, a)

    def step(s, v, lo, hi, a=0.0, b=1.0):
        n = s.new("MapRange")
        n.interpolation_type = "SMOOTHSTEP"
        s.put(n.inputs[0], v)
        for i, q in enumerate((lo, hi, a, b)):
            s.put(n.inputs[i + 1], q)
        return n.outputs[0]

    def mix(s, f, a, b):
        n = s.new("Mix")
        n.data_type = "RGBA"
        for i, v in ((0, f), (6, a), (7, b)):
            s.put(n.inputs[i], v)
        return n.outputs[2]

    def num(s, f, a, b):
        n = s.new("Mix")
        n.data_type = "FLOAT"
        for i, v in ((0, f), (2, a), (3, b)):
            s.put(n.inputs[i], v)
        return n.outputs[0]

    def scaled(s, col, f):
        n = s.new("VectorMath")
        n.operation = "SCALE"
        s.put(n.inputs[0], tuple(kit.lin(col)) if isinstance(col, str) else col)
        s.put(n.inputs["Scale"], f)
        return n.outputs[0]

    def noise(s, size, detail=5, stretch=(1, 1, 1), rough=.6, of=None, warp=0.0):
        """Every noise has its own place, so none repeats another. size: of its features, in metres."""
        s.k += 1
        mp = s.new("Mapping")
        mp.inputs["Scale"].default_value = stretch
        mp.inputs["Location"].default_value = (s.k * 3.17 + S.seed * 7.7, s.k * 1.93, s.k * 2.71 + S.seed)
        s.link(of or s.pos, mp.inputs[0])
        n = s.new("TexNoise")
        n.inputs["Scale"].default_value = 1 / size
        n.inputs["Detail"].default_value = detail
        n.inputs["Roughness"].default_value = rough
        n.inputs["Distortion"].default_value = warp
        s.link(mp.outputs[0], n.inputs[0])
        return n.outputs[0]

    def cells(s, size, of=None, stretch=(1, 1, 1), feature="F1", out="Distance"):
        s.k += 1
        mp = s.new("Mapping")
        mp.inputs["Scale"].default_value = stretch
        mp.inputs["Location"].default_value = (s.k * 2.3 + S.seed, s.k * 1.1, s.k * .7)
        s.link(of or s.pos, mp.inputs[0])
        n = s.new("TexVoronoi")
        n.feature = feature
        n.inputs["Scale"].default_value = 1 / size
        s.link(mp.outputs[0], n.inputs[0])
        return n.outputs[out]

    def cavity(s, far):
        ao = s.new("AmbientOcclusion")
        ao.samples = 8
        ao.inputs["Distance"].default_value = far
        return s.inv(ao.outputs["AO"])

    def edge(s, r):
        """How much of a corner this is: 0 on a flat, 1 on a sharp edge that sticks out."""
        bev = s.new("Bevel")
        bev.samples = 6
        bev.inputs[0].default_value = r
        d = s.new("VectorMath")
        d.operation = "DOT_PRODUCT"
        s.link(bev.outputs[0], d.inputs[0])
        s.link(s.geo.outputs["Normal"], d.inputs[1])
        sharp = s.step(s.inv(d.outputs["Value"]), .015, .12)
        return s.mul(sharp, s.inv(s.step(s.cavity(r * 2.5), .25, .55)))

    def bump(s, height, far, strength=1.0, on=None):
        n = s.new("Bump")
        n.inputs["Strength"].default_value = strength
        n.inputs["Distance"].default_value = far
        s.link(height, n.inputs["Height"])
        if on is not None:
            s.link(on, n.inputs["Normal"])
        return n.outputs[0]


def surface(m):
    """Draws a material as LIB says: a Principled BSDF with everything on its sockets."""
    p = LIB[m.name]
    n = Nodes(m)
    out, b = n.new("OutputMaterial"), n.new("BsdfPrincipled")
    n.link(b.outputs[0], out.inputs[0])
    if p["kind"] == "glow":
        n.put(b.inputs["Base Color"], p["col"])
        n.put(b.inputs["Emission Color"], p["col"])
        n.put(b.inputs["Emission Strength"], 2.0)
        return
    sep = n.new("SeparateXYZ")
    n.link(n.pos, sep.inputs[0])
    height = sep.outputs[2]
    up = n.step(n.nz, .35, .95)
    side = n.inv(n.m("ABSOLUTE", n.nz))
    big, mid, fine = n.noise(.5, 4), n.noise(.09, 6), n.noise(.012, 6, rough=.7)
    cave = n.step(n.cavity(.035), .18, .75)                              # where dirt stays and water sits
    colour, rough, metal, normal = p["col"], p["rough"], 0.0, None
    kind, rust, wear = p["kind"], p.get("rust", 0), p.get("wear", 0)

    if kind in ("paint", "plastic"):
        colour = n.scaled(colour, n.num(n.step(big, .3, .7), .72, 1.12))
        colour = n.scaled(colour, n.num(n.step(mid, .35, .7), .88, 1.08))
        pale = tuple(min(1, .16 + .72 * q) for q in kit.lin(p["col"])) + (1,)
        colour = n.mix(n.mul(up, n.step(big, .35, .65), p.get("fade", 0) * .42), colour, pale)   # the sun has been on it
        normal = n.bump(n.noise(.0022 if kind == "plastic" else .004, 2), .0004 if kind == "plastic" else .00016)
        rough = n.add(p["rough"] - .07, n.mul(mid, .16))
        for d in DECALS.get(m.name, []):
            colour = _mark(n, d, colour)
        edge = n.edge(.010)
    if kind == "paint":
        # Chips: at the edges, a few in the flats, and scratches. Round them the primer shows, in the middle bare steel that has rusted.
        ragged = n.add(n.mul(n.noise(.028, 9, rough=.72), .7), n.mul(n.noise(.007, 5), .3))
        at_edge = n.mul(edge, n.step(big, .25, .6, .55, 1.0))
        place = n.max(n.mul(at_edge, .27), n.mul(n.step(n.noise(.16, 3), .47, .68), (.08 + .13 * rust) * p["patches"]), n.mul(n.step(cave, .3, .9), .10 * rust))
        low = n.mul(n.inv(n.step(height, .0, .16)), .13 * (.4 + rust))
        worn = n.add(ragged, n.add(place, low))
        t = .78 - .17 * wear
        primer, bare = n.step(worn, t, t + .012), n.step(worn, t + .035, t + .06)
        scr = n.mul(n.step(n.noise(.05, 2, (.05, 1, 1)), .705, .72), n.step(big, .5, .62), wear)
        rusty = n.noise(.02, 8, rough=.7)
        orange, dark, bright = "#4E2A0E", "#20150D", "#666766"
        ruston = n.mix(n.step(rusty, .35, .68), dark, orange)
        steel = n.mix(n.step(n.noise(.05, 5), .62 - .35 * rust, .70 - .35 * rust), bright, ruston)
        colour = n.mix(primer, colour, p["primer"])
        colour = n.mix(n.mul(scr, .8), colour, "#8B8982")
        colour = n.mix(bare, colour, steel)
        # Rust that has run down the paint below and round the chips.
        run = n.mul(n.step(n.noise(.022, 5, (1, 1, .06)), .52, .74), n.step(n.noise(.22, 3), .46, .66), side)
        halo = n.mul(n.step(worn, t - .11, t + .02), n.inv(primer))
        stain = n.mul(n.max(n.mul(run, .75), n.mul(halo, .6), n.mul(cave, n.step(mid, .4, .65), .7)), rust)
        colour = n.mix(n.mul(stain, .85), colour, "#33200E")
        grime = n.mul(n.step(n.noise(.045, 7, (1, 1, .12)), .54, .78), n.step(n.noise(.3, 3), .40, .62), side)   # black where water runs for years
        colour = n.mix(n.mul(grime, .5 * p.get("dirt", .5) + .2), colour, "#17150F")
        rough = n.num(primer, rough, .8)
        rough = n.num(bare, rough, n.num(n.step(rusty, .3, .6), .5, .93))
        rough = n.num(stain, rough, .82)
        metal = n.mul(bare, n.inv(n.step(n.noise(.05, 5), .55 - .35 * rust, .66 - .35 * rust)), .85)
        h = n.add(n.mul(n.inv(primer), .6), n.mul(bare, rusty, .7))
        normal = n.bump(h, .0009, 1.0, normal)
    elif kind == "plastic":
        scuff = n.mul(edge, n.step(n.noise(.02, 8, (1, 1, 1), .72), .62 - .22 * wear, .72 - .2 * wear))
        scr = n.mul(n.max(n.step(n.noise(.05, 2, (.05, 1, 1)), .69, .72), n.step(n.noise(.06, 2, (1, .7, .05)), .70, .73)), n.step(big, .44, .6), wear)
        colour = n.mix(n.max(n.mul(scuff, .75), n.mul(scr, .55)), colour, p.get("under", "#8C8D88"))
        rough = n.num(n.max(scuff, scr), rough, .85)
        normal = n.bump(n.inv(n.max(scuff, scr)), .0004, .7, normal)
    elif kind == "bare":
        rusty = n.noise(.018, 8, rough=.72)
        cover = n.step(n.add(n.noise(.07, 7, rough=.68), n.mul(cave, .22)), .80 - .52 * rust, .90 - .5 * rust)
        colour = n.scaled(colour, n.num(n.step(mid, .3, .7), .78, 1.1))
        if m.name == "zinc":
            colour = n.scaled(colour, n.num(n.cells(.02, out="Distance"), .85, 1.12))
        colour = n.mix(cover, colour, n.mix(n.step(rusty, .35, .68), "#24170F", "#4E2B10"))
        rough = n.num(cover, n.add(p["rough"] - .08, n.mul(fine, .2)), .92)
        metal = n.num(cover, .95, .05)
        normal = n.bump(n.mul(rusty, n.num(cover, .12, 1.0)), .0008)
    elif kind == "wood":
        at = n.attr("grain")                                             # x along the board, its own place for every board
        tone = n.attr("board")                                           # x: a number of the board's own, 0..1
        ts = n.new("SeparateXYZ")
        n.link(tone, ts.inputs[0])
        own = ts.outputs[0]
        rings = n.noise(.017, 5, (.045, 1, 1), .6, at, .7)
        fibre = n.noise(.0035, 4, (.03, 1, 1), .7, at)
        late = n.step(rings, .42, .62)
        crack = n.step(n.noise(.02, 3, (.028, 1, 1), .5, at, .25), .672, .70)
        colour = n.scaled(colour, n.num(own, .50, 1.22))
        colour = n.scaled(colour, n.num(late, 1.14, .62))
        colour = n.scaled(colour, n.num(fibre, .66, 1.26))
        knot = n.cells(.34, at, (.55, 1.5, 1.5))
        eye = n.inv(n.step(knot, .035, .062))
        colour = n.mix(n.mul(eye, .85), colour, "#35231A")
        colour = n.mix(n.mul(n.inv(n.step(knot, .055, .16)), .30), colour, "#4A3122")
        grey = n.mul(n.max(up, .45), n.step(n.add(n.mul(big, .7), n.mul(own, .35)), .32, .74), p["grey"])
        colour = n.mix(grey, colour, n.scaled("#77736A", n.num(fibre, .55, 1.25)))
        wetfoot = n.mul(n.inv(n.step(n.add(height, n.mul(n.noise(.08, 5), .22)), .14, .44)), .78)
        ringed = n.mul(n.step(n.noise(.19, 5, rough=.55, warp=.8), .54, .60), .42)
        colour = n.mix(n.mul(n.max(wetfoot, ringed), p.get("stain", 1.0)), colour, n.scaled("#332A22", n.num(fibre, .7, 1.2)))
        es = n.new("SeparateXYZ")
        n.link(n.attr("ends"), es.inputs[0])                             # end grain drinks and goes dark
        colour = n.mix(n.mul(es.outputs[0], .5), colour, "#3B3027")
        for d in DECALS.get(m.name, []):
            colour = _mark(n, d, colour, fibre)
        edge = n.edge(.008)
        frayed = n.mul(edge, n.step(n.noise(.03, 7, (.3, 1, 1), .7, at), .5, .62), wear)
        colour = n.mix(n.mul(frayed, .7), colour, "#A08763")
        colour = n.mix(n.mul(crack, .9), colour, "#1D1612")
        soft = 0 if p["even"] else 1                                     # varnish shines the same over all of the grain
        rough = n.num(late, p["rough"] + .05 * soft, p["rough"] - .08 * soft)
        h = n.add(n.mul(fibre, .35), n.add(n.mul(late, .45), n.mul(n.inv(crack), 1.0)))
        normal = n.bump(h, .0022, p["bump"])
    else:
        colour = n.scaled(colour, n.num(n.step(mid, .3, .7), .82, 1.1))
        for d in DECALS.get(m.name, []):
            colour = _mark(n, d, colour)
        normal = n.bump(n.noise(p.get("grain", .002), 3), p.get("grain", .002) * .5, p.get("bump", .25))
        rough = n.add(p["rough"] - .05, n.mul(mid, .1))

    # Dirt over it all: in the corners, on what faces up, splashed up from the ground, and run down the sides.
    d = p.get("dirt", 0)
    splash = n.mul(n.inv(n.step(height, .02, .34)), n.step(n.noise(.05, 8, rough=.7), .36, .62), .8)
    lies = n.mul(up, n.step(n.noise(.14, 7), .38, .70), .55)
    ran = n.mul(side, n.step(n.noise(.03, 5, (1, 1, .05)), .55, .8), .4)
    f = n.mul(n.max(n.mul(cave, .85), splash, lies, ran), d)
    colour = n.mix(f, colour, n.mix(n.step(mid, .4, .6), "#3E372D", "#6A6050"))
    rough = n.num(f, rough, .93)
    metal = n.mul(metal, n.inv(f)) if not isinstance(metal, float) else metal
    n.put(b.inputs["Base Color"], colour)
    n.put(b.inputs["Roughness"], rough)
    n.put(b.inputs["Metallic"], metal)
    if normal is not None:
        n.link(normal, b.inputs["Normal"])


def _mark(n, d, colour, grain=None):
    """A stencilled mark, projected along its normal onto what lies within 3 cm of it."""
    right = d["up"].cross(d["n"]).normalized()
    rel = n.new("VectorMath")
    rel.operation = "SUBTRACT"
    n.link(n.pos, rel.inputs[0])
    rel.inputs[1].default_value = d["at"]

    def dot(v, of=None):
        q = n.new("VectorMath")
        q.operation = "DOT_PRODUCT"
        n.link(of or rel.outputs[0], q.inputs[0])
        q.inputs[1].default_value = v
        return q.outputs["Value"]
    uv = n.new("CombineXYZ")
    n.link(n.add(n.m("DIVIDE", dot(right), d["size"][0]), .5), uv.inputs[0])
    n.link(n.add(n.m("DIVIDE", dot(d["up"]), d["size"][1]), .5), uv.inputs[1])
    t = n.new("TexImage")
    t.image, t.extension = d["img"], "CLIP"
    n.link(uv.outputs[0], t.inputs[0])
    near = n.m("LESS_THAN", n.m("ABSOLUTE", dot(d["n"])), .03)
    faces = n.m("GREATER_THAN", dot(d["n"], n.geo.outputs["Normal"]), .7)
    w = d["worn"]
    holds = n.step(n.add(n.mul(n.noise(.02, 8, rough=.72), .75), n.mul(grain if grain is not None else n.noise(.005, 4), .25)), .30 + .22 * w, .38 + .24 * w)
    return n.mix(n.mul(t.outputs[0], near, faces, holds, .9), colour, d["col"])


# ------------------------------------------------------------------------------------------------ solids
def begin(seed=1):
    kit.reset()
    S.seed = seed
    S.rng = random.Random(seed)
    DECALS.clear()
    DRIPS.clear()


def last():
    return S.parts[S.current]["objs"][-1]


def shell(lo, hi, t, material, open="+z", bevel=.004):
    """A box of sheet or plate with walls t thick and one side open."""
    lo, hi = Vector(lo), Vector(hi)
    a = box(hi - lo, (lo + hi) / 2, material, bevel=0)
    il, ih = lo + V(t, t, t), hi - V(t, t, t)
    i = "xyz".index(open[1])
    if open[0] == "+":
        ih[i] = hi[i] + .05
    else:
        il[i] = lo[i] - .05
    b = box(ih - il, (il + ih) / 2, material, bevel=0)
    return cut(a, b, bevel=bevel)


def plate(w, h, t, at, material, normal="-y", holes=(), bevel=.002, corner=0.0):
    """A flat plate, its middle at `at`. normal: -y, +y, +z, +x, -x. holes: (u, v, w, h) from its middle."""
    ob = _slab(w, h, t, corner, material)
    cutters = [box((hw, t * 4, hh), (u, 0, v), material, bevel=0) for u, v, hw, hh in holes]
    if cutters:
        cut(ob, *cutters, bevel=0)
    turn = {"-y": Matrix(), "+y": Matrix.Rotation(math.pi, 4, "Z"), "+x": Matrix.Rotation(math.pi / 2, 4, "Z"), "-x": Matrix.Rotation(-math.pi / 2, 4, "Z"),
            "+z": Matrix.Rotation(-math.pi / 2, 4, "X")}[normal]
    ob.data.transform(Matrix.Translation(at) @ turn)
    return finish(ob, bevel) if bevel else ob


def _slab(w, h, t, r, material):
    if r <= 0:
        return box((w, t, h), (0, 0, 0), material, bevel=0)
    pts = []
    for cx, cz, a0 in ((1, 1, 0), (-1, 1, 90), (-1, -1, 180), (1, -1, 270)):
        for k in range(5):
            a = math.radians(a0 + 22.5 * k)
            pts.append((cx * (w / 2 - r) + r * math.cos(a), cz * (h / 2 - r) + r * math.sin(a)))
    return kit.prism(pts, t, material, axis="y", bevel=0)


def board(size, at, material, along="x", turn=0.0, jitter=.0015, bevel=.0025):
    """A plank with its own grain, a little off true and with corners knocked about. turn: degrees in its own plane."""
    r = S.rng
    i = "xyz".index(along)
    L, (a, b) = size[i], [size[k] for k in range(3) if k != i]
    bm = bmesh.new()
    bmesh.ops.create_cube(bm, size=1)
    bmesh.ops.scale(bm, vec=(L, a, b), verts=bm.verts)
    cuts = max(1, int(L / .11))
    bmesh.ops.subdivide_edges(bm, edges=[e for e in bm.edges if abs(e.verts[0].co.x - e.verts[1].co.x) > .5 * L], cuts=cuts)
    bow, cup = r.uniform(-1, 1) * jitter * 1.4, r.uniform(-1, 1) * jitter
    for v in bm.verts:
        q = v.co.x / L * 2
        n = mnoise.noise_vector(v.co * 7 + V(S.seed, len(S.parts[S.current]["objs"]) * 3.1, 0))
        v.co += V(0, n.y * jitter * .8, n.z * jitter * .8 + bow * (1 - q * q))
        if abs(q) > .99:
            v.co.x += n.x * jitter * 2.0
    bm.faces.ensure_lookup_table()
    m = {"x": Matrix(((1, 0, 0), (0, 1, 0), (0, 0, 1))), "y": Matrix(((0, 1, 0), (1, 0, 0), (0, 0, 1))), "z": Matrix(((0, 1, 0), (0, 0, 1), (1, 0, 0)))}[along].to_4x4()
    thin = min(range(3), key=lambda k: size[k])
    bmesh.ops.transform(bm, matrix=Matrix.Translation(at) @ Matrix.Rotation(math.radians(turn), 4, "xyz"[thin].upper()) @ m, verts=bm.verts)
    ob = kit._finish(bm, material)
    ob["grain"] = [*m.transposed().to_3x3().col[0], 0]
    ob["axis"] = i
    ob["own"] = (len(S.parts[S.current]["objs"]) * .618 + S.seed * .37) % 1    # no two alike side by side
    ob["shift"] = [r.uniform(0, 9) for _ in range(3)]
    return finish(ob, bevel, seg=2)


def drip(at, normal, r, on):
    """Iron at this place has stained what is round and below it. Drawn into the picture by bake.py."""
    if on:
        DRIPS.append((Vector(at), Vector(normal).normalized(), r, on))


def nail(at, normal, r=.0045, material="iron", stains="wood"):
    drip(at, normal, r, stains)
    disc(Vector(at) + Vector(normal) * .0006, normal, r, .0024, material, seg=10, bevel=0)


def bolt(at, normal, r=.009, material="zinc", stains="paint"):
    drip(at, normal, r, stains)
    R.hexbolt(at, normal, r=r, material=material)


def rivet(at, normal, r=.005, material="zinc", stains="paint"):
    drip(at, normal, r, stains)
    a = Vector(normal).normalized()
    lathe([(r, 0), (r * .92, r * .35), (r * .55, r * .62), (0, r * .7)], at, a, material, seg=12, angle=80)


def dent(ob, at, r, depth, normal):
    """Pushes in what lies within r of a point. The mesh needs vertices there: see grid()."""
    at, normal = Vector(at), Vector(normal).normalized()
    for v in ob.data.vertices:
        d = (v.co - at).length / r
        if d < 1:
            v.co -= normal * depth * (1 - d * d) ** 2
    ob.data.update()


def grid(ob, size=.05):
    """More vertices, so that dents have something to bend."""
    bm = bmesh.new()
    bm.from_mesh(ob.data)
    for axis in range(3):
        n = V(*(1.0 if k == axis else 0.0 for k in range(3)))
        lo, hi = min(v.co[axis] for v in bm.verts), max(v.co[axis] for v in bm.verts)
        k = int((hi - lo) / size)
        for i in range(1, k + 1):
            bmesh.ops.bisect_plane(bm, geom=bm.verts[:] + bm.edges[:] + bm.faces[:], plane_co=n * (lo + (hi - lo) * i / (k + 1)), plane_no=n)
    bm.to_mesh(ob.data)
    bm.free()
    return ob


def buckle(ob, amount=.0015, size=.25):
    """Sheet that is no longer quite flat. Needs grid() too."""
    for v in ob.data.vertices:
        v.co += v.normal * mnoise.noise(v.co / size + V(S.seed * 3.3, 0, 0)) * amount * 2
    ob.data.update()


def louvre(at, w, material, normal="-y", h=.022, out=.009):
    """One pressed slot of a vent, its opening downwards."""
    t = .0016
    prof = [(0, h / 2), (-out * .55, h * .22), (-out, -h * .28), (-out, -h / 2), (-out + t, -h / 2), (-out + t, -h * .26), (-out * .55 + t, h * .2), (0, h / 2 - t)]
    ob = kit.prism(prof, w, material, axis="x", bevel=0)
    back = kit.box((w * .96, .001, h * .5), (0, -.0008, -h * .22), "slot", bevel=0)
    for o in (ob, back):
        turn = {"-y": 0, "+x": math.pi / 2, "-x": -math.pi / 2}[normal]
        o.data.transform(Matrix.Translation(at) @ Matrix.Rotation(turn, 4, "Z"))


LIB["print"] = dict(kind="soft", col="#2A2824", rough=.9, dirt=.1)
LIB["slot"] = dict(kind="soft", col="#070707", rough=1.0, dirt=0)


def seal(at, on=None, normal=(0, -1, 0), turn=8, loop=None):
    """The pale tag on its wire: on every container nobody has opened yet. `at`: where the wire goes through."""
    here = S.current
    part("seal_on_" + on if on else "seal")
    at, n = Vector(at), Vector(normal).normalized()
    side = V(0, 0, 1).cross(n).normalized()
    m = Matrix((side, -n, V(0, 0, 1))).transposed().to_4x4()
    m.translation = at
    tilt = m @ Matrix.Rotation(math.radians(turn), 4, "Y")
    r = random.Random(S.seed * 13 + 5)                                   # each kind's tag has been through something else
    w, h = .040 * r.uniform(.92, 1.15), .076 * r.uniform(.92, 1.2)
    lost = r.choice((.004, .010, .018))                                  # a corner of it
    cols, rows, curl = 6, 10, r.uniform(-.006, .008)
    bm = bmesh.new()
    skin = []
    for side_of in (0, 1):
        g_ = {}
        for j in range(rows + 1):
            v = j / rows                                                 # 0 at the top
            z = -.016 - h * v
            half = w / 2 - max(0, .012 - h * v) * .85
            for i in range(cols + 1):
                u = i / cols * 2 - 1
                x = u * half
                zz = z + max(0, lost - (w / 2 - x) - (h - h * v)) * .7
                y = -.006 - curl * v * v - .0025 * u * u * v + .0012 * mnoise.noise(V(x * 60, z * 60, S.seed)) + side_of * .0009
                g_[i, j] = bm.verts.new((x, y, zz))
        for j in range(rows):
            for i in range(cols):
                f = (g_[i, j], g_[i, j + 1], g_[i + 1, j + 1], g_[i + 1, j])
                bm.faces.new(f if not side_of else f[::-1])
        skin.append(g_)
    rim = [(i, 0) for i in range(cols)] + [(cols, j) for j in range(rows)] + [(i, rows) for i in range(cols, 0, -1)] + [(0, j) for j in range(rows, 0, -1)]
    for p, q in zip(rim, rim[1:] + rim[:1]):
        bm.faces.new((skin[0][p], skin[0][q], skin[1][q], skin[1][p]))
    bmesh.ops.recalc_face_normals(bm, faces=bm.faces)
    ob = kit._finish(bm, "tag", angle=50)
    ob.data.transform(tilt)
    for c, k in ((-.40, .7), (-.52, .45), (-.80, .7)):                    # a stamped number would be read: these are only bars
        at_z = -.016 + h * c
        b = kit.box((w * k, .0007, .0035), (-w * (.72 - k) / 2, -.0072 - curl * c * c, at_z), "print", bevel=0)
        b.data.transform(tilt)
    torus(tilt @ V(0, -.0068, -.024), tilt.to_3x3() @ V(0, 1, 0), .0042, .0012, "zinc", seg=14, rseg=6)
    eye = [tilt @ V(0, -.006, -.024)]
    path = loop or [m @ V(-.006, -.002, -.004), m @ V(-.004, .004, .004), m @ V(.005, .003, .003)]
    cable([eye[0], *path, eye[0] + V(.001, 0, .001)], .0011, "zinc", res=4)
    part(here) if here in S.parts else None


# ------------------------------------------------------------------------------------------------ one mesh, one picture set
def dress_mesh(ob):
    """Where every point is with everything shut, and the grain of the boards."""
    me = ob.data
    n = len(me.vertices)
    co = np.empty(n * 3, np.float32)
    me.vertices.foreach_get("co", co)
    me.attributes.new("rest", "FLOAT_VECTOR", "POINT").data.foreach_set("vector", co)
    co = co.reshape(-1, 3)
    grain, tone, ends = np.zeros((n, 3), np.float32), np.zeros((n, 3), np.float32), np.zeros((len(me.polygons), 3), np.float32)
    if "axis" in ob:
        i = ob["axis"]
        order = [i] + [k for k in range(3) if k != i]
        grain = co[:, order] + np.array(ob["shift"], np.float32)
        tone[:, 0] = ob["own"]
        no = np.empty(len(me.polygons) * 3, np.float32)
        me.polygons.foreach_get("normal", no)
        ends[:, 0] = np.abs(no.reshape(-1, 3)[:, i]) > .8
    me.attributes.new("grain", "FLOAT_VECTOR", "POINT").data.foreach_set("vector", grain.astype(np.float32).ravel())
    me.attributes.new("board", "FLOAT_VECTOR", "POINT").data.foreach_set("vector", tone.ravel())
    me.attributes.new("ends", "FLOAT_VECTOR", "FACE").data.foreach_set("vector", ends.ravel())


def smooth(t):
    t = min(1.0, max(0.0, t))
    return t * t * (3 - 2 * t)


def poses(kind, t):
    """Blender matrices of the moving parts when the whole is `t` open, as Opening::pose does it (without its bounce)."""
    parts, out = KINDS[kind]["opening"]["parts"], {}
    for p in parts:
        a, b = p.get("when", [0, 1])
        s = smooth((t - a) / (b - a))
        h = g(*p.get("hinge", [0, 0, 0]))
        m = Matrix.Translation(h + g(*p.get("slide", [0, 0, 0])) * s) @ Matrix.Rotation(math.radians(p.get("degrees", 0)) * s, 4, _axis(p.get("axis", [1, 0, 0]))) @ Matrix.Translation(-h)
        also = p.get("also", {"slide": [0, 0, 0], "when": [0, 1]})
        a, b = also["when"]
        m = Matrix.Translation(g(*also["slide"]) * smooth((t - a) / (b - a))) @ m
        on = p.get("on", -1)
        out[p["node"]] = (out[parts[on]["node"]] if on >= 0 else Matrix()) @ m
    return out


def _axis(a):
    return g(*a).normalized()                                             # a turn keeps its hand: both spaces are right-handed


def pose_of(name, at):
    return at.get(name[8:] if name.startswith("seal_on_") else name, Matrix())


def check(kind):
    """Is every part there, does it keep to its size, and is there something to hold where the hands go?"""
    k, ok = KINDS[kind], True
    names = {p["node"] for p in k["opening"]["parts"]}
    have = {n for n, p in S.parts.items() if p["objs"]}
    for n in names - have:
        print(f"  !! no part {n}")
        ok = False
    lo, hi = Vector((9, 9, 9)), Vector((-9, -9, -9))
    for n, p in S.parts.items():
        for o in p["objs"]:
            for v in o.data.vertices:
                for i in range(3):
                    lo[i], hi[i] = min(lo[i], v.co[i]), max(hi[i], v.co[i])
    w, h, d = k["size"]
    foot = k.get("mount", 0)
    print(f"  {kind}: x {lo.x:.3f}..{hi.x:.3f} (+-{w / 2}), depth {lo.y:.3f}..{hi.y:.3f} (+-{d / 2}), z {lo.z:.3f}..{hi.z:.3f} ({foot}..{foot + h:.2f})")
    for i, q in enumerate(k["opening"]["grips"]):
        on = q.get("on", 0)
        node = k["opening"]["parts"][on]["node"] if on >= 0 else "body"
        at, best = g(*q["at"]), 9.0
        for o in S.parts.get(node, {"objs": []})["objs"]:
            hit, p, *_ = o.closest_point_on_mesh(at)
            best = min(best, (p - at).length)
        print(f"  grip {i} on {node}: {best * 100:.1f} cm from it")
        ok &= best < .035
    print("  " + ("fits" if ok else "DOES NOT FIT"), flush=True)
    return ok


def triangles():
    return sum(sum(len(f.vertices) - 2 for f in o.data.polygons) for p in S.parts.values() for o in p["objs"])


# ------------------------------------------------------------------------------------------------ quick looks
def look(kind, path, shots, size=(720, 560), samples=10, ground=True):
    """shots: (open 0..1, eye (right, back, up) in metres from the middle of the foot, look at, lens). One picture side by side."""
    from PIL import Image
    for p in S.parts.values():
        for o in p["objs"]:
            if "rest" not in o.data.attributes:
                dress_mesh(o)
    for m in D.materials:
        if m.name in LIB:
            surface(m)
    R.LIB["_stone"] = dict(col="#6B655A")
    R._stage(1.0, Vector((0, 0, 0)), False)
    C.scene.view_settings.exposure = -.1
    if KINDS[kind].get("mount") or not ground:
        wall = D.meshes.new("wall")
        y = KINDS[kind]["size"][2] / 2
        wall.from_pydata([(-6, y, 0), (6, y, 0), (6, y, 4), (-6, y, 4)], [], [(0, 1, 2, 3)])
        m = D.materials.new("wall")
        m.use_nodes = True
        m.node_tree.nodes["Principled BSDF"].inputs["Base Color"].default_value = (.30, .29, .27, 1)
        wall.materials.append(m)
        C.scene.collection.objects.link(D.objects.new("wall", wall))
    cam = D.cameras.new("c")
    co = D.objects.new("c", cam)
    C.scene.collection.objects.link(co)
    sc = C.scene
    sc.camera = co
    kit._cycles(samples)
    sc.cycles.use_denoising = True
    sc.cycles.max_bounces = 4
    sc.render.resolution_x, sc.render.resolution_y = size
    pics = []
    for i, (t, eye, at, lens) in enumerate(shots):
        now = poses(kind, t)
        for n, p in S.parts.items():
            for o in p["objs"]:
                o.matrix_world = pose_of(n, now)
                o.hide_render = n.startswith("seal") and t > .15
        eye, at = Vector(eye), Vector(at)
        co.location = eye
        co.rotation_euler = (at - eye).to_track_quat("-Z", "Y").to_euler()
        cam.lens = lens
        cam.clip_start = .02
        sc.render.filepath = f"{path}.{i}.png"
        bpy.ops.render.render(write_still=True)
        pics.append(Image.open(sc.render.filepath).convert("RGB"))
        os.remove(sc.render.filepath)
    cols = 2 if len(pics) > 1 else 1
    rows = (len(pics) + cols - 1) // cols
    sheet = Image.new("RGB", (size[0] * cols, size[1] * rows))
    for i, im in enumerate(pics):
        sheet.paste(im, (i % cols * size[0], i // cols * size[1]))
    sheet.save(path, quality=92)
    print("looked:", path, flush=True)

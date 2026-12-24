#!/usr/bin/env python3
"""Turns the drawn guns and their parts into the models the game loads: assets/models/stage-03/<gun>.glb and
assets/models/gun-parts/<part>.glb.

    pip install bpy pillow numpy scipy xatlas
    python3 tools/guns/export_guns.py gaff,sprat [--size 2048] [--samples 12] [--out DIR]
    python3 tools/guns/export_guns.py --parts halyard_barrel_long,bodkin [--out DIR]

guns_c.py draws each gun in the game's metres (Blender's -y is the muzzle end, z is up), every piece the game
moves or swaps as a part of its own. It is drawn twice: dense, as in the pictures of the design, and light (light.py),
which is what the game gets. Faces of the light one that nobody can ever see go, the rest is unwrapped into one picture
set (colour; occlusion, roughness and metal; normals), and every solid is painted from its own dense one. The file gets
the joints the game asks for: where the hands go, the muzzle, what moves and the slots of the parts.
A gun with a file of its name is drawn with it at once (Art::load); without one it borrows a neighbour's.
"""
import io
import json
import math
import os
import struct
import sys
import time

import bpy  # first: the next two come with it
import numpy as np
from mathutils import Matrix, Vector
from mathutils.bvhtree import BVHTree
from PIL import Image

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import guns_c as G  # noqa: E402
import kit  # noqa: E402
import light as L  # noqa: E402
import real as R  # noqa: E402

GAME = os.path.normpath(os.path.join(os.path.dirname(os.path.abspath(__file__)), "../.."))
arg = lambda n, d: sys.argv[sys.argv.index(n) + 1] if n in sys.argv else d  # noqa: E731
C, D = bpy.context, bpy.data

# Where the front hand's palm goes, (y, z). The trigger hand is the same on every gun of a kind.
SUPPORT = {"halyard": (-.204, -.023), "scupper": (-.290, -.044), "gaff": (-.170, -.010), "longshore": (-.205, -.014), "keelson": (-.232, -.024), "donkey": (-.218, -.070),
           "windlass": (-.290, -.070), "bollard": (-.262, -.048), "sprat": (-.180, -.040)}
GRIP, PISTOL_GRIP = (.151, -.087), (.013, -.061)
EYE = {"halyard": (.206, .162), "scupper": (.035, .171), "gaff": (.128, .156), "longshore": (.206, .188), "keelson": (.153, .164), "donkey": (.100, .171), "windlass": (.035, .171), "bollard": (.042, .1345)}
# What the free hand takes in a reload, (y, z): PlayerModel reckons the palm from here.
MAGAZINE = {"halyard": (.226, -.060), "scupper": (-.155, -.060), "gaff": (-.106, -.008), "longshore": (-.112, -.017), "keelson": (.234, -.098), "donkey": (-.127, -.063), "windlass": (-.136, -.140), "bollard": (-.158, -.078),
            "sprat": (.052, -.216), "fid": (.016, -.093), "kedge": (.016, -.091), "bodkin": (.016, -.091)}
# The end of the charging handle, (x, y, z), for the rifles that are cocked by hand.
HANDLE = {"halyard": (.046, -.020, .098), "scupper": (.053, -.028, .098), "gaff": (.040, -.014, .096), "longshore": (.078, .114, .087), "keelson": (.054, -.020, .106), "donkey": (.062, .040, .100), "windlass": (.058, -.028, .098), "bollard": (.055, .092, .096)}
# The game's light is softer than the sheet's: its shells are a little brighter and warmer, so they match the first guns.
SHELL = {"shell": "#CBC8BC", "shell2": "#BAB7AA"}
LAMPS = {"led_green", "led_amber", "led_red", "led_white"}
BORE = {"fid": .044, "kedge": .0425, "sprat": .040}
START = time.time()


def say(*a):
    print(f"[{time.time() - START:4.0f}s]", *a, flush=True)


# ------------------------------------------------------------------------------------------------ solids as arrays
class Solid:
    """One solid of a piece: triangles with a place and a normal for every corner."""

    def __init__(self, ob, piece):
        self.piece, self.made, self.material = piece, ob["made"], ob.data.materials[0].name
        L.outward(ob)
        L.straighten(ob)
        L.triangles(ob)
        me = ob.data
        n = len(me.polygons)
        co, vi, no = np.empty(len(me.vertices) * 3, np.float32), np.empty(n * 3, np.int32), np.empty(n * 9, np.float32)
        me.vertices.foreach_get("co", co)
        me.loops.foreach_get("vertex_index", vi)
        me.corner_normals.foreach_get("vector", no)
        self.at, self.normal = co.reshape(-1, 3)[vi].reshape(n, 3, 3), no.reshape(n, 3, 3)
        cross = np.cross(self.at[:, 1] - self.at[:, 0], self.at[:, 2] - self.at[:, 0])
        self.area = np.linalg.norm(cross, axis=1) / 2
        self.keep(self.area > 1e-11)

    def keep(self, which):
        self.at, self.normal, self.area = self.at[which], self.normal[which], self.area[which]


def draw(build):
    """The solids of a gun: {number: Solid} dense, the light ones as a list, what is painted on which light solid, how far that stands out."""
    R.begin()
    kit.S.parts.clear()
    kit.part("body")
    with L.light():
        build()
    guests, stands = L.leave_to_paint(kit.S.parts)
    order = [n for n, p in kit.S.parts.items() if p["objs"]]
    pivots = {n: tuple(p["pivot"]) for n, p in kit.S.parts.items()}
    drawn = [(o, n) for n in order for o in kit.S.parts[n]["objs"]]
    low = [Solid(o, n) for o, n in drawn]
    for o in list(D.objects):                               # or they would stand in the dense ones' light
        D.objects.remove(o)
    kit.S.parts.clear()
    kit.part("body")
    with L.dense():
        build()
    high = {o["made"]: o for p in kit.S.parts.values() for o in p["objs"]}
    for o in high.values():
        L.outward(o)
        L.mend(o)
        L.straighten(o)
    missing = [s.made for s in low if s.made not in high]
    assert not missing, f"the two runs differ: {missing}"
    return low, high, guests, stands, order, pivots


def ball(n):
    """n directions evenly round the ball."""
    i = np.arange(n) + .5
    z, a = 1 - 2 * i / n, i * 2.399963
    r = np.sqrt(1 - z * z)
    return np.stack([r * np.cos(a), r * np.sin(a), z], 1)


def seen(solids, spots=10, ways=96):
    """For every triangle of these solids, the share of the lines outward from it that reach the open."""
    at = np.concatenate([s.at for s in solids])
    n = len(at)
    tree = BVHTree.FromPolygons(at.reshape(-1, 3).tolist(), np.arange(3 * n).reshape(-1, 3).tolist())
    rng, W = np.random.default_rng(7), ball(ways)
    normal = np.cross(at[:, 1] - at[:, 0], at[:, 2] - at[:, 0])
    normal /= np.maximum(np.linalg.norm(normal, axis=1, keepdims=True), 1e-20)
    mix = np.concatenate([[[1 / 3] * 3], [[.9, .05, .05], [.05, .9, .05], [.05, .05, .9], [.48, .48, .04], [.04, .48, .48], [.48, .04, .48]], rng.dirichlet([1] * 3, 60)])
    area = np.concatenate([s.area for s in solids])
    share = np.zeros(n)
    for t in range(n):
        k = min(len(mix), spots + int(area[t] / 4e-5))
        out = W[W @ normal[t] > .05]
        free = 0
        for q in range(k):
            p = Vector(mix[q] @ at[t] + normal[t] * 1.5e-4)
            for w in out[rng.permutation(len(out))[:10 if free else 40]]:
                free += tree.ray_cast(p, Vector(w))[0] is None
        if not free:          # perhaps only a narrow strip of it shows: a look at every two square millimetres
            for m in rng.dirichlet([1] * 3, min(800, int(area[t] / 2e-6))):
                p = Vector(m @ at[t] + normal[t] * 1.5e-4)
                if any(tree.ray_cast(p, Vector(w))[0] is None for w in out[rng.permutation(len(out))[:12]]):
                    free = 1
                    break
        share[t] = free / (k * 10)
    # A splinter is easily missed, and a crack where it was: it stays when the face it is part of can be seen.
    edge = np.linalg.norm(at - np.roll(at, 1, 1), axis=2).max(1)
    beside, first = {}, 0
    for s in solids:
        for t, corners in enumerate(np.round(s.at * 1e6).astype(int).tolist()):
            for i in range(3):
                beside.setdefault((first, *sorted((tuple(corners[i]), tuple(corners[i - 1])))), []).append(first + t)
        first += len(s.at)
    thin = (share == 0) & (area < edge * 2e-4)
    for _ in range(3):
        for group in beside.values():
            most = max(group, key=lambda t: share[t])
            for t in group:
                if thin[t] and share[t] == 0 and share[most] > 0 and normal[t] @ normal[most] > .9:
                    share[t] = 1e-6
    return np.split(share, np.cumsum([len(s.at) for s in solids])[:-1])


def lift(low):
    """Two solids with faces in the same plane flicker through each other. The smaller one's face comes out a tenth of a millimetre."""
    order = sorted(low, key=lambda s: -s.area.sum())
    at = np.concatenate([s.at for s in order])
    owner = np.concatenate([[i] * len(s.at) for i, s in enumerate(order)])
    normal = np.cross(at[:, 1] - at[:, 0], at[:, 2] - at[:, 0])
    normal /= np.maximum(np.linalg.norm(normal, axis=1, keepdims=True), 1e-20)
    tree = BVHTree.FromPolygons(at.reshape(-1, 3).tolist(), np.arange(3 * len(at)).reshape(-1, 3).tolist())
    mix = np.concatenate([[[1 / 3] * 3], np.random.default_rng(5).dirichlet([1] * 3, 40)])
    level = np.zeros(len(at), int)
    for t in range(len(at)):
        for m in mix[:min(len(mix), 6 + int(order[owner[t]].area[t - np.searchsorted(owner, owner[t])] / 1e-5))]:
            for _, n, k, _ in tree.find_nearest_range(Vector(m @ at[t]), 2e-5):
                if owner[k] < owner[t] and normal[k] @ normal[t] > .99:
                    level[t] = max(level[t], level[k] + 1)
    first = 0
    for s in order:
        mine = slice(first, first + len(s.at))
        first += len(s.at)
        if not level[mine].any():
            continue
        moves = {}
        for t in np.flatnonzero(level[mine]):
            for c in np.round(s.at[t] * 1e6).astype(int).tolist():
                moves.setdefault(tuple(c), {})[tuple(np.round(normal[mine][t], 1))] = normal[mine][t] * level[mine][t] * 1e-4
        for t, corners in enumerate(np.round(s.at * 1e6).astype(int).tolist()):
            for i, c in enumerate(corners):
                if tuple(c) in moves:
                    s.at[t, i] += sum(moves[tuple(c)].values())
    return int((level > 0).sum())


def weld(at, normal):
    """Corners with the same place and normal become one: points, normals and the triangles that use them."""
    rows = np.round(np.concatenate([at.reshape(-1, 3), normal.reshape(-1, 3)], 1), 5)
    _, first, back = np.unique(rows, axis=0, return_index=True, return_inverse=True)
    return at.reshape(-1, 3)[first], normal.reshape(-1, 3)[first], back.reshape(-1, 3)


def unwrap(low, size, gap):
    """Every light solid into one sheet; what is hardly seen gets less room, what is written on more. Sharp edges are seams."""
    import xatlas
    atlas = xatlas.Atlas()
    for s in low:
        p, n, t = weld(s.at, s.normal)
        s.weight = .42 + .58 * min(1, float((s.open * s.area).sum() / s.area.sum()) * 1.6) + (.22 if s.words else 0)
        atlas.add_mesh(p * s.weight, t.astype(np.uint32), n)
    chart, pack = xatlas.ChartOptions(), xatlas.PackOptions()
    chart.max_cost, chart.normal_seam_weight, chart.normal_deviation_weight = 2.5, 1000.0, 2.0
    pack.resolution, pack.padding, pack.bilinear, pack.bruteForce, pack.create_image = size, gap, True, False, False
    area = sum(s.weight ** 2 * s.area.sum() for s in low)
    density = size * (.68 / area) ** .5
    while True:
        pack.texels_per_unit = density
        atlas.generate(chart, pack)
        if atlas.atlas_count == 1 and max(atlas.width, atlas.height) <= size:
            break
        density *= .97
    used = 0
    for i, s in enumerate(low):
        _, index, uv = atlas[i]
        s.uv = (uv * [atlas.width / size, atlas.height / size])[index].astype(np.float32)
        e, f = s.uv[:, 1] - s.uv[:, 0], s.uv[:, 2] - s.uv[:, 0]
        used += np.abs(e[:, 0] * f[:, 1] - e[:, 1] * f[:, 0]).sum() / 2
    say(f"sheet {size}: {used:.0%} used, {density / 1000:.2f} pixels to the millimetre, {atlas.chart_count} patches")


# ------------------------------------------------------------------------------------------------ painting
def mesh(name, at, normal=None, uv=None):
    me = D.meshes.new(name)
    n = len(at)
    me.from_pydata(at.reshape(-1, 3).tolist(), [], np.arange(3 * n).reshape(-1, 3).tolist())
    if uv is not None:
        me.uv_layers.new(name="uv").uv.foreach_set("vector", uv.reshape(-1).astype(np.float32))
    if normal is not None:
        me.polygons.foreach_set("use_smooth", [True] * n)
        me.normals_split_custom_set(normal.reshape(-1, 3).tolist())
    ob = D.objects.new(name, me)
    C.scene.collection.objects.link(ob)
    return ob


def cage(s, stand):
    """How far out of every corner the painter starts to look: past what stands out, but not into the wall across a slot."""
    tree = BVHTree.FromPolygons(s.at.reshape(-1, 3).tolist(), np.arange(3 * len(s.at)).reshape(-1, 3).tolist())
    far = np.full(s.at.shape[:2], max(.0009, stand + .0006), np.float32)
    middle = s.at.mean(1, keepdims=True)
    for t in range(len(s.at)):
        for k in range(3):
            p, n = Vector(s.at[t, k] * .97 + middle[t, 0] * .03), Vector(s.normal[t, k])
            d = tree.ray_cast(p + n * 1e-5, n, .02)[3]
            if d is not None:
                far[t, k] = min(far[t, k], .4 * d)
    return s.at + s.normal * far[..., None]


def apart(low):
    """A place of its own for every solid, so that nothing stands in the way when it is painted."""
    x, row, places = 0.0, 0, []
    for s in low:
        lo, hi = s.at.min((0, 1)), s.at.max((0, 1))
        if x > 3:
            x, row = 0.0, row + 1
        places.append(np.array([x - lo[0], (row % 4) * 1.5, (row // 4) * .6], np.float32))
        x += hi[0] - lo[0] + .08
    return places


def nodes_of(material, scale):
    R._build(material, scale)
    nt = material.node_tree
    shader = next(n for n in nt.nodes if n.type == "BSDF_PRINCIPLED")
    for link in list(shader.inputs["Normal"].links):        # the grain is finer than the picture
        nt.links.remove(link)
    return nt, shader, next(n for n in nt.nodes if n.type == "OUTPUT_MATERIAL")


def target(ob, image):
    m = D.materials.new("target")
    m.use_nodes = True
    t = m.node_tree.nodes.new("ShaderNodeTexImage")
    t.image = image
    m.node_tree.nodes.active = t
    ob.data.materials.clear()
    ob.data.materials.append(m)
    return m


def blank(size, name):
    im = D.images.new(name, size, size, alpha=True, float_buffer=True, is_data=True)
    im.generated_color = (0, 0, 0, 0)
    return im


def pixels(im):
    wide, high = im.size
    a = np.empty(wide * high * 4, np.float32)
    im.pixels.foreach_get(a)
    D.images.remove(im)
    return a.reshape(high, wide, 4)[::-1]


def grow(a, hit):
    """What was not painted takes the colour of the nearest pixel that was, so nothing bleeds in at a distance."""
    from scipy.ndimage import distance_transform_edt
    j = distance_transform_edt(~hit, return_distances=False, return_indices=True)
    return a[j[0], j[1], :3].copy()


def bake(low, high, guests, stands, scale, size, samples):
    """Colour, (occlusion, roughness, metal) and normals of the dense solids on the sheet of the light ones."""
    s = C.scene
    kit._cycles(samples)
    s.cycles.max_bounces = 0
    s.render.bake.margin = 0
    places = apart(low)
    sheet = mesh("light", np.concatenate([q.at + p for q, p in zip(low, places)]), np.concatenate([q.normal for q in low]), np.concatenate([q.uv for q in low]))
    around = mesh("cage", np.concatenate([cage(q, stands.get(q.made, 0)) + p for q, p in zip(low, places)]))
    around.hide_render = True
    objs, used = [], set()
    for q, p in zip(low, places):
        for made in [q.made] + guests.get(q.made, []):
            if made in high and made not in used:
                used.add(made)
                high[made].data.transform(Matrix.Translation(Vector(p)))
                objs.append(high[made])
    for made, o in high.items():
        if made not in used:
            D.objects.remove(o)
    bpy.ops.object.select_all(action="DESELECT")
    for o in objs:
        o.select_set(True)
    C.view_layer.objects.active = objs[0]
    bpy.ops.object.join()
    whole = objs[0]
    kinds = {}
    for m in whole.data.materials:
        if m and m.name not in kinds:
            kinds[m.name] = nodes_of(m, scale)

    def shot(kind, name, res, wire=None):
        im = blank(res, name)
        for nt, shader, out in kinds.values():
            if wire:
                e = nt.nodes.new("ShaderNodeEmission")
                wire(nt, shader, e.inputs[0])
                nt.links.new(e.outputs[0], out.inputs[0])
            else:
                nt.links.new(shader.outputs[0], out.inputs[0])
        target(sheet, im)
        bpy.ops.object.select_all(action="DESELECT")
        whole.select_set(True)
        sheet.select_set(True)
        C.view_layer.objects.active = sheet
        bpy.ops.object.bake(type=kind, use_selected_to_active=True, use_cage=True, cage_object="cage", max_ray_distance=.014)
        return pixels(im)

    def give(nt, shader, socket, to):
        q = shader.inputs[socket]
        if q.links:
            nt.links.new(q.links[0].from_socket, to)
        else:
            to.default_value = tuple(q.default_value) if socket == "Base Color" else q.default_value

    def surface(nt, shader, to):
        ao, three = nt.nodes.new("ShaderNodeAmbientOcclusion"), nt.nodes.new("ShaderNodeCombineColor")
        ao.samples = 4
        ao.inputs["Distance"].default_value = .007
        nt.links.new(ao.outputs["AO"], three.inputs[0])
        give(nt, shader, "Roughness", three.inputs[1])
        give(nt, shader, "Metallic", three.inputs[2])
        nt.links.new(three.outputs[0], to)

    # The baker looks once into each pixel: twice as many each way, or the edges of the words are stairs.
    s.cycles.samples = 1
    colour = shot("EMIT", "colour", 2 * size, lambda nt, shader, to: give(nt, shader, "Base Color", to))
    s.cycles.samples = samples
    four = colour.reshape(size, 2, size, 2, 4)
    held = four[..., 3:] > .5
    colour = np.concatenate([(four[..., :3] * held).sum((1, 3)) / np.maximum(held.sum((1, 3)), 1), held.mean((1, 3))], 2).astype(np.float32)
    hit = colour[:, :, 3] > 0
    say(f"colour, {hit.mean():.0%} of the sheet")
    orm = shot("EMIT", "orm", size, surface)
    s.cycles.samples = max(8, samples)
    bumps = shot("NORMAL", "normal", size)
    bumps[..., :3] = np.where(bumps[..., 2:3] < .5, 1 - bumps[..., :3], bumps[..., :3])          # the back of a face, such as in a screw's hexagon
    say("surface and normals")
    colour, orm, bumps = grow(colour, hit), grow(orm, orm[:, :, 3] > .5), grow(bumps, bumps[:, :, 3] > .5)
    D.objects.remove(whole)
    D.objects.remove(around)
    shade, corner, dusty = shadows(low, sheet, size // 2, samples)
    say("shadows")
    # Dust gathers where the solids meet, which they don't while they are painted apart from each other.
    f = np.clip((1 - corner - .25) / .55, 0, 1)
    f = (f * f * (3 - 2 * f) * .8 * dusty)[..., None]
    colour = colour * (1 - f) + np.array(kit.lin("#6E6250")) * f
    orm[..., 1:] = orm[..., 1:] * (1 - f) + np.array([.92, 0]) * f
    orm[..., 0] = orm[..., 0] * shade
    return colour, orm, bumps


def shadows(low, sheet, size, samples):
    """Occlusion of the light gun put together: wide for the shade, narrow for the dust, and how much dust each surface takes."""
    ob = sheet
    at = np.concatenate([q.at for q in low])
    ob.data.vertices.foreach_set("co", at.reshape(-1))
    ob.data.update()
    im = blank(size, "shadows")
    me = ob.data
    me.materials.clear()
    names = list(dict.fromkeys(q.material for q in low))
    for n in names:
        m = D.materials.new("shade_" + n)
        m.use_nodes = True
        nt = m.node_tree
        nt.nodes.clear()
        out, e, three, t = (nt.nodes.new("ShaderNode" + k) for k in ("OutputMaterial", "Emission", "CombineColor", "TexImage"))
        for i, far in enumerate((.035, .05 * .30)):
            ao = nt.nodes.new("ShaderNodeAmbientOcclusion")
            ao.samples = 8
            ao.inputs["Distance"].default_value = far
            nt.links.new(ao.outputs["AO"], three.inputs[i])
        three.inputs[2].default_value = R.LIB[n].get("dust", 0)
        nt.links.new(three.outputs[0], e.inputs[0])
        nt.links.new(e.outputs[0], out.inputs[0])
        t.image = im
        nt.nodes.active = t
        me.materials.append(m)
    me.polygons.foreach_set("material_index", np.concatenate([np.full(len(q.at), names.index(q.material), np.int32) for q in low]))
    bpy.ops.object.select_all(action="DESELECT")
    ob.select_set(True)
    C.view_layer.objects.active = ob
    C.scene.cycles.samples = max(16, samples)
    bpy.ops.object.bake(type="EMIT", use_selected_to_active=False)
    a = pixels(im)
    a = grow(a, a[:, :, 3] > .5)
    big = [np.asarray(Image.fromarray(a[:, :, i]).resize((2 * size, 2 * size), Image.BICUBIC)).clip(0, 1) for i in range(3)]
    D.objects.remove(ob)
    return big


def srgb(a):
    a = np.clip(a, 0, 1)
    return np.where(a <= .0031308, a * 12.92, 1.055 * np.power(a, 1 / 2.4) - .055)


def picture(a, size=None, quality=91):
    im = Image.fromarray((np.clip(a, 0, 1) * 255 + .5).astype(np.uint8))
    if size and size != im.size[0]:
        im = im.resize((size, size), Image.LANCZOS)
    out = io.BytesIO()
    im.save(out, "JPEG", quality=quality, subsampling=0)
    return out.getvalue()


# ------------------------------------------------------------------------------------------------ the file
game = lambda p: (-p[0], p[2], p[1])  # noqa: E731  Blender's metres to the game's


def joints(name, order, pivots, low):
    pistol = G.GUNS[name][1] in ("pistol", "heavy pistol", "quiet pistol", "machine pistol")
    bore = BORE.get(name, .036 if pistol else .052)
    grip = PISTOL_GRIP if pistol else GRIP
    action = "slide" if "slide" in order else "bolt"
    at = {"receiver": (0, 0, 0), action: pivots[action], "muzzle": (0, low, bore), "grip": (0, *grip),
          "support": (0, *SUPPORT.get(name, grip)), "magazine": (0, *MAGAZINE[name])}
    if name in HANDLE:
        at["handle"] = (-HANDLE[name][0], *HANDLE[name][1:])
    if name in EYE:
        at["eye"] = (0, *EYE[name])
    for slot in ("barrel", "magazine", "sight", "stock"):
        if slot in order:
            at["slot_" + slot] = pivots[slot]
    return at, action


def write(path, name, solids, order, pics, at=None, action=None):
    """at: the joints of a gun; None for a part, which has none."""
    blob, views, accessors = bytearray(), [], []

    def add(a, kind, comp, target=None, bounds=False):
        while len(blob) % 4:
            blob.append(0)
        data = a.tobytes()
        views.append({"buffer": 0, "byteOffset": len(blob), "byteLength": len(data), **({"target": target} if target else {})})
        blob.extend(data)
        acc = {"bufferView": len(views) - 1, "componentType": comp, "count": len(a) if kind != "SCALAR" else a.size, "type": kind}
        if bounds:
            acc["min"], acc["max"] = a.min(0).tolist(), a.max(0).tolist()
        accessors.append(acc)
        return len(accessors) - 1

    nodes, names, skins = [], [], []
    if at:
        # The rig the first guns have: the root lies on its back, the joints in Blender's metres.
        names = ["root"] + list(at)
        nodes = [{"name": "root", "rotation": [-math.sqrt(.5), 0, 0, math.sqrt(.5)], "children": [1]}]
        for n in at:
            x, y, z = at[n]
            nodes.append({"name": n, **({} if n == "receiver" else {"translation": [-x, -y, z]})})
        nodes[1]["children"] = list(range(2, len(nodes)))
        inverse = []
        for n in names:
            turn = np.array([[1, 0, 0, 0], [0, 0, 1, 0], [0, -1, 0, 0], [0, 0, 0, 1]], np.float32)      # root's -90 degrees
            turn[:3, 3] = game(at[n]) if n != "root" else (0, 0, 0)
            inverse.append(np.linalg.inv(turn).T.astype(np.float32))                                    # column by column
        skins = [{"inverseBindMatrices": add(np.stack(inverse).reshape(-1, 16), "MAT4", 5126), "joints": list(range(len(names))), "name": name}]

    meshes, total, glows = [], 0, False
    for p in order:
        prims = []
        for glow in (False, True):
            pick = [s for s in solids if s.piece == p and (s.material in LAMPS) == glow and len(s.at)]
            if not pick:
                continue
            glows |= glow
            rows = np.concatenate([np.concatenate([s.at, s.normal, s.uv], 2).reshape(-1, 8) for s in pick]).astype(np.float32)
            rows, back = np.unique(np.round(rows, 6), axis=0, return_inverse=True)
            pos, nor = np.stack([-rows[:, 0], rows[:, 2], rows[:, 1]], 1), np.stack([-rows[:, 3], rows[:, 5], rows[:, 4]], 1)
            nor /= np.maximum(np.linalg.norm(nor, axis=1, keepdims=True), 1e-6)
            tex = np.stack([rows[:, 6], 1 - rows[:, 7]], 1)
            n = len(rows)
            attributes = {"POSITION": add(pos.astype(np.float32), "VEC3", 5126, 34962, True), "NORMAL": add(nor.astype(np.float32), "VEC3", 5126, 34962), "TEXCOORD_0": add(tex.astype(np.float32), "VEC2", 5126, 34962)}
            if at:
                weights, js = np.zeros((n, 4), np.float32), np.zeros((n, 4), np.uint8)
                weights[:, 0], js[:, 0] = 1, names.index({"bolt": action, "slide": action, "magazine": "magazine"}.get(p, "receiver"))
                attributes |= {"JOINTS_0": add(js, "VEC4", 5121, 34962), "WEIGHTS_0": add(weights, "VEC4", 5126, 34962)}
            prims.append({"attributes": attributes, "indices": add(back.reshape(-1).astype(np.uint32), "SCALAR", 5125, 34963), "material": 1 if glow else 0})
            total += len(back.reshape(-1)) // 3
        if prims:
            meshes.append({"name": p, "primitives": prims})
            nodes.append({"name": p, "mesh": len(meshes) - 1, **({"skin": 0} if at else {})})
    if at:
        nodes.append({"name": name.capitalize() + " Rig", "children": [0] + list(range(len(names), len(names) + len(meshes)))})
    top = [len(nodes) - 1] if at else list(range(len(nodes)))

    images = []
    size = len(pics[0])
    for data in (picture(srgb(pics[0])), picture(pics[1], size // 2), picture(pics[2], quality=93)):
        while len(blob) % 4:
            blob.append(0)
        views.append({"buffer": 0, "byteOffset": len(blob), "byteLength": len(data)})
        blob.extend(data)
        images.append({"bufferView": len(views) - 1, "mimeType": "image/jpeg"})
    while len(blob) % 4:
        blob.append(0)
    materials = [{"name": "Gun", "pbrMetallicRoughness": {"baseColorTexture": {"index": 0}, "metallicRoughnessTexture": {"index": 1}, "metallicFactor": 1, "roughnessFactor": 1},
                  "occlusionTexture": {"index": 1}, "normalTexture": {"index": 2}}]
    if glows:
        materials.append({"name": "Lamp", "pbrMetallicRoughness": {"baseColorFactor": [.05, .4, .12, 1], "metallicFactor": 0, "roughnessFactor": .5}, "emissiveFactor": [.06, 1, .20]})
    doc = {"asset": {"version": "2.0", "generator": "WRACKLINE tools/guns/export_guns.py"}, "scene": 0, "scenes": [{"nodes": top}], "nodes": nodes, "meshes": meshes,
           **({"skins": skins} if skins else {}), "accessors": accessors, "bufferViews": views, "buffers": [{"byteLength": len(blob)}],
           "samplers": [{"magFilter": 9729, "minFilter": 9987}], "images": images, "textures": [{"source": i, "sampler": 0} for i in range(3)], "materials": materials}
    text = json.dumps(doc, separators=(",", ":")).encode()
    text += b" " * (-len(text) % 4)
    with open(path, "wb") as f:
        f.write(struct.pack("<4sII", b"glTF", 2, 12 + 8 + len(text) + 8 + len(blob)))
        f.write(struct.pack("<I4s", len(text), b"JSON") + text + struct.pack("<I4s", len(blob), b"BIN\0") + bytes(blob))
    at = np.concatenate([s.at for s in solids]).reshape(-1, 3)
    lo, hi = at.min(0), at.max(0)
    say(f"{name}: {total} triangles, {hi[0] - lo[0]:.3f} x {hi[2] - lo[2]:.3f} x {hi[1] - lo[1]:.3f} m, {os.path.getsize(path) / 1e6:.1f} MB")


def make(build, wear, size, samples):
    low, high, guests, stands, order, pivots = draw(build)
    front = min(v.co.y for o in high.values() for v in o.data.vertices)
    drawn = sum(len(s.at) for s in low)
    flush = lift(low)
    pieces = [[s for s in low if s.piece == p] for p in order]
    for group in pieces:                                    # a piece comes off, so only its own solids can hide a face
        for s, open_ in zip(group, seen(group)):
            s.open = open_[open_ > 0]
            s.keep(open_ > 0)
    low = [s for s in low if len(s.at)]
    for s in low:
        s.words = any(high[g].get("words") for g in guests.get(s.made, []))
    say(f"{sum(len(o.data.polygons) for o in high.values())} faces drawn dense, {drawn} triangles light, {sum(len(s.at) for s in low)} of them can be seen, {len(low)} solids, {flush} triangles lifted")
    unwrap(low, size, 3 if size > 1024 else 2)
    return low, order, pivots, front, bake(low, high, guests, stands, wear, size, samples)


def main():
    samples = int(arg("--samples", 12))
    for m, colour in SHELL.items():
        R.LIB[m]["col"] = colour
    if "--parts" in sys.argv:
        return parts(arg("--parts", "all").split(","), arg("--out", os.path.join(GAME, "assets/models/gun-parts")), int(arg("--size", 0)), samples)
    out = arg("--out", os.path.join(GAME, "assets/models/stage-03"))
    os.makedirs(out, exist_ok=True)
    for name in sys.argv[1].split(","):
        size = int(arg("--size", 1536 if "pistol" in G.GUNS[name][1] and name != "sprat" else 2048))
        L.fine("small" if "pistol" in G.GUNS[name][1] else "long")
        low, order, pivots, front, pics = make(G.GUNS[name][0], G.GUNS[name][4], size, samples)
        at, action = joints(name, order, pivots, front)
        write(os.path.join(out, name + ".glb"), name, low, order, pics, at, action)


# Parts that would get less than .8 pixels to the millimetre out of a sheet of 512.
LARGE = {f"{n}_{t}" for n in ("scupper_barrel_choke", "scupper_stock_heavy") for t in (1, 2, 3)} | {"halyard_barrel_muffled_3", "halyard_barrel_long_3", "halyard_magazine_long_3", "windlass_magazine_large_3"}
MIDDLE = {"donkey_magazine_large_2", "donkey_magazine_large_3", "fid_magazine_ram", "bollard_magazine_crowd", "longshore_barrel_rail", "kedge_barrel_far", "keelson_sight_deep", "windlass_magazine_large_1", "windlass_magazine_large_2", "scupper_stock_heavy_2@tube", "scupper_stock_heavy_3@tube"}      # 640


def parts(wanted, out, size, samples):
    """The parts that can be swapped, each with its origin at its slot. The drawings call tier 2 ..._2, the game leaves the number out."""
    import importlib
    os.makedirs(out, exist_ok=True)
    for f in ("halyard", "halyard_b", "scupper", "scupper_b", "bodkin", "more", "more_b", "special_a", "special_b", "special_c"):
        m = importlib.import_module("parts_" + f)
        for name, build in m.PARTS.items():
            if not any(name.startswith(w) or w == "all" for w in wanted):
                continue
            gun = getattr(m, "OF", {}).get(name) or m.GUN           # parts_more.py draws parts for many guns
            L.fine("small" if "pistol" in G.GUNS[gun][1] else "long")
            low, order, _, _, pics = make(build, G.GUNS[gun][4], size or (768 if name in LARGE else 640 if name in MIDDLE else 512), samples)
            own, _, only = name.partition("@")                      # name@gun: the shape of a part on that gun alone
            own = (own[:-2] if own.endswith("_2") else own) + ("@" + only if only else "")
            write(os.path.join(out, own + ".glb"), own, low, order, pics)


if __name__ == "__main__":
    main()

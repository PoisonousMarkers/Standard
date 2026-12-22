"""Shapes, materials and light for WRACKLINE's item pictures. Needs `pip install bpy` (Blender 5.1).

The look follows the first ten pictures made by Astra (batch 7): ceramic, graphite, repaired green cloth and copper,
seen from above at an angle, without shadow or background.
"""
import math, random
import bpy, bmesh
from mathutils import Vector, Matrix

# sRGB
CERAMIC, GRAPHITE, STEEL, GREEN, SAGE, COPPER, CLOTH, DARK, GLASS, PAPER, BLUEPRINT, RUBBER = (
    0xE6E2DA, 0x414B51, 0x8B979C, 0x2F5E50, 0x93A282, 0xB2603A, 0xB8A388, 0x1B2023, 0x1E5158, 0xE3DAC2, 0x3C6377, 0x2A2E30)

def linear(h):
    c = [((h >> s) & 255) / 255 for s in (16, 8, 0)]
    return [x / 12.92 if x <= 0.04045 else ((x + 0.055) / 1.055) ** 2.4 for x in c] + [1]

_mats = {}
def mat(colour, rough=None, metal=None, glow=0.0, wear=True):
    """One material for each colour, with faint uneven paint so that flat faces don't look like plastic."""
    key = (colour, rough, metal, glow, wear)
    if key in _mats: return _mats[key]
    metals = {STEEL: (0.42, 0.65), COPPER: (0.40, 0.55), GRAPHITE: (0.5, 0.35)}
    r, me = metals.get(colour, (0.62, 0.0))
    if colour == GLASS: r = 0.12
    r, me = rough if rough is not None else r, metal if metal is not None else me
    m = bpy.data.materials.new(f"m{colour:06x}")
    m.use_nodes = True
    n, l = m.node_tree.nodes, m.node_tree.links
    b = n["Principled BSDF"]
    b.inputs["Roughness"].default_value, b.inputs["Metallic"].default_value = r, me
    c = linear(colour)
    b.inputs["Base Color"].default_value = c
    if glow:
        b.inputs["Emission Color"].default_value = c
        b.inputs["Emission Strength"].default_value = glow
    if wear:
        geo, noise, ramp, mix = n.new("ShaderNodeNewGeometry"), n.new("ShaderNodeTexNoise"), n.new("ShaderNodeValToRGB"), n.new("ShaderNodeMix")
        noise.inputs["Scale"].default_value, noise.inputs["Detail"].default_value = 26, 6
        ramp.color_ramp.elements[0].position, ramp.color_ramp.elements[1].position = 0.38, 0.62
        mix.data_type = "RGBA"
        dark = [x * 0.84 for x in c[:3]] + [1]
        mix.inputs[6].default_value, mix.inputs[7].default_value = dark, c
        l.new(geo.outputs["Position"], noise.inputs["Vector"])
        l.new(noise.outputs["Fac"], ramp.inputs["Fac"])
        l.new(ramp.outputs["Color"], mix.inputs[0])
        l.new(mix.outputs[2], b.inputs["Base Color"])
    _mats[key] = m
    return m

def reset():
    bpy.ops.wm.read_factory_settings(use_empty=True)
    _mats.clear()

def _finish(bm, name, material, at, turn, bevel, smooth=False):
    me = bpy.data.meshes.new(name)
    bmesh.ops.recalc_face_normals(bm, faces=bm.faces)
    bm.to_mesh(me); bm.free()
    o = bpy.data.objects.new(name, me)
    bpy.context.collection.objects.link(o)
    o.location = at
    o.rotation_euler = [math.radians(a) for a in turn]
    if material is not None: me.materials.append(material if not isinstance(material, int) else mat(material))
    if bevel > 0:
        b = o.modifiers.new("bevel", "BEVEL")
        b.width, b.segments, b.limit_method, b.angle_limit = bevel, 2, "ANGLE", math.radians(35)
    if smooth:
        for p in me.polygons: p.use_smooth = True
    return o

def box(size, at=(0, 0, 0), m=CERAMIC, turn=(0, 0, 0), bevel=0.004, taper=1.0):
    """Its origin is in the middle. taper: the top's size compared with the bottom's."""
    bm = bmesh.new()
    bmesh.ops.create_cube(bm, size=1)
    for v in bm.verts:
        k = taper if v.co.z > 0 else 1
        v.co = Vector((v.co.x * size[0] * k, v.co.y * size[1] * k, v.co.z * size[2]))
    return _finish(bm, "box", m, at, turn, bevel)

def cyl(r, h, at=(0, 0, 0), m=GRAPHITE, axis="z", sides=24, r2=None, bevel=0.003, turn=None):
    bm = bmesh.new()
    bmesh.ops.create_cone(bm, cap_ends=True, segments=sides, radius1=r, radius2=r if r2 is None else r2, depth=h)
    t = turn or {"z": (0, 0, 0), "x": (0, 90, 0), "y": (90, 0, 0)}[axis]
    return _finish(bm, "cyl", m, at, t, bevel)

def ring(r, inner, h, at=(0, 0, 0), m=GRAPHITE, axis="z", sides=28, bevel=0.002):
    bm = bmesh.new()
    loops = []
    for rad, z in ((r, -h / 2), (r, h / 2), (inner, h / 2), (inner, -h / 2)):
        loops.append([bm.verts.new((rad * math.cos(a), rad * math.sin(a), z)) for a in (2 * math.pi * i / sides for i in range(sides))])
    for k in range(4):
        a, b = loops[k], loops[(k + 1) % 4]
        for i in range(sides):
            j = (i + 1) % sides
            bm.faces.new((a[i], a[j], b[j], b[i]))
    return _finish(bm, "ring", m, at, {"z": (0, 0, 0), "x": (0, 90, 0), "y": (90, 0, 0)}[axis], bevel)

def slab(points, thick, at=(0, 0, 0), m=CERAMIC, plane="xy", bevel=0.004):
    """A flat shape cut out of a sheet. plane: where its points lie; it is `thick` across that."""
    bm = bmesh.new()
    lift = {"xy": lambda p, t: (p[0], p[1], t), "xz": lambda p, t: (p[0], t, p[1]), "yz": lambda p, t: (t, p[0], p[1])}[plane]
    lo = [bm.verts.new(lift(p, -thick / 2)) for p in points]
    hi = [bm.verts.new(lift(p, thick / 2)) for p in points]
    bm.faces.new(lo); bm.faces.new(hi)
    for i in range(len(points)):
        j = (i + 1) % len(points)
        bm.faces.new((lo[i], lo[j], hi[j], hi[i]))
    return _finish(bm, "slab", m, at, (0, 0, 0), bevel)

def tube(points, r, m=RUBBER, closed=False, sides=5):
    """A cable or bent pipe through the points, rounded."""
    c = bpy.data.curves.new("tube", "CURVE")
    c.dimensions, c.bevel_depth, c.bevel_resolution, c.use_fill_caps = "3D", r, sides, True
    s = c.splines.new("NURBS")
    s.points.add(len(points) - 1)
    for p, q in zip(s.points, points): p.co = (*q, 1)
    s.use_endpoint_u, s.use_cyclic_u, s.order_u, s.resolution_u = not closed, closed, 3, 8
    o = bpy.data.objects.new("tube", c)
    bpy.context.collection.objects.link(o)
    c.materials.append(mat(m) if isinstance(m, int) else m)
    return o

def coil(r, length, turns, wire, at=(0, 0, 0), m=COPPER, axis="z"):
    n = int(turns * 16)
    pts = []
    for i in range(n + 1):
        a, t = 2 * math.pi * i / 16, (i / n - 0.5) * length
        x, y = r * math.cos(a), r * math.sin(a)
        p = {"z": (x, y, t), "x": (t, x, y), "y": (x, t, y)}[axis]
        pts.append(tuple(p[k] + at[k] for k in range(3)))
    return tube(pts, wire, m)

def bolt(at, r=0.008, axis="z", m=STEEL):
    return cyl(r, r * 0.9, at, m, axis, 6, bevel=0.001)

def bolts_round(radius, count, z, r=0.008, axis="z", at=(0, 0, 0), start=0.0):
    for i in range(count):
        a = 2 * math.pi * i / count + start
        x, y = radius * math.cos(a), radius * math.sin(a)
        p = {"z": (x, y, z), "x": (z, x, y), "y": (x, z, y)}[axis]
        bolt([p[k] + at[k] for k in range(3)], r, axis)

def load(path, keep=None, drop=None):
    """A model of the game. keep / drop: a test of an object's name."""
    before = set(bpy.data.objects)
    bpy.ops.import_scene.gltf(filepath=str(path))
    new = [o for o in bpy.data.objects if o not in before]
    out = []
    for o in new:
        if o.type != "MESH" or (keep and not keep(o.name)) or (drop and drop(o.name)): continue
        w = o.matrix_world.copy()
        o.parent = None
        o.matrix_world = w
        out.append(o)
    for o in new:
        if o.type == "MESH" and o not in out: bpy.data.objects.remove(o)
    return out

def bounds(objects=None):
    bpy.context.view_layer.update()
    dg = bpy.context.evaluated_depsgraph_get()
    pts = []
    for o in objects or [o for o in bpy.data.objects if o.type in ("MESH", "CURVE")]:
        if o.hide_render: continue
        e = o.evaluated_get(dg)
        me = e.to_mesh()
        pts += [e.matrix_world @ v.co for v in me.vertices]
        e.to_mesh_clear()
    return pts

def sun(turn, strength, colour=(1, 1, 1), angle=20):
    d = bpy.data.lights.new("sun", "SUN")
    d.energy, d.color, d.angle = strength, colour, math.radians(angle)
    o = bpy.data.objects.new("sun", d)
    o.rotation_euler = [math.radians(a) for a in turn]
    bpy.context.collection.objects.link(o)

def cycles(w, h, samples, clear):
    s = bpy.context.scene
    s.render.engine = "CYCLES"
    s.cycles.samples, s.cycles.use_denoising = samples, True
    s.cycles.use_adaptive_sampling, s.cycles.adaptive_threshold = True, 0.02
    s.cycles.max_bounces, s.cycles.diffuse_bounces = 5, 3
    s.render.resolution_x, s.render.resolution_y, s.render.resolution_percentage = w, h, 100
    s.render.film_transparent = clear
    s.render.image_settings.file_format = "PNG"
    s.render.image_settings.color_mode = "RGBA" if clear else "RGB"
    s.view_settings.view_transform = "Standard"
    return s

def picture(path, size=256, elevation=35, azimuth=45, fill=0.83, samples=48, roll=0, light=1.0):
    """All of what is there, seen from the front right and above; the larger side fills `fill` of it."""
    s = cycles(size, size, samples, True)
    w = bpy.data.worlds.new("w")
    w.use_nodes = True
    w.node_tree.nodes["Background"].inputs[0].default_value = (0.88, 0.93, 0.97, 1)
    w.node_tree.nodes["Background"].inputs[1].default_value = 0.62 * light
    s.world = w
    sun((38, 0, azimuth - 105), 2.25 * light, (1.0, 0.98, 0.96))
    sun((62, 0, azimuth + 65), 0.75 * light, (0.80, 0.90, 1.0))
    e, a = math.radians(elevation), math.radians(azimuth)
    back = Vector((math.cos(e) * math.sin(a), -math.cos(e) * math.cos(a), math.sin(e)))
    right = Vector((math.cos(a), math.sin(a), 0))
    up = back.cross(right)
    if roll:
        q = Matrix.Rotation(math.radians(roll), 3, back)
        right, up = q @ right, q @ up
    pts = bounds()
    xs, ys = [p.dot(right) for p in pts], [p.dot(up) for p in pts]
    zs = [p.dot(back) for p in pts]
    c = bpy.data.cameras.new("cam")
    c.type, c.ortho_scale = "ORTHO", max(max(xs) - min(xs), max(ys) - min(ys)) / fill
    c.clip_end = 1000
    o = bpy.data.objects.new("cam", c)
    bpy.context.collection.objects.link(o)
    mid = right * (max(xs) + min(xs)) / 2 + up * (max(ys) + min(ys)) / 2 + back * (max(zs) + 5)
    o.matrix_world = Matrix((right, up, back)).transposed().to_4x4()
    o.location = mid
    s.camera = o
    s.render.filepath = str(path)
    bpy.ops.render.render(write_still=True)

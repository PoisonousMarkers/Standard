"""Hollow Orchard model kit: shared helpers for building, exporting and previewing models in bpy.

Conventions (match the engine showcase contract): metres, glTF +Y up, the model's front faces glTF +Z,
origin at the ground contact point (base centre). Blender is Z-up and the glTF exporter maps
Blender (x, y, z) to glTF (x, z, -y), so everything is modelled with its front toward Blender -Y.

Colours are written as sRGB hex and converted to linear. Materials are plain metallic/roughness factors
(no textures, no vertex colours: the engine's glTF loader reads neither), so colour variation comes from
splitting faces into material zones.
"""
import math
import os
import random

import bpy  # noqa: F401  (must load before bmesh)
import bmesh
import bpy
from mathutils import Euler, Matrix, Vector, noise

C = bpy.context
D = bpy.data


# ----------------------------------------------------------------------------- scene / colour
def srgb_to_linear(c):
    return c / 12.92 if c <= 0.04045 else ((c + 0.055) / 1.055) ** 2.4


def hex_rgb(h):
    h = h.lstrip("#")
    return tuple(srgb_to_linear(int(h[i:i + 2], 16) / 255.0) for i in (0, 2, 4))


def reset():
    bpy.ops.wm.read_factory_settings(use_empty=True)
    _MATS.clear()


_MATS = {}


def mat(name, color, rough=0.8, metal=0.0, emit=None, emit_strength=0.0, sheen=0.0):
    """Cached Principled material. Emission exports as emissiveFactor + KHR_materials_emissive_strength."""
    if name in _MATS:
        return _MATS[name]
    m = D.materials.new(name)
    try:
        m.use_nodes = True
    except Exception:
        pass
    b = m.node_tree.nodes["Principled BSDF"]
    b.inputs["Base Color"].default_value = (*hex_rgb(color), 1.0)
    b.inputs["Roughness"].default_value = rough
    b.inputs["Metallic"].default_value = metal
    if sheen:
        b.inputs["Sheen Weight"].default_value = sheen
    if emit:
        b.inputs["Emission Color"].default_value = (*hex_rgb(emit), 1.0)
        b.inputs["Emission Strength"].default_value = emit_strength
    m.diffuse_color = (*hex_rgb(color), 1.0)
    _MATS[name] = m
    return m


def T(loc=(0, 0, 0), rot=(0, 0, 0), scale=(1, 1, 1)):
    r = Euler(tuple(math.radians(a) for a in rot), "XYZ").to_matrix().to_4x4()
    return Matrix.Translation(loc) @ r @ Matrix.Diagonal((*scale, 1.0))


# ----------------------------------------------------------------------------- objects
def link(ob):
    C.scene.collection.objects.link(ob)
    return ob


def obj_from_bm(name, bm, material=None, smooth=True):
    me = D.meshes.new(name)
    bm.to_mesh(me)
    bm.free()
    ob = link(D.objects.new(name, me))
    if material is not None:
        ob.data.materials.append(material)
    for p in ob.data.polygons:
        p.use_smooth = smooth
    return ob


def bake(ob, name=None):
    """Replace an object (metaball, curve, modifiers) by a plain mesh object of its evaluated result."""
    dg = C.evaluated_depsgraph_get()
    ev = ob.evaluated_get(dg)
    me = D.meshes.new_from_object(ev)
    new = link(D.objects.new(name or ob.name + "_m", me))
    new.matrix_world = ob.matrix_world.copy() if ob.type != "META" else ob.matrix_world.copy()
    mats = [s.material for s in ob.material_slots]
    me.materials.clear()
    for m in mats:
        me.materials.append(m)
    D.objects.remove(ob, do_unlink=True)
    return new


def apply_mods(ob):
    return bake(ob, ob.name)


def join(objs, name):
    objs = [o for o in objs if o is not None]
    bm = bmesh.new()
    mats = []
    for o in objs:
        me = o.data
        tmp = bmesh.new()
        tmp.from_mesh(me)
        tmp.transform(o.matrix_world)
        remap = []
        for s in o.material_slots:
            if s.material not in mats:
                mats.append(s.material)
            remap.append(mats.index(s.material))
        for f in tmp.faces:
            if remap:
                f.material_index = remap[f.material_index] if f.material_index < len(remap) else remap[0]
        me2 = D.meshes.new("tmp")
        tmp.to_mesh(me2)
        tmp.free()
        bm.from_mesh(me2)
        D.meshes.remove(me2)
    for o in objs:
        D.objects.remove(o, do_unlink=True)
    me = D.meshes.new(name)
    bm.to_mesh(me)
    bm.free()
    for m in mats:
        me.materials.append(m)
    return link(D.objects.new(name, me))


def set_smooth(ob, smooth=True, angle=None):
    for p in ob.data.polygons:
        p.use_smooth = smooth
    if smooth and angle is not None:
        try:
            ob.data.set_sharp_from_angle(angle=math.radians(angle))
        except Exception:
            pass
    return ob


def decimate(ob, target_tris):
    tris = sum(len(p.vertices) - 2 for p in ob.data.polygons)
    if tris <= target_tris:
        return ob
    md = ob.modifiers.new("dec", "DECIMATE")
    md.ratio = target_tris / tris
    return bake(ob, ob.name)


def tri_count(ob):
    return sum(len(p.vertices) - 2 for p in ob.data.polygons)


# ----------------------------------------------------------------------------- primitives (bmesh, returning objects)
def sphere(name, r, loc=(0, 0, 0), scale=(1, 1, 1), rot=(0, 0, 0), material=None, seg=16, rings=10, smooth=True):
    bm = bmesh.new()
    bmesh.ops.create_uvsphere(bm, u_segments=seg, v_segments=rings, radius=r,
                              matrix=T(loc, rot, scale))
    return obj_from_bm(name, bm, material, smooth)


def ico(name, r, loc=(0, 0, 0), scale=(1, 1, 1), rot=(0, 0, 0), material=None, sub=2, smooth=True):
    bm = bmesh.new()
    bmesh.ops.create_icosphere(bm, subdivisions=sub, radius=r, matrix=T(loc, rot, scale))
    return obj_from_bm(name, bm, material, smooth)


def cyl(name, r1, r2, depth, loc=(0, 0, 0), rot=(0, 0, 0), scale=(1, 1, 1), material=None, seg=16, smooth=True,
        caps=True):
    """Cone/cylinder along local +Z, base at loc (not centred)."""
    bm = bmesh.new()
    m = T(loc, rot, scale) @ Matrix.Translation((0, 0, depth / 2))
    bmesh.ops.create_cone(bm, cap_ends=caps, segments=seg, radius1=r1, radius2=r2, depth=depth, matrix=m)
    ob = obj_from_bm(name, bm, material, smooth)
    if smooth:
        set_smooth(ob, True, 50)
    return ob


def box(name, size, loc=(0, 0, 0), rot=(0, 0, 0), material=None, bevel=0.0, seg=2):
    bm = bmesh.new()
    bmesh.ops.create_cube(bm, size=1.0, matrix=T(loc, rot, size))
    if bevel > 0:
        bmesh.ops.bevel(bm, geom=list(bm.edges), offset=bevel, segments=seg, profile=0.5, affect="EDGES",
                        clamp_overlap=True)
    ob = obj_from_bm(name, bm, material, smooth=bevel > 0)
    if bevel > 0:
        set_smooth(ob, True, 40)
    return ob


def torus(name, R, r, loc=(0, 0, 0), rot=(0, 0, 0), scale=(1, 1, 1), material=None, seg=24, rseg=8):
    bm = bmesh.new()
    verts = []
    for i in range(seg):
        a = 2 * math.pi * i / seg
        ring = []
        for j in range(rseg):
            b = 2 * math.pi * j / rseg
            x = (R + r * math.cos(b)) * math.cos(a)
            y = (R + r * math.cos(b)) * math.sin(a)
            z = r * math.sin(b)
            ring.append(bm.verts.new((x, y, z)))
        verts.append(ring)
    for i in range(seg):
        for j in range(rseg):
            a, b = verts[i][j], verts[(i + 1) % seg][j]
            c, d = verts[(i + 1) % seg][(j + 1) % rseg], verts[i][(j + 1) % rseg]
            bm.faces.new((a, b, c, d))
    bm.transform(T(loc, rot, scale))
    return obj_from_bm(name, bm, material, True)


def lathe(name, profile, seg=24, loc=(0, 0, 0), rot=(0, 0, 0), scale=(1, 1, 1), material=None, close=True,
          smooth=True, angle=360.0):
    """profile: list of (radius, z) from bottom to top. Revolved about Z."""
    bm = bmesh.new()
    full = abs(angle - 360.0) < 1e-6
    n = seg if full else seg + 1
    rings = []
    for i in range(n):
        a = math.radians(angle) * i / seg
        ring = []
        for (r, z) in profile:
            ring.append(bm.verts.new((r * math.cos(a), r * math.sin(a), z)))
        rings.append(ring)
    for i in range(seg):
        r0, r1 = rings[i], rings[(i + 1) % n]
        for j in range(len(profile) - 1):
            vs = [r0[j], r1[j], r1[j + 1], r0[j + 1]]
            if len({v.index for v in vs}) < 4 and False:
                continue
            try:
                bm.faces.new(vs)
            except ValueError:
                pass
    bmesh.ops.remove_doubles(bm, verts=bm.verts, dist=1e-6)
    if close and full:
        for j in (0, len(profile) - 1):
            if profile[j][0] > 1e-5:
                ring = [rings[i][j] for i in range(n)]
                if all(v.is_valid for v in ring):
                    try:
                        f = bm.faces.new(ring if j else list(reversed(ring)))
                    except ValueError:
                        pass
    bmesh.ops.recalc_face_normals(bm, faces=bm.faces)
    bm.transform(T(loc, rot, scale))
    ob = obj_from_bm(name, bm, material, smooth)
    if smooth:
        set_smooth(ob, True, 45)
    return ob


def tube(name, pts, radii, material=None, res=8, caps=True, smooth=True):
    """Swept tube through 3D points with per-point radius (curve with bevel), baked to mesh."""
    cu = D.curves.new(name, "CURVE")
    cu.dimensions = "3D"
    cu.bevel_depth = 1.0
    cu.bevel_resolution = max(0, res // 4 - 1)
    cu.use_fill_caps = caps
    sp = cu.splines.new("POLY" if len(pts) < 3 else "BEZIER")
    if sp.type == "POLY":
        sp.points.add(len(pts) - 1)
        for p, co, r in zip(sp.points, pts, radii):
            p.co = (*co, 1.0)
            p.radius = r
    else:
        sp.bezier_points.add(len(pts) - 1)
        for p, co, r in zip(sp.bezier_points, pts, radii):
            p.co = co
            p.handle_left_type = p.handle_right_type = "AUTO"
            p.radius = r
        cu.resolution_u = 4
    ob = link(D.objects.new(name, cu))
    if material:
        cu.materials.append(material)
    ob = bake(ob, name)
    set_smooth(ob, smooth, 60 if smooth else None)
    return ob


def metaballs(name, elems, res=0.02, thresh=0.6, material=None):
    """elems: list of dicts: t (BALL/ELLIPSOID/CAPSULE), co, r, s=(sx,sy,sz), rot=(deg xyz), neg, stiff."""
    mb = D.metaballs.new(name)
    mb.resolution = res
    mb.render_resolution = res
    mb.threshold = thresh
    for e in elems:
        el = mb.elements.new(type=e.get("t", "ELLIPSOID"))
        el.co = e["co"]
        el.radius = e["r"]
        s = e.get("s", (1, 1, 1))
        el.size_x, el.size_y, el.size_z = s
        el.rotation = Euler(tuple(math.radians(a) for a in e.get("rot", (0, 0, 0))), "XYZ").to_quaternion()
        el.stiffness = e.get("stiff", 2.0)
        el.use_negative = e.get("neg", False)
    ob = link(D.objects.new(name, mb))
    if material:
        mb.materials.append(material)
    out = bake(ob, name + "_mesh")
    out.name = name
    set_smooth(out, True)
    return out


def displace_noise(ob, amp, freq, seed=0, octaves=2, along_normal=True):
    me = ob.data
    off = Vector((seed * 13.1, seed * 7.7, seed * 3.3))
    for v in me.vertices:
        p = v.co * freq + off
        n = noise.fractal(p, 0.5, 2.0, octaves) if octaves > 1 else noise.noise(p)
        if along_normal:
            v.co += v.normal * (n * amp)
        else:
            v.co += Vector((noise.noise(p), noise.noise(p + Vector((5, 5, 5))), noise.noise(p + Vector((9, 9, 9))))) * amp
    me.update()


def zone_materials(ob, materials, fn):
    """Assign per-face materials. fn(center_world, normal_world) -> index into materials."""
    me = ob.data
    me.materials.clear()
    for m in materials:
        me.materials.append(m)
    mw = ob.matrix_world
    nm = mw.to_3x3()
    for p in me.polygons:
        p.material_index = fn(mw @ p.center, (nm @ p.normal).normalized())


def add_materials(ob, materials):
    for m in materials:
        if m.name not in [s.name for s in ob.data.materials if s]:
            ob.data.materials.append(m)


def mat_index(ob, m):
    names = [s.name if s else None for s in ob.data.materials]
    if m.name not in names:
        ob.data.materials.append(m)
        names.append(m.name)
    return names.index(m.name)


def recess_faces(ob, select_fn, depth, inner_mat, wall_mat=None, inset=0.004):
    """Cut an opening: faces chosen by select_fn(center, normal) are inset, then pushed inward by depth.
    The floor gets inner_mat, the new side walls get wall_mat (or inner_mat). Returns the removed shell
    as a separate bmesh copy of the original faces (for a fallen-off panel)."""
    me = ob.data
    bm = bmesh.new()
    bm.from_mesh(me)
    bm.faces.ensure_lookup_table()
    sel = [f for f in bm.faces if select_fn(f.calc_center_median(), f.normal)]
    if not sel:
        bm.free()
        return None
    # copy of the panel before cutting
    panel = bmesh.new()
    vmap = {}
    for f in sel:
        vs = []
        for v in f.verts:
            if v not in vmap:
                vmap[v] = panel.verts.new(v.co)
            vs.append(vmap[v])
        try:
            panel.faces.new(vs)
        except ValueError:
            pass
    avg_n = Vector()
    for f in sel:
        avg_n += f.normal
    avg_n.normalize()
    if inset:
        r = bmesh.ops.inset_region(bm, faces=sel, thickness=inset, depth=0.0)
        rim = r["faces"]
    else:
        rim = []
    ext = bmesh.ops.extrude_face_region(bm, geom=sel)
    new_verts = [g for g in ext["geom"] if isinstance(g, bmesh.types.BMVert)]
    new_faces = [g for g in ext["geom"] if isinstance(g, bmesh.types.BMFace)]
    bmesh.ops.delete(bm, geom=sel, context="FACES")
    bmesh.ops.translate(bm, verts=new_verts, vec=-avg_n * depth)
    ii = mat_index(ob, inner_mat)
    wi = mat_index(ob, wall_mat or inner_mat)
    for f in new_faces:
        f.material_index = ii
    side = set()
    for v in new_verts:
        for f in v.link_faces:
            if f not in new_faces:
                side.add(f)
    for f in side:
        f.material_index = wi
    for f in rim:
        f.material_index = wi
    bmesh.ops.recalc_face_normals(bm, faces=bm.faces)
    bm.to_mesh(me)
    bm.free()
    me.update()
    return panel


def ground_offset(objs):
    """Move objects so the lowest vertex sits at z = 0."""
    zmin = min((o.matrix_world @ v.co).z for o in objs for v in o.data.vertices)
    for o in objs:
        o.location.z -= zmin


def bounds(objs):
    pts = [o.matrix_world @ v.co for o in objs if o.type == "MESH" for v in o.data.vertices]
    mn = Vector((min(p.x for p in pts), min(p.y for p in pts), min(p.z for p in pts)))
    mx = Vector((max(p.x for p in pts), max(p.y for p in pts), max(p.z for p in pts)))
    return mn, mx


# ----------------------------------------------------------------------------- export
def export_glb(objs, path):
    os.makedirs(os.path.dirname(path), exist_ok=True)
    bpy.ops.object.select_all(action="DESELECT")
    for o in objs:
        o.select_set(True)
    C.view_layer.objects.active = objs[0]
    bpy.ops.export_scene.gltf(filepath=path, export_format="GLB", use_selection=True, export_yup=True,
                              export_apply=True, export_materials="EXPORT", export_extras=False,
                              export_cameras=False, export_lights=False)


# ----------------------------------------------------------------------------- preview render
def setup_stage(ground="#d9cdb4", sky="#a9c4dc", sun_energy=3.6, sun_rot=(56, 0, 38), snow=False, floor_z=0.0):
    sc = C.scene
    sc.render.engine = "CYCLES"
    sc.cycles.device = "CPU"
    sc.cycles.use_denoising = True
    try:
        sc.cycles.denoiser = "OPENIMAGEDENOISE"
    except Exception:
        pass
    sc.cycles.max_bounces = 6
    sc.cycles.diffuse_bounces = 3
    sc.cycles.glossy_bounces = 2
    sc.cycles.transmission_bounces = 2
    sc.cycles.transparent_max_bounces = 2
    try:
        sc.view_settings.view_transform = "AgX"
        sc.view_settings.look = "AgX - Punchy"
    except Exception:
        pass
    w = D.worlds.new("w")
    sc.world = w
    try:
        w.use_nodes = True
    except Exception:
        pass
    bg = w.node_tree.nodes["Background"]
    bg.inputs["Color"].default_value = (*hex_rgb(sky), 1)
    bg.inputs["Strength"].default_value = 0.9
    sun = D.lights.new("sun", "SUN")
    sun.energy = sun_energy
    sun.color = (1.0, 0.84, 0.64)   # low golden-hour sun, as in the storybook mockup
    sun.angle = math.radians(4)
    so = link(D.objects.new("sun", sun))
    so.rotation_euler = Euler(tuple(math.radians(a) for a in sun_rot))
    # floor
    bm = bmesh.new()
    bmesh.ops.create_circle(bm, cap_ends=True, segments=64, radius=200)
    gm = mat("_ground", ground, rough=0.95)
    g = obj_from_bm("_ground", bm, gm, smooth=False)
    g.location.z = floor_z
    g.is_shadow_catcher = True
    sc.render.film_transparent = True
    g["_stage"] = True
    so["_stage"] = True
    return g


def render(objs, path, view=(1.0, -1.35, 0.62), res=(1000, 1000), samples=64, lens=50, margin=1.12,
           target=None, dist_scale=1.0):
    sc = C.scene
    mn, mx = bounds(objs)
    center = (mn + mx) / 2 if target is None else Vector(target)
    radius = (mx - mn).length / 2
    cam_d = D.cameras.new("cam")
    cam_d.lens = lens
    cam_d.sensor_width = 36
    cam = link(D.objects.new("cam", cam_d))
    fov = 2 * math.atan(18 / lens)
    dist = radius / math.sin(fov / 2) * margin * dist_scale
    d = Vector(view).normalized()
    cam.location = center + d * dist
    cam.rotation_euler = (center - cam.location).to_track_quat("-Z", "Y").to_euler()
    cam_d.clip_end = 1000
    sc.camera = cam
    sc.render.resolution_x, sc.render.resolution_y = res
    sc.render.resolution_percentage = 100
    sc.cycles.samples = samples
    sc.render.filepath = path
    sc.render.image_settings.file_format = "PNG"
    os.makedirs(os.path.dirname(path), exist_ok=True)
    bpy.ops.render.render(write_still=True)
    D.objects.remove(cam, do_unlink=True)
    composite(path)


BACKDROP = ((0xEE, 0xE6, 0xD6), (0xD9, 0xCF, 0xBC))


def composite(path):
    """Lay the transparent render (object + caught shadow) over a soft warm vertical gradient."""
    from PIL import Image
    im = Image.open(path).convert("RGBA")
    w, h = im.size
    top, bot = BACKDROP
    grad = Image.new("RGBA", (1, h))
    for y in range(h):
        t = y / max(1, h - 1)
        grad.putpixel((0, y), tuple(int(top[i] + (bot[i] - top[i]) * t) for i in range(3)) + (255,))
    bg = grad.resize((w, h))
    bg.alpha_composite(im)
    bg.convert("RGB").save(path)


# ----------------------------------------------------------------------------- shared palette (GDD board 07)
P = {
    # seasons
    "spring_blossom": "#F4D6D9", "spring_leaf": "#9CC47A", "spring_sky": "#CFE0D8", "bark": "#6B4A2F",
    "summer_leaf": "#4F7A3A", "summer_gold": "#E2A72E", "summer_sky": "#8FB3C9", "cream": "#F6E7C8",
    "autumn_red": "#C8452D", "autumn_orange": "#D98E32", "autumn_brown": "#7A5C3A", "straw": "#E9D3A8",
    "winter_snow": "#E6E9EC", "winter_stone": "#8A97A0", "winter_slate": "#3E4A52", "winter_frost": "#B9C4C9",
    # inside the hill (mechanism)
    "hill_dark": "#1C2026", "resin": "#6FA3A0", "copper": "#B87333", "bone": "#E9E4D8",
}


def mech_mats():
    return {
        "dark": mat("mech_cavity", P["hill_dark"], rough=0.6),
        "resin": mat("mech_resin", P["resin"], rough=0.35),
        "copper": mat("mech_copper", P["copper"], rough=0.3, metal=1.0),
        "bone": mat("mech_fibre", P["bone"], rough=0.7),
        "glow": mat("mech_glow", "#9fe0d6", rough=0.4, emit="#9fe0d6", emit_strength=4.0),
    }


# ----------------------------------------------------------------------------- surface helpers
def surface_point(ob, origin, direction):
    """Ray-cast onto ob (object at identity). Returns (location, normal) or (None, None)."""
    ok, loc, nrm, _ = ob.ray_cast(Vector(origin), Vector(direction).normalized())
    return (loc, nrm) if ok else (None, None)


def section_ring(ob, point, normal, name, material, r=0.0018, lift=0.0012):
    """A thin closed tube following the cross-section of ob by the plane (point, normal): a seam line."""
    point, normal = Vector(point), Vector(normal).normalized()
    bm = bmesh.new()
    bm.from_mesh(ob.data)
    res = bmesh.ops.bisect_plane(bm, geom=list(bm.verts) + list(bm.edges) + list(bm.faces), dist=1e-6,
                                 plane_co=point, plane_no=normal)
    cut = [g for g in res["geom_cut"] if isinstance(g, bmesh.types.BMVert)]
    pts = [v.co.copy() for v in cut]
    bm.free()
    # keep the loop nearest the point (the cut may cross several limbs)
    pts = [p for p in pts if (p - point).length < 0.6 * max((q - point).length for q in pts) + 1e-9] or pts
    cen = sum(pts, Vector()) / len(pts)
    u = normal.orthogonal().normalized()
    v = normal.cross(u)
    pts.sort(key=lambda p: math.atan2((p - cen).dot(v), (p - cen).dot(u)))
    pts = [p + (p - cen).normalized() * lift for p in pts]
    # thin evenly
    step = max(1, len(pts) // 48)
    pts = pts[::step]
    pts.append(pts[0])
    return tube(name, pts, [r] * len(pts), material, res=4)

"""Puts a game model next to its WRACKLINE reference: same camera, same light, same ground, in Blender 4.5 or 5.x.

    blender -b --factory-startup -P match.py -- --item halyard --model halyard.glb --out out --tag round-00

The reference is not a picture here. It is the real geometry behind the picture, built by style_c.py each time, so it can be
looked at from every side. The game model is only turned and scaled for the comparison, its file is never changed.

  --item    halyard, scupper, drover, lark, bulwark, picker, locker or gantry
  --model   the game GLB (+Y up, front -Z). Leave it out to render the reference alone
  --views   picture (the camera of the original picture), left, right, front, back, top, low, high. Default: all of them
  --clay    also render both in plain grey, which shows shape without colour
  --draft   half size and few samples, for the rounds in between. Judge a round on full renders only
  --plain   no ground, plain grey behind, soft sun that comes from over the camera's shoulder in every view. Meant as input
            for a picture-to-model tool, not for judging
  --words   keep the painted names on the reference. They are left out by default, the game wants no words

For each view: out/<item>_<tag>_<view>.png with the reference on top and the game model below, and
out/<item>_<tag>_<view>_outline.png with grey = both, red = only the reference, blue = only the game model.
out/<item>_<tag>.json holds the outline agreement per view (1.0 = identical outline).
"""
import importlib
import json
import math
import os
import sys
import time

import bpy
import numpy as np
from mathutils import Matrix, Vector

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import kit  # noqa: E402
import real as R  # noqa: E402
import style_c  # noqa: E402

ITEMS = {  # builder in style_c.py, camera of the original picture, how the game model is laid over the reference
    "halyard": dict(fn="rifle", view=(-1, -.30, .16), size=(1400, 700), scale=.22, floating=True, bore=.062),
    "scupper": dict(fn="shotgun", view=(-1, -.30, .16), size=(1400, 700), scale=.22, floating=True, bore=.058),
    "drover": dict(fn="fighter", view=(-.62, -1, .26), size=(1400, 1050), scale=.9),
    "lark": dict(fn="scout", view=(-.62, -1, -.10), size=(1400, 1050), scale=.45, floating=True),
    "bulwark": dict(fn="heavy", view=(-.80, -1, .24), size=(1400, 1050), scale=1.3),
    # built later in the same style, in files of their own
    "picker": dict(fn="picker", module="style_c_picker", view=(-.38, -1, .30), size=(1400, 1050), scale=.45),
    "locker": dict(fn="locker", module="style_c_locker", view=(-.62, -1, .30), size=(1400, 1050), scale=.7),
    "gantry": dict(fn="gantry", module="style_c_gantry", view=(-.62, -1, .10), size=(1400, 1050), scale=4.0),
}
VIEWS = {"left": (1, 0, .02), "right": (-1, 0, .02), "front": (0, -1, .04), "back": (0, 1, .04), "top": (0, -.02, 1),
         "low": (-.7, -.9, -.45), "high": (.75, .85, .75)}


def option(name, default=None):
    a = sys.argv[sys.argv.index("--") + 1:] if "--" in sys.argv else sys.argv[1:]
    if "--" + name not in a:
        return default
    i = a.index("--" + name)
    return True if i + 1 >= len(a) or a[i + 1].startswith("--") else a[i + 1]


def bounds(objs):
    p = np.array([(o.matrix_world @ Vector(c)) for o in objs for c in o.bound_box])
    return p.min(0), p.max(0)


def load(path, item, lo, hi):
    """Imports the GLB, turns its front to -Y and lays it over the reference."""
    before = set(bpy.data.objects)
    bpy.ops.import_scene.gltf(filepath=os.path.abspath(path))
    new = [o for o in bpy.data.objects if o not in before]
    # the importer adds a small ball as a bone shape, that is not part of the model
    shapes = {b.custom_shape for o in new if o.type == "ARMATURE" for b in o.pose.bones if b.custom_shape}
    meshes = [o for o in new if o.type == "MESH" and o not in shapes]
    for o in shapes:
        o.hide_render = True
    top = bpy.data.objects.new("candidate", None)
    bpy.context.scene.collection.objects.link(top)
    for o in new:
        if o.parent is None and o not in shapes:
            m = o.matrix_world.copy()
            o.parent = top
            o.matrix_parent_inverse.identity()
            o.matrix_basis = m
    turn = Matrix.Rotation(math.pi, 4, "Z")
    top.matrix_world = turn
    bpy.context.view_layer.update()
    a, b = bounds(meshes)
    k = 1.0
    if "bore" in ITEMS[item]:                   # guns: same length, tip on tip, bore on bore
        k = (hi[1] - lo[1]) / (b[1] - a[1])
        z = None
        for o in new:
            if o.type == "ARMATURE" and "muzzle" in o.pose.bones:
                z = (o.matrix_world @ o.pose.bones["muzzle"].matrix).translation.z
            elif o.type == "EMPTY" and o.name.split(".")[0] == "muzzle":
                z = o.matrix_world.translation.z
        if z is None:
            raise SystemExit("no node called muzzle in " + path)
        at = Vector((0, lo[1] - a[1] * k, ITEMS[item]["bore"] - z * k))
    elif ITEMS[item].get("floating"):           # the Lark hangs in the air: middle on middle
        at = Vector([(lo[i] + hi[i]) / 2 - (a[i] + b[i]) / 2 for i in range(3)])
    else:                                       # robots on wheels: true size, on the ground, middle on middle
        at = Vector((0, (lo[1] + hi[1]) / 2 - (a[1] + b[1]) / 2, -a[2]))
    top.matrix_world = Matrix.Translation(at) @ Matrix.Scale(k, 4) @ turn
    bpy.context.view_layer.update()
    return meshes, k, [round(float(v), 3) for v in (b - a)]


def camera(view, size, points, lens=75, margin=1.08):
    d = Vector(view).normalized()
    q = d.to_track_quat("Z", "Y")
    cam = bpy.data.cameras.new("match")
    cam.lens = lens
    co = bpy.data.objects.new("match", cam)
    bpy.context.scene.collection.objects.link(co)
    co.rotation_euler = q.to_euler()
    w, h = size
    asp, k = (max(w, h) / w, max(w, h) / h), 18 / lens / margin
    cen = Vector((points.min(0) + points.max(0)) / 2)
    p = (points - np.array(cen)) @ np.array(q.to_matrix())
    for _ in range(5):
        dist = (np.maximum(np.abs(p[:, 0]) * asp[0], np.abs(p[:, 1]) * asp[1]) / k + p[:, 2]).max()
        u, v = p[:, 0] / (dist - p[:, 2]), p[:, 1] / (dist - p[:, 2])
        sx, sy = (u.max() + u.min()) / 2 * dist, (v.max() + v.min()) / 2 * dist
        p = p - np.array([sx, sy, 0])
        cen = cen + q @ Vector((sx, sy, 0))
    co.location = cen + d * dist
    cam.clip_start, cam.clip_end = dist * .01, dist * 200
    return co


def shoot(path, cam, size, samples):
    sc = bpy.context.scene
    sc.camera = cam
    sc.render.resolution_x, sc.render.resolution_y = size
    sc.cycles.samples = samples
    sc.render.image_settings.file_format, sc.render.image_settings.color_mode = "PNG", "RGBA"
    sc.render.filepath = os.path.abspath(path)
    bpy.ops.render.render(write_still=True)
    return pixels(path)


def pixels(path):
    im = bpy.data.images.load(os.path.abspath(path), check_existing=False)
    im.colorspace_settings.name = "Non-Color"
    w, h = im.size
    a = np.empty(w * h * 4, np.float32)
    im.pixels.foreach_get(a)
    bpy.data.images.remove(im)
    return a.reshape(h, w, 4)[::-1].copy()


def save(path, a):
    h, w = a.shape[:2]
    im = bpy.data.images.new("sheet", w, h, alpha=True)
    im.colorspace_settings.name = "Non-Color"
    im.pixels.foreach_set(a[::-1].astype(np.float32).ravel())
    im.filepath_raw, im.file_format = os.path.abspath(path), "PNG"
    im.save()
    bpy.data.images.remove(im)


def main():
    item, model, tag = option("item"), option("model"), option("tag", "ref")
    if item not in ITEMS:
        raise SystemExit(__doc__)
    out = os.path.abspath(option("out", "out"))
    os.makedirs(out, exist_ok=True)
    spec, draft = ITEMS[item], bool(option("draft"))
    builder = importlib.import_module(spec.get("module", "style_c"))
    if not option("words"):
        style_c.stencil = builder.stencil = lambda *a, **k: None
    R.begin()
    getattr(builder, spec["fn"])()
    lo, hi = R.render("", scale=spec["scale"], floating=spec.get("floating", False), setup=True)
    ref = [o for p in kit.S.parts.values() for o in p["objs"]]
    print(f"reference {item}: width, length, height = {[round(b - a, 3) for a, b in zip(lo, hi)]}")
    points = np.concatenate([np.array([o.matrix_world @ v.co for v in o.data.vertices]) for o in ref])
    ours, k = [], 1.0
    if model:
        ours, k, size = load(model, item, lo, hi)
        print(f"game model: width, length, height = {size}, shown at {k:.4f} of its size")
    sc = bpy.context.scene
    scenery = [o for o in bpy.data.objects if o.name in ("ground", "stones")]
    flat = bpy.data.materials.new("flat")
    clay = bpy.data.materials.new("clay")
    for m in (flat, clay):
        m.use_nodes = True
    clay.node_tree.nodes["Principled BSDF"].inputs["Base Color"].default_value = (.35, .35, .35, 1)
    clay.node_tree.nodes["Principled BSDF"].inputs["Roughness"].default_value = .55
    views = option("views")
    views = views.split(",") if views else ["picture", *VIEWS]
    if set(views) - {"picture", *VIEWS}:
        raise SystemExit("unknown view, choose from picture," + ",".join(VIEWS))
    report = {"item": item, "model": os.path.basename(model) if model else None, "shown_at": round(k, 4), "outline": {}}
    layer = bpy.context.view_layer
    plain, sun = bool(option("plain")), bpy.data.objects["sun"]
    if plain:
        sun.data.energy, sun.data.angle, sun.data.color = 2.2, math.radians(25), (1, .97, .93)

    def show(which):
        for o in ref:
            o.hide_render = which != "ref"
        for o in ours:
            o.hide_render = which != "ours"

    for name in views:
        t = time.time()
        size = spec["size"] if name not in ("front", "back") else (spec["size"][1], spec["size"][1])
        if draft:
            size = tuple(v // 2 for v in size)
        look = spec["view"] if name == "picture" else VIEWS[name]
        cam = camera(look, size, points)
        bare = plain or look[2] < -.2           # from below the ground would hide the model
        if plain:                               # travels away from the camera, 35 degrees to one side and downward
            d = Matrix.Rotation(math.radians(35), 4, "Z") @ -Vector(look).normalized()
            sun.rotation_euler = Vector((d.x, d.y, d.z - .6)).to_track_quat("-Z", "Y").to_euler()
        base = os.path.join(out, f"{item}_{tag}_{name}")
        both = ("ref", "ours") if model else ("ref",)
        passes = [("", None)] + ([("_clay", clay)] if option("clay") else [])
        for suffix, over in passes:
            rows = []
            for which in both:
                show(which)
                layer.material_override = over
                for o in scenery:
                    o.hide_render = bare or over is not None
                rows.append(shoot(base + "_tmp.png", cam, size, 12 if draft else 56))
                rows.append(np.ones((12, size[0], 4), np.float32))
            save(base + suffix + ".png", np.concatenate(rows[:-1]))
        if model:                               # outlines: one flat pass without ground, then compare
            sc.render.film_transparent, layer.material_override = True, flat
            mask = []
            for o in scenery:
                o.hide_render = True
            for which in both:
                show(which)
                mask.append(shoot(base + "_tmp.png", cam, size, 8)[..., 3] > .5)
            sc.render.film_transparent, layer.material_override = False, None
            a, b = mask
            pic = np.ones((*a.shape, 4), np.float32)
            pic[a & b, :3], pic[a & ~b, :3], pic[b & ~a, :3] = (.55, .55, .55), (.85, .15, .12), (.12, .35, .85)
            save(base + "_outline.png", pic)
            report["outline"][name] = round(float((a & b).sum() / max(1, (a | b).sum())), 4)
        for o in scenery:
            o.hide_render = False
        os.remove(base + "_tmp.png")
        print(f"[{item} {tag}] {name}: outline {report['outline'].get(name, '-')}, {time.time() - t:.0f}s", flush=True)
    if model:
        with open(os.path.join(out, f"{item}_{tag}.json"), "w") as f:
            json.dump(report, f, indent=1)


main()

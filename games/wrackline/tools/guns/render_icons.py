#!/usr/bin/env python3
"""Inventory pictures of the guns, assets/ui/items/icon_<gun>.png, from the same pieces the models are made of.

    python3 tools/guns/render_icons.py [gaff,sprat] [--out DIR]

256 x 256 on nothing, muzzle down to the left, so that a long gun fills the square and is told apart at 60 pixels."""
import math
import os
import sys

import bpy  # first: the next ones come with it
from mathutils import Matrix, Vector
from PIL import Image

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import export_guns as X  # noqa: E402
import guns_c as G  # noqa: E402
import kit  # noqa: E402
import real as R  # noqa: E402

C, D = bpy.context, bpy.data
TILT = {"pistol": 14, "heavy pistol": 14, "quiet pistol": 24, "machine pistol": 16}  # degrees; the long ones 33


def lamp(name, at, to, size, power, colour=(1, 1, 1)):
    d = D.lights.new(name, "AREA")
    d.size, d.energy, d.color = size, power, colour
    o = D.objects.new(name, d)
    C.scene.collection.objects.link(o)
    o.location = at
    o.rotation_euler = (Vector(to) - Vector(at)).to_track_quat("-Z", "Y").to_euler()


def main():
    names = [a for a in sys.argv[1:2] if not a.startswith("--")]
    out = X.arg("--out", os.path.join(X.GAME, "assets/ui/items"))
    os.makedirs(out, exist_ok=True)
    for m, colour in X.SHELL.items():
        R.LIB[m]["col"] = colour
    for name in names[0].split(",") if names else G.GUNS:
        R.begin()
        build, kind, _, _, wear = G.GUNS[name]
        build()
        objs = [o for p in R.S.parts.values() for o in p["objs"]]
        for m in {m for o in objs for m in o.data.materials}:
            R._build(m, wear)
        pts = [o.matrix_world @ v.co for o in objs for v in o.data.vertices]
        # From the gun's left, a little from the front and above, then the picture itself is turned.
        look = Vector((-1, .30, -.26)).normalized()
        side = look.cross(Vector((0, 0, 1))).normalized()
        up = side.cross(look)
        a = math.radians(TILT.get(kind, 33))
        side, up = side * math.cos(a) - up * math.sin(a), up * math.cos(a) + side * math.sin(a)
        u, v = [p.dot(side) for p in pts], [p.dot(up) for p in pts]
        middle = side * (min(u) + max(u)) / 2 + up * (min(v) + max(v)) / 2 + look * (sum(p.dot(look) for p in pts) / len(pts))
        span = max(max(u) - min(u), max(v) - min(v))
        cam = D.objects.new("cam", D.cameras.new("cam"))
        C.scene.collection.objects.link(cam)
        cam.data.type, cam.data.ortho_scale = "ORTHO", span * 1.07
        cam.matrix_world = Matrix.Translation(middle - look * 4) @ Matrix((side, up, -look)).transposed().to_4x4()
        C.scene.camera = cam
        k = span
        at = lambda s, t, d: middle + (side * s + up * t - look * d) * k  # noqa: E731
        lamp("key", at(-.7, 1.1, 1.2), middle, .9 * k, 38 * k * k, (1, .97, .92))
        lamp("fill", at(1.2, .1, 1.3), middle, 1.4 * k, 14 * k * k, (.86, .93, 1))
        lamp("rim", at(.5, 1.0, -1.1), middle, .8 * k, 46 * k * k, (.80, .90, 1))
        lamp("under", at(-.2, -1.2, .4), middle, 1.0 * k, 10 * k * k, (.80, .90, 1))
        world = D.worlds.new("w")
        world.use_nodes = True
        world.node_tree.nodes["Background"].inputs[0].default_value = (.55, .62, .70, 1)
        world.node_tree.nodes["Background"].inputs[1].default_value = .35
        s = C.scene
        s.world = world
        kit._cycles(48)
        s.cycles.use_denoising = True
        s.render.film_transparent = True
        s.view_settings.view_transform = "Standard"
        s.render.resolution_x = s.render.resolution_y = 768
        s.render.resolution_percentage = 100
        s.render.image_settings.file_format, s.render.image_settings.color_mode = "PNG", "RGBA"
        path = os.path.join(out, f"icon_{name}.png")
        s.render.filepath = path
        bpy.ops.render.render(write_still=True)
        Image.open(path).convert("RGBa").resize((256, 256), Image.LANCZOS).convert("RGBA").save(path)
        print(f"[icon] {name}", flush=True)


if __name__ == "__main__":
    main()

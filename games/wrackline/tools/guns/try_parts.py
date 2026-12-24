#!/usr/bin/env python3
"""Puts finished parts on finished guns, as the game does, and looks at them: from the side and from the front corner.

    python3 tools/guns/try_parts.py gaff+halyard_barrel_long,fid+bodkin_barrel_muffled_3 [--out DIR] [--width 900] [--samples 12]
                                    [--views side,corner,rear,left,low,high] [--close .30] [--sheet NAME --cols 2]
    python3 tools/guns/try_parts.py --measure          how far every barrel that fits a gun reaches past its standard one

"gun+part+part" fits several parts, "gun" alone is the standard gun, "+part" is the part alone. gun+long finds an override of
its own (<part>@<gun>.glb) first, "gun+part!" takes the shared one. --close: only so many metres round the slot of the last part.
"""
import json
import math
import os
import struct
import sys

import numpy as np

HERE = os.path.dirname(os.path.abspath(__file__))
MODELS = os.path.normpath(os.path.join(HERE, "../../assets/models"))
arg = lambda n, d=None: sys.argv[sys.argv.index(n) + 1] if n in sys.argv else d  # noqa: E731
GUNS, PARTS = arg("--guns", os.path.join(MODELS, "stage-03")), [d for d in (arg("--parts"), os.path.join(MODELS, "gun-parts")) if d]      # --parts DIR is looked into first
VIEWS = {"side": (-1, 0, .04), "corner": (-1, -.75, .34), "rear": (-1, .80, .34), "left": (1, 0, .04), "low": (-.8, -.7, -.55), "high": (-.55, -.25, 1), "front": (0, -1, .05),
         "back": (0, 1, .05), "farcorner": (1, -.75, .34), "farrear": (1, .80, .34), "top": (0, -.01, 1), "bottom": (-.02, 0, -1)}

# Models that serve more than the gun they are named after: {part: {gun: whose}}. The stocks with their own tube suit every gun whose whole stock comes off.
SHARED = {"halyard_barrel_long": {"donkey": "longshore"}, "scupper_barrel_short": {"bollard": "windlass"},
          **{f"scupper_stock_{k}": {g: "tube" for g in ("gaff", "longshore", "donkey", "windlass", "bollard")} for k in ("heavy", "folding")}}
RIFLES, SHOTGUNS = ("halyard", "gaff", "longshore", "keelson", "donkey"), ("scupper", "windlass", "bollard")
BARRELS = {**{g: ("halyard_barrel_long", "halyard_barrel_muffled", "halyard_barrel_brake") for g in RIFLES}, **{g: ("scupper_barrel_choke", "scupper_barrel_short") for g in SHOTGUNS},
           **{g: ("bodkin_barrel_long", "bodkin_barrel_muffled") for g in ("bodkin", "fid", "sprat")}, "kedge": ("kedge_barrel_short",)}


def tiers(family):
    return [family + "_1", family, family + "_3"]


def family(part):
    return part[:-2] if part[-2:] in ("_1", "_3") else part


def file_of(gun, part):
    """The model of this part on this gun: an override when there is one."""
    names = [part.rstrip("!") + ".glb"]
    if not part.endswith("!"):
        names = [f"{part}@{own}.glb" for own in (gun, SHARED.get(family(part), {}).get(gun)) if own] + names
    return next((p for p in (os.path.join(d, n) for n in names for d in PARTS) if os.path.exists(p)), os.path.join(PARTS[-1], names[-1]))


class Glb:
    def __init__(self, path):
        b = open(path, "rb").read()
        n = struct.unpack("<I", b[12:16])[0]
        self.doc, self.bin = json.loads(b[20:20 + n]), b[28 + n:]

    def read(self, i):
        a = self.doc["accessors"][i]
        v = self.doc["bufferViews"][a["bufferView"]]
        kind, wide = {5126: np.float32, 5125: np.uint32, 5123: np.uint16, 5121: np.uint8}[a["componentType"]], {"SCALAR": 1, "VEC2": 2, "VEC3": 3, "VEC4": 4, "MAT4": 16}[a["type"]]
        return np.frombuffer(self.bin, kind, a["count"] * wide, v["byteOffset"]).reshape(-1, wide)

    def points(self, mesh=None):
        return np.concatenate([self.read(p["attributes"]["POSITION"]) for m in self.doc["meshes"] if mesh in (None, m["name"]) for p in m["primitives"]])

    def slots(self):
        """Places of the slots, in the space of the file: +y up, the barrel along -z."""
        at = {n["name"]: n["translation"] for n in self.doc["nodes"] if "translation" in n}
        return {n[5:]: np.array([t[0], t[2], -t[1]]) for n, t in at.items() if n.startswith("slot_")}


def measure():
    """Metres every barrel's tip is ahead of the gun's standard one."""
    for gun, families in BARRELS.items():
        g = Glb(os.path.join(GUNS, gun + ".glb"))
        tip, slot = g.points("barrel")[:, 2].min(), g.slots()["barrel"][2]
        for part in (t for f in families for t in tiers(f)):
            p = file_of(gun, part)
            if os.path.exists(p):
                print(f"{gun:10} {part:26} {tip - (Glb(p).points()[:, 2].min() + slot):+.3f}   {os.path.basename(p)}")


def main():
    import bpy
    from mathutils import Matrix, Vector
    from PIL import Image, ImageDraw
    C, D = bpy.context, bpy.data
    out, views, close = arg("--out", "/tmp/work/parts"), arg("--views", "side,corner").split(","), arg("--close")
    wide, samples = int(arg("--width", 900)), int(arg("--samples", 12))
    os.makedirs(out, exist_ok=True)

    def load(path, skip=(), at=(0, 0, 0)):
        before = set(D.objects)
        bpy.ops.import_scene.gltf(filepath=path)
        new = [o for o in D.objects if o not in before]
        graph, turn, objs = C.evaluated_depsgraph_get(), Matrix.Rotation(math.pi, 4, "Z"), []
        for o in new:
            if o.type != "MESH" or o.name.startswith("Icosphere") or o.name.split(".")[0] in skip:
                continue
            me = D.meshes.new_from_object(o.evaluated_get(graph), preserve_all_data_layers=True, depsgraph=graph)
            me.transform(Matrix.Translation(at) @ turn @ o.matrix_world)
            for m in me.materials:                      # the game draws no backs
                m.use_backface_culling = True
            q = D.objects.new("try", me)
            C.scene.collection.objects.link(q)
            objs.append(q)
        for o in new:
            D.objects.remove(o)
        return objs

    def picture(objs, view, path, focus):
        look = Vector(VIEWS[view]).normalized()
        cam = D.objects.new("cam", D.cameras.new("cam"))
        C.scene.collection.objects.link(cam)
        C.scene.camera = cam
        cam.data.type, cam.data.clip_start, cam.data.clip_end = "ORTHO" if view in ("side", "left", "front", "back", "top", "bottom") else "PERSP", .01, 50
        cam.rotation_euler = look.to_track_quat("Z", "Y").to_euler()
        turn = cam.rotation_euler.to_matrix().transposed()
        pts = [turn @ v.co for o in objs for v in o.data.vertices]
        lo, hi = [min(p[i] for p in pts) for i in range(3)], [max(p[i] for p in pts) for i in range(3)]
        mid = turn.transposed() @ Vector([(a + b) / 2 for a, b in zip(lo, hi)])
        across = max(hi[0] - lo[0], 2 * (hi[1] - lo[1])) * 1.06
        if close:
            mid, across = focus, float(close)
        cam.data.ortho_scale, cam.data.lens = across, 90
        cam.location = mid + look * across * 90 / 36 * (1.0 if close else 1.12)
        s = C.scene
        s.render.engine, s.cycles.samples, s.cycles.use_denoising = "CYCLES", samples, True
        s.cycles.max_bounces, s.render.resolution_x, s.render.resolution_y = 3, wide, wide // 2
        s.view_settings.view_transform = "AgX"
        s.render.filepath = path
        bpy.ops.render.render(write_still=True)
        D.objects.remove(cam)

    def light():
        w = D.worlds.new("w")
        C.scene.world = w
        w.use_nodes = True
        nt = w.node_tree
        c, m, r, b = (nt.nodes.new("ShaderNode" + k) for k in ("TexCoord", "SeparateXYZ", "ValToRGB", "Background"))
        nt.links.new(c.outputs["Generated"], m.inputs[0])
        nt.links.new(m.outputs["Z"], r.inputs[0])
        r.color_ramp.elements[0].color, r.color_ramp.elements[0].position = (.13, .12, .11, 1), .0
        r.color_ramp.elements[1].color, r.color_ramp.elements[1].position = (.62, .68, .74, 1), .75
        nt.links.new(r.outputs[0], b.inputs[0])
        b.inputs[1].default_value = 1.1
        nt.links.new(b.outputs[0], next(n for n in nt.nodes if n.type == "OUTPUT_WORLD").inputs[0])
        for turn, power, size in (((.75, -.25, .5), 2.6, .12), ((1.0, .3, -2.4), 1.0, .4)):
            sun = D.objects.new("sun", D.lights.new("sun", "SUN"))
            sun.data.energy, sun.data.angle, sun.rotation_euler = power, size, turn
            C.scene.collection.objects.link(sun)

    tiles = []
    for job in sys.argv[1].split(","):
        gun, *fitted = job.split("+")
        bpy.ops.wm.read_factory_settings(use_empty=True)
        light()
        objs, focus = [], Vector()
        slots = Glb(os.path.join(GUNS, gun + ".glb")).slots() if gun else {}
        which = [next(k for k in ("barrel", "magazine", "sight", "stock") if f"_{k}_" in p) for p in fitted]
        skip = set(which) | ({"foretip"} if any("scupper_barrel_short" in p for p in fitted) else set())
        if gun:
            objs += load(os.path.join(GUNS, gun + ".glb"), skip)
        for part, slot in zip(fitted, which):
            x, y, z = slots.get(slot, (0, 0, 0))
            focus = Vector((-x, z, y))
            new = load(file_of(gun, part), at=focus)
            objs += new
            if close and "--middle" in sys.argv:
                pts = [v.co for o in new for v in o.data.vertices]
                focus = Vector([(min(p[i] for p in pts) + max(p[i] for p in pts)) / 2 for i in range(3)])
        for view in views:
            path = os.path.join(out, f"{job.replace('+', '-').strip('-')}_{view}.png")
            picture(objs, view, path, focus)
            tiles.append((job, view, path))
    if arg("--sheet"):
        cols = int(arg("--cols", len(views)))
        rows = -(-len(tiles) // cols)
        sheet = Image.new("RGB", (cols * wide, rows * (wide // 2)))
        pen = ImageDraw.Draw(sheet)
        for i, (job, view, path) in enumerate(tiles):
            x, y = i % cols * wide, i // cols * (wide // 2)
            sheet.paste(Image.open(path).convert("RGB"), (x, y))
            pen.text((x + 8, y + 6), f"{job}  {view}", fill=(255, 255, 255))
        sheet.save(os.path.join(out, arg("--sheet") + ".jpg"), quality=90)


if __name__ == "__main__":
    measure() if "--measure" in sys.argv else main()

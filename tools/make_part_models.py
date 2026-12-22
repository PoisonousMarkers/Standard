#!/usr/bin/env python3
"""Generates the stand-in machine and gun built from separate parts (standard library only):

  sandbox/assets/models/rover.glb         a small wheeled machine: parts, lights, simpler versions
  sandbox/assets/models/gun.glb           a gun with five slots, and a standard part in each
  sandbox/assets/models/gun_*.glb         parts for those slots
  tests/data/rover_rig.glb                the same machine, but skinned to bones

Run from anywhere: python3 tools/make_part_models.py
They are boxes and cylinders on purpose. What matters is how they are put together and named,
the way engine/src/render/Model.h (PartName) and engine/src/scene/ModelParts.h expect it.
Forward is -Z, up is +Y, metres; "_L" is on -X.
"""
import math
import os

from make_skinned_models import ARRAY_BUFFER, ELEMENT_ARRAY_BUFFER, ROOT, U8, U16, Gltf, cross, dot, normalize, sub


class Shape:
    """Flat-shaded triangles around the origin of the node they go on."""

    def __init__(self):
        self.pos, self.nrm = [], []

    def tri(self, points, outward):
        a, b, c = points
        n = normalize(cross(sub(b, a), sub(c, a)))
        if dot(n, outward) < 0:
            b, c, n = c, b, (-n[0], -n[1], -n[2])
        self.pos += [a, b, c]
        self.nrm += [n] * 3

    def quad(self, a, b, c, d, outward):
        self.tri((a, b, c), outward)
        self.tri((a, c, d), outward)

    def box(self, size, at=(0, 0, 0), top=1.0):
        """`top` narrows the upper face, for sloped plates."""
        x, y, z = (s / 2 for s in size)
        lo = [(sx * x, -y, sz * z) for sx, sz in ((-1, -1), (1, -1), (1, 1), (-1, 1))]
        hi = [(px * top, y, pz * top) for px, _, pz in lo]
        lo, hi = ([(p[0] + at[0], p[1] + at[1], p[2] + at[2]) for p in ring] for ring in (lo, hi))
        self.quad(*lo, (0, -1, 0))
        self.quad(*hi, (0, 1, 0))
        for k, outward in enumerate(((0, 0, -1), (1, 0, 0), (0, 0, 1), (-1, 0, 0))):
            self.quad(lo[k], lo[(k + 1) % 4], hi[(k + 1) % 4], hi[k], outward)
        return self

    def rod(self, axis, radius, length, at=(0, 0, 0), sides=12, end_radius=None):
        """A cylinder along axis "x", "y" or "z", centred on `at`; end_radius: at the + end."""
        end_radius = radius if end_radius is None else end_radius

        def place(along, r, k):
            a = math.tau * (k + 0.5) / sides
            u, v = r * math.cos(a), r * math.sin(a)
            p = {"x": (along, u, v), "y": (u, along, v), "z": (u, v, along)}[axis]
            return tuple(p[i] + at[i] for i in range(3))

        unit = {"x": (1, 0, 0), "y": (0, 1, 0), "z": (0, 0, 1)}[axis]
        ends = [tuple(at[i] + unit[i] * s * length / 2 for i in range(3)) for s in (-1, 1)]
        for k in range(sides):
            a, b = place(-length / 2, radius, k), place(-length / 2, radius, k + 1)
            c, d = place(length / 2, end_radius, k + 1), place(length / 2, end_radius, k)
            mid = tuple((a[i] + b[i]) / 2 - ends[0][i] for i in range(3))
            self.quad(a, b, c, d, mid)
            self.tri((ends[0], a, b), tuple(-u for u in unit))
            self.tri((ends[1], c, d), unit)
        return self


class PartFile:
    """Objects, empties and lights under each other, as they come out of Blender."""

    def __init__(self, rigged=False):
        self.g = Gltf()
        self.g.doc["asset"]["generator"] = "make_part_models.py"
        self.rigged = rigged
        self.nodes, self.at, self.shared, self.lights, self.skinned = {}, {}, {}, [], []
        self.materials = {}

    def material(self, name, color, metallic=0.0, roughness=0.7, glow=None, strength=1.0):
        index = self.g.material(name, color, metallic, roughness, glow)
        if glow and strength != 1.0:
            self.g.doc["materials"][index]["extensions"] = {"KHR_materials_emissive_strength": {"emissiveStrength": strength}}
            self.use("KHR_materials_emissive_strength")
        self.materials[name] = index

    def use(self, extension):
        used = self.g.doc.setdefault("extensionsUsed", [])
        if extension not in used:
            used.append(extension)

    def add(self, name, under=None, at=(0, 0, 0), light=None):
        """An empty (a bone in a rigged file)."""
        fields = {"name": name}
        if any(at):
            fields["translation"] = list(at)
        if light:
            self.lights.append(dict(light, name=name))
            fields["extensions"] = {"KHR_lights_punctual": {"light": len(self.lights) - 1}}
            self.use("KHR_lights_punctual")
        node = self.g.node(**fields)
        if under is None:
            self.g.doc["scenes"][0]["nodes"].append(node)
            self.at[name] = tuple(at)
        else:
            self.g.doc["nodes"][self.nodes[under]].setdefault("children", []).append(node)
            self.at[name] = tuple(self.at[under][i] + at[i] for i in range(3))
        self.nodes[name] = node
        return node

    def part(self, name, under, shape, material, at=(0, 0, 0), copy_of=None, bone=False):
        """An object with a mesh. copy_of: uses that object's mesh (Blender: Alt+D)."""
        if self.rigged:
            if bone:
                self.add(name, under, at)
            self.skinned.append((name, name if bone else under, shape, material, (0, 0, 0) if bone else at))
            return
        node = self.g.doc["nodes"][self.add(name, under, at)]
        if copy_of:
            node["mesh"] = self.shared[copy_of]
            return
        self.g.doc["meshes"].append({"name": name, "primitives": [self.primitive(shape, material)]})
        self.shared[name] = node["mesh"] = len(self.g.doc["meshes"]) - 1

    def primitive(self, shape, material, move=(0, 0, 0), joint=None):
        pos = [tuple(p[i] + move[i] for i in range(3)) for p in shape.pos]
        attributes = {"POSITION": self.g.accessor(pos, "VEC3", target=ARRAY_BUFFER, minmax=True),
                      "NORMAL": self.g.accessor(shape.nrm, "VEC3", target=ARRAY_BUFFER)}
        if joint is not None:
            attributes["JOINTS_0"] = self.g.accessor([(joint, 0, 0, 0)] * len(pos), "VEC4", U8, ARRAY_BUFFER)
            attributes["WEIGHTS_0"] = self.g.accessor([(1.0, 0.0, 0.0, 0.0)] * len(pos), "VEC4", target=ARRAY_BUFFER)
        return {"attributes": attributes, "material": self.materials[material],
                "indices": self.g.accessor(list(range(len(pos))), "SCALAR", U16, ELEMENT_ARRAY_BUFFER)}

    def write(self, path):
        if self.rigged:
            bones = [n for n in self.nodes if not any(self.nodes[n] == i for i, node in enumerate(self.g.doc["nodes"]) if "extensions" in node)]
            binds = [(1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0) + tuple(-c for c in self.at[b]) + (1,) for b in bones]
            self.g.doc["skins"].append({"joints": [self.nodes[b] for b in bones], "inverseBindMatrices": self.g.accessor(binds, "MAT4")})
            for name, bone, shape, material, at in self.skinned:
                move = tuple(self.at[bone][i] + at[i] for i in range(3))
                self.g.doc["meshes"].append({"name": name, "primitives": [self.primitive(shape, material, move, bones.index(bone))]})
                node = self.g.node(name=name, mesh=len(self.g.doc["meshes"]) - 1, skin=0)
                self.g.doc["scenes"][0]["nodes"].append(node)
        if self.lights:
            self.g.doc["extensions"] = {"KHR_lights_punctual": {"lights": self.lights}}
        self.g.write_glb(path)


def spot(color, intensity, reach, degrees):
    return {"type": "spot", "color": list(color), "intensity": intensity, "range": reach,
            "spot": {"outerConeAngle": math.radians(degrees / 2), "innerConeAngle": math.radians(degrees / 4)}}


def point(color, intensity, reach):
    return {"type": "point", "color": list(color), "intensity": intensity, "range": reach}


WHITE, AMBER = (0.9, 0.95, 1.0), (1.0, 0.22, 0.01)


def bolts(places, axis, radius=0.022, length=0.03):
    shape = Shape()
    for at in places:
        shape.rod(axis, radius, length, at, sides=6)
    return shape


# --- The machine -------------------------------------------------------------------------

def make_rover(path, rigged=False):
    f = PartFile(rigged)
    f.material("paint", (0.30, 0.34, 0.20), 0.1, 0.65)
    f.material("plate", (0.42, 0.44, 0.36), 0.35, 0.5)
    f.material("dark", (0.045, 0.047, 0.05), 0.5, 0.55)
    f.material("rubber", (0.02, 0.02, 0.022), 0.0, 0.9)
    f.material("steel", (0.45, 0.45, 0.46), 0.9, 0.35)
    f.material("burnt", (0.03, 0.022, 0.018), 0.0, 0.95)
    f.material("lamp", (0.16, 0.17, 0.18), 0.0, 0.3, WHITE, 5.0)
    f.material("core", (0.16, 0.06, 0.01), 0.0, 0.4, AMBER, 1.6)

    f.add("root")
    f.add("hull", "root", (0, 0.72, 0))
    # The body: what is left when everything else has come off. Bolts and seams in the same paint
    # join it; the pipes are only there up close; far away it is a single box.
    f.part("body", "hull", Shape().box((1.1, 0.5, 2.2)).box((0.9, 0.16, 1.7), (0, 0.33, 0.1), top=0.88), "paint")
    f.part("body.bolts", "hull", bolts([(x, 0.255, z) for x in (-0.5, 0.5) for z in (-0.95, -0.6, -0.2, 0.2, 0.6, 0.95)], "y"), "paint")
    f.part("body.frame", "hull", Shape().box((0.9, 0.12, 2.0), (0, -0.3, 0)).rod("x", 0.05, 1.5, (0, -0.33, -0.7)).rod("x", 0.05, 1.5, (0, -0.33, 0.7)), "dark")
    pipes = Shape()
    for x in (-0.36, -0.28, 0.28, 0.36):
        pipes.rod("z", 0.022, 1.5, (x, 0.43, 0.1), sides=8)
    f.part("body.detail_pipes", "hull", pipes, "steel")
    f.part("body.lod1", "hull", Shape().box((1.1, 0.5, 2.2)).box((0.9, 0.16, 1.7), (0, 0.33, 0.1), top=0.88), "paint")
    f.part("body.lod2", "hull", Shape().box((1.1, 0.68, 2.2), (0, 0.06, 0)), "paint")

    # Armour: each plate is a whole block that can fly off, with what it leaves behind under it.
    f.part("plate_front", "hull", Shape().box((1.0, 0.52, 0.09), (0, 0, 0)), "plate", (0, 0.0, -1.16))
    f.part("plate_front.bolts", "hull", bolts([(x, y, -1.215) for x in (-0.42, 0, 0.42) for y in (-0.19, 0.19)], "z"), "plate")
    f.part("scar_plate_front", "hull", Shape().box((0.86, 0.4, 0.02)), "burnt", (0, 0, -1.108))
    for side, x in (("L", -1), ("R", 1)):
        f.part("plate_" + side, "hull", Shape().box((0.09, 0.44, 1.5)), "plate", (x * 0.6, 0.02, 0.05))
        f.part("plate_%s.bolts" % side, "hull", bolts([(x * 0.655, y, z) for y in (-0.13, 0.17) for z in (-0.6, -0.2, 0.3, 0.7)], "x"), "plate")

    # The weak point sits behind the front plate and is the only thing that is amber.
    f.part("weak_core", "hull", Shape().rod("z", 0.15, 0.06, sides=16), "core", (0, 0, -1.115))
    # Its light is well in front of it: right on top it would bleach the core white.
    f.add("weak_core.light", "hull", (0, 0.05, -1.6), point(AMBER, 0.9, 2.5))

    f.add("turret", "hull", (0, 0.41, 0.15))
    f.part("body_ring", "hull", Shape().rod("y", 0.36, 0.06, sides=20), "dark", (0, 0.42, 0.15))
    f.part("body_turret", "turret", Shape().box((0.62, 0.3, 0.7), (0, 0.18, 0), top=0.8), "paint")
    f.part("eye_lamp", "turret", Shape().rod("z", 0.075, 0.06, sides=14), "lamp", (-0.17, 0.2, -0.35))
    f.add("eye_lamp.light", "turret", (-0.17, 0.2, -0.39), spot(WHITE, 7.0, 12.0, 55))
    f.add("gun", "turret", (0.13, 0.17, -0.3))
    f.part("part_gun", "gun", Shape().box((0.15, 0.17, 0.36), (0, 0, -0.08)).rod("z", 0.042, 0.8, (0, 0, -0.62)).rod("z", 0.06, 0.12, (0, 0, -1.0)), "dark")
    f.add("muzzle", "gun", (0, 0, -1.07))

    wheel = Shape().rod("x", 0.34, 0.24, sides=18)
    for name, x, z in (("wheel_FL", -1, -0.7), ("wheel_FR", 1, -0.7), ("wheel_BL", -1, 0.7), ("wheel_BR", 1, 0.7)):
        f.part(name, "root", wheel, "rubber", (x * 0.82, 0.34, z), copy_of=None if name == "wheel_FL" else "wheel_FL", bone=True)
        hub = Shape().rod("x", 0.16, 0.27, sides=8).box((0.275, 0.09, 0.4))
        f.part(name + ".hub", name, hub, "steel", copy_of=None if name == "wheel_FL" else "wheel_FL.hub")

    f.part("wreck_hull", "hull", Shape().box((1.0, 0.3, 2.0), (0, -0.12, 0), top=0.8), "burnt")
    f.write(path)


# --- The gun -----------------------------------------------------------------------------

def gun_file():
    f = PartFile()
    f.material("body", (0.10, 0.11, 0.12), 0.6, 0.45)
    f.material("grip", (0.16, 0.10, 0.06), 0.0, 0.8)
    f.material("steel", (0.35, 0.35, 0.36), 0.9, 0.35)
    f.material("mark", (0.55, 0.30, 0.10), 0.2, 0.6)
    f.material("dot", (0.10, 0.45, 0.35), 0.0, 0.3, (0.1, 1.0, 0.7), 3.0)
    return f


def make_gun(path):
    f = gun_file()
    f.add("gun")
    f.part("receiver", "gun", Shape().box((0.055, 0.085, 0.34)).box((0.035, 0.012, 0.30), (0, 0.048, 0)), "body")
    f.part("receiver.pins", "gun", bolts([(0.029, y, z) for y in (-0.02, 0.02) for z in (-0.12, 0.0, 0.12)], "x", 0.006, 0.006), "body")
    for slot, at in (("barrel", (0, 0.01, -0.17)), ("magazine", (0, -0.0425, -0.06)), ("sight", (0, 0.054, -0.02)),
                     ("grip", (0, -0.0425, 0.11)), ("stock", (0, 0, 0.17))):
        f.add("slot_" + slot, "gun", at)
    # The standard parts, named like their slots: whatever is fitted takes their place.
    f.part("barrel", "slot_barrel", Shape().rod("z", 0.012, 0.26, (0, 0, -0.13)).box((0.04, 0.045, 0.14), (0, -0.002, -0.07)), "steel")
    f.add("muzzle", "slot_barrel", (0, 0, -0.26))
    f.part("magazine", "slot_magazine", Shape().box((0.03, 0.13, 0.055), (0, -0.065, 0)), "steel")
    f.part("sight", "slot_sight", Shape().box((0.006, 0.022, 0.008), (0, 0.011, -0.10)).box((0.02, 0.016, 0.008), (0, 0.008, 0.10)), "steel")
    f.add("eye", "slot_sight", (0, 0.022, 0.2))
    f.part("grip", "slot_grip", Shape().box((0.034, 0.1, 0.045), (0, -0.05, 0.005)), "grip")
    f.part("stock", "slot_stock", Shape().box((0.03, 0.05, 0.16), (0, -0.01, 0.08)).box((0.036, 0.11, 0.02), (0, -0.03, 0.17)), "grip")
    f.write(path)


def make_gun_part(path, build):
    """One part for a slot: its own origin sits on the slot."""
    f = gun_file()
    build(f)
    f.write(path)


def barrel_long(f):
    f.add("barrel_long")
    f.part("tube", "barrel_long", Shape().rod("z", 0.013, 0.46, (0, 0, -0.23)).box((0.044, 0.05, 0.24), (0, -0.002, -0.12)), "steel")
    f.part("tube.bands", "barrel_long", Shape().rod("z", 0.019, 0.02, (0, 0, -0.3)).rod("z", 0.019, 0.02, (0, 0, -0.4)), "mark")
    f.add("muzzle", "barrel_long", (0, 0, -0.46))
    f.add("slot_muzzle", "barrel_long", (0, 0, -0.46))


def barrel_short(f):
    f.add("barrel_short")
    f.part("tube", "barrel_short", Shape().rod("z", 0.018, 0.12, (0, 0, -0.06), end_radius=0.012), "mark")
    f.add("muzzle", "barrel_short", (0, 0, -0.12))


def muffler(f):
    f.add("muffler")
    f.part("can", "muffler", Shape().rod("z", 0.024, 0.17, (0, 0, -0.085), sides=16), "body")
    f.add("muzzle", "muffler", (0, 0, -0.17))


def magazine_drum(f):
    f.add("magazine_drum")
    f.part("drum", "magazine_drum", Shape().box((0.03, 0.05, 0.05), (0, -0.025, 0)).rod("x", 0.065, 0.06, (0, -0.1, 0), sides=20), "mark")


def sight_dot(f):
    f.add("sight_dot")
    f.part("housing", "sight_dot", Shape().box((0.03, 0.012, 0.05), (0, 0.006, 0)).box((0.004, 0.035, 0.012), (-0.017, 0.028, -0.01))
           .box((0.004, 0.035, 0.012), (0.017, 0.028, -0.01)).box((0.038, 0.004, 0.012), (0, 0.047, -0.01)), "body")
    f.part("lens", "sight_dot", Shape().rod("z", 0.004, 0.002, (0, 0, 0), sides=8), "dot", (0, 0.029, -0.01))
    f.add("eye", "sight_dot", (0, 0.029, 0.2))


def grip_angled(f):
    f.add("grip_angled")
    f.part("handle", "grip_angled", Shape().box((0.036, 0.05, 0.045), (0, -0.025, 0.004)).box((0.036, 0.06, 0.045), (0, -0.075, 0.018)), "mark")


def stock_heavy(f):
    f.add("stock_heavy")
    f.part("butt", "stock_heavy", Shape().box((0.04, 0.09, 0.2), (0, -0.025, 0.1)).box((0.046, 0.13, 0.03), (0, -0.035, 0.215)), "mark")


if __name__ == "__main__":
    models = os.path.join(ROOT, "sandbox", "assets", "models")
    make_rover(os.path.join(models, "rover.glb"))
    make_rover(os.path.join(ROOT, "tests", "data", "rover_rig.glb"), rigged=True)
    make_gun(os.path.join(models, "gun.glb"))
    for build in (barrel_long, barrel_short, muffler, magazine_drum, sight_dot, grip_angled, stock_heavy):
        make_gun_part(os.path.join(models, "gun_%s.glb" % build.__name__), build)

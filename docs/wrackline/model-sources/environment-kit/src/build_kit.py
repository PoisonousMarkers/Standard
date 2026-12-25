"""Build the first layout-independent Flats pieces.

  python build_kit.py OUT_DIR CODEX_TEXTURE_DIR      (Python 3.13 with bpy 5.3.1)
  blender -b -P build_kit.py -- OUT_DIR CODEX_TEXTURE_DIR

Writes OUT_DIR/assets/models/env/*.glb, OUT_DIR/src/flats-kit-01.blend and OUT_DIR/src/manifest.json.
The two concrete and steel pictures are Codex's pilot pictures, used unchanged.
Blender axes here: X along the piece, Y front, Z up. In the GLB the front is -Z and up is +Y.
"""
from pathlib import Path
import json, math, shutil, struct, sys
import bpy, bmesh
from mathutils import Matrix, Vector

args = sys.argv[sys.argv.index("--") + 1:] if "--" in sys.argv else sys.argv[1:]
OUT, CODEX = Path(args[0]).resolve(), Path(args[1]).resolve()
MODELS, TEXTURES = OUT / "assets/models/env", OUT / "assets/textures/env"
for folder in (MODELS, TEXTURES, OUT / "src"):
    folder.mkdir(parents=True, exist_ok=True)
PICTURES = {"cast": "flats_cast_albedo.png", "steel": "flats_steel_albedo.png"}
shutil.copyfile(CODEX / "Flats_cast_04x08.png", TEXTURES / PICTURES["cast"])
shutil.copyfile(CODEX / "Flats_steel_04x08.png", TEXTURES / PICTURES["steel"])

bpy.ops.wm.read_factory_settings(use_empty=True)
scene = bpy.context.scene
scene.unit_settings.system = "METRIC"

# Seals, recesses and bolt heads share the steel material: every corner of such a face
# points at one spot of the steel picture, a dark one or a light one.
SPOT = {"seal": (0.5156, 0.0339), "rim": (0.5365, 0.6536)}


def material(name, picture, metallic, roughness):
    m = bpy.data.materials.new(name)
    m.use_nodes = True
    m.use_backface_culling = True
    shader = m.node_tree.nodes["Principled BSDF"]
    shader.inputs["Metallic"].default_value = metallic
    shader.inputs["Roughness"].default_value = roughness
    if picture:
        tex = m.node_tree.nodes.new("ShaderNodeTexImage")
        tex.image = bpy.data.images.load(str(TEXTURES / PICTURES[picture]))
        m.node_tree.links.new(tex.outputs["Color"], shader.inputs["Base Color"])
    return m


CAST = material("Flats / Cast", "cast", 0.0, 0.82)
STEEL = material("Flats / Steel", "steel", 0.35, 0.62)
COLLISION = material("Flats / Collision", None, 0.0, 1.0)
box_shader = COLLISION.node_tree.nodes["Principled BSDF"]
box_shader.inputs["Base Color"].default_value = (0, 0, 0, 1)
box_shader.inputs["Alpha"].default_value = 0.0
COLLISION.surface_render_method = "DITHERED"


class Piece:
    def __init__(self, name, size, origin):
        self.name, self.size, self.origin = name, size, origin
        self.verts, self.faces, self.keys, self.boxes = [], [], [], []

    def emit(self, bm, key, place):
        bm.verts.index_update()
        start = len(self.verts)
        self.verts += [place @ v.co for v in bm.verts]
        for f in bm.faces:
            self.faces.append([start + v.index for v in f.verts])
            self.keys.append(key)
        bm.free()

    def box(self, key, centre, size, bevel=0.0, frame=Matrix()):
        bm = bmesh.new()
        bmesh.ops.create_cube(bm, size=1)
        for v in bm.verts:
            v.co = Vector(a * b for a, b in zip(v.co, size))
        if bevel:
            bmesh.ops.bevel(bm, geom=list(bm.edges), offset=min(bevel, min(size) * 0.43), segments=1, affect="EDGES")
        self.emit(bm, key, frame @ Matrix.Translation(centre))

    def bolt(self, frame, x, y, z, r):
        """A dark round recess with a hexagon head, facing +Y of the frame. Never stands proud of y."""
        for key, radius, depth, sides, back in (("seal", r, 0.005, 8, 0.0035), ("rim", r * 0.66, 0.006, 6, 0.003)):
            bm = bmesh.new()
            bmesh.ops.create_cone(bm, cap_ends=True, segments=sides, radius1=radius, radius2=radius, depth=depth)
            bmesh.ops.rotate(bm, verts=list(bm.verts), matrix=Matrix.Rotation(-math.pi / 2, 3, "X"))
            self.emit(bm, key, frame @ Matrix.Translation((x, y - back, z)))

    def face(self, frame, width, h, bays, courses, base, cap, pockets=True):
        """Panels, posts, seal and bolts on one side. The frame's y = 0 is the outer face, +Y outward."""
        self.box("seal", (0, -0.017, h - cap - 0.011), (width - 0.064, 0.009, 0.017), frame=frame)
        bay = width / bays
        low, high = base + 0.015, h - cap - 0.024
        course = (high - low) / courses
        for i in range(bays):
            cx = -width / 2 + bay * (i + 0.5)
            for k in range(courses):
                cz = low + course * (k + 0.5)
                self.box("cast", (cx, -0.017, cz), (bay - 0.27, 0.022, course - 0.012), 0.011, frame)
                for sx in (-1, 1):
                    for sz in (-1, 1):
                        self.bolt(frame, cx + sx * (bay / 2 - 0.205), -0.0055, cz + sz * (course / 2 - 0.075), 0.019)
            if pockets:
                for sx in (-1, 1):
                    x, z = cx + sx * bay * 0.264, h - cap - 0.156
                    self.box("seal", (x, -0.0045, z), (0.178, 0.003, 0.051), frame=frame)
                    self.box("steel", (x, -0.0025, z + 0.010), (0.132, 0.002, 0.015), frame=frame)
        for i in range(bays + 1):
            inset = 0.074 if i == 0 else -0.074 if i == bays else 0.0
            x = -width / 2 + bay * i + inset
            self.box("steel", (x, -0.017, (low + high) / 2), (0.082, 0.019, high - low), 0.007, frame)
            for z in (low + 0.068, high - 0.068):
                self.bolt(frame, x, -0.0055, z, 0.018)

    def block(self, centre_x, w, d, h, base, cap):
        """Core, foot and an unbroken cap with one level top."""
        self.box("cast", (centre_x, 0, h / 2), (w - 0.005 if self.origin == "left end" else w - 0.048, d - 0.048, h - 0.1), 0.014)
        self.box("cast", (centre_x, 0, h - cap / 2), (w, d, cap), 0.012)
        self.box("cast", (centre_x, 0, base / 2), (w, d, base), 0.012)
        self.boxes.append(((centre_x, 0, h / 2), (w, d, h)))


def side(angle, distance, x=0.0):
    """Frame of a vertical side: turned about Z, then moved outward."""
    return Matrix.Translation((x, 0, 0)) @ Matrix.Rotation(angle, 4, "Z") @ Matrix.Translation((0, distance, 0))


def cover(name, d, h, courses):
    p = Piece(name, (4, d, h), "left end")
    p.block(2, 4, d, h, 0.21, 0.152)
    for angle in (0, math.pi):
        p.face(side(angle, d / 2, 2), 4, h, 2, courses, 0.21, 0.152)
    return p


def plinth(name, w, d, h, bays_w, bays_d, pockets):
    p = Piece(name, (w, d, h), "middle")
    p.block(0, w, d, h, 0.17, 0.14)
    for angle, width, distance, bays in ((0, w, d / 2, bays_w), (math.pi, w, d / 2, bays_w),
                                         (math.pi / 2, d, w / 2, bays_d), (-math.pi / 2, d, w / 2, bays_d)):
        p.face(side(angle, distance), width, h, bays, 1, 0.17, 0.14, pockets)
    return p


def add_uvs(mesh, keys):
    """The pilot's rule: one picture spans 4 m along and 8 m up, stains follow the height.
    The back is shifted along the picture, so a piece turned round looks different."""
    layer = mesh.uv_layers.new(name="UV0")
    for face, key in zip(mesh.polygons, keys):
        n = face.normal
        axis = max(range(3), key=lambda k: abs(n[k]))
        for li in face.loop_indices:
            if key in SPOT:
                layer.data[li].uv = SPOT[key]
                continue
            p = mesh.vertices[mesh.loops[li].vertex_index].co
            if axis == 2:
                u, v = p.x / 4, (p.y + (4.95 if p.z > 0.05 else 1.75)) / 8
            else:
                u = (p.y if axis == 0 else p.x) / 4 + (0.27 if n[axis] < 0 else 0.0) + (0.6 if axis == 0 else 0.0)
                v = max(0.004, p.z / 8)
            layer.data[li].uv = (u, v)


def share_pictures(path):
    """Take the pictures Blender packs into the GLB out again, and link the shared files."""
    data = path.read_bytes()
    length = struct.unpack_from("<I", data, 12)[0]
    g = json.loads(data[20:20 + length])
    blob = data[28 + length:]
    for image in g["images"]:
        g["bufferViews"][image.pop("bufferView")]["drop"] = True
        image.pop("mimeType", None)
        image["uri"] = "../../textures/env/" + PICTURES["cast" if "cast" in image["name"] else "steel"]
        image["name"] = Path(image["uri"]).stem
    kept, remap, out = [], {}, b""
    for i, view in enumerate(g["bufferViews"]):
        if view.pop("drop", False):
            continue
        at = view.get("byteOffset", 0)
        remap[i] = len(kept)
        view["byteOffset"] = len(out)
        out += blob[at:at + view["byteLength"]]
        out += b"\0" * (-len(out) % 4)
        kept.append(view)
    g["bufferViews"] = kept
    for accessor in g["accessors"]:
        accessor["bufferView"] = remap[accessor["bufferView"]]
    g["buffers"] = [{"byteLength": len(out)}]
    text = json.dumps(g, separators=(",", ":")).encode()
    text += b" " * (-len(text) % 4)
    path.write_bytes(struct.pack("<4sIIII", b"glTF", 2, 28 + len(text) + len(out), len(text), 0x4E4F534A) + text
                     + struct.pack("<II", len(out), 0x004E4942) + out)


def save(piece, shelf_x):
    collection = bpy.data.collections.new(piece.name)
    scene.collection.children.link(collection)
    mesh = bpy.data.meshes.new(piece.name)
    mesh.from_pydata(piece.verts, [], piece.faces)
    mesh.update()
    assert not mesh.validate(), piece.name
    mesh.materials.append(CAST)
    mesh.materials.append(STEEL)
    for face, key in zip(mesh.polygons, piece.keys):
        face.material_index = 0 if key == "cast" else 1
    add_uvs(mesh, piece.keys)
    objects = [bpy.data.objects.new(piece.name, mesh)]
    for i, (centre, size) in enumerate(piece.boxes, 1):
        name = f"col_{piece.name}_{i}"
        cube = bpy.data.meshes.new(name)
        bm = bmesh.new()
        bmesh.ops.create_cube(bm, size=1)
        for v in bm.verts:
            v.co = Vector(a * b for a, b in zip(v.co, size))
        bm.to_mesh(cube)
        bm.free()
        cube.materials.append(COLLISION)
        ob = bpy.data.objects.new(name, cube)
        ob.location = centre
        ob.display_type = "WIRE"
        ob["collision"] = "box"
        objects.append(ob)
    for ob in objects:
        collection.objects.link(ob)
    bpy.ops.object.select_all(action="DESELECT")
    for ob in objects:
        ob.select_set(True)
    bpy.context.view_layer.update()
    path = MODELS / (piece.name + ".glb")
    bpy.ops.export_scene.gltf(filepath=str(path), export_format="GLB", use_selection=True, export_yup=True,
                              export_animations=False, export_extras=True, export_image_format="AUTO")
    share_pictures(path)
    # Laid out on a shelf in the .blend only. The collection offset keeps the snap point.
    for ob in objects:
        ob.location.x += shelf_x
        ob.hide_render = ob.name.startswith("col_")
    collection.instance_offset = (shelf_x, 0, 0)
    return dict(size_m=piece.size, origin=piece.origin, triangles=sum(len(f) - 2 for f in piece.faces), colliders=len(piece.boxes))


pieces = [
    cover("env_block_high_4", 0.8, 2.5, 2),
    cover("env_block_low_4", 0.6, 1.2, 1),
    plinth("env_pad", 4, 4, 1.0, 2, 2, True),
    plinth("env_step_08", 2, 1.6, 0.8, 1, 1, False),
    plinth("env_step_12", 2, 1.6, 1.2, 1, 1, True),
]
manifest, x = {}, 0.0
for piece in pieces:
    left = 0.0 if piece.origin == "left end" else piece.size[0] / 2
    manifest[piece.name] = save(piece, x + left)
    x += piece.size[0] + 1.5
(OUT / "src/manifest.json").write_text(json.dumps(manifest, indent=2) + "\n")
bpy.context.preferences.filepaths.save_version = 0
blend = str(OUT / "src/flats-kit-01.blend")
bpy.ops.wm.save_as_mainfile(filepath=blend, compress=True)
bpy.ops.file.make_paths_relative()
bpy.ops.wm.save_as_mainfile(filepath=blend, compress=True)
print(json.dumps(manifest, indent=1))

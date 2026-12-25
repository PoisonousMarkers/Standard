"""Test poses on a finished file: python glbpose.py FILE.glb OUT.jpg "pose,pose" [size samples view]. Reads the file as the game does and moves it with rig.pose()."""
import sys, json, struct, math
sys.path.insert(0, "/tmp/a/src")
import bpy, numpy as np
from mathutils import Vector
from PIL import Image
import rig, kit, io
from rig import rx

def read(f):
    b = open(f, "rb").read(); n = struct.unpack("<I", b[12:16])[0]; js = json.loads(b[20:20 + n]); B = b[28 + n:]
    def acc(i):
        a = js["accessors"][i]; v = js["bufferViews"][a["bufferView"]]; t = {5126: np.float32, 5121: np.uint8, 5123: np.uint16, 5125: np.uint32}[a["componentType"]]
        k = {"SCALAR": 1, "VEC2": 2, "VEC3": 3, "VEC4": 4, "MAT4": 16}[a["type"]]
        return np.frombuffer(B, t, a["count"] * k, v.get("byteOffset", 0)).reshape(a["count"], k)
    J = [js["nodes"][j]["name"] for j in js["skins"][0]["joints"]]
    im = [B[js["bufferViews"][q["bufferView"]]["byteOffset"]:][:js["bufferViews"][q["bufferView"]]["byteLength"]] for q in js.get("images", [])]
    out = []
    for m in js["meshes"]:
        for p in m["primitives"]:
            a = p["attributes"]; W = np.zeros((js["accessors"][a["POSITION"]]["count"], len(rig.ORDER)), np.float32)
            ji, jw = acc(a["JOINTS_0"]), acc(a["WEIGHTS_0"])
            for c in range(4): np.add.at(W, (np.arange(len(W)), [rig.IX[J[k]] for k in ji[:, c]]), jw[:, c])
            out.append((m["name"], rig.g2b(acc(a["POSITION"])), rig.g2b(acc(a["NORMAL"])), acc(a["TEXCOORD_0"]), acc(p["indices"]).reshape(-1, 3), W, p["material"]))
    return js, out, im

# in Blender axes of the rest pose: wearer's left +x, front -y, up +z. Turning about +x by a positive angle leans things that stand up backwards... so see each use
AX, AY, AZ = (1, 0, 0), (0, 1, 0), (0, 0, 1)
def arm(s, up, elbow, roll=0, wrist=None, pole=None):
    """up: direction of the upper arm, elbow: bend in degrees, pole: where the elbow's hollow looks (direction of the forearm from the upper arm)."""
    sg = 1 if s == "L" else -1
    d0 = rig.unit(rig.POS["fore_" + s] - rig.POS["arm_" + s]); f0 = np.array([0, -1.0, 0]); f0 = rig.unit(f0 - d0 * (f0 @ d0))
    d = rig.unit(up); p = np.asarray(pole if pole is not None else (0, -1, 0), float); p = rig.unit(p - d * (p @ d))
    B0 = np.stack([d0, f0, np.cross(d0, f0)], 1); B1 = np.stack([d, p, np.cross(d, p)], 1)
    T = {"arm_" + s: B1 @ B0.T, "fore_" + s: rx(np.cross(d0, f0), elbow)}
    H = rx(d0, roll)
    if wrist: H = rx(np.cross(d0, f0), wrist[1]) @ rx(f0, wrist[0]) @ H
    T["hand_" + s] = H
    return T
def fingers(s, a, thumb=None):
    T = {}
    k = rig.POS["little1_" + s] - rig.POS["index1_" + s]; f = rig.POS["grip2_" + s] - rig.POS["grip1_" + s]
    down = np.array([0, 0, -1.0])
    for n in ("index", "grip", "ring", "little"):
        for j, m in ((1, 1), (2, 1.15), (3, .75)):
            f = rig.unit(rig.POS[f"{n}2_{s}"] - rig.POS[f"{n}1_{s}"]); ax = np.cross(f, np.cross(rig.unit(k), f) * (1 if s == "R" else -1)); ax = rig.unit(k - f * (k @ f)) * (-1 if s == "R" else 1)
            T[f"{n}{j}_{s}"] = rx(ax, a * m)
    t = a * .4 if thumb is None else thumb
    f = rig.unit(rig.POS[f"thumb3_{s}"] - rig.POS[f"thumb1_{s}"])
    for j in (2, 3): T[f"thumb{j}_{s}"] = rx(np.cross(f, rig.unit(k)), t)
    return T
def leg(s, fwd, knee, out=0, ankle=0, toe=0):
    sg = 1 if s == "L" else -1
    return {"thigh_" + s: rx(AY, -out * sg) @ rx(AX, -fwd), "shin_" + s: rx(AX, knee), "foot_" + s: rx(AX, -ankle), "toe_" + s: rx(AX, -toe)}
def spine(f=0, t=0, b=0):
    return {n: rx(AZ, t * k) @ rx(AX, f * k) @ rx(AY, b * k) for n, k in (("spine", .3), ("spine2", .3), ("chest", .4))}
def head(yaw=0, nod=0, tilt=0):
    return {n: rx(AZ, yaw * k) @ rx(AX, nod * k) @ rx(AY, tilt * k) for n, k in (("neck", .4), ("head", .6))}
def both(f): return {**f("L"), **f("R")}
def clav(s, up=0, fwd=0):
    sg = 1 if s == "L" else -1
    return {"clav_" + s: rx(AZ, -fwd * sg) @ rx(AY, -up * sg)}
P = {
 "rest": lambda: {},
 "down": lambda: {**both(lambda s: arm(s, ((.10 if s == "L" else -.10), 0, -1), 12)), **both(lambda s: fingers(s, 25))},
 "level": lambda: {**both(lambda s: arm(s, ((.12 if s == "L" else -.12), -1, 0), 5, pole=(0, 0, 1))), **both(lambda s: clav(s, 5, 10)), **both(lambda s: fingers(s, 85))},
 "overhead": lambda: {**both(lambda s: clav(s, 25)), **both(lambda s: arm(s, ((.2 if s == "L" else -.2), -.15, 1), 25, pole=(0, -1, 0))), **head(0, -20)},
 "across": lambda: {**clav("R", 0, 20), **arm("R", (.55, -.8, -.1), 95, pole=(.8, .5, .3)), **arm("L", (.15, .1, -1), 20), **head(35)},
 "elbow": lambda: {**both(lambda s: arm(s, ((.15 if s == "L" else -.15), 0, -1), 140)), **both(lambda s: fingers(s, 80))},
 "rifle": lambda: {**spine(8, -12), **clav("R", 5, 5), **clav("L", 5, 22), **arm("R", (-.45, -.55, -.75), 112, pole=(.5, -.6, .7)), **arm("L", (.12, -.85, -.45), 48, pole=(-.8, -.3, .5)), **head(12, 5, 8), **fingers("R", 55), **fingers("L", 40)},
 "low": lambda: {**spine(5, 5), **arm("R", (-.35, .15, -.9), 80, pole=(.4, -1, .1)), **arm("L", (.25, -.45, -.85), 85, pole=(-.8, -.5, .2)), **fingers("R", 50), **fingers("L", 50)},
 "sprint": lambda: {**spine(20, 12), **arm("L", (.18, -.75, -.6), 95, pole=(-.2, -.3, 1)), **arm("R", (-.2, .8, -.6), 80, pole=(0, -.6, -.6)), **leg("L", -25, 70, 0, -30, 30), **leg("R", 75, 85, 0, 10), **head(0, -15), **both(lambda s: fingers(s, 70))},
 "crouch": lambda: {**spine(35), **both(lambda s: leg(s, 105, 130, 12, 25)), **head(0, -30), **both(lambda s: arm(s, ((.3 if s == "L" else -.3), -.7, -.6), 70))},
 "slide": lambda: {**spine(20), **leg("L", 85, 20, 8, -10), **leg("R", 70, 110, 25), **head(0, -10), **both(lambda s: arm(s, ((.4 if s == "L" else -.4), .3, -.8), 40))},
 "bend": lambda: {**spine(45, 0), **head(60, 20), **both(lambda s: leg(s, 20, 20)), **both(lambda s: arm(s, ((.3 if s == "L" else -.3), -.2, -.9), 20))},
 "twist": lambda: {**spine(-20, 45), **head(70), **leg("L", 0, 0, 40), **leg("R", -30, 10), **both(lambda s: arm(s, ((1 if s == "L" else -1), 0, .1), 90, pole=(0, 0, 1)))},
 "nod": lambda: {**head(0, 45), **both(lambda s: arm(s, ((.3 if s == "L" else -.3), 0, -.9), 15, roll=70 if s == "L" else -70, wrist=(0, 45)))},
 "up": lambda: {**head(30, -45, 15), **both(lambda s: arm(s, ((.9 if s == "L" else -.9), -.2, -.2), 60, roll=-70 if s == "L" else 70, wrist=(20, -45)))},
}
def scene(js, im):
    for o in list(bpy.data.objects): bpy.data.objects.remove(o)
    tex = []
    for i, d in enumerate(im):
        fn = f"/tmp/a/tp/_im{__import__("os").getpid()}_{i}.jpg"; open(fn, "wb").write(d); t = bpy.data.images.load(fn); t.colorspace_settings.name = "sRGB" if i == 0 else "Non-Color"; tex.append(t)
    ms = []
    for q in js["materials"]:
        m = bpy.data.materials.new(q["name"]); m.use_nodes = True; nt = m.node_tree; b = nt.nodes["Principled BSDF"]; pb = q["pbrMetallicRoughness"]
        if "baseColorTexture" in pb and tex:
            def T(i):
                x = nt.nodes.new("ShaderNodeTexImage"); x.image = tex[i]; return x.outputs[0]
            nt.links.new(T(0), b.inputs["Base Color"])
            sp = nt.nodes.new("ShaderNodeSeparateColor"); nt.links.new(T(1), sp.inputs[0]); nt.links.new(sp.outputs[1], b.inputs["Roughness"]); nt.links.new(sp.outputs[2], b.inputs["Metallic"])
            nm = nt.nodes.new("ShaderNodeNormalMap"); nt.links.new(T(2), nm.inputs[1]); nt.links.new(nm.outputs[0], b.inputs["Normal"])
        else:
            b.inputs["Base Color"].default_value = pb.get("baseColorFactor", (1, 1, 1, 1)); b.inputs["Roughness"].default_value = pb.get("roughnessFactor", .6)
        if q.get("emissiveFactor"): b.inputs["Emission Color"].default_value = (*q["emissiveFactor"], 1); b.inputs["Emission Strength"].default_value = 2
        ms.append(m)
    return ms
def mesh(pieces, ms, T, shift=(0, 0, 0), only=None):
    po = rig.pose(T, shift)
    for n, Po, No, uv, tri, W, mi in pieces:
        if only and not n.startswith(only): continue
        Q = rig.skin(Po, W, po)
        N = np.einsum("vb,bij,vj->vi", W, np.stack([po[k][0] for k in rig.ORDER]), No, optimize=True)
        me = bpy.data.meshes.new(n); me.from_pydata(Q.tolist(), [], tri.tolist())
        u = me.uv_layers.new(name="uv"); q = uv[tri.ravel()].copy(); q[:, 1] = 1 - q[:, 1]; u.uv.foreach_set("vector", q.ravel())
        me.shade_smooth(); me.normals_split_custom_set_from_vertices((N / np.maximum(np.linalg.norm(N, axis=1, keepdims=True), 1e-9)).tolist())
        me.materials.append(ms[mi]); o = bpy.data.objects.new(n, me); bpy.context.scene.collection.objects.link(o)
    return po
def light(sm):
    sc = bpy.context.scene; kit._cycles(sm); sc.cycles.use_denoising = True
    sc.view_settings.view_transform, sc.view_settings.look = "Standard", "None"
    sc.world = bpy.data.worlds.new("w"); sc.world.use_nodes = True; sc.world.node_tree.nodes["Background"].inputs[0].default_value = (.42, .45, .48, 1)
def shoot(path, d, c, sp, w, h):
    sc = bpy.context.scene; d = Vector(d).normalized()
    if "k" not in bpy.data.objects:
        L = bpy.data.lights.new("k", "SUN"); L.energy, L.angle = 3.0, .15; sc.collection.objects.link(bpy.data.objects.new("k", L))
        cam = bpy.data.cameras.new("c"); cam.type = "ORTHO"; sc.collection.objects.link(bpy.data.objects.new("c", cam))
    k, co = bpy.data.objects["k"], bpy.data.objects["c"]
    co.data.ortho_scale = sp * max(1, w / h) if w > h else sp; co.location = Vector(c) + d * 5; co.rotation_euler = d.to_track_quat("Z", "Y").to_euler(); sc.camera = co
    k.rotation_euler = (d + Vector((0, 0, .8)) + d.cross(Vector((0, 0, 1))) * -.7).to_track_quat("Z", "Y").to_euler()
    sc.render.resolution_x, sc.render.resolution_y = w, h; sc.render.image_settings.file_format = "JPEG"; sc.render.image_settings.quality = 92; sc.render.filepath = path; bpy.ops.render.render(write_still=True)
VIEW = dict(f=(-.45, -1, .12), b=(.5, 1, .2), l=(1, -.25, .08), r=(-1, -.25, .08), F=(0, -1, .05), t=(-.3, -1, .9))
if __name__ == "__main__":
    f, out, names = sys.argv[1:4]
    size, sm = (int(sys.argv[4]), int(sys.argv[5])) if len(sys.argv) > 5 else (420, 8)
    vs = sys.argv[6] if len(sys.argv) > 6 else "fb"
    js, pcs, im = read(f); tiles = []
    for n in names.split(","):
        ms = scene(js, im); po = mesh(pcs, ms, P[n]()); light(sm)
        z = min((v.co.z for o in bpy.data.objects if o.type == "MESH" for v in o.data.vertices)); 
        for v in vs:
            shoot("/tmp/a/tp/_t.jpg", VIEW[v], (0, po["pelvis"][1][1] * 0, z + 1.0), 2.15, size, int(size * 1.15) // 2 * 2); tiles.append(Image.open("/tmp/a/tp/_t.jpg").copy())
    c = min(len(tiles), 6 if len(tiles) > 5 else len(tiles)); r = -(-len(tiles) // c); w, h = tiles[0].size
    g = Image.new("RGB", (c * w, r * h))
    for i, t in enumerate(tiles): g.paste(t, (i % c * w, i // c * h))
    g.save(out, quality=90)

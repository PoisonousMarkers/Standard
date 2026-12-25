"""LURCHER for the game: the running dog. A leg comes off above the knee, and it runs on. See ready.py."""
import math

from mathutils import Matrix, Vector

import r_lurcher as r

V = Vector
MIRROR = Matrix.Diagonal((-1, 1, 1, 1))
CUT = .744                                              # where the upper leg parts: the gap between its shell and the cuff over the knee
LEGS = {"FL": (1, r.FRONT, "body"), "FR": (-1, r.FRONT, "body"), "RL": (1, r.REAR, "hips"), "RR": (-1, r.REAR, "hips")}


def pins(k):
    s, q, _ = LEGS[k]
    return [V((p.x * s, p.y, p.z)) for p in q]


def thigh(k):
    """The line the upper leg is built on."""
    s, p = LEGS[k][0], pins(k)
    return p[0] + V((s * .066, 0, 0)), p[1] - V((s * .004, 0, 0))


def bar(part, joint, a, b, wide, deep):
    """Hit box along the line from a to b: `wide` across it sideways, `deep` across it front to back."""
    a, b = V(a), V(b)
    d = b - a
    g = V((-d.x, d.z, d.y)).normalized()                # in the game's axes
    return (part, joint, "box", tuple((a + b) / 2), (wide, d.length, deep), [round(math.degrees(-math.asin(g.y)), 1), round(math.degrees(math.atan2(g.x, g.z)), 1), 0])


G, T = r.GUN, r.TUR
JOINTS = [("root", None, (0, 0, 0)), ("body", "root", "body"), ("hips", "body", "hips"), ("neck", "body", "neck"), ("head", "neck", "head"), ("eye", "head", (-.0395, -.806, .869)), ("lamp", "head", (-.0395, -.806, .869)),
          ("turret", "body", "gun_yaw"), ("gun", "turret", "part_gun"), ("muzzle_L", "gun", (.0175, G.y - .72, G.z)), ("muzzle_R", "gun", (-.0175, G.y - .72, G.z)),
          ("pack", "hips", "weak_pack"), ("smoke", "hips", (0, .60, .93))]
MESHES = {"body": ("body_core", "body"), "hips": ("body_hips", "hips"), "neck": ("body_neck", "neck"), "head": ("part_head", "head"), "gun_yaw": ("body_turret", "turret"), "part_gun": ("part_gun", "gun"), "weak_pack": ("body_pack", "pack")}
GLOW, LAMP = {"weak_pack": ("weak_pack", "pack")}, {"head": ("eye_lamp", "head")}
SHARE, SCARS, AIM = [], [], []
HITS = [("body", "body", "box", (0, -.23, .79), (.27, .62, .30)), ("body", "hips", "box", (0, .38, .84), (.25, .36, .20)), bar("part_head", "head", (0, -.60, .876), (0, -.90, .852), .15, .10),
        ("part_gun", "gun", "box", (0, G.y + .02, G.z), (.13, .46, .10)), bar("part_gun", "gun", (0, G.y - .31, G.z), (0, G.y - .72, G.z), .07, .045), bar("weak_pack", "pack", (0, .555, .835), (0, .640, .881), .22, .20)]
for i in range(3):
    JOINTS.append((f"scute_{i}", "body", f"scute_{i}"))
    MESHES[f"scute_{i}"] = (f"body_scute_{i}", f"scute_{i}")
    if i:
        SHARE.append(("scute_0", f"scute_{i}", Matrix.Translation((0, .057 * i, 0))))
for s, k in ((1, "L"), (-1, "R")):
    for h, home in (("a", "body"), ("b", "hips")):
        n = f"ram_waist_{k}_{h}"
        JOINTS.append((n, home, n))
        MESHES[n] = ("body_" + n, n)
    AIM.append([f"ram_waist_{k}_a", f"ram_waist_{k}_b"])
    for p, home in (("plate_shoulder_", "body"), ("plate_haunch_", "hips")):
        MESHES[p + k] = (p + k, home)
        a, b = ((0, -.535, .80), (0, -.21, .80)) if home == "body" else ((0, .265, .84), (0, .535, .84))
        HITS.append((p + k, home, "box", (s * (.147 if home == "body" else .132), (a[1] + b[1]) / 2, a[2]), (.045, b[1] - a[1], .26 if home == "body" else .18)))
        SCARS.append((p + k, home, (s * (.128 if home == "body" else .112), -.245 if home == "body" else .285, .885 if home == "body" else .875), (s, 0, .5), .034, .020, 61 + len(SCARS)))
    SHARE += [(p + "L", p + "R", MIRROR) for p in ("plate_shoulder_", "plate_haunch_", "ram_waist_") if s > 0 and p[0] == "p"]
SHARE += [("ram_waist_L_" + h, "ram_waist_R_" + h, MIRROR) for h in "ab"]
for k, (s, _, home) in LEGS.items():
    P, (a, b) = pins(k), thigh(k)
    JOINTS += [("leg_" + k, home, "leg_" + k), ("shank_" + k, "leg_" + k, "shank_" + k), ("paw_" + k, "shank_" + k, "paw_" + k), ("foot_" + k, "paw_" + k, (P[3].x, P[3].y, 0)), ("torn_" + k, "leg_" + k, tuple(a.lerp(b, CUT)))]
    MESHES.update({"leg_" + k: ("body_leg_" + k, "leg_" + k), "cuff_" + k: ("part_leg_" + k, "leg_" + k), "shank_" + k: ("part_shank_" + k, "shank_" + k), "paw_" + k: ("part_paw_" + k, "paw_" + k)})
    for h, on in (("a", "shank_"), ("b", "paw_")):
        n = f"ram_{k}_{h}"
        JOINTS.append((n, on + k, n))
        MESHES[n] = ("part_" + n, n)
    AIM.append([f"ram_{k}_a", f"ram_{k}_b"])
    if s < 0:
        SHARE += [(n + k[0] + "L" + t, n + k + t, MIRROR) for n, t in (("leg_", ""), ("cuff_", ""), ("shank_", ""), ("paw_", ""), ("ram_", "_a"), ("ram_", "_b"))]
    HITS += [bar("body", "leg_" + k, a, a.lerp(b, CUT), .075, .15), bar("part_leg_" + k, "leg_" + k, a.lerp(b, CUT), b, .085, .105), bar("part_leg_" + k, "shank_" + k, P[1], P[2], .085, .10), bar("part_leg_" + k, "paw_" + k, P[2], P[3], .07, .07),
             ("part_leg_" + k, "paw_" + k, "box", (P[3].x, P[3].y - .02, .020), (.085, .16, .045))]
    d = (b - a).normalized()
    SCARS.append(("part_leg_" + k, "leg_" + k, tuple(a.lerp(b, CUT - .02)), tuple(d), .046, .034, 71 + len(SCARS)))
SCARS += [("part_gun", "turret", (0, G.y, T.z + .024), (0, -.2, 1), .046, .034, 91), ("part_head", "neck", (0, -.618, .866), (0, -1, 0), .046, .034, 93)]
LOW = dict(DEV=.0007)
DENSE = {"head": 1.3, "part_gun": 1.2, "gun_yaw": .9, "weak_pack": .8}
NOTES = dict(aim=AIM, legs={k: dict(pieces=[f"part_leg_{k}", f"part_shank_{k}", f"part_paw_{k}", f"part_ram_{k}_a", f"part_ram_{k}_b"], comes_loose_as="one", stays=f"body_leg_{k}") for k in LEGS})


def _halves(ob, a, b):
    """The upper leg in two objects at the gap over the knee. Only the cables run through the gap, so only they are cut."""
    import bmesh
    import bpy
    d = (b - a).normalized()
    at, o = a.lerp(b, CUT), ob.location
    two = ob.copy()
    two.data = ob.data.copy()
    bpy.context.scene.collection.objects.link(two)
    for x, up in ((ob, True), (two, False)):
        bm = bmesh.new()
        bm.from_mesh(x.data)
        cable = {i for i, m in enumerate(x.data.materials) if m and m.name.split(".")[0] in ("cablejacket", "rubber")}
        seen, drop, split = set(), [], []
        for f in bm.faces:
            if f in seen:
                continue
            todo, isle = [f], []
            seen.add(f)
            while todo:
                q = todo.pop()
                isle.append(q)
                for e in q.edges:
                    for w in e.link_faces:
                        if w not in seen:
                            seen.add(w)
                            todo.append(w)
            h = [(v.co + o - at).dot(d) for q in isle for v in q.verts]
            lo, hi = min(h), max(h)
            if lo < 0 < hi and isle[0].material_index in cable:
                split += isle
            elif ((lo + hi) / 2 < 0) != up:
                drop += isle
        if split:
            geo = list({v for q in split for v in q.verts}) + list({e for q in split for e in q.edges}) + split
            bmesh.ops.bisect_plane(bm, geom=geo, dist=1e-6, plane_co=at - o, plane_no=d if up else -d, clear_outer=True)
        bmesh.ops.delete(bm, geom=[f for f in drop if f.is_valid], context="FACES")
        bm.to_mesh(x.data)
        bm.free()
    return two


def prepare(high, lo, piv):
    for P in (high, lo):
        for k in LEGS:
            P["cuff_" + k] = _halves(P["leg_" + k], *thigh(k))
            piv["cuff_" + k] = piv["leg_" + k]

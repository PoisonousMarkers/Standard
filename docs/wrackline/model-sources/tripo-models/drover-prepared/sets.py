"""Exploded picture sets for Tripo: the reference's own geometry, taken apart so that every moving piece is seen from all sides.

  python sets.py SET view,view size [samples]      SET: droverA droverB larkA larkB; views: front left back right look
"""
import bpy, inspect, math, sys, time
sys.path[:0] = ["/root/work/rob", "/root/work/src"]
import items
import kit, real as R, style_c as C
from mathutils import Matrix, Vector
V = R.V


def patch(src, reps):
    for a, b in reps:
        assert src.count(a) == 1, (src.count(a), a)
        src = src.replace(a, b)
    return src


def run(src, name, *a, **g):
    ns = dict(C.__dict__, **g)
    ns["stencil"] = lambda *a, **k: None
    exec(compile(src, name, "exec"), ns)
    return ns


LEG = patch(inspect.getsource(C._leg), [
    ("    bellows((sx", '    P = lambda n: part(n if (sx, sy) == (1, -1) else "x" + n)\n    part("hull")\n    bellows((sx'),
    ("    actuator(hip, ax", '    P("arm")\n    actuator(hip, ax'),
    ("    actuator(V(sx * .455", '    P("shin")\n    actuator(V(sx * .455'),
    ("    screws([a.lerp(k, t)", '    P("arm")\n    screws([a.lerp(k, t)'),
    ("    airless(hub", '    P("wheel")\n    airless(hub'),
    ("    loom([V(sx * .33", '    P("arm")\n    loom([V(sx * .33'),
    ("V(sx * .43, sy * .87, .74), V(sx * .50, sy * .86, .60),\n", "V(sx * .43, sy * .87, .74)], n=3, r=.006, spread=.006, seed=3)\n    P(\"shin\")\n    loom([V(sx * .43, sy * .87, .74), V(sx * .50, sy * .86, .60),\n"),
    ("    led(k + V", '    P("shin")\n    led(k + V'),
])


def drover():
    s = patch(items.DROVER, [
        ('    part("body")', '    part("hull")'),
        ("                _leg(sx, sy)\n" if "                _leg(sx, sy)\n" in items.DROVER else "            _leg(sx, sy)\n", "            _leg(sx, sy)\n            part(\"hull\")\n"),
        ("    # coil gun recessed in the slot\n", '    part("gun")\n'),
        ('    part("sensor")', '    part("mast")'),
        ("    for s, h in ((-1, .40), (1, .34)):", '    part("aerial")\n    for s, h in ((-1, .40), (1, .34)):'),
        ("    for s in (-1, 1):\n        torus((s * .07, -.05, 1.283)", '    part("turret")\n    for s in (-1, 1):\n        torus((s * .07, -.05, 1.283)'),
    ])
    ns = run(LEG, "leg")
    run(s, "drover", _leg=ns["_leg"])["fighter"]()


GUNS = '''
    part("guns")
    for s in (-1, 1):
        x, zg = s * .090, z - .055
        pod((x, -.170, zg), (x, -.375, zg), [(0, .017, .020, .6), (.10, .022, .027, .5), (.80, .022, .027, .5), (1, .016, .019, .6)], "shell2", gaps=(.36,), core="graphite", bevel=.002, gap=.003, inset=.003)
        for k in range(3):
            box((.050, .010, .008), (x, -.268 - k * .022, zg - .004), "graphite", bevel=.0015)
        rod((x, -.370, zg), (x, -.560, zg), .0085, "gunmetal", seg=28)
        pod((x, -.372, zg), (x, -.440, zg), [(0, .013, .015, .5), (1, .0115, .0125, .5)], "graphite", bevel=.0015)
        for k in range(4):
            torus((x, -.452 - k * .013, zg), (0, 1, 0), .0095, .0022, "coil", seg=24, rseg=8)
        m = kit.rod((x, -.520, zg), (x, -.585, zg), .0145, "graphite", seg=32)
        cut(m, kit.rod((x, -.54, zg), (x, -.60, zg), .0065, "graphite", seg=20), *[bit((.06, .008, .010), (x, y, zg)) for y in (-.542, -.560)], bevel=.001)
        screws([(x + s * .0222, y, zg + .010) for y in (-.205, -.350)], (s, 0, 0), .0030)
    pod((-.090, -.285, z - .046), (.090, -.285, z - .046), [(0, .030, .010, .5), (1, .030, .010, .5)], "graphite", bevel=.002)
    grille((0, -.3155, z - .046), .055, .012, 3, normal=(0, -1, 0), depth=.006)
    part("camera")
    c = V(0, -.110, 0)
    lathe([(.050, .254), (.066, .252), (.072, .240), (.080, .232), (.080, .206), (.074, .198), (.050, .198)][::-1], c, (0, 0, 1), "graphite", seg=64, angle=30)
    ring_of(screw, c + V(0, 0, .219), (0, 0, 1), .0800, 12, r=.0028)
    lathe([(.0735, .200), (.0735, .186), (.0690, .182), (.0600, .182), (.0600, .200)][::-1], c, (0, 0, 1), "ring", seg=64, angle=30)
    lathe([(.066, .184), (.069, .180), (.067, .172), (.058, .170)][::-1], c, (0, 0, 1), "alu", seg=64, angle=30)
    lathe([(.0585, .176), (.0560, .150), (.0470, .122), (.0300, .100), (.0120, .0885), (0, .0865)][::-1], c, (0, 0, 1), "glass", seg=56)
    part("belly")
'''


def lark():
    if "ring" not in R.LIB:
        R.paint("ring", "#E08A1E", under="#7A5038", rough=.4, wear=.1, dust=.1, streak=0)
    s = patch(inspect.getsource(C.scout), [
        ("        rotor(c +", '        part("rotor" if s > 0 else "xrotor")\n        rotor(c +'),
        ("        lathe([(.012, -.074)", '        part("stator" if s > 0 else "xstator")\n        lathe([(.012, -.074)'),
        ("        for k in range(7):\n            a = k * 2 * math.pi / 7 + .2", "        lathe([(Rd - .0165, -.050), (Rd - .0165, -.012), (Rd - .024, -.014), (Rd - .024, -.048), (Rd - .0165, -.050)], c, (0, 0, 1), \"graphite\", seg=72, angle=30)\n        for k in range(5):\n            a = k * 2 * math.pi / 5 + .2"),
        ("(.0035, .042), (.003, .034), \"carbon\", bevel=0)", "(.010, .036), (.007, .028), \"carbon\", bevel=.002)"),
        ("        for y in (-.075, 0, .075):\n            L =", "        for y in ():\n            L ="),
        ("        for t in (-1, 1):\n            box((.018", "        for t in ():\n            box((.018"),
        ("        # wing-tip fin", '        part("body")\n        # wing-tip fin'),
        ("        # landing foot", '        part("skid" if s > 0 else "xskid")'),
        ("beam((s * .075, y, z - .04), (s * .125, y * 1.15, .035), (.010, .022), (.007, .014)", "beam((s * .135, y, z - .04), (s * .170, y * 1.15, .056), (.012, .024), (.009, .016)"),
        ("rod((s * .125, -.19, .030), (s * .125, .215, .030), .0065", "rod((s * .170, -.19, .051), (s * .170, .215, .051), .0075"),
        ("rod((s * .125, y - .03, .028), (s * .125, y + .03, .028), .011", "rod((s * .170, y - .03, .052), (s * .170, y + .03, .052), .0115"),
        ("        screws([(s * a, b, z + .0615)", '        part("body")\n        screws([(s * a, b, z + .0615)'),
        ("box((.085, .040, .003), (s * .125, -.262", "box((.085, .040, .003), (s * .200, -.262"),
        ('    part("spine")', '    part("body")'),
        ('    part("belly")', GUNS),
        ("    lathe([(.043, 0), (.043, .010)", '    part("xbelly")\n    lathe([(.043, 0), (.043, .010)'),
        ("    grille((0, .06, z - .0885)", '    part("belly")\n    grille((0, .06, z - .0885)'),
    ])
    run(s, "lark")["scout"]()


Rx = lambda a: Matrix.Rotation(math.radians(a), 4, "X")
Ry = lambda a: Matrix.Rotation(math.radians(a), 4, "Y")
Rz = lambda a: Matrix.Rotation(math.radians(a), 4, "Z")
T = lambda *a: Matrix.Translation(a)
# set: builder, wear scale, azimuth direction of "front", camera height over the horizon in degrees, {part: where it goes}
SETS = {
    "droverA": (drover, .9, (-1, 0), 12, {"hull": T(0, 0, 0), "turret": T(0, 0, .30)}),
    "droverB": (drover, .9, (1, 0), 6, {"wheel": T(-.60, .67, 0), "shin": T(-.53, .72, .42), "arm": T(-.40, .60, .80), "gun": T(0, .58, .72), "mast": T(0, -.13, .76)}),
    "larkA": (lark, .45, (0, -1), 0, {"body": Rx(90), "belly": Rx(90)}),
    "larkB": (lark, .45, (0, -1), 4, {"rotor": Rx(90) @ T(-.292, 0, -.33), "stator": T(0, 0, -.44) @ Rx(90) @ T(-.292, 0, -.27), "guns": T(0, 0, -.98) @ Rz(90) @ T(0, .38, 0),
                                      "camera": T(0, 0, -.985) @ Rx(-90) @ T(0, .11, -.17), "skid": T(0, 0, -1.45) @ Rz(90) @ T(-.15, 0, 0)}),
}


def stage(size_, lo, floating):
    sc = bpy.context.scene
    kit._cycles(SAMPLES)
    sc.cycles.use_denoising = True
    sc.view_settings.view_transform, sc.view_settings.exposure = "Standard", .42
    w = bpy.data.worlds.new("w")
    sc.world, w.use_nodes = w, True
    b = w.node_tree.nodes["Background"]
    b.inputs[0].default_value, b.inputs[1].default_value = (.72, .72, .72, 1), .9
    for n, e, d, a in (("sun", 1.1, (-.3, .5, -.8), 30), ("fill", .6, (.6, -.5, -.4), 40)):
        l = bpy.data.lights.new(n, "SUN")
        l.energy, l.angle = e, math.radians(a)
        o = bpy.data.objects.new(n, l)
        sc.collection.objects.link(o)
        o.rotation_euler = Vector(d).to_track_quat("-Z", "Y").to_euler()


def build(name):
    fn, scale, front, el, place = SETS[name]
    R.begin()
    fn()
    for n, p in R.S.parts.items():
        for o in p["objs"]:
            if n in place:
                o.matrix_world = place[n] @ o.matrix_world
    bpy.context.view_layer.update()
    for n in [n for n in R.S.parts if n not in place]:
        for o in R.S.parts[n]["objs"]:
            bpy.data.objects.remove(o)
        del R.S.parts[n]
    return SETS[name]


if __name__ == "__main__":
    name, views, size = sys.argv[1], sys.argv[2].split(","), int(sys.argv[3])
    SAMPLES = int(sys.argv[4]) if len(sys.argv) > 4 else 16
    R._stage = stage
    _, scale, (fx, fy), el, _ = build(name)
    t = math.tan(math.radians(el))
    D = dict(front=(fx, fy, t), left=(-fy, fx, t), back=(-fx, -fy, t), right=(fy, -fx, t), look=(fx - .6 * fy, fy + .6 * fx, .45))
    for v in views:
        t0 = time.time()
        dims = R.render(f"/root/work/rob/{name}_{v}.png", view=D[v], size=(size, size), samples=SAMPLES, scale=scale, floating=True, lens=200, dof=False, margin=1.06)
        print(name, v, [round(x, 2) for x in dims], round(time.time() - t0), "s", flush=True)

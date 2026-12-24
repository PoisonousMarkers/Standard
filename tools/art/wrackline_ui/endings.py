"""The pictures of the three endings, for the Ledger page: made like those of scenes.py, with the game's own models.

    python endings.py --out ../../../games/wrackline/assets/ui/scenes [--only end_nil] [--quick]

    end_nil    the morning after: a Drover stands on the road with nothing to do, and Cass puts her hand on it
    end_town   the machines round the ramp, facing outwards, and somebody on the road who isn't on the list
    end_owner  a Drover brings Dov a green coat; behind it the others wait their turn, and the guns lie in rows

The words stand in the lower left, so what matters is on the right.
"""
import scenes
from scenes import *

GAME = MODELS.parent
TOWN, PROPS = GAME / "town", GAME / "env"
NEW = {n: GAME / f"{n}.glb" for n in ("drover", "bulwark", "lark")}


def machine(name, at, turn=0, scale=1.0, armed=True):
    o = load(NEW.get(name, MODELS / f"{name}.glb"), drop=lambda n: n.startswith("Ico") or (not armed and "gun" in n))
    move(o, at, turn, scale)
    return o


def folk(name, at, turn=0, scale=1.0, bends=(), head=1.0):
    """Somebody of the town. `turn`: 0 looks at the camera's side (-Y). bends: (bone, axis, degrees).
    head: larger for a child. There is no child among the figures, so one is a grown-up made small."""
    before = set(bpy.data.objects)
    bpy.ops.import_scene.gltf(filepath=str(TOWN / f"folk_{name}.glb"))
    new = [o for o in bpy.data.objects if o not in before]
    for o in [o for o in new if o.name.startswith("Ico")]:
        new.remove(o); bpy.data.objects.remove(o)
    rig = next((o for o in new if o.type == "ARMATURE"), None)
    if rig:
        rig.animation_data_clear()
        for bone, axis, deg in bends:
            p = rig.pose.bones[bone]; bpy.context.view_layer.update()
            h = p.matrix.translation.copy()
            p.matrix = Matrix.Translation(h) @ Matrix.Rotation(math.radians(deg), 4, axis) @ Matrix.Translation(-h) @ p.matrix
        if head != 1.0: rig.pose.bones["head"].scale = (head,) * 3
        bpy.context.view_layer.update()
    top = [o for o in new if o.parent not in new]
    move(top, at, turn, scale)
    return rig


def hat(rig, colour):
    """A knitted one with a bobble, pulled well down."""
    bpy.context.view_layer.update()
    # The head is what the mesh has above the neck.
    neck = (rig.matrix_world @ rig.pose.bones["head"].matrix).translation
    deps = bpy.context.evaluated_depsgraph_get()
    points = []
    for o in bpy.data.objects:
        if o.type == "MESH" and any(m.type == "ARMATURE" and m.object == rig for m in o.modifiers):
            e = o.evaluated_get(deps); points += [e.matrix_world @ v.co for v in e.data.vertices]
    points = [q for q in points if q.z > neck.z + .05 and (q - neck).xy.length < .16]
    low, high = (Vector(f(q[i] for q in points) for i in range(3)) for f in (min, max))
    middle, top, wide = (low + high) / 2, high.z, max((high - low).xy) / 2 + .002
    wool = mat(colour, rough=1.0, wear=False)
    r = random.Random(4)
    # Rows of stitches, each a ring, drawn in towards the top.
    rows = 15
    for i in range(rows):
        k = i / rows
        ring = wide * math.sqrt(max(1 - (k * .98) ** 2.6, .02))
        z = top - .078 + k * .098
        tube([(middle.x + ring * math.cos(a), middle.y + ring * math.sin(a), z + r.uniform(-.0006, .0006)) for a in [j * math.tau / 36 for j in range(37)]], .0105 if i < 3 else .0068, wool, sides=8)
    for _ in range(60):
        d = Vector((r.gauss(0, 1), r.gauss(0, 1), r.gauss(0, 1))).normalized()
        a = Vector((middle.x, middle.y, top + .042)); tube([a, a + d * r.uniform(.024, .031)], .0055, mat(0xE6DCC6, rough=1.0, wear=False), sides=5)


def concrete(middle, half):
    """Old slabs: stained, cracked, with water standing on them and silt washed in from both sides."""
    m = bpy.data.materials.new("concrete"); m.use_nodes = True
    n, l = m.node_tree.nodes, m.node_tree.links; b = n["Principled BSDF"]
    at = n.new("ShaderNodeNewGeometry").outputs["Position"]
    def node(kind, **values):
        x = n.new(kind)
        for k, v in values.items(): x.inputs[k].default_value = v
        return x
    def noise(scale, detail=6):
        t = node("ShaderNodeTexNoise", Scale=scale, Detail=detail); l.new(at, t.inputs["Vector"]); return t.outputs["Fac"]
    def ramp(f, a, b_, ca=0.0, cb=1.0):
        x = n.new("ShaderNodeMapRange"); x.inputs["From Min"].default_value, x.inputs["From Max"].default_value = a, b_
        x.inputs["To Min"].default_value, x.inputs["To Max"].default_value = ca, cb; l.new(f, x.inputs[0]); return x.outputs[0]
    def sum_(a, b_, how="ADD"):
        x = n.new("ShaderNodeMath"); x.operation = how
        for i, v in enumerate((a, b_)):
            if isinstance(v, (int, float)): x.inputs[i].default_value = v
            else: l.new(v, x.inputs[i])
        return x.outputs[0]
    def mix(f, a, b_):
        x = n.new("ShaderNodeMix"); x.data_type = "RGBA"; l.new(f, x.inputs[0])
        for i, c in ((6, a), (7, b_)):
            if isinstance(c, int): x.inputs[i].default_value = linear(c)
            else: l.new(c, x.inputs[i])
        return x.outputs[2]
    xyz = n.new("ShaderNodeSeparateXYZ"); l.new(at, xyz.inputs[0])
    side = sum_(sum_(sum_(xyz.outputs["X"], -middle), 0, "ABSOLUTE"), half, "DIVIDE")
    mud = ramp(sum_(side, sum_(noise(.55, 7), .9, "MULTIPLY")), 1.10, 1.26)
    wet = ramp(noise(.42, 5), .53, .56)
    crack = node("ShaderNodeTexVoronoi", Scale=.8); crack.feature = "DISTANCE_TO_EDGE"
    bent = n.new("ShaderNodeVectorMath"); bent.operation = "ADD"; l.new(at, bent.inputs[0])
    wob = node("ShaderNodeTexNoise", Scale=2.2, Detail=6); l.new(at, wob.inputs["Vector"])
    small = n.new("ShaderNodeVectorMath"); small.operation = "SCALE"; small.inputs["Scale"].default_value = .5; l.new(wob.outputs["Color"], small.inputs[0]); l.new(small.outputs[0], bent.inputs[1])
    l.new(bent.outputs[0], crack.inputs["Vector"])
    line = sum_(ramp(crack.outputs["Distance"], .001, .007, 1, 0), ramp(noise(.23, 3), .46, .56), "MULTIPLY")  # only here and there
    colour = mix(ramp(noise(.9, 9), .34, .68), 0x5F5D56, 0x86837A)
    colour = mix(ramp(noise(14, 4), .56, .74, 0, .35), colour, 0x3D3C38)
    colour = mix(line, colour, 0x24231F)
    colour = mix(ramp(wet, 0, 1, 0, .62), colour, 0x2B2B28)
    colour = mix(mud, colour, 0x5E5644)
    l.new(colour, b.inputs["Base Color"])
    l.new(sum_(ramp(wet, 0, 1, .72, .05), ramp(mud, 0, 1, 0, .4)), b.inputs["Roughness"])
    bump = node("ShaderNodeBump", Strength=.45, Distance=.03)
    high = sum_(sum_(ramp(noise(9, 8), 0, 1, 0, .35), sum_(wet, -1, "MULTIPLY"), "ADD"), sum_(line, -.8, "MULTIPLY"))
    l.new(high, bump.inputs["Height"]); l.new(bump.outputs[0], b.inputs["Normal"])
    return m


def on(x, y):
    """How high whatever stands there is."""
    bpy.context.view_layer.update()
    hit, at, *_ = bpy.context.scene.ray_cast(bpy.context.evaluated_depsgraph_get(), (x, y, 30), (0, 0, -1))
    return at.z if hit else 0.0


def road(wide=7.0, x=0.0, y0=-20, y1=300, z=.06):
    """The old works road: slabs, sunk here and there, wet."""
    r = random.Random(3)
    m = concrete(x, wide / 2)
    y = y0
    while y < y1:
        long = 5.0
        box((wide, long - .07, .5), (x + r.uniform(-.05, .05), y + long / 2, z - .25 + r.uniform(-.035, .02)), m, (r.uniform(-.5, .5), r.uniform(-.5, .5), r.uniform(-.4, .4)), .03)
        y += long


def posts(x, y0, y1, step, seed=5):
    r = random.Random(seed)
    y = y0
    while y < y1:
        cyl(.07, r.uniform(.8, 1.15), (x + r.uniform(-.2, .2), y, .45), DARKWOOD, turn=(r.uniform(-7, 7), r.uniform(-7, 7), 0)); y += step * r.uniform(.8, 1.2)


def tufts(n, x0, x1, y0, y1, clear=lambda x, y: False, seed=9):
    """Marsh grass at the edge of the road."""
    r = random.Random(seed)
    for _ in range(n):
        x, y = r.uniform(x0, x1), r.uniform(y0, y1)
        if clear(x, y): continue
        c = r.choice((0x5B5A3C, 0x6B6545, 0x4C4E35, 0x7A7050))
        for k in range(r.randint(7, 13)):
            h = r.uniform(.16, .5)
            box((.012, .004, h), (x + r.gauss(0, .09), y + r.gauss(0, .09), h * .45), c, (r.uniform(-24, 24), r.uniform(-24, 24), r.uniform(0, 180)), 0)


def weathered(m):
    """The same paint after some winters: runs of rust and salt down the plates."""
    if not m or not m.node_tree or "Principled BSDF" not in m.node_tree.nodes: return m
    m = m.copy(); n, l = m.node_tree.nodes, m.node_tree.links; base = n["Principled BSDF"].inputs["Base Color"]
    at = n.new("ShaderNodeNewGeometry")
    last = base.links[0].from_socket if base.links else None
    for scale, detail, low, high, most, colour in (((1.5, 1.5, .10), 8, .50, .74, .62, 0x6A4531), ((.8, .8, .05), 6, .52, .70, .40, 0xB9BDB6), ((.10, .10, .13), 9, .42, .66, .38, 0x33403D)):
        size = n.new("ShaderNodeVectorMath"); size.operation = "MULTIPLY"; size.inputs[1].default_value = scale; l.new(at.outputs["Position"], size.inputs[0])
        noise = n.new("ShaderNodeTexNoise"); noise.inputs["Scale"].default_value, noise.inputs["Detail"].default_value = 1.0, detail; l.new(size.outputs[0], noise.inputs["Vector"])
        k = n.new("ShaderNodeMapRange"); l.new(noise.outputs["Fac"], k.inputs[0])
        for name, v in (("From Min", low), ("From Max", high), ("To Max", most)): k.inputs[name].default_value = v
        mix = n.new("ShaderNodeMix"); mix.data_type = "RGBA"; l.new(k.outputs[0], mix.inputs[0]); mix.inputs[7].default_value = linear(colour)
        if last: l.new(last, mix.inputs[6])
        else: mix.inputs[6].default_value = base.default_value
        last = mix.outputs[2]
    l.new(last, base)
    return m


def ship(at, turn):
    """The ferry of scenes.ferry, alone."""
    keep = {n: getattr(scenes, n) for n in ("world", "sun", "silt", "look", "haze", "person")}
    nothing = lambda *a, **k: None
    for n in keep: setattr(scenes, n, nothing)
    before = set(bpy.data.objects)
    try: scenes.ferry()
    finally:
        for n, f in keep.items(): setattr(scenes, n, f)
    bpy.context.view_layer.update()
    new = [o for o in bpy.data.objects if o not in before]
    # ferry() has put it at (6, 78), turned by -22: undo that first
    back = (Matrix.Translation((6, 78, -.7)) @ Matrix.Rotation(math.radians(-22), 4, "Z") @ Matrix.Rotation(math.radians(1.2), 4, "Y")).inverted()
    for o in new: o.matrix_world = back @ o.matrix_world
    # The boats and posts it stands among are far from it now
    for o in new:
        c = o.matrix_world.translation
        if abs(c.y) > 16 or c.x < -62: o.hide_render = True
    done = {}
    for o in new:
        if o.type == "MESH" and max(o.dimensions) > 14:
            for k in o.material_slots:
                if k.material:
                    if k.material.name not in done: done[k.material.name] = weathered(k.material)
                    k.material = done[k.material.name]
    move(new, at, turn, 1, (0, 1.2))
    return new


@scene("end_nil", 2560, 1440, 128)
def end_nil():
    world((.44, .48, .50), (.80, .79, .75), 1.25)
    sun((78, 0, 118), 2.2, (1.0, .93, .84), 6)
    silt(900, .49)
    road(7.4, .8)
    machine("drover", (2.0, 8.7, .07), 24)
    # She has to reach up a little.
    cass = folk("girl", (1.12, 7.60, .06), 160, .66, (("arm_R", "X", -92), ("fore_R", "X", -14), ("head", "X", -14)), 1.32)
    hat(cass, 0x74382E)
    # Further off, the same: they stand where they stood when it was signed.
    machine("drover", (6.2, 38, 0), 205); machine("drover", (-2.4, 62, .07), 170); machine("bulwark", (13, 82, 0), 230)
    machine("gantry", (-46, 150, 0), 160)
    for x, y, t in ((-9, 34, 0), (17, 47, 0)): cyl(.16, 8.5, (x, y, 4), DARKWOOD, turn=(1.5, 2 - t, 0)); box((1.9, .12, .12), (x, y, 7.6), DARKWOOD)
    posts(-3.6, 6, 60, 4.2); posts(5.4, 7, 70, 4.6, 8)
    tufts(420, -9, 13, 4.5, 34, lambda x, y: -3.1 < x < 4.8)
    look((-.75, 1.7, 1.12), (.15, 9.6, 1.55), 35, (6.4, 5))
    haze(9, 170, .95)


@scene("end_town", 2560, 1440, 128)
def end_town():
    world((.30, .35, .40), (.92, .76, .58), 1.0)
    sun((80, 0, 197), 3.4, (1.0, .80, .60), 3)
    silt(900, .47)
    road(7.0, 0, 6, 320)
    # The foot of the ramp and its rails, from the car deck.
    box((9.5, 13, .4), (0, 3.4, 1.3), GRAPHITE, (-13, 0, 0), .04)
    for i in range(8): box((9.5, .12, .14), (0, -2.0 + i * 1.6, 2.75 - i * .37), STEEL, (-13, 0, 0), 0)
    for x in (-4.9, 4.9):
        for i in range(6): cyl(.045, 1.1, (x, -1.6 + i * 2.2, 3.2 - i * .51), CERAMIC)
        for h in (.55, 1.08): tube([(x, -2.4, 2.86 + h), (x, 10, 0.02 + h)], .035, CERAMIC, sides=8)
    # In a line, twelve metres out, all looking the other way.
    for i, x in enumerate((-15.5, -9.4, -3.3, 3.3, 9.4, 15.5)):
        y = 21.5 - (x / 15.5) ** 2 * 5.0
        machine("bulwark" if i in (0, 5) else "drover", (x, y, .05 if abs(x) < 3.6 else 0), 180 + x * 1.7)
    machine("gantry", (25, 47, 0), 200)
    for x, y, z, t in ((-6, 30, 8.5, 170), (12, 34, 10, 185)): machine("lark", (x, y, z), t)
    # Somebody with a bag, and a child who holds on to them.
    folk("carrier", (.7, 36, .06), 4, 1.0, (("arm_R", "Y", 150), ("fore_R", "Y", 14)))
    folk("girl", (1.27, 35.8, .06), 10, .62, (("arm_R", "Y", 62),), 1.32)
    # And three at the rail who would like to tell them.
    folk("singer", (3.35, 2.4, 1.64), 186, 1.0, (("arm_L", "Y", -146), ("arm_R", "Y", 158), ("fore_L", "Y", -16)))
    folk("netmaker", (2.35, 1.5, 1.85), 172)
    folk("winchman", (4.2, 3.6, 1.36), 176)
    posts(-5, 26, 130, 6); posts(5.2, 27, 130, 6.4, 8)
    tufts(300, -22, 22, 25, 44, lambda x, y: abs(x) < 3.9)
    look((-1.5, -7.0, 6.1), (.9, 24, 2.3), 33)
    haze(26, 300, .9)


COAT = 0x2B4B36
def r_(i): return (i * 37 % 11 - 5) * .5  # a little crooked


@scene("end_owner", 2560, 1440, 112)
def end_owner():
    world((.20, .27, .36), (.86, .74, .62), .85)
    sun((72, 0, -64), 3.0, (1.0, .84, .66), 3)
    silt(900, .47)
    road(7.6, 0, -4, 300)
    for o in ship((44, 62, -.7), -62):  # its lamps have gone home too
        for i, k in enumerate(o.material_slots):
            if k.material and k.material.node_tree and any(x.type == "BSDF_PRINCIPLED" and x.inputs["Emission Strength"].default_value > 0 for x in k.material.node_tree.nodes): k.material = mat(GLASS) if isinstance(GLASS, int) else GLASS
    # The one whose turn it is, and what it has brought: folded, on its back.
    machine("drover", (2.6, 9.0, .07), 48, armed=False)
    area((-.6, 4.6, 4.2), (1.4, 8.4, 1.2), .9, 260, (1.0, .95, .88))
    folk("breaker", (.98, 8.05, .06), 142)
    # Folded twice, the collar outside, one button gone.
    x, y = 2.52, 9.02; z = on(x, y); cloth = mat(COAT, rough=.95, wear=False)
    for i, (w, d) in enumerate(((.52, .40), (.51, .39), (.49, .38), (.48, .37), (.46, .36))): box((w, d, .036), (x + .004 * i, y, z + .018 + .027 * i), cloth, (r_(i), r_(i + 9), 48 + r_(i + 4)), .013)
    box((.34, .10, .035), (x - .07, y - .10, z + .165), mat(0x243F2E, rough=.95, wear=False), (5, 0, 50), .015)
    box((.13, .035, .34), (x - .20, y - .16, z - .04), cloth, (6, 4, 48), .015)  # a sleeve
    for k in (-.10, .0, .10): cyl(.014, .008, (x + k * .67 + .02, y + k * .74 - .02, z + .164), CERAMIC)
    # The queue. They have a list.
    for i, (n, x, y, t, s) in enumerate((("drover", 3.2, 17.5, 20, 1), ("picker", .9, 20.5, 14, 1), ("drover", 2.4, 27, 10, 1), ("bulwark", 1.2, 36, 8, 1), ("drover", 1.9, 46, 4, 1), ("picker", .3, 50, 4, 1), ("drover", 1.2, 57, 3, 1), ("drover", .8, 70, 2, 1))): machine(n, (x, y, .06), t, s, armed=False)
    # What some of them bring: a piano, books, a plaque.
    box((1.5, .62, 1.25), (-1.7, 22.4, .69), DARKWOOD, (0, 0, 16), .03); box((1.42, .34, .10), (-1.83, 21.94, .72), DARKWOOD, (0, 0, 16), .02); box((1.24, .16, .02), (-1.85, 21.86, .78), PAPER, (0, 0, 16), .004)
    for k in range(18): box((.022, .09, .02), (-1.84 + (k - 8.5) * .068 * .961, 21.90 + (k - 8.5) * .068 * .276, .795), DARK, (0, 0, 16), 0)
    for k in (-.62, .62): box((.07, .07, .62), (-1.86 + k * .961, 21.83 + k * .276, .37), DARKWOOD, (0, 0, 16), .01)
    # The guns, in rows, all pointing the same way.
    for row in range(2):
        for i in range(7): place(("sprat", "longshore", "donkey", "keelson")[(i + row) % 4], (-2.75 + row * 1.5, 8.6 + i * 1.05, .1), 90, 1.15, (0, 90))
    posts(-4.4, 17, 90, 5); posts(5.0, 12, 90, 5.4, 8)
    tufts(260, -14, 12, 6, 34, lambda x, y: -8 < x < 4.6)
    look((-1.3, .8, 1.62), (.9, 9.6, 1.5), 31, (8.0, 4.5))
    haze(16, 210, .9)


def grain(path):
    """A little noise. The sky is so even that without it the shade under the words shows as steps."""
    from PIL import Image
    im = np.asarray(Image.open(path).convert("RGB")).astype(np.float32)
    noise = np.random.default_rng(7).normal(0, 1.7, im.shape[:2]).astype(np.float32)[..., None]
    Image.fromarray(np.clip(im + noise + .5, 0, 255).astype(np.uint8)).save(path, quality=91)


if __name__ == "__main__":
    for n in [n for n in SCENES if not n.startswith("end_")]: del SCENES[n]
    main()
    out, only = (sys.argv[sys.argv.index(k) + 1] if k in sys.argv else "" for k in ("--out", "--only"))
    for n in only.split(",") if only else SCENES: grain(pathlib.Path(out) / f"{n}.jpg")

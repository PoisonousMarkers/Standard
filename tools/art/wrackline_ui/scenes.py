"""The pictures behind the menus, and one for each trader and workshop of High Staithe.

    python scenes.py --out ../../../games/wrackline/assets/ui/scenes [--only flats,ferry] [--quick]

    flats   the start page: a Bulwark on the Flats at low tide     ferry   High Staithe, the beached car ferry, behind the town's pages
    sunk    a pack on the seabed with the sea over it: the page after a raid that went wrong
    figure  the player, cut out, for the storage
    trader_<id>, workshop_<id>: ids of market.json and workshop.json

Lamps are neutral white: amber, red and blue mean something else in this game.
"""
import argparse, pathlib, sys
sys.path.insert(0, str(pathlib.Path(__file__).resolve().parent))
import numpy as np
import items
from items import ITEMS, MODELS, slots
from kit import *

ENV = pathlib.Path("/mnt/project-files/art/wrackline/environment-kit/v02/assets")
PLAYER = pathlib.Path("/mnt/project-files/art/wrackline/codex-player/files")
SCENES = {}
WOOD, DARKWOOD, RUST, HAZE = 0x8A6B4A, 0x5A4634, 0x7A4B34, (0.70, 0.70, 0.67)

def scene(name, w, h, samples=96):
    def wrap(f):
        SCENES[name] = (f, w, h, samples)
        return f
    return wrap

def place(name, at, turn=0, scale=1.0, tilt=(0, 0)):
    """An item from items.py, standing in the scene."""
    before = set(bpy.data.objects)
    (ITEMS[name][0] if name in ITEMS else items.astra(f"item_{name}.glb"))()  # Astra's ten have a model but no builder
    move([o for o in bpy.data.objects if o not in before], at, turn, scale, tilt)
def move(objects, at, turn=0, scale=1.0, tilt=(0, 0)):
    bpy.context.view_layer.update()
    m = Matrix.Translation(at) @ Matrix.Rotation(math.radians(turn), 4, "Z") @ Matrix.Rotation(math.radians(tilt[0]), 4, "X") @ Matrix.Rotation(math.radians(tilt[1]), 4, "Y") @ Matrix.Scale(scale, 4)
    for o in objects: o.matrix_world = m @ o.matrix_world

def world(top, horizon, strength):
    w = bpy.data.worlds.new("w"); w.use_nodes = True
    n, l = w.node_tree.nodes, w.node_tree.links
    c, s, r = n.new("ShaderNodeTexCoord"), n.new("ShaderNodeSeparateXYZ"), n.new("ShaderNodeValToRGB")
    r.color_ramp.elements[0].position, r.color_ramp.elements[1].position = 0.0, 0.55
    r.color_ramp.elements[0].color, r.color_ramp.elements[1].color = (*horizon, 1), (*top, 1)
    l.new(c.outputs["Generated"], s.inputs[0]); l.new(s.outputs["Z"], r.inputs[0]); l.new(r.outputs[0], n["Background"].inputs[0])
    n["Background"].inputs[1].default_value = strength
    bpy.context.scene.world = w

def look(eye, at, lens=35, blur=None):
    c = bpy.data.cameras.new("cam"); c.lens, c.clip_end = lens, 3000
    if blur: c.dof.use_dof, c.dof.focus_distance, c.dof.aperture_fstop = True, (Vector(at) - Vector(eye)).length if blur[0] is None else blur[0], blur[1]
    o = bpy.data.objects.new("cam", c); bpy.context.collection.objects.link(o)
    o.location = eye; o.rotation_euler = (Vector(at) - Vector(eye)).to_track_quat("-Z", "Y").to_euler()
    bpy.context.scene.camera = o

def area(at, to, size, power, colour=(1, 1, 1)):
    d = bpy.data.lights.new("area", "AREA"); d.energy, d.size, d.color = power, size, colour
    o = bpy.data.objects.new("area", d); bpy.context.collection.objects.link(o)
    o.location = at; o.rotation_euler = (Vector(to) - Vector(at)).to_track_quat("-Z", "Y").to_euler()

def silt(size=900, puddle=0.50):
    """Ribbed wet mud with pools standing in it."""
    bm = bmesh.new(); bmesh.ops.create_grid(bm, x_segments=1, y_segments=1, size=size)
    me = bpy.data.meshes.new("silt"); bm.to_mesh(me); bm.free()
    o = bpy.data.objects.new("silt", me); bpy.context.collection.objects.link(o)
    m = bpy.data.materials.new("silt"); m.use_nodes = True; me.materials.append(m)
    n, l = m.node_tree.nodes, m.node_tree.links; b = n["Principled BSDF"]
    geo = n.new("ShaderNodeNewGeometry")
    def noise(scale, detail=5, stretch=(1, 1, 1)):
        mp, t = n.new("ShaderNodeMapping"), n.new("ShaderNodeTexNoise")
        mp.inputs["Scale"].default_value = stretch; t.inputs["Scale"].default_value, t.inputs["Detail"].default_value = scale, detail
        l.new(geo.outputs["Position"], mp.inputs[0]); l.new(mp.outputs[0], t.inputs["Vector"]); return t.outputs["Fac"]
    def ramp(f, a, b_, ca, cb):
        r = n.new("ShaderNodeValToRGB"); e = r.color_ramp.elements
        e[0].position, e[1].position, e[0].color, e[1].color = a, b_, ca, cb; l.new(f, r.inputs[0]); return r.outputs[0]
    wet = ramp(noise(0.11, 6, (1, 2.6, 1)), puddle, puddle + 0.025, (0, 0, 0, 1), (1, 1, 1, 1))
    mud = ramp(noise(1.3, 8), 0.3, 0.7, (*linear(0x57503F)[:3], 1), (*linear(0x7E7562)[:3], 1))
    mix = n.new("ShaderNodeMix"); mix.data_type = "RGBA"; l.new(wet, mix.inputs[0]); l.new(mud, mix.inputs[6]); mix.inputs[7].default_value = linear(0x3E3D38); l.new(mix.outputs[2], b.inputs["Base Color"])
    l.new(ramp(wet, 0, 1, (0.5, 0.5, 0.5, 1), (0.03, 0.03, 0.03, 1)), b.inputs["Roughness"])
    wave = n.new("ShaderNodeTexWave"); wave.inputs["Scale"].default_value, wave.inputs["Distortion"].default_value, wave.inputs["Detail"].default_value = 1.5, 5, 3
    wave.bands_direction = "Y"; l.new(geo.outputs["Position"], wave.inputs["Vector"])
    fade = n.new("ShaderNodeMix"); fade.data_type = "FLOAT"; l.new(wet, fade.inputs[0]); l.new(wave.outputs["Fac"], fade.inputs[2]); fade.inputs[3].default_value = 0.3
    bump = n.new("ShaderNodeBump"); bump.inputs["Strength"].default_value, bump.inputs["Distance"].default_value = 0.5, 0.05
    l.new(fade.outputs[0], bump.inputs["Height"]); l.new(bump.outputs[0], b.inputs["Normal"])
    return o

def planks(at, w, d, count, m=WOOD, thick=.05, along="x", seed=1):
    r = random.Random(seed); each = d / count
    for i in range(count):
        size, p = [w, each - .006, thick], [at[0], at[1] - d / 2 + each * (i + .5), at[2] - thick / 2 + r.uniform(-.003, .003)]
        if along == "z": size, p = [each - .006, thick, d], [at[0] - w / 2 + (w / count) * (i + .5), at[1], at[2]]; size[0] = w / count - .006
        c = m; k = r.uniform(.82, 1.1)
        c = sum(min(255, int(((m >> s) & 255) * k)) << s for s in (16, 8, 0))
        box(size, p, grain(c, 0 if along == "x" else 2), bevel=.004)
def grain(colour, axis):
    """Wood: stripes that run along the board."""
    m = mat(colour, rough=.7).copy()
    for n in m.node_tree.nodes:
        if n.type == "TEX_NOISE":
            mp = m.node_tree.nodes.new("ShaderNodeMapping"); s = [22, 22, 22]; s[axis] = 1.2
            mp.inputs["Scale"].default_value = s; n.inputs["Scale"].default_value = 1.4
            src = n.inputs["Vector"].links[0].from_socket
            m.node_tree.links.new(src, mp.inputs[0]); m.node_tree.links.new(mp.outputs[0], n.inputs["Vector"])
        if n.type == "MIX": n.inputs[6].default_value = [x * .55 for x in list(n.inputs[7].default_value)[:3]] + [1]
    return m

def robot(name, at, turn=0, scale=1.0, drop=None, shift=None):
    o = load(MODELS / f"{name}.glb", drop=lambda n: n.startswith("Ico") or bool(drop and drop(n)))
    move(o, at, turn, scale)
    return o

def person(at, turn, stands=False):
    before = set(bpy.data.objects)
    bpy.ops.import_scene.gltf(filepath=str(MODELS / "wracker.glb"))
    new = [o for o in bpy.data.objects if o not in before]
    rig = next(o for o in new if o.type == "ARMATURE")
    for o in new:
        if o.name.startswith("Ico"): bpy.data.objects.remove(o)
    def bend(bone, axis, deg):
        p = rig.pose.bones[bone]; bpy.context.view_layer.update()
        h = p.matrix.translation.copy()
        p.matrix = Matrix.Translation(h) @ Matrix.Rotation(math.radians(deg), 4, axis) @ Matrix.Translation(-h) @ p.matrix
        bpy.context.view_layer.update()
    bend("arm_L", "Y", -34); bend("arm_R", "Y", 34); bend("fore_L", "X", 16); bend("fore_R", "X", 22)
    if not stands: bend("thigh_L", "X", 12); bend("thigh_R", "X", -14); bend("shin_R", "X", -12); bend("head", "Z", 12)
    rig.matrix_world = Matrix.Translation(at) @ Matrix.Rotation(math.radians(turn), 4, "Z") @ rig.matrix_world

def haze(start, end, most=1.0):
    """How far away each point is, as a second quick picture. main() mixes the haze in with it."""
    bpy.context.scene["haze"] = [start, end, most]

# --- Wide pictures ---
@scene("flats", 2560, 1440, 128)
def flats():
    world((.36, .42, .46), (.86, .82, .74), 1.15)
    sun((74, 0, 128), 4.6, (1.0, .90, .76), 3)
    silt(900, .47)
    robot("bulwark", (2.3, 13.5, 0), 212)
    robot("drover", (-4.6, 34, 0), 160)
    robot("lark", (4.4, 24, 6.4), 200)
    robot("gantry", (-34, 120, 0), 200)
    person((-.62, 5.2, 0), 335)
    r = random.Random(4)
    # Sites of the drowned works on the horizon: halls, chimneys, and the barrage behind them.
    for x, y, w, d, h in ((-70, 170, 34, 20, 13), (-46, 185, 12, 14, 24), (70, 210, 44, 24, 11), (95, 215, 12, 12, 33), (-120, 260, 60, 30, 18)):
        box((w, d, h), (x, y, h / 2), mat(0x77766F, rough=.8), bevel=.4)
        for i in range(int(w / 5)): box((1.1, .5, h * .55), (x - w / 2 + 2.5 + i * 5, y - d / 2 - .1, h * .5), DARK, bevel=0)
    for i in range(26): box((3.4, 10, 25), (-260 + i * 21, 420, 12), mat(0x7A7B76, rough=.8), bevel=.5)
    box((560, 7, 5), (0, 420, 25), mat(0x7A7B76, rough=.8), bevel=.3)
    # The wrack line: weed, posts and bits of machine left by the last tide.
    for i in range(130):
        x = r.uniform(-14, 16); y = 8.6 + .8 * math.sin(x * .5) + r.uniform(-.35, .35)
        s = r.uniform(.03, .12)
        box((s * 2, s * 1.4, s * .7), (x, y, s * .2), r.choice((0x35382A, 0x3E3B2C, 0x4A4534)), (r.uniform(-25, 25), r.uniform(-25, 25), r.uniform(0, 180)), s * .25)
    for i, x in enumerate((-9.5, -6.6, -3.7)): cyl(.10, 1.5 - i * .16, (x, 10.5 + i * 2.6, .6), DARKWOOD, turn=(3 * i - 4, 4 - 3 * i, 0))
    place("shell_plate", (.9, 5.4, .02), 30, 1.6, (8, -12)); place("wheel_motor", (1.6, 5.9, -.03), 0, 1.3, (20, 8))
    look((.15, .0, 1.35), (-1.5, 13, 1.9), 29, (11.5, 6))
    haze(14, 420, .88)

@scene("ferry", 2560, 1440, 96)
def ferry():
    world((.20, .25, .29), (.72, .68, .60), 1.0)
    sun((70, 0, 62), 3.6, (1.0, .88, .72), 4)
    silt(900, .49)
    hull, deck = mat(0xD6D0C2, rough=.6), mat(0x2F5E50, rough=.6)
    before = set(bpy.data.objects)
    L = 46                                                    # half its length; the bow is at -X, its ramp down
    slab([(-L + 7, 0), (L - 3, 0), (L, 3), (L, 9), (-L, 9), (-L, 5.4)], 17, (0, 0, 0), deck, "xz", .25)
    slab([(-L + 7, -.1), (L - 3, -.1), (L - 1, 1.6), (-L + 5.4, 1.6)], 17.1, (0, 0, 0), RUST, "xz", .1)
    slab([(-L, 9), (L, 9), (L, 14.5), (-L + 5, 14.5), (-L, 12)], 17.05, (0, 0, 0), hull, "xz", .2)
    box((.5, 11, 6.4), (-L - .1, 0, 8.8), DARK, bevel=0)      # the car deck, open
    ramp = box((13, 9.5, .5), (-L - 5.0, 0, 2.5), GRAPHITE, (0, -23, 0), .05)
    for i in range(7): box((.12, 9.5, .62), (-L - 9.8 + i * 1.6, 0, .5 + i * .68), STEEL, (0, -23, 0), 0)
    for k, (x0, x1, z, h, w) in enumerate(((-28, 34, 14.5, 3.2, 15), (-24, 28, 17.7, 3.0, 13.5), (-22, -8, 20.7, 3.4, 12))):
        box((x1 - x0, w, h), ((x0 + x1) / 2, 0, z + h / 2), hull, bevel=.15); box((x1 - x0 + 1.6, w + 1.6, .22), ((x0 + x1) / 2, 0, z + h), GRAPHITE, bevel=.03)
        n = int((x1 - x0) / 2.2)
        for i in range(n): box((1.25, .12, 1.0), (x0 + 1.3 + i * 2.2, -w / 2 - .02, z + h * .58), mat(0xF1EBDD, glow=1.1, wear=False) if (i * 7 + k * 3) % 5 < 2 else GLASS, bevel=0)
    for i in range(20): box((1.5, .12, 1.3), (-36 + i * 3.7, -8.56, 11.6), mat(0xF1EBDD, glow=1.0, wear=False) if i % 4 == 1 else GLASS, bevel=0)
    box((7, 6, 8), (17, 0, 24), deck, bevel=.8); box((7.1, 6.1, 1.4), (17, 0, 25.6), hull, bevel=.1); cyl(.3, 12, (-15, 0, 29), STEEL); box((.2, 6, .2), (-15, 0, 32), STEEL)
    # What the town has added: sheds, cloths on lines, stairs, and boats at the foot.
    r = random.Random(7)
    for x, w, h, c in ((-5, 5, 3, WOOD), (1.5, 4, 2.4, CLOTH), (30.5, 5, 3.4, WOOD), (38, 4.4, 3, SAGE)):
        box((w, 4, h), (x, -4, (20.7 if x < 29 else 14.5) + h / 2), c, bevel=.1); box((w + .7, 4.8, .2), (x, -4, (20.7 if x < 29 else 14.5) + h + .1), RUST, (6, 0, 0), .03)
    for i in range(11): box((1.5, .05, 1.7 - (i % 3) * .3), (-20 + i * 1.9, -8.9, 18.6 - .35 * math.sin(i / 10 * math.pi)), (CERAMIC, SAGE, CLOTH, GREEN)[i % 4], (r.uniform(-8, 8), 0, 0), .01)
    for i in range(16): box((1.2, 1.6, .15), (12 + i * 1.1, -10, .6 + i * .56), WOOD, bevel=.02)
    for x in (14, 20, 26): cyl(.12, 2 + (x - 11) * .5, (x, -10.7, (2 + (x - 11) * .5) / 2), DARKWOOD)
    bpy.context.view_layer.update()
    move([o for o in bpy.data.objects if o not in before and o.type == "MESH"], (6, 78, -.7), -22, 1, (0, 1.2))
    for x, y, t, c in ((-24, 40, 20, GREEN), (-17, 37, -10, CERAMIC)):
        slab([(-2.6, 0), (2.2, 0), (2.9, .95), (-3.0, .95)], 1.7, (0, 0, 0), c, "xz", .12); move([bpy.context.collection.objects[-1]], (x, y, 0), t, 1, (9, 0))
    for i in range(9): cyl(.13, 2.6, (-30 + i * 4.2, 30 + i * 1.6, 1), DARKWOOD, turn=(r.uniform(-5, 5), r.uniform(-5, 5), 0))
    person((-9.5, 20, 0), 20)
    look((-6, .0, 1.8), (-1, 70, 12.5), 27)
    haze(30, 420, .85)

@scene("sunk", 2560, 1440, 160)
def sunk():
    world((.10, .22, .23), (.03, .08, .09), .55)
    silt(900, .99)
    # Light that comes down through the water in shafts, on the pack.
    area((-3.4, 9.0, 9.0), (-1.75, 5.2, 0), 1.3, 1050, (.72, .96, .94)); area((3.0, 12, 11), (1.2, 9, 0), 1.0, 700, (.62, .90, .90))
    pack = load(PLAYER / "loot_lost_pack.glb")
    move(pack, (-1.75, 5.2, .02), 28, 2.1, (8, -10))
    r = random.Random(11)
    for i in range(170):  # weed and stones
        x, y = r.uniform(-9, 9), r.uniform(3.6, 16); s = r.uniform(.03, .13)
        if abs(x + 1.75) < .75 and abs(y - 5.2) < .7: continue
        box((s * 2, s * 1.5, s), (x, y, s * .25), r.choice((0x35382A, 0x3E3B2C, 0x55534A)), (r.uniform(-20, 20), r.uniform(-20, 20), r.uniform(0, 180)), s * .3)
    for i in range(34):  # weed in tufts, bent by the stream
        x, y, tall = r.uniform(-7, 8), r.uniform(6.6, 15), r.uniform(.07, .19)
        for k in range(r.randint(3, 6)):
            at, lean, turn, c = Vector((x + r.uniform(-.16, .16), y + r.uniform(-.16, .16), 0)), r.uniform(2, 14), r.uniform(-25, 25), r.choice((0x39432E, 0x2E3A2C, 0x4A4A30))
            for j in range(8):
                step = Vector((math.sin(math.radians(lean)), 0, math.cos(math.radians(lean)))) * tall
                box((.055 - j * .005, .008, tall * 1.12), at + step / 2, c, (0, lean, turn if j == 0 else turn * .5), 0)
                at += step; lean += r.uniform(4, 11)
    place("shell_plate", (-.35, 6.1, .02), 60, 1.6, (12, -10)); place("wheel_motor", (-3.3, 6.4, -.05), 10, 1.4, (24, 6))
    for i, x in enumerate((3.4, 5.4)): cyl(.12, 7, (x, 11 + i * 2, 3), DARKWOOD, turn=(3, 4 - 7 * i, 0))
    robot("drover", (3.6, 24, 0), 205)
    look((0, 0, .95), (-.35, 8, .85), 29, (5.6, 4))
    haze(3.0, 34, .97)

# --- Still lifes: a bench or a shelf seen from close by, in soft daylight from the left ---
def room(back=DARKWOOD, lamp=1.0, wall=True):
    world((.10, .12, .13), (.22, .23, .23), .7)
    area((-2.6, -1.8, 2.8), (0, 0, .5), 1.5, 150 * lamp, (1.0, .97, .92)); area((2.6, -1.4, 1.6), (0, 0, .4), 2.0, 45 * lamp, (.80, .90, 1.0))
    if wall: planks((0, .62, .9), 5.2, 2.6, 22, back, .05, "z")
def lamp(x, z=1.02):
    tube([(x, .55, z + .35), (x, .30, z + .37), (x, .22, z + .20)], .010, GRAPHITE); cyl(.10, .08, (x, .22, z + .15), CERAMIC, r2=.03, bevel=.004); cyl(.075, .012, (x, .22, z + .105), mat(0xFFF8EE, glow=3.0, wear=False), bevel=0)
    d = bpy.data.lights.new("lamp", "POINT"); d.energy, d.shadow_soft_size, d.color = 7, .07, (1, .95, .87); o = bpy.data.objects.new("lamp", d); o.location = (x, .20, z + .04); bpy.context.collection.objects.link(o)
def bench(m=WOOD): planks((0, .05, 0), 5.2, 1.1, 5, m, .07)
def shelf(z, w=5.2, x=0): box((w, .30, .035), (x, .46, z), grain(WOOD, 0), bevel=.005)
def rope(at, r=.12, turns=5, m=CLOTH, wire=.013): coil(r, turns * wire * 1.9, turns, wire, (at[0], at[1], at[2] + turns * wire * .95), m)
def gun(name, at, turn=0, tilt=0):
    """Hung on the wall: from the side, its muzzle to the left."""
    before = set(bpy.data.objects); ITEMS[name][0](); move([o for o in bpy.data.objects if o not in before], at, -90, 1, (tilt, 0))
def close(at=(0, .1, .50), eye=(0, -2.9, 1.12), lens=34): look(eye, at, lens, (None, 3.2))

@scene("workshop_gun_bench", 960, 480)
def gun_bench():
    room(); bench(); close()
    box((2.6, .04, .86), (0, .56, .66), GRAPHITE, bevel=.01)
    gun("scupper", (-.30, .50, .86)); gun("bodkin", (.62, .50, .90))
    for i, (h, w) in enumerate(((.26, .05), (.30, .035), (.22, .06), (.28, .03))): box((.022, .02, h), (.90 + i * .09, .51, .80), CLOTH, bevel=.005); box((w, .024, .06), (.90 + i * .09, .51, .80 + h / 2), STEEL, bevel=.005)
    gunmat = box((1.35, .50, .012), (-.10, -.08, .008), GREEN, bevel=.004)
    before = set(bpy.data.objects); ITEMS["halyard"][0](); move([o for o in bpy.data.objects if o not in before], (-.10, -.08, .075), -83, 1, (0, 86))
    place("halyard_round", (.86, .10, 0), 15, 1.5); place("bodkin_magazine_long", (.80, -.24, .02), 60, 1, (0, 88)); place("halyard_sight_magnified", (1.12, -.12, 0), -35, 1.2)
    place("tools", (-1.10, .18, 0), 12, 1.15); place("bolts", (-1.02, -.28, 0), -18, .9); lamp(-.95); lamp(1.35)

@scene("workshop_net_loft", 960, 480)
def net_loft():
    room(); bench(); close()
    for i in range(15):                                                       # a net, hung to dry
        x = -1.95 + i * .13; tube([(x, .50, 1.42), (x + .02, .46, .95), (x + .10 * math.sin(i), .42, .42 + .05 * math.sin(i * 1.7))], .0045, SAGE)
    for k in range(8): z = .50 + k * .125; tube([(-1.95 + i * .13, .485 - .06 * (1.4 - z), z - .035 * math.sin(i * 1.4 + k)) for i in range(15)], .0045, SAGE)
    for i in range(6): cyl(.036, .055, (-1.88 + i * .33, .47, 1.40), CLOTH, "x", bevel=.010)
    place("pack", (.10, .16, 0), 14, 1.35); place("vest_75", (.72, .30, .0), -10, 1.25); place("quiet_boots", (1.28, .05, 0), 24, .95); place("bandage", (-.32, -.22, .043), 25, 1.1); place("bandage", (-.16, -.30, .043), -30, 1.0)
    for i, c in enumerate((GREEN, CLOTH, SAGE)): cyl(.072, .62, (-.85 + (i % 2) * .05, .10 - i * .155 + (i == 2) * .16, .072 + (i == 2) * .128), c, "x", bevel=.012)
    place("small_pack", (-1.42, .02, 0), -14, 1.05); lamp(.42)

@scene("workshop_winch_room", 960, 480)
def winch_room():
    room(0x5E6763); bench(0x6B6A63); close()
    for s in (-1, 1): cyl(.40, .045, (.0 + .36 * s, .18, .44), CERAMIC, "x", bevel=.010); cyl(.13, .06, (.37 * s, .18, .44), GRAPHITE, "x"); bolts_round(.32, 10, .39 * s, .020, "x", (0, .18, .44)); box((.09, .52, .44), (.50 * s, .18, .22), GRAPHITE, bevel=.015)
    cyl(.25, .66, (0, .18, .44), STEEL, "x"); coil(.275, .62, 15, .021, (0, .18, .44), COPPER, "x"); tube([(.20, -.10, .44), (.26, -.40, .30), (.52, -.55, .02), (.95, -.42, .02), (1.1, -.30, .02)], .021, COPPER)
    cyl(.10, .24, (.72, .18, .44), GREEN, "x"); place("wheel_motor", (.86, .18, .44), 0, .8, (0, 90))
    before = set(bpy.data.objects); ITEMS["line_gun"][0](); move([o for o in bpy.data.objects if o not in before], (-1.10, .02, .15), -72, 1.35)
    place("copper_cable", (1.35, .05, 0), 20, 1.2); rope((-1.62, -.10, 0), .14, 6); place("pump_valve", (1.72, .12, 0), -20, 1.0)
    for x in (-1.5, 1.45): tube([(x, .55, 1.5), (x, .52, .92)], .012, STEEL); ring(.055, .032, .03, (x, .52, .87), STEEL, "y")
    lamp(-.85); lamp(1.05)

@scene("workshop_radio_room", 960, 480)
def radio_room():
    room(0x4F5B58); bench(); close()
    box((1.15, .42, .56), (0, .20, .28), CERAMIC, bevel=.025); box((1.07, .02, .48), (0, -.015, .28), GRAPHITE, bevel=.008)
    for x in (-.36, 0): cyl(.105, .02, (x, -.03, .36), CERAMIC, "y"); cyl(.094, .008, (x, -.042, .36), PAPER, "y", bevel=0); box((.006, .004, .078), (x + .018, -.048, .385), DARK, (0, 28, 0), 0)
    for i in range(9):
        a = math.radians(-60 + i * 15)
        for x in (-.36, 0): box((.004, .004, .014), (x + .082 * math.sin(a), -.048, .36 + .082 * math.cos(a)), DARK, (0, math.degrees(a), 0), 0)
    slots((.34, -.03, .37), 9, (.012, .010, .19), .030)
    for i in range(6): cyl(.026, .035, (-.42 + i * .115, -.045, .15), GREEN if i == 2 else STEEL, "y")
    for i in range(4): cyl(.010, .01, (.31 + i * .05, -.03, .16), mat(0xFFFFFF, glow=2.2, wear=False), "y", bevel=0)
    tube([(.45, .32, .56), (.47, .32, 1.05), (.52, .32, 1.55)], .007, STEEL)
    planks((-1.25, .585, .82), .95, .02, 1, DARKWOOD); slab([(-.46, 0), (.46, 0), (.46, .62), (-.46, .62)], .01, (-1.25, .56, .52), PAPER, "xz", .001)      # the tide table
    tube([(-1.66 + i * .041, .552, .83 + .17 * math.sin(i * .62)) for i in range(21)], .006, GREEN); box((.86, .004, .005), (-1.25, .552, .83), GRAPHITE, bevel=0)
    for i in range(6): box((.004, .004, .46), (-1.62 + i * .148, .553, .83), CLOTH, bevel=0)
    before = set(bpy.data.objects); tube([(-.085, 0, .01), (-.095, 0, .10), (0, 0, .19), (.095, 0, .10), (.085, 0, .01)], .012, GRAPHITE); cyl(.055, .04, (-.085, 0, .0), GREEN, "x", bevel=.012); cyl(.055, .04, (.085, 0, .0), GREEN, "x", bevel=.012); move([o for o in bpy.data.objects if o not in before], (.82, -.22, .06), 25, 1.2, (-62, 0))
    place("books", (1.15, .20, 0), -14, 1.1); place("battery", (-.92, .08, 0), 14, 1.25); place("camera_glass", (1.60, .05, 0), 0, 1.2); place("wiring", (-1.45, -.05, 0), -30, 1.2)
    place("ledger_page", (-.55, -.32, .005), 10, 1); lamp(1.05, 1.0)

@scene("workshop_boathouse", 960, 480)
def boathouse():
    room(0x6A6F68, 1.15); planks((0, .0, -.02), 5.4, 2.4, 10, 0x6B5B49, .05); close((0, .1, .46), (0, -3.0, 1.12), 32)
    for x in (-.75, .75): box((.10, .8, .14), (x, .1, .05), DARKWOOD, bevel=.01); box((.10, .13, .13), (x, -.22, .16), DARKWOOD, (22, 0, 0), .01)
    bm = bmesh.new(); n = 26; rings = []                                      # the boat
    for i in range(n + 1):
        t = i / n * 2 - 1; w = .36 * (1 - max(0, t) ** 2.6) * (1 - .22 * max(0, -t) ** 2); low = .10 * max(0, t) ** 2.5; high = .40 + .13 * max(0, t) ** 2
        rings.append([bm.verts.new((t * 1.30, .1 + s * w * k, low + (high - low) * z)) for s, k, z in ((-1, 1, 1), (-1, .93, .52), (-1, .55, .10), (0, 0, 0), (1, .55, .10), (1, .93, .52), (1, 1, 1))])
    for a, b in zip(rings, rings[1:]):
        for i in range(6): bm.faces.new((a[i], a[i + 1], b[i + 1], b[i]))
    bm.faces.new(rings[0])
    me = bpy.data.meshes.new("boat"); bm.to_mesh(me); bm.free(); o = bpy.data.objects.new("boat", me); bpy.context.collection.objects.link(o); me.materials.append(mat(CERAMIC)); o.location.z = .13
    s = o.modifiers.new("s", "SOLIDIFY"); s.thickness = .022
    for s in (-1, 1): tube([(i / 12 * 2.6 - 1.3, .1 + s * (.372 * (1 - max(0, i / 6 - 1) ** 2.6) * (1 - .22 * max(0, 1 - i / 6) ** 2)), .535 + .13 * max(0, i / 6 - 1) ** 2) for i in range(13)], .018, GREEN)
    for x in (-.55, .15): box((.16, .66, .025), (x, .1, .47), grain(WOOD, 1), bevel=.004)
    box((.17, .22, .24), (-1.40, .1, .66), GRAPHITE, bevel=.03); box((.175, .226, .06), (-1.40, .1, .74), CERAMIC, bevel=.02); box((.06, .08, .44), (-1.42, .1, .36), STEEL, bevel=.01); cyl(.07, .02, (-1.46, .1, .16), GRAPHITE, "x")
    for i, z in enumerate((.98, 1.10)): cyl(.017, 1.9, (.05, .56, z), WOOD, "x"); box((.40, .02, .105), (1.05 - 2.0 * (i % 2), .56, z), WOOD if i else GREEN, bevel=.008)
    rope((1.70, -.15, .0), .15, 6); place("fan_motor", (-1.90, -.25, 0), 10, 1.5); ring(.19, .115, .07, (1.70, .52, .92), CERAMIC, "y", bevel=.028)
    for a in (45, 135, 225, 315): box((.075, .078, .060), (1.70 + .153 * math.cos(math.radians(a)), .52, .92 + .153 * math.sin(math.radians(a))), GREEN, (0, -a, 0), .006)
    lamp(-.70, 1.14)

@scene("trader_breaker", 1440, 400)
def breaker():
    room(lamp=1.2, wall=False); planks((0, .0, 0), 7.0, 2.6, 9, 0x5E5A52, .05); planks((0, .72, .9), 7.0, 2.6, 26, 0x59625F, .05, "z"); close((0, .1, .44), (0, -3.0, 1.1), 26)
    robot("drover", (-.10, .05, -.13), 64, .78, lambda n: n in ("part_wheel_FL", "part_mast", "eye_lamp", "plate_hull_L", "plate_hull_R", "part_gun_barrels"))
    place("ceramic_plate", (-1.35, .10, .0), 20, 1.5); place("shell_plate", (-1.32, .10, .13), -15, 1.3); place("shell_plate", (-1.75, .30, .0), 60, 1.4, (62, 0)); place("wheel_motor", (-.92, -.42, 0), 0, 1.0)
    place("gun_coil", (.95, -.30, 0), 0, 1.15); place("power_cell", (1.35, .05, 0), 18, 1.35); place("copper_cable", (1.78, -.28, 0), 0, 1.15); place("wiring", (.55, -.55, 0), 40, 1.1); place("bolts", (-1.75, -.35, 0), 18, 1.2); place("gun_barrels", (1.85, .28, .11), 70, 1.5); place("capacitor_bank", (2.25, .10, 0), -12, 1.2); place("pump_valve", (-2.25, -.05, 0), 24, 1.25)
    lamp(-1.1, 1.2); lamp(1.35, 1.2)

@scene("trader_gunsmith", 1440, 400)
def gunsmith():
    room(lamp=1.1, wall=False); planks((0, .62, .9), 7.0, 2.6, 26, DARKWOOD, .05, "z"); planks((0, .05, 0), 7.0, 1.1, 5, WOOD, .07); close((0, .1, .47), (0, -2.95, .98), 26)
    for z in (.50, .82): box((4.4, .05, .06), (0, .56, z), GRAPHITE, bevel=.008)
    gun("halyard", (-1.05, .47, .86)); gun("longshore", (.95, .47, .84)); gun("scupper", (-1.05, .47, .50)); gun("sprat", (.30, .47, .50)); gun("donkey", (1.35, .44, .50))
    for x, n, t, s in ((-1.95, "scupper_round", 0, 1.5), (-1.45, "halyard_round", 14, 1.4), (-.35, "bodkin_round", -12, 1.4), (.15, "halyard_magazine_long", 20, .9), (.42, "scupper_magazine_large", 25, 1.1), (1.55, "longshore_round", 8, 1.2), (2.05, "limpet_charge", 0, .9)): place(n, (x, -.10, 0), t, s)
    before = set(bpy.data.objects); ITEMS["bodkin"][0](); move([o for o in bpy.data.objects if o not in before], (-.88, -.14, .03), -70, 1.1, (0, 86)); place("weapon_drawing", (.98, -.15, .005), 6, 1.3)
    lamp(-1.75, 1.06); lamp(.02, 1.06); lamp(1.95, 1.06)

@scene("trader_chandler", 1440, 400)
def chandler():
    room(lamp=1.15, wall=False); planks((0, .62, .9), 7.0, 2.6, 26, 0x5B6A60, .05, "z"); planks((0, .05, 0), 7.0, 1.1, 5, WOOD, .07); close((0, .1, .47), (0, -2.95, .98), 26); shelf(.52, 7.0); shelf(.95, 7.0)
    for x, n, t, s in ((-1.95, "tinned_food", 0, 1.1), (-1.60, "tinned_food", 40, 1.0), (-1.18, "medicine", 14, 1.5), (-.78, "bandage", 80, 1.0), (-.52, "bandage", 70, 1.0), (-.10, "books", 10, 1.0), (.42, "fog_pot", 0, .95), (.76, "fog_pot", 30, .95), (1.18, "tools", -10, 1.0), (1.62, "tinned_food", 10, 1.1), (2.02, "medicine", -14, 1.4)):
        place(n, (x, .44, .54 + (.043 if n == "bandage" else 0)), t, s)
    rope((-1.95, -.08, 0), .15, 6); place("decoy_bell", (-1.38, -.08, 0), 0, 1.15); place("pack", (-.72, .02, 0), 16, 1.1); place("stim", (-.12, -.22, .0), 10, 1.1); place("stim", (.10, -.12, .0), -14, 1.1); place("quiet_boots", (.62, -.05, 0), 30, .85); place("vest_50", (1.18, .08, 0), -12, 1.05); place("hatch_key", (1.62, -.18, 0), 14, 1.2); place("small_pack", (2.08, .0, 0), -16, 1.1)
    lamp(-.42, 1.12); lamp(1.45, 1.12)

@scene("figure", 640, 1200)
def figure():
    """You, as you stand in front of your storage: alone, on nothing."""
    world((.50, .56, .60), (.34, .35, .36), .95)
    person((0, 0, 0), 200, stands=True)
    area((-2.2, -2.6, 2.9), (0, 0, 1.1), 1.6, 190); area((2.6, 1.6, 2.2), (0, 0, 1.2), .9, 260, (.80, .90, 1.0)); area((-2.0, 2.2, 1.4), (0, 0, 1.0), .7, 120)
    look((0, -6.2, 1.15), (0, 0, .915), 109)

def render(name, out, quick):
    f, w, h, samples = SCENES[name]
    reset(); f()
    s = cycles(w // (3 if quick else 1), h // (3 if quick else 1), 24 if quick else samples, name == "figure")
    s.cycles.max_bounces, s.cycles.diffuse_bounces, s.cycles.sample_clamp_indirect = 6, 3, 4
    s.view_settings.view_transform, s.view_settings.look = "AgX", "AgX - Medium High Contrast"
    raw = pathlib.Path("/tmp") / f"wl_{name}.png"
    s.render.filepath = str(raw); bpy.ops.render.render(write_still=True)
    if name == "figure":
        raw.replace(out / "figure.png")
        return
    def pixels(p):
        i = bpy.data.images.load(str(p), check_existing=False); a = np.empty(i.size[0] * i.size[1] * 4, np.float32); i.pixels.foreach_get(a)
        return a.reshape(i.size[1], i.size[0], 4)[:, :, :3]
    a = pixels(raw)
    if "haze" in s:
        start, end, most = s["haze"]
        m = bpy.data.materials.new("depth"); m.use_nodes = True; n, l = m.node_tree.nodes, m.node_tree.links; n.clear()
        c, r, e, o = n.new("ShaderNodeCameraData"), n.new("ShaderNodeMapRange"), n.new("ShaderNodeEmission"), n.new("ShaderNodeOutputMaterial")
        r.inputs["From Min"].default_value, r.inputs["From Max"].default_value = start, end
        l.new(c.outputs["View Distance"], r.inputs[0]); l.new(r.outputs[0], e.inputs[0]); l.new(e.outputs[0], o.inputs[0])
        bpy.context.view_layer.material_override = m; s.view_settings.view_transform, s.view_settings.look = "Raw", "None"
        s.cycles.samples, s.cycles.use_denoising = 8, False; s.world.node_tree.nodes["Background"].inputs[1].default_value = 0; s.render.film_transparent = False
        z = raw.with_name(raw.stem + "_z.png"); s.render.filepath = str(z); bpy.ops.render.render(write_still=True)
        far = pixels(z)[:, :, :1]
        k = np.where(far > 0, (1 - np.exp(-3.0 * far)) * most, 0)
        a = a * (1 - k) + np.array({"flats": HAZE, "sunk": (.075, .165, .172)}.get(name, (.50, .53, .535))) * k
    from PIL import Image
    im = Image.fromarray((np.clip(a[::-1], 0, 1) * 255 + .5).astype(np.uint8))
    im.save(out / f"{name}.jpg", quality=90, subsampling=0)

def main():
    p = argparse.ArgumentParser()
    p.add_argument("--out", type=pathlib.Path, required=True); p.add_argument("--only", default=""); p.add_argument("--astra", type=pathlib.Path, required=True); p.add_argument("--quick", action="store_true")
    a = p.parse_args()
    items.ASTRA = a.astra
    a.out.mkdir(parents=True, exist_ok=True)
    for name in a.only.split(",") if a.only else SCENES: render(name, a.out.resolve(), a.quick)

if __name__ == "__main__":
    main()

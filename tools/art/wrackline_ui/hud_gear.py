"""Lower right of the display (HudGear.cpp): the guns from the side, the rounds in a magazine, the gadget tiles.

    python3 hud_gear.py --out ../../../games/wrackline/assets/ui/hud [--only a,b]
    python3 hud_gear.py --out ../../../games/wrackline/assets/ui/hud --guns [gaff,sprat]

The guns need bpy (5.1) and are made of the same pieces as the models (games/wrackline/tools/guns). They are seen flat from
their left, as on a workshop drawing, so that each keeps its outline at 40 pixels.
"""
import sys
from pathlib import Path
import numpy as np
from PIL import Image, ImageFilter
from fittings import CERAMIC, Part
from hud import fastener, make, panel, ramp, slab, slot, vents

GUNS = Path(__file__).resolve().parents[3] / "games/wrackline/tools/guns"
WIDE, HIGH = 480, 184  # the box a gun has to fit in; its picture is cut to the gun


def guns(names, out):
    import bpy  # first: mathutils comes with it
    from mathutils import Matrix, Vector
    sys.path.insert(0, str(GUNS))
    import export_guns as X, guns_c as G, kit, real as R
    for m, colour in X.SHELL.items(): R.LIB[m]["col"] = colour

    def lamp(at, to, size, power, colour):
        d = bpy.data.lights.new("lamp", "AREA")
        d.size, d.energy, d.color = size, power, colour
        o = bpy.data.objects.new("lamp", d)
        bpy.context.scene.collection.objects.link(o)
        o.location = at
        o.rotation_euler = (Vector(to) - Vector(at)).to_track_quat("-Z", "Y").to_euler()

    for name in names or G.GUNS:
        R.begin()
        build, _, _, _, wear = G.GUNS[name]
        build()
        objs = [o for p in R.S.parts.values() for o in p["objs"]]
        for m in {m for o in objs for m in o.data.materials}: R._build(m, wear * .4)
        pts = [o.matrix_world @ v.co for o in objs for v in o.data.vertices]
        look, side, up = Vector((-1, 0, 0)), Vector((0, 1, 0)), Vector((0, 0, 1))
        u, v = [p.dot(side) for p in pts], [p.dot(up) for p in pts]
        middle = side * (min(u) + max(u)) / 2 + up * (min(v) + max(v)) / 2 + look * (sum(p.dot(look) for p in pts) / len(pts))
        k = max(max(u) - min(u), (max(v) - min(v)) * WIDE / HIGH) * 1.02
        cam = bpy.data.objects.new("cam", bpy.data.cameras.new("cam"))
        bpy.context.scene.collection.objects.link(cam)
        cam.data.type, cam.data.ortho_scale = "ORTHO", k
        cam.matrix_world = Matrix.Translation(middle - look * 4) @ Matrix((side, up, -look)).transposed().to_4x4()
        s = bpy.context.scene
        s.camera = cam
        at = lambda a, b, d: middle + (side * a + up * b - look * d) * k
        lamp(at(-.5, 1.2, 1.0), middle, .7 * k, 46 * k * k, (1, .98, .95))
        lamp(at(.9, .2, 1.6), middle, 1.6 * k, 22 * k * k, (.92, .96, 1))
        lamp(at(0, -1.2, .8), middle, 1.4 * k, 14 * k * k, (.85, .93, 1))
        world = bpy.data.worlds.new("w")
        world.use_nodes = True
        world.node_tree.nodes["Background"].inputs[0].default_value = (.6, .64, .68, 1)
        world.node_tree.nodes["Background"].inputs[1].default_value = .55
        s.world = world
        kit._cycles(48)
        s.cycles.use_denoising = True
        s.render.film_transparent = True
        s.view_settings.view_transform = "Standard"
        s.render.resolution_x, s.render.resolution_y, s.render.resolution_percentage = 2 * WIDE, 2 * HIGH, 100
        s.render.image_settings.file_format, s.render.image_settings.color_mode = "PNG", "RGBA"
        path = out / f"gear_gun_{name}.png"
        s.render.filepath = str(path)
        bpy.ops.render.render(write_still=True)
        finish(Image.open(path)).save(path)
        print(name, flush=True)


def finish(im):  # the dark parts lifted off a dark plate, hardly any colour, cut to the gun
    a = np.asarray(im.convert("RGBA"), np.float32) / 255
    grey = a[..., :3] @ np.array([.3, .59, .11], np.float32)
    rgb = grey[..., None] * .8 + a[..., :3] * .2
    near = Image.fromarray((np.dstack([grey * a[..., 3], a[..., 3]])[..., 0] * 255).astype(np.uint8)).filter(ImageFilter.GaussianBlur(22))
    cover = Image.fromarray((a[..., 3] * 255).astype(np.uint8)).filter(ImageFilter.GaussianBlur(22))
    mean = np.asarray(near, np.float32) / np.maximum(np.asarray(cover, np.float32), 1)
    rgb = rgb + .75 * (grey - mean)[..., None]  # its seams and edges, so that the white shell does not run into one patch
    rgb = np.clip(.24 + .62 * rgb, .16, .97) * np.array([1, .993, .975])
    im = Image.fromarray((np.dstack([np.clip(rgb, 0, 1), a[..., 3]]) * 255).round().astype(np.uint8), "RGBA")
    im = im.convert("RGBa").resize((WIDE, HIGH), Image.LANCZOS).convert("RGBA")
    return im.crop(im.getchannel("A").point(lambda v: 255 * (v > 6)).getbbox())


# --- Rounds: white, for a tint. Drawn eight times as large; two pixels for each unit of the display ---
def rounds(kind, spent):
    s, (w, h) = 8, {"long": (20, 44), "shell": (28, 44), "short": (20, 32)}[kind]
    y, x = np.mgrid[0:h * s, 0:w * s].astype(np.float32)
    x, y = (x + .5) / s - w / 2, (y + .5) / s
    ax = np.abs(x)
    if kind == "long":    # a point, a neck, a shoulder, the case, its rim
        t = np.clip((17 - y) / 16, 0, 1)
        tip = np.maximum(ax - 4.4 * np.sqrt(np.clip(1 - t ** 1.9, 0, 1)), np.maximum(1 - y, y - 16.5))
        half = np.where(y < 22, 4.6 + (np.clip(y - 18.5, 0, 3.5)) * .9, 7.75)
        case = np.maximum(ax - half, np.maximum(18.5 - y, y - 37.5))
        rim = np.maximum(ax - 7.75, np.maximum(39.5 - y, y - 43))
        parts = [(tip, .80), (case, 1.0), (rim, 1.0)]
    elif kind == "short":
        t = np.clip((13 - y) / 12, 0, 1)
        tip = np.maximum(ax - 6.6 * np.sqrt(np.clip(1 - t ** 2.4, 0, 1)), np.maximum(1 - y, y - 11.5))
        case = np.maximum(ax - 7.75, np.maximum(13.5 - y, y - 25.5))
        rim = np.maximum(ax - 7.75, np.maximum(27.5 - y, y - 31))
        parts = [(tip, .80), (case, 1.0), (rim, 1.0)]
    else:                 # a crimped tube on a metal foot
        q = np.hypot(np.maximum(ax - 9.0, 0), np.maximum(5 - y, 0)) - 2.6
        tube = np.maximum(np.where(y < 5, q, ax - 11.6), np.maximum(2 - y, y - 29))
        foot = np.maximum(ax - 11.6, np.maximum(31 - y, y - 39))
        rim = np.maximum(ax - 13.4, np.maximum(39 - y, y - 43))
        parts = [(tube, .86), (foot, 1.0), (rim, 1.0)]
    a, l = np.zeros_like(x), np.zeros_like(x)
    for d, tone in parts:
        m = np.clip(.5 - d * s / 2, 0, 1)
        if spent:  # only its edge is left, and a little of its shade
            m = np.maximum(m * .30, np.clip(.5 - (np.abs(d + .75) - .75) * s / 2, 0, 1))
            tone = 1.0
        a = np.maximum(a, m)
        l = np.where(m > 0, np.maximum(l, tone), l)
    if not spent: l *= np.clip(1.0 - .30 * np.clip((x + 1.5) / 8, 0, 1), 0, 1)  # round, lit from the left
    a, l = (v.reshape(h, s, w, s).mean(axis=(1, 3)) for v in (a, l * (a > 0)))
    cover = np.maximum((np.zeros_like(a) + a), 1e-3)
    l = np.clip(l / cover, 0, 1) if not spent else np.ones_like(l)
    g = (np.where(a > 0, l, 1) * 255).round().astype(np.uint8)
    return Image.fromarray(np.dstack([g, g, g, (a * 255).round().astype(np.uint8)]), "RGBA")


# --- The gun card's shell, 352 by 138 units: over the name, and round the corner down the side of the screen's edge ---
def card():
    p = Part(704, 276)
    slab(p, panel(p, 0, 0, 521, 64, (15, 4, 4, 4)), CERAMIC, facet=4.0, high=3.0)
    turn = np.minimum(panel(p, 524, 0, 704, 64, (4, 15, 4, 4)), panel(p, 672, 0, 704, 276, (4, 15, 15, 4)))
    turn = np.minimum(turn, np.maximum.reduce([(p.y - 64) + (672 - p.x) - 14, 50 - p.y, p.x - 690]) * .7071)  # the inner corner, cut
    slab(p, turn, CERAMIC, facet=4.0, high=3.0)
    lip = np.maximum(p.x - 682, 84 - p.y)          # a lower step towards the tray
    p.z -= 1.4 * ramp(lip, 2.0) * (turn < -2)
    slot(p, 24, 10, 70, 54, 5)       # the key
    slot(p, 552, 12, 648, 52, 5)     # what the trigger gives
    fastener(p, 678, 30, 7.5)
    for i in range(4): slot(p, 683, 172 + 14 * i, 698, 179 + 14 * i, 2)  # cooling slots
    vents(p, 472, 17, 506, 47, 4, 4.4, 7)
    return p.lit(.66, .03)


# --- Gadgets: the pictures of the pack, with their orange taken out. In play that colour belongs to weak points alone ---
def tool(name):
    im = Image.open(Path(__file__).resolve().parents[3] / f"games/wrackline/assets/ui/items/icon_{name}.png").convert("RGBA")
    a = np.asarray(im, np.float32)
    rgb = a[..., :3]
    warm = np.clip((rgb[..., 0] - rgb[..., 2]) / 60 - .35, 0, 1)[..., None]
    grey = (rgb @ np.array([.3, .59, .11], np.float32))[..., None] * np.array([.66, .69, .70], np.float32)
    rgb = rgb * (1 - warm) + grey * warm
    if name == "line_gun": rgb = 255 * (rgb.clip(0, 255) / 255) ** .72  # nearly all of it is dark
    a = np.dstack([rgb, a[..., 3]])
    im = Image.fromarray(a.clip(0, 255).round().astype(np.uint8), "RGBA")
    if name == "line_gun": im = im.crop(im.getchannel("A").getbbox())
    return im.convert("RGBa").resize((128, round(128 * im.height / im.width)), Image.LANCZOS).convert("RGBA")


PARTS = {f"gear_{k}{'_spent' if off else ''}": (lambda k=k, off=off: rounds(k, off)) for k in ("long", "shell", "short") for off in (False, True)}
PARTS["gear_card"] = card
PARTS |= {f"gear_tool_{n}": (lambda n=n: tool(n)) for n in ("decoy_bell", "fog_pot", "limpet_charge", "line_gun")}

if __name__ == "__main__":
    if "--guns" in sys.argv:
        i = sys.argv.index("--guns")
        out = Path(sys.argv[sys.argv.index("--out") + 1])
        names = sys.argv[i + 1].split(",") if i + 1 < len(sys.argv) and not sys.argv[i + 1].startswith("--") else []
        sys.argv = sys.argv[:1]
        guns(names, out)
    else:
        make(PARTS, __doc__)

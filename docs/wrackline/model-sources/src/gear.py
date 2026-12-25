"""The wracker (player figure) and the three weapons."""
import math

import kit
from kit import *  # noqa: F401,F403


def V(*a):
    return Vector(a)


# ------------------------------------------------------------------------------------------------ weapons
# Local frame: origin at the top of the grip, muzzle toward -Y, up +Z. split=False keeps everything in one part.
def _p(split, name, pivot):
    if split:
        part(name, pivot, "body" if name != "body" else None)


def halyard(split=True):
    """0.98 m rifle: machine plate over a pipe receiver, rope-wrapped fore-end, cocked by pulling a cord on a block."""
    _p(split, "body", (0, 0, 0))
    prism([(.10, .022), (.10, .088), (.06, .102), (-.24, .102), (-.27, .08), (-.27, .022)], .042, "dark", bevel=.005)
    _p(split, "plate_receiver", (0, -.1, .1))
    prism([(.075, .050), (.055, .108), (-.215, .108), (-.235, .050)], .052, "green", bevel=.004)
    for s in (-1, 1):
        text("7", (s * .0265, -.02, .078), .038, rot=(0, 0, s * 90))
    _p(split, "body", (0, 0, 0))
    # stock and grip
    prism([(.09, .080), (.09, .026), (.17, .010), (.335, -.050), (.345, -.045), (.345, .070), (.33, .078)], .034, "wood", bevel=.008)
    box((.036, .018, .125), (0, .350, .012), "rubber", bevel=.004)
    beam((0, .012, .030), (0, .058, -.095), (.032, .046), (.030, .040), "wood", up=(0, -1, 0), bevel=.008)
    cable([(0, .008, .022), (0, -.010, -.014), (0, -.045, -.020), (0, -.068, .022)], .0035, "steel")
    rod((0, -.030, .022), (0, -.024, -.008), .0035, "steel", seg=6)
    # barrel and fore-end
    rod((0, -.26, .068), (0, -.70, .068), .0115, "steel")
    rod((0, -.26, .068), (0, -.47, .068), .026, "wood", r2=.023, seg=14)
    for k in range(12):
        torus((0, -.315 - k * .0105, .068), (0, 1, .12), .0265, .0055, "rope", seg=18, rseg=6)
    rod((0, -.24, .038), (0, -.52, .042), .007, "dark", seg=10)
    lathe([(.013, 0), (.019, .008), (.019, .062), (.014, .070), (.008, .070), (0, .05)], (0, -.70, .068), (0, -1, 0), "dark", seg=16)
    for y in (-.722, -.742):
        box((.042, .008, .010), (0, y, .068), "black", bevel=0)
    if split:
        empty("muzzle", (0, -.78, .068))
        empty("grip_left", (0, -.38, .045))
    prism([(-.655, .078), (-.665, .112), (-.672, .112), (-.678, .078)], .006, "dark", bevel=0)
    disc((0, -.667, .078), (0, 1, 0), .016, .02, "dark", seg=14, bevel=.002)
    # scope: a cut-down spyglass
    for y in (-.02, -.14):
        box((.016, .018, .040), (0, y, .122), "dark", bevel=.003)
    lathe([(.016, 0), (.018, .01), (.015, .02), (.015, .10), (.018, .11), (.018, .17), (.021, .18), (.021, .225), (.017, .225), (0, .215)],
          (0, .045, .148), (0, -1, 0), "brass", seg=20)
    disc((0, .046, .148), (0, 1, 0), .013, .004, "glass", seg=16, bevel=0)
    # magazine
    _p(split, "magazine", (0, -.13, .02))
    prism([(-.095, .030), (-.165, .030), (-.185, -.050), (-.215, -.125), (-.150, -.140), (-.120, -.060)], .026, "ochre", bevel=.005)
    # pulley block and cord
    _p(split, "charging_block", (.03, -.19, .07))
    for x in (.030, .044):
        prism([(-.215, .052), (-.215, .085), (-.19, .098), (-.165, .085), (-.165, .052), (-.19, .040)], .005, "brass", at=x, bevel=.001)
    disc((.037, -.19, .070), (1, 0, 0), .020, .008, "dark", seg=18, bevel=0)
    disc((.037, -.19, .070), (1, 0, 0), .006, .024, "steel", seg=8, bevel=0)
    cable([(.037, -.02, .056), (.037, -.10, .050), (.037, -.19, .049), (.037, -.211, .070), (.037, -.19, .091), (.037, -.12, .080),
           (.040, -.06, .045), (.046, -.035, .005)], .0036, "rope")
    rod((.028, -.035, .000), (.064, -.035, .004), .007, "wood", seg=10)


def scupper(split=True):
    """0.72 m double-barrel shotgun made from bronze drain pipe with flared mouths."""
    _p(split, "body", (0, 0, 0))
    prism([(.08, .018), (.07, .085), (.02, .108), (-.12, .108), (-.12, .012)], .062, "dark", bevel=.007)
    prism([(.07, .078), (.07, .020), (.13, .000), (.235, -.055), (.250, -.050), (.250, .040), (.235, .052)], .038, "wood", bevel=.009)
    box((.040, .016, .100), (0, .254, -.005), "rubber", bevel=.004)
    beam((0, .010, .020), (0, .052, -.095), (.036, .048), (.034, .042), "wood", up=(0, -1, 0), bevel=.009)
    cable([(0, .004, .014), (0, -.014, -.022), (0, -.055, -.026), (0, -.080, .014)], .004, "steel")
    for y in (-.024, -.050):
        rod((0, y, .014), (0, y + .006, -.014), .0035, "steel", seg=6)
    for s in (-1, 1):
        disc((s * .032, -.02, .062), (1, 0, 0), .024, .008, "ochre", seg=18, bevel=.002)
        beam((s * .016, .055, .098), (s * .016, .080, .122), (.010, .012), (.012, .008), "steel", bevel=.002)
    _p(split, "barrels", (0, -.115, .03))
    for s in (-1, 1):
        lathe([(.0225, 0), (.0225, .33), (.026, .37), (.035, .40), (.036, .405), (.030, .402), (.019, .36), (.018, .20), (0, .20)],
              (s * .0245, -.115, .074), V(s * .02, -1, 0), "brass", seg=24)
        for y in (.05, .19, .30):
            lathe([(.0225, y - .009), (.026, y - .007), (.026, y + .007), (.0225, y + .009)], (s * .0245, -.115, .074), V(s * .02, -1, 0),
                  "dark", seg=24)
    box((.010, .34, .008), (0, -.285, .098), "dark", bevel=.002)
    disc((0, -.44, .106), (0, 1, 0), .004, .008, "barnacle", seg=8, bevel=0)
    prism([(-.135, .050), (-.135, .022), (-.170, .012), (-.330, .020), (-.345, .050)], .060, "green", bevel=.008)
    for k in range(7):
        box((.063, .006, .024), (0, -.185 - k * .020, .028), "dark", bevel=.001)
    if split:
        empty("muzzle", (0, -.53, .074))
        empty("grip_left", (0, -.24, .02))
    _p(split, "body", (0, 0, 0))
    for k in range(4):                          # spare shells on the stock
        lathe([(.0095, 0), (.0095, .012)], (.024, .115 + k * .024, .020 - k * .008), (0, 0, 1), "brass", seg=12)
        lathe([(.0085, .012), (.0085, .050), (0, .052)], (.024, .115 + k * .024, .020 - k * .008), (0, 0, 1), "flag", seg=12)
    box((.006, .108, .020), (.028, .150, .024), "leather", rot=(-18, 0, 0), bevel=.002)


def bodkin(split=True):
    """0.34 m pistol: a slim spike of a barrel, a net-needle bayonet under it and a cord-bound grip."""
    _p(split, "body", (0, 0, 0))
    prism([(.045, .022), (.050, .050), (.030, .066), (-.085, .066), (-.100, .050), (-.100, .022)], .028, "dark", bevel=.004)
    beam((0, .012, .026), (0, .048, -.090), (.027, .044), (.027, .038), "wood", up=(0, -1, 0), bevel=.008)
    d = (V(0, .048, -.090) - V(0, .012, .026)).normalized()
    for k in range(6):
        torus(V(0, .012, .026) + d * (.040 + k * .0095), d, .0215, .0046, "rope", seg=18, rseg=6)
    torus((0, .052, -.105), (1, 0, 0), .012, .0025, "steel", seg=18, rseg=6)
    cable([(0, -.004, .022), (0, -.014, -.010), (0, -.044, -.013), (0, -.060, .022)], .003, "steel")
    rod((0, -.026, .022), (0, -.020, -.004), .003, "steel", seg=6)
    lathe([(.013, 0), (.013, .02), (.0095, .03), (.0075, .17), (.011, .175), (.011, .195), (.005, .195), (0, .18)], (0, -.095, .050),
          (0, -1, 0), "steel", seg=16)
    lathe([(.004, 0), (.0055, .02), (.0045, .12), (.0006, .19)], (0, -.095, .030), (0, -1, 0), "brass", seg=10)
    box((.012, .012, .030), (0, -.165, .040), "dark", bevel=.002)
    box((.004, .012, .010), (0, -.278, .064), "dark", bevel=0)
    if split:
        empty("muzzle", (0, -.295, .050))
    _p(split, "slide", (0, 0, .06))
    prism([(.040, .052), (.028, .072), (-.070, .072), (-.080, .052)], .033, "green", bevel=.003)
    text("9", (.0168, -.022, .061), .015, rot=(0, 0, 90))
    for k in range(4):
        box((.035, .003, .013), (0, .022 - k * .007, .062), "dark", bevel=0)
    _p(split, "magazine", (0, .03, -.09))
    box((.029, .044, .012), (0, .050, -.098), "ochre", rot=(16, 0, 0), bevel=.003)


# ------------------------------------------------------------------------------------------------ player
def wracker():
    """1.8 m player: oilskin and sou'wester over chest waders, a load harness, dry-bag pack and shoulder signal flag."""
    AY = (0, 1, 0)
    part("body", (0, 0, .95))
    loft([((0, .0, .84), .165, .135), ((0, 0, .95), .175, .14), ((0, 0, 1.08), .160, .13)], "wader", power=2.4)
    part("torso", (0, 0, 1.06), "body")
    loft([((0, .005, .77), .225, .185), ((0, .005, .80), .222, .182), ((0, .005, .95), .197, .160), ((0, 0, 1.08), .172, .140), ((0, 0, 1.22), .188, .148),
          ((0, .005, 1.35), .205, .150), ((0, .01, 1.44), .185, .130), ((0, .01, 1.50), .115, .100), ((0, .01, 1.54), .080, .085)],
         "oilskin", power=2.5, seg=28)
    prism([(-.186, .775), (-.166, .95), (-.151, 1.08), (-.158, 1.22), (-.156, 1.35), (-.130, 1.44), (-.110, 1.44), (-.130, 1.35),
           (-.130, 1.08), (-.150, .775)], .050, "oilskin", bevel=.003)
    for z, y in ((.90, -.172), (.99, -.162), (1.17, -.156), (1.32, -.157)):
        disc((.0, y, z), (0, 1, 0), .011, .012, "brass", seg=10, bevel=0)
    # collar and knitted neckerchief
    loft([((0, .008, 1.48), .100, .100), ((0, -.002, 1.53), .092, .098), ((0, .0, 1.57), .080, .088)], "knit", seg=22)
    # harness
    for s in (-1, 1):
        cable([(s * .09, -.150, 1.09), (s * .105, -.168, 1.25), (s * .115, -.140, 1.40), (s * .115, .01, 1.497), (s * .11, .14, 1.38), (s * .06, .165, 1.15)],
              .0165, "leather")
        disc((s * .108, -.176, 1.30), (0, 1, 0), .022, .012, "brass", seg=16, bevel=.002)
    loft([((0, .003, 1.055), .186, .152), ((0, .003, 1.105), .184, .152)], "leather", power=2.5, seg=28)
    box((.055, .016, .045), (0, -.155, 1.08), "brass", bevel=.004)
    loft([((0, .0, 1.232), .199, .160), ((0, .0, 1.260), .202, .162)], "leather", power=2.5, seg=28)
    for x, w, m in ((-.125, .075, "canvas"), (.125, .085, "canvas"), (.04, .05, "leather")):
        box((w, .055, .095), (x, -.155 if abs(x) < .1 else -.135, 1.035), m, rot=(0, 0, x * 260), bevel=.012)
        box((w + .006, .060, .030), (x, -.157 if abs(x) < .1 else -.137, 1.072), "leather", rot=(0, 0, x * 260), bevel=.006)
    torus((.195, -.03, .98), (1, .1, 0), .032, .006, "steel", seg=18, rseg=6)
    lathe([(.03, 0), (.034, .01), (.034, .09), (.026, .10)], (-.205, .02, .96), (0, 0, 1), "amber", seg=14)       # belt lamp
    lathe([(.037, -.012), (.037, .004)], (-.205, .02, .96), (0, 0, 1), "dark", seg=14)
    lathe([(.036, .095), (.020, .118)], (-.205, .02, .96), (0, 0, 1), "dark", seg=14)
    # pack: roll-top dry bag, rope coil, short pry bar
    part("pack", (0, .16, 1.3), "torso")
    loft([((0, .245, .98), .125, .075), ((0, .250, 1.00), .150, .095), ((0, .252, 1.25), .158, .105), ((0, .248, 1.42), .150, .090),
          ((0, .245, 1.50), .145, .040)], "canvas", power=3, seg=24)
    rod((-.165, .245, 1.525), (.165, .245, 1.525), .036, "canvas", seg=16, bevel=.008)
    for x in (-.09, .09):
        cable([(x, .245, 1.568), (x, .325, 1.50), (x, .362, 1.30), (x, .350, 1.05), (x, .25, .965)], .010, "leather")
    for k in range(4):
        torus((0, .372 + k * .010, 1.20), (0, 1, .08), .085 - .004 * (k % 2), .010, "rope", seg=28, rseg=6)
    rod((-.185, .25, 1.02), (-.185, .25, 1.52), .010, "steel", seg=8)
    rod((-.185, .25, 1.52), (-.175, .19, 1.55), .010, "steel", seg=8)
    # signal flag on the left shoulder
    part("flag", (.17, .15, 1.45), "torso")
    rod((.185, .17, 1.30), (.20, .20, 2.02), .0065, "wood", seg=8)
    ball((.20, .20, 2.025), .011, "brass", seg=10)
    import bmesh
    bm = bmesh.new()
    nx, nz = 10, 5
    grid = []
    for i in range(nx + 1):
        u = i / nx
        col = []
        for j in range(nz + 1):
            w = j / nz
            h = .150 * (1 - u * .35)
            col.append(bm.verts.new((.20 + .018 * math.sin(u * 7 + w) * (.3 + u) + .03 * u, .20 + u * .23,
                                     1.995 - .03 * u * u - w * h - .02 * u)))
        grid.append(col)
    for i in range(nx):
        for j in range(nz):
            bm.faces.new((grid[i][j], grid[i + 1][j], grid[i + 1][j + 1], grid[i][j + 1]))
    bmesh.ops.solidify(bm, geom=list(bm.faces), thickness=.003)
    kit._finish(bm, "flag", angle=80)

    # head: knitted balaclava, goggles, respirator, sou'wester
    part("head", (0, .01, 1.56), "torso")
    ball((0, .0, 1.660), .092, "knit", scale=(.86, 1.02, 1.16), seg=24)
    box((.112, .030, .034), (0, -.080, 1.684), "skin", bevel=.012)
    for s in (-1, 1):
        lathe([(.030, 0), (.031, .022), (.026, .026), (.024, .016), (0, .016)], (s * .035, -.082, 1.686), (s * .16, -1, 0), "rubber", seg=20)
        disc((s * .038, -.101, 1.686), (s * .16, -1, 0), .0235, .004, "glass", seg=20, bevel=0)
        disc((s * .040, -.105, 1.612), (s * .8, -.75, -.25), .025, .030, "dark", seg=16, bevel=.004)
        disc((s * .050, -.115, 1.609), (s * .8, -.75, -.25), .017, .012, "ochre", seg=16, bevel=0)
    loft([((0, .004, 1.676), .087, .100), ((0, .004, 1.696), .087, .100)], "leather", seg=24)
    loft([((0, -.050, 1.625), .052, .055), ((0, -.098, 1.620), .040, .042), ((0, -.120, 1.616), .024, .026)], "rubber", axis_up=(0, 0, 1), seg=18)
    # sou'wester: short brim in front, long at the back
    lathe([(.103, 0), (.106, .02), (.098, .06), (.070, .092), (.030, .106), (0, .108)], (0, .008, 1.700), (0, -.06, 1), "oilskin", seg=28)
    bm = bmesh.new()
    rings = []
    n = 36
    for r in range(5):
        t = r / 4
        ring = []
        for i in range(n):
            a = 2 * math.pi * i / n
            back = max(0, math.sin(a)) ** 1.5
            w = .030 + .095 * back + .012 * max(0, -math.sin(a))
            R0 = .100 + w * t
            ring.append(bm.verts.new((R0 * math.cos(a) * .98, .008 + R0 * math.sin(a), 1.712 - .22 * w * t - (.45 * w * t * t) * (.4 + back))))
        rings.append(ring)
    for r0, r1 in zip(rings, rings[1:]):
        for i in range(n):
            j = (i + 1) % n
            bm.faces.new((r0[i], r0[j], r1[j], r1[i]))
    bmesh.ops.solidify(bm, geom=list(bm.faces), thickness=.005)
    kit._finish(bm, "oilskin", angle=60)
    empty("eye", (0, -.10, 1.686))

    # legs: waders into heavy boots, left foot forward
    for s, side, fy in ((-1, "R", .09), (1, "L", -.11)):
        hip, knee, ank = V(s * .095, .0, .92), V(s * .125, fy * .55 - .035, .50), V(s * .135, fy + .02, .11)
        part("thigh_" + side, hip, "body")
        loft([(hip + V(0, 0, .03), .098, .115), (hip.lerp(knee, .35), .094, .108), (hip.lerp(knee, .8), .076, .086), (knee, .072, .080), (knee - V(0, 0, .03), .068, .074)],
             "wader", axis_up=AY)
        box((.085, .040, .115), knee + V(0, -.068, .01), "rubber", rot=(-4, 0, 0), bevel=.018)
        part("shin_" + side, knee, "thigh_" + side)
        loft([(knee + V(0, 0, .02), .070, .077), (knee.lerp(ank, .3) + V(0, .012, 0), .070, .080), (knee.lerp(ank, .65), .064, .072), (ank + V(0, 0, .02), .060, .068)],
             "wader", axis_up=AY)
        loft([(knee.lerp(ank, .52) + V(0, .002, 0), .078, .086), (knee.lerp(ank, .56), .079, .087), (ank + V(0, 0, .03), .066, .074), (ank - V(0, 0, .03), .062, .078)], "rubber", axis_up=AY)
        part("foot_" + side, ank, "shin_" + side)
        y = ank.y
        prism([(y - .185, .022), (y - .190, .055), (y - .150, .088), (y - .060, .118), (y + .02, .135), (y + .075, .120), (y + .085, .022)], .108, "rubber",
              at=ank.x, taper=.78, bevel=.014)
        prism([(y - .198, .0), (y - .200, .024), (y + .092, .024), (y + .090, .0)], .118, "dark", at=ank.x, taper=.90, bevel=.004)
        cable([(ank.x - s * -.057, y + .03, .10), (ank.x, y - .085, .118), (ank.x + s * -.057, y + .03, .10)], .008, "leather")

    # arms on the rifle
    grip, fore = V(-.10, -.23, 1.115), V(-.015, -.565, 1.155)
    for s, side, el, hand in ((-1, "R", V(-.315, .035, 1.175), grip + V(-.005, .035, -.03)), (1, "L", V(.225, -.235, 1.165), fore + V(.012, .02, -.004))):
        sh = V(s * .195, .01, 1.425)
        part("upperarm_" + side, sh, "torso")
        loft([(sh + V(-s * .05, 0, .022), .060, .066), (sh + V(s * .012, 0, 0), .076, .080), (sh.lerp(el, .5), .066, .068), (el, .060, .062)], "oilskin", axis_up=AY)
        ball(el, .061, "oilskin", seg=18)
        part("forearm_" + side, el, "upperarm_" + side)
        loft([(el, .060, .060), (el.lerp(hand, .35), .058, .060), (el.lerp(hand, .72), .052, .054), (el.lerp(hand, .76), .054, .056)], "oilskin", axis_up=(0, 0, 1))
        loft([(el.lerp(hand, .70), .044, .046), (el.lerp(hand, .90), .034, .036)], "rubber", axis_up=(0, 0, 1))
        part("hand_" + side, hand, "forearm_" + side)
        d = (hand - el).normalized()
        ball(hand - d * .012, .043, "rubber", scale=(.86, 1.0, .92), seg=16)
        gd = (fore - grip).normalized()
        gun_x = gd.cross(V(0, 0, 1)).normalized()
        base = (grip + V(0, .015, -.045)) if side == "R" else (fore + V(0, 0, .014))
        for k in range(4):                      # fingers curl round the grip or fore-end
            if side == "R":
                c0 = base + V(0, 0, .030 - k * .020)
                pts = [c0 - gun_x * .030 - gd * .010, c0 - gun_x * .028 + gd * .026, c0 + gun_x * .004 + gd * .036, c0 + gun_x * .026 + gd * .020]
            else:
                c0 = base + gd * (-.032 + k * .021)
                pts = [c0 + gun_x * -.034 + V(0, 0, .0), c0 + gun_x * -.012 + V(0, 0, -.032), c0 + gun_x * .020 + V(0, 0, -.026), c0 + gun_x * .034 + V(0, 0, .008)]
            loft([(p, .0115, .0115) for p in pts], "rubber", seg=8, axis_up=(.1, .2, 1) if side == "L" else (0, 0, 1))
    # rifle in hand, one node so the engine can hide it or swap it
    part("weapon", grip, "torso")
    first = len(S.parts["weapon"]["objs"])
    halyard(split=False)
    z = (grip - fore).normalized()              # local +Y is from muzzle to butt
    y = z
    x = y.cross(V(0, 0, 1)).normalized()
    up = x.cross(y)
    m = Matrix((x, y, up)).transposed().to_4x4()
    m.translation = grip + V(0, 0, -.03) + up * .0
    for o in S.parts["weapon"]["objs"][first:]:
        o.data.transform(m)
    empty("muzzle", m @ V(0, -.78, .068), "weapon")


GUN = dict(scale=.16, ground=False, view=(1, .42, .30), layout="wide", tex=1024)
MODELS = {
    "wracker": dict(build=wracker, scale=.45),
    "halyard": dict(build=halyard, **GUN),
    "scupper": dict(build=scupper, **GUN),
    "bodkin": dict(build=bodkin, **GUN),
}

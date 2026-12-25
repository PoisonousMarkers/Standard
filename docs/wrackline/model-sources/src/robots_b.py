"""Locker, Kiln, Bulwark and Gantry."""
import math

import bmesh

import kit
from kit import *  # noqa: F401,F403


def V(*a):
    return Vector(a)


# ------------------------------------------------------------------------------------------------ Locker
def _crate_shell(z0, z1, w=1.2, d=.78):
    """Ribbed tub between z0 and z1, open at the top."""
    t = .035
    for s in (-1, 1):
        box((t, d, z1 - z0), (s * (w / 2 - t / 2), 0, (z0 + z1) / 2), "hull", bevel=.008)
        for y in (-.2, .0, .2):
            box((.03, .05, z1 - z0 - .06), (s * w / 2, y, (z0 + z1) / 2), "hull", bevel=.008)
        box((w, t, z1 - z0), (0, s * (d / 2 - t / 2), (z0 + z1) / 2), "hull", bevel=.008)
    box((w - .02, d - .02, .05), (0, 0, z0 + .025), "dark", bevel=.008)
    for x in (-1, 1):
        for y in (-1, 1):
            box((.075, .075, z1 - z0 + .015), (x * (w / 2 - .02), y * (d / 2 - .02), (z0 + z1) / 2), "dark", bevel=.012)


def locker_closed():
    """The crate as wrackers find it. The tells: amber in the seam and weed that hangs from four hidden feet."""
    part("body", (0, 0, .1))
    _crate_shell(.08, .62)
    part("weak_core", (0, 0, .64), "body")
    box((1.10, .70, .022), (0, 0, .632), "amber", bevel=0)
    part("plate_lid", (0, .37, .64), "body")
    box((1.2, .78, .035), (0, 0, .662), "dark", bevel=.01)
    prism([(-.60, .675), (-.57, .775), (-.50, .80), (.50, .80), (.57, .775), (.60, .675)], .78, "hull", axis="y", bevel=.012)
    for x in (-.3, 0, .3):
        box((.05, .79, .03), (x, 0, .80), "hull", bevel=.008)
    part("plate_front", (0, -.39, .12), "body")
    box((.92, .03, .40), (0, -.40, .36), "hull", bevel=.01)
    text("55", (-.27, -.417, .40), .24)
    text("STORES", (.18, -.417, .45), .10, "black")
    text("RETURN TO BARRAGE", (.18, -.417, .36), .040, "black")
    for s in (-1, 1):
        box((.11, .045, .17), (s * .33, -.40, .645), "ochre", bevel=.012)
        rod((s * .33 - .05, -.43, .60), (s * .33 + .05, -.43, .60), .012, "steel")
        part("arm_" + "RL"[s > 0], (s * .60, .2, .5), "body")
        for y in (-.14, .14):
            rod((s * .60, y, .44), (s * .67, y, .44), .013, "steel")
        rod((s * .67, -.14, .44), (s * .67, .14, .44), .016, "rubber")
        part("plate_front", (0, -.39, .12), "body")
    for i, (x, y) in enumerate(((-1, -1), (1, -1), (1, 1), (-1, 1))):
        part("foot_%d" % (i + 1), (x * .5, y * .3, .1), "body")
        box((.20, .17, .06), (x * .5, y * .30, .05), "dark", bevel=.012)
        box((.21, .18, .025), (x * .5, y * .30, .0125), "rubber", bevel=.005)


def locker():
    """The crate sprung: lid up as a jaw, front plate down, bolt-cutter arms out, standing on four folding feet."""
    z0, z1 = .62, 1.02
    part("body", (0, 0, z0))
    _crate_shell(z0, z1)
    # inside: core, loot and gut
    part("weak_core", (0, .12, .86), "body")
    lathe([(.11, -.13), (.13, -.10), (.13, .10), (.11, .13)], (0, .16, .88), (1, 0, 0), "amber")
    for x in (-.15, .15):
        disc((x, .16, .88), (1, 0, 0), .155, .05, "steel")
    for a in range(0, 360, 60):
        q = V(0, .16 + .135 * math.cos(math.radians(a)), .88 + .135 * math.sin(math.radians(a)))
        rod(q - V(.14, 0, 0), q + V(.14, 0, 0), .009, "dark", seg=8)
    part("loot", (0, 0, .7), "body")
    box((.26, .20, .16), (-.36, -.10, .76), "canvas", rot=(0, 6, 15), bevel=.03)
    box((.20, .16, .18), (.38, -.12, .77), "teal", rot=(0, -5, -20), bevel=.012)
    lathe([(.05, 0), (.055, .01), (.055, .18), (.03, .21), (.03, .24)], (.36, .16, .68), (0, 0, 1), "brass")
    torus((-.36, .18, .80), (.2, 0, 1), .10, .022, "rope", seg=24, rseg=6)
    # lid as upper jaw
    hinge = V(0, .36, 1.05)
    ang = math.radians(58)
    up = V(0, -math.cos(ang), math.sin(ang))
    n = V(0, math.sin(ang), math.cos(ang))
    part("plate_lid", hinge, "body")
    rot = (-58, 0, 0)
    c = hinge + up * .39
    box((1.2, .78, .045), c, "dark", rot=rot, bevel=.01)
    box((1.17, .75, .11), c + n * .07, "hull", rot=rot, bevel=.03)
    for x in (-.3, 0, .3):
        box((.05, .76, .03), c + n * .13 + V(x, 0, 0), "hull", rot=rot, bevel=.008)
    for x in range(-5, 6):
        q = hinge + up * .775 + V(x * .105, 0, 0)
        beam(q, q - n * .11 + up * .012, (.05, .035), (.012, .012), "ochre", bevel=.004)
    for s in (-1, 1):
        piston((s * .48, .22, .92), hinge + up * .42 + V(s * .48, 0, 0) - n * .03, .024)
    part("eye_stalk", hinge + up * .3, "plate_lid")
    q = hinge + up * .36 - n * .04
    e = q - n * .16 + up * .06
    rod(q, e, .028, "dark")
    joint(q, (1, 0, 0), .045, .12)
    lens(e, (0, -1, .02), .068)
    empty("eye", e + V(0, -.08, 0))
    # front plate as lower jaw
    part("plate_front", (0, -.39, .68), "body")
    f = V(0, -math.cos(math.radians(32)), -math.sin(math.radians(32)))
    fn = V(0, -math.sin(math.radians(32)), math.cos(math.radians(32)))
    h = V(0, -.40, .70)
    m = h + f * .21
    box((.92, .42, .035), m, "hull", rot=(32, 0, 0), bevel=.01)
    for x in range(-4, 5):
        q = h + f * .41 + V(x * .105, 0, 0)
        beam(q, q + fn * .09, (.05, .03), (.012, .012), "ochre", bevel=.004)
    for s in (-1, 1):
        joint((s * .36, -.40, .70), (1, 0, 0), .035, .12)
    part("body")
    for s in (-1, 1):
        text("55", (s * .605, .0, .84), .22, rot=(0, 0, s * 90))
    # bolt-cutter arms
    for s, side in ((-1, "R"), (1, "L")):
        a, b, w = V(s * .64, -.10, .92), V(s * .92, -.22, 1.16), V(s * .72, -.72, 1.02)
        part("arm_" + side, a, "body")
        joint(a, (1, 0, 0), .075, .12)
        beam(a, b, (.06, .09), (.05, .07), "dark")
        part("forearm_" + side, b, "arm_" + side)
        joint(b, (0, 0, 1), .06, .10)
        beam(b, w, (.055, .08), (.045, .06), "hull")
        piston(b + V(0, .0, -.055), b.lerp(w, .8) + V(0, 0, -.055), .015)
        d = (w - b).normalized()
        t = d.cross(V(0, 0, 1)).normalized()
        for k in (-1, 1):
            part("cutter_%s_%d" % (side, (k + 3) // 2), w, "forearm_" + side)
            joint(w, (0, 0, 1), .05, .085)
            m1, m2 = w + d * .15 + t * k * .10, w + d * .34 + t * k * .012
            beam(w, m1, (.055, .05), (.06, .045), "ochre", bevel=.008)
            beam(m1, m2, (.06, .045), (.012, .03), "steel", bevel=.005)
    # folding feet
    for i, (x, y) in enumerate(((-1, -1), (1, -1), (1, 1), (-1, 1))):
        hip, knee, foot = V(x * .46, y * .27, .66), V(x * .74, y * .50, .46), V(x * .66, y * .52, .05)
        nm = "leg_%d" % (i + 1)
        ax = V(-y, x, 0).normalized()
        part(nm, hip, "body")
        joint(hip, ax, .06, .13)
        beam(hip, knee, (.07, .09), (.06, .07), "dark")
        part(nm + "_lower", knee, nm)
        joint(knee, ax, .055, .11)
        beam(knee, foot, (.07, .09), (.055, .06), "hull", up=(x, y, 0))
        part("foot_%d" % (i + 1), foot, nm + "_lower")
        ball(foot + V(0, 0, .02), .045, "steel", seg=14)
        box((.20, .17, .05), (foot.x, foot.y, .04), "dark", bevel=.012)
        box((.21, .18, .025), (foot.x, foot.y, .0125), "rubber", bevel=.005)


# ------------------------------------------------------------------------------------------------ Kiln
def kiln():
    """2.4 m walking boiler that lobs shells from a tilting stack. Its furnace door is the weak point."""
    part("body", (0, 0, .85))
    R = .60
    lathe([(.30, .62), (.48, .68), (R, .84), (R, 1.62), (.55, 1.74), (.40, 1.82), (.0, 1.86)], (0, 0, 0), (0, 0, 1), "hull",
          seg=40, bevel=0)
    lathe([(.18, .56), (.32, .60), (.32, .66)], (0, 0, 0), (0, 0, 1), "dark")
    for z in (.90, 1.24, 1.58):
        lathe([(R - .01, -.035), (R + .018, -.03), (R + .018, .03), (R - .01, .035)], (0, 0, z), (0, 0, 1), "dark", seg=40)
        for i in range(24):
            a = 2 * math.pi * i / 24
            disc(((R + .02) * math.cos(a), (R + .02) * math.sin(a), z), (math.cos(a), math.sin(a), 0), .014, .018, "steel",
                 seg=8, bevel=0)
    # furnace door
    part("weak_door", (0, -R, 1.16), "body")
    lathe([(.27, -.10), (.27, .06), (.235, .085), (.225, .05), (0, .05)], (0, -R + .02, 1.16), (0, -1, 0), "dark", seg=32)
    disc((0, -R - .035, 1.16), (0, 1, 0), .222, .012, "amber", seg=32, bevel=0)
    for k in range(-2, 3):
        L = math.sqrt(.222 ** 2 - (k * .075) ** 2)
        rod((k * .075, -R - .06, 1.16 - L), (k * .075, -R - .06, 1.16 + L), .017, "soot", seg=10)
    rod((-.225, -R - .065, 1.16), (.225, -R - .065, 1.16), .017, "soot", seg=10)
    bolts((0, -R - .075, 1.16), (0, -1, 0), .252, 12, .013)
    joint((.30, -R + .03, 1.16), (0, 0, 1), .032, .24)
    part("body")
    # visor eye above the door
    box((.30, .16, .13), (0, -.55, 1.60), "dark", rot=(8, 0, 0), bevel=.02)
    lens((0, -.65, 1.60), (0, -1, -.12), .052)
    empty("eye", (0, -.74, 1.59))
    for s in (-1, 1):
        text("31", (s * .43, -.448, 1.41), .16, rot=(0, 0, s * 44))
        # shell racks
        part("rack_" + "RL"[s > 0], (s * .66, .1, 1.1), "body")
        box((.20, .60, .035), (s * .73, .10, .94), "dark", bevel=.008)
        box((.05, .60, .05), (s * .82, .10, 1.24), "dark", bevel=.008)
        for y in (-.10, .10, .30):
            lathe([(.075, 0), (.082, .015), (.082, .24), (.075, .27), (.045, .36), (.012, .41)], (s * .73, y, .955), (0, 0, 1),
                  "brass", seg=16)
            lathe([(.084, .19), (.084, .225)], (s * .73, y, .955), (0, 0, 1), "ochre", seg=16)
        part("body")
    # mortar stack
    piv = V(0, .06, 1.92)
    part("mortar_mount", (0, .06, 1.84), "body")
    disc((0, .06, 1.86), (0, 0, 1), .34, .07, "dark", seg=32)
    for s in (-1, 1):
        prism([(-.12, 1.88), (.24, 1.88), (.12, 2.06), (.0, 2.06)], .06, "ochre", at=s * .25, bevel=.012)
    part("mortar", V(0, .06, 2.0), "mortar_mount")
    d = V(0, -.50, .87).normalized()
    piv = V(0, .06, 2.0)
    rod(piv - V(.29, 0, 0), piv + V(.29, 0, 0), .05, "steel")
    lathe([(.12, -.20), (.19, -.16), (.19, .06), (.165, .09), (.165, .34), (.20, .36), (.20, .45), (.15, .455), (.14, .10), (0, .10)],
          piv, d, "hull", seg=28)
    for h in (.0, .20):
        lathe([(.185, h - .02), (.20, h - .015), (.20, h + .015), (.185, h + .02)], piv, d, "dark", seg=28)
    lathe([(.202, .37), (.206, .38), (.206, .43), (.202, .44)], piv, d, "soot", seg=28)
    empty("muzzle", piv + d * .47)
    part("body")
    # smoke pipe at the back
    cable([(.22, .44, 1.30), (.24, .72, 1.34), (.24, .76, 1.62), (.24, .74, 1.95)], .055, "soot", res=8)
    lathe([(.07, 0), (.07, .05), (.10, .09), (.02, .15)], (.24, .74, 1.95), (0, 0, 1), "dark", seg=16)
    box((.40, .12, .46), (-.12, .62, 1.22), "dark", bevel=.02)
    vent((-.12, .69, 1.22), .32, .36, 5, rot=(0, 0, 180), depth=.02, material="steel")
    # legs
    for i, (x, y) in enumerate(((-1, -1), (1, -1), (1, 1), (-1, 1))):
        u = V(x * .74, y * .67, 0)
        ax = V(-u.y, u.x, 0)
        hip, knee, foot = u * .54 + V(0, 0, .80), u * 1.0 + V(0, 0, .74), u * 1.06 + V(0, 0, .12)
        nm = "leg_%d" % (i + 1)
        part(nm, hip, "body")
        joint(hip, ax, .13, .22)
        beam(hip, knee, (.16, .19), (.15, .17), "dark", bevel=.02)
        part("plate_thigh_%d" % (i + 1), hip, nm)
        beam(hip + u * .10 + V(0, 0, .10), knee + V(0, 0, .11) + u * .06, (.22, .06), (.20, .05), "hull")
        part(nm + "_lower", knee, nm)
        joint(knee, ax, .12, .24)
        beam(knee, foot, (.15, .15), (.12, .12), "dark", up=u, bevel=.02)
        piston(hip + V(0, 0, -.12), knee.lerp(foot, .55) - u * .09, .032)
        part("plate_shin_%d" % (i + 1), knee, nm + "_lower")
        beam(knee + u * .12 + V(0, 0, -.04), foot + u * .11 + V(0, 0, .12), (.20, .06), (.17, .05), "hull", up=u)
        part("foot_%d" % (i + 1), foot, nm + "_lower")
        lathe([(.21, 0), (.215, .035), (.17, .075), (.10, .12), (.08, .17)], (foot.x, foot.y, 0), (0, 0, 1), "dark", seg=20)
        bolts((foot.x, foot.y, .068), (0, 0, 1), .165, 8, .014)


# ------------------------------------------------------------------------------------------------ Bulwark
def bulwark():
    """2.6 m tracked plough. The blade takes everything from the front; the radiator at the back does not."""
    part("body", (0, .3, .8))
    prism([(-1.05, .55), (-1.05, 1.05), (-.70, 1.32), (1.30, 1.32), (1.62, 1.10), (1.62, .55), (1.40, .38), (-.80, .38)], 1.26,
          "dark", bevel=.03)
    part("plate_deck", (0, .4, 1.34), "body")
    prism([(-.98, 1.06), (-.68, 1.36), (.52, 1.40), (.52, 1.33), (-.66, 1.30)], 1.32, "hull", bevel=.012)
    # tracks
    for s, side in ((-1, "R"), (1, "L")):
        x = s * .92
        part("track_" + side, (x, .3, .4), "body")
        prof = [(-.95, .12), (-1.17, .30), (-1.20, .55), (-1.02, .80), (-.70, .88), (1.35, .88), (1.66, .74), (1.76, .50),
                (1.66, .25), (1.45, .08), (-.60, .03), ]
        prism(prof, .50, "rubber", at=x, bevel=.02)
        n = len(prof)
        for i in range(n):
            a, b = V(x, *prof[i]), V(x, *prof[(i + 1) % n])
            L = (b - a).length
            k = max(1, round(L / .16))
            out = V(0, (b - a).z, -(b - a).y).normalized()
            if out.dot(a - V(x, .3, .45)) < 0:
                out = -out
            for j in range(k):
                p = a.lerp(b, (j + .5) / k)
                beam(p - out * .01, p + out * .032, (.52, .075), (.50, .045), "dark", up=(b - a), bevel=.004)
        for y, r in ((-.86, .24), (-.28, .20), (.24, .20), (.76, .20), (1.38, .27)):
            z = .45 if r > .22 else .26
            disc((x + s * .25, y, z), (1, 0, 0), r, .06, "dark", seg=28, bevel=.012)
            disc((x + s * .28, y, z), (1, 0, 0), r * .45, .05, "ochre", seg=20)
            bolts((x + s * .28, y, z), (s, 0, 0), r * .72, 8, .016)
        part("plate_skirt_" + side, (x, .3, .95), "body")
        prism([(-1.22, .74), (-1.02, .98), (1.50, .98), (1.72, .80), (1.72, .62), (1.40, .62), (1.30, .74), (-.80, .74), (-.98, .62)],
              .05, "hull", at=x + s * .30, bevel=.012)
        box((.60, 2.6, .05), (x, .25, .97), "hull", bevel=.012)
        text("04", (x + s * .33, .30, .855), .19, rot=(0, 0, s * 90))
        # plough arms
        part("blade_arm_" + side, (s * .58, -.6, .62), "body")
        joint((s * .60, -.75, .62), (1, 0, 0), .12, .16)
        beam((s * .60, -.75, .62), (s * .60, -1.62, .55), (.14, .20), (.12, .17), "ochre", bevel=.02)
        piston((s * .42, -.98, 1.06), (s * .42, -1.66, 1.18), .055)
    # blade: three curved mouldboards
    prof_out = [(-1.98, .06), (-1.84, .30), (-1.78, .62), (-1.79, 1.00), (-1.88, 1.38), (-2.05, 1.72)]
    prof_in = [(-1.95, 1.75), (-1.77, 1.40), (-1.67, 1.00), (-1.66, .62), (-1.72, .28), (-1.88, .06)]
    part("plate_blade", (0, -1.7, .6), "body")
    prism(prof_out + prof_in, 1.50, "hull", bevel=.012)
    for x in (-.5, 0, .5):
        beam((x, -1.69, .30), (x, -1.70, 1.40), (.09, .10), (.09, .08), "dark", up=(0, 1, 0))
    box((1.50, .10, .10), (0, -1.62, .55), "dark")
    text("04", (0, -1.90, 1.36), .46, rot=(20, 0, 0), depth=.03)
    for i in range(6):
        box((.20, .16, .10), (-.62 + i * .248, -2.02, .07), "ochre", rot=(-35, 0, 0), bevel=.012)
    for s, side in ((-1, "R"), (1, "L")):
        part("plate_blade_" + side, (s * .75, -1.7, .6), "plate_blade")
        # wing: same section swept back
        k = len(prof_out + prof_in)
        bm = bmesh.new()
        A = [bm.verts.new((s * .77, y, z)) for y, z in prof_out + prof_in]
        B = [bm.verts.new((s * 1.62, y + .42, z)) for y, z in prof_out + prof_in]
        bm.faces.new(A)
        bm.faces.new(B)
        for i in range(k):
            j = (i + 1) % k
            bm.faces.new((A[i], A[j], B[j], B[i]))
        kit._finish(bm, "hull", .012)
        for i in range(3):
            t = .16 + i * .32
            box((.24, .16, .10), (s * (.77 + .85 * t), -2.02 + .42 * t, .07), "ochre", rot=(-35, 0, s * 26), bevel=.012)
        for i, z in enumerate((1.45, 1.25, 1.05, .85, .65, .45)):    # draught marks
            q = .60
            yy = [-1.932, -1.852, -1.805, -1.787, -1.787, -1.812][i]
            text(str(16 - 2 * i), (s * (.77 + .85 * q), yy + .42 * q - .008, z), .13, "barnacle" if z < .95 else "black",
                 rot=([17, 10, 6, 0, 0, -8][i], 0, s * 26), depth=.012)
    # turret cab
    part("turret", (0, -.05, 1.38), "body")
    disc((0, -.05, 1.42), (0, 0, 1), .56, .12, "steel", seg=36)
    prism([(-.72, 1.52), (-.76, 1.86), (-.52, 2.30), (.30, 2.36), (.62, 2.10), (.62, 1.50), (.40, 1.46), (-.55, 1.46)], 1.02,
          "dark", taper=.9, bevel=.03)
    part("plate_cab", (0, -.1, 2.3), "turret")
    prism([(-.84, 2.10), (-.60, 2.38), (-.45, 2.43), (.32, 2.43), (.50, 2.30), (.30, 2.35), (-.50, 2.32), (-.74, 2.08)], 1.14, "hull",
          taper=.93, bevel=.014)
    for s in (-1, 1):
        part("plate_cab_" + "RL"[s > 0], (s * .5, 0, 1.9), "turret")
        prism([(-.66, 1.54), (-.70, 1.84), (-.48, 2.24), (.26, 2.29), (.54, 2.06), (.54, 1.56)], .06, "hull", at=s * .525, bevel=.014)
        text("04", (s * .557, -.05, 1.88), .36, rot=(0, 0, s * 90))
    part("turret")
    box((.86, .08, .16), (0, -.735, 1.93), "glass", rot=(-12, 0, 0), bevel=.012)
    for x in (-.24, .24):
        lens((x, -.77, 1.93), (0, -1, .05), .062, name="eye_lamp")
    empty("eye", (0, -.88, 1.94))
    lathe([(.07, 0), (.07, .03)], (.32, .15, 2.43), (0, 0, 1), "dark")
    part("beacon", (.32, .15, 2.45), "turret")
    lathe([(.055, .02), (.057, .10), (.038, .15), (0, .16)], (.32, .15, 2.43), (0, 0, 1), "amber")
    part("gun", (0, -.68, 1.68), "turret")
    box((.42, .22, .26), (0, -.78, 1.68), "ochre", bevel=.03)
    for x in (-.10, .10):
        lathe([(.062, 0), (.062, .30), (.040, .34), (.036, 1.18), (.056, 1.19), (.056, 1.36), (.036, 1.36), (0, 1.30)],
              (x, -.86, 1.72), V(0, -1, .09), "dark", seg=20)
    empty("muzzle", (0, -2.24, 1.85))
    cable([(.46, .30, 1.40), (.70, .20, 1.55), (.66, -.40, 1.62), (.22, -.66, 1.66)], .03)
    # weak radiator
    part("weak_radiator", (0, 1.62, .95), "body")
    box((1.10, .16, .84), (0, 1.66, .95), "dark", bevel=.02)
    box((.98, .02, .70), (0, 1.745, .95), "amber", bevel=0)
    for i in range(9):
        box((1.0, .035, .022), (0, 1.765, .64 + i * .0775), "steel", rot=(28, 0, 0), bevel=.003)
    for x in (-.25, .25):
        torus((x, 1.79, .95), (0, 1, 0), .235, .02, "dark", seg=28, rseg=8)
        disc((x, 1.79, .95), (0, 1, 0), .06, .04, "dark")
        for k in range(5):
            a = k * 1.2566
            beam((x, 1.79, .95), (x + .22 * math.cos(a), 1.79, .95 + .22 * math.sin(a)), (.03, .012), (.08, .008), "dark",
                 up=(.5 * math.sin(a), 1, -.5 * math.cos(a)), bevel=.002)
    part("body")
    for x in (-.36, .36):
        cable([(x, 1.20, 1.28), (x, 1.36, 1.50), (x, 1.32, 1.86)], .05, "soot", res=8)
        lathe([(.055, 0), (.075, .02), (.075, .13), (.05, .13), (0, .10)], (x, 1.32, 1.84), (0, 0, 1), "soot", seg=16)
    box((.50, .40, .22), (0, .95, 1.42), "hull", bevel=.03)


# ------------------------------------------------------------------------------------------------ Gantry
def _ladder(a, b, side, w=.42, material="ochre"):
    a, b, side = Vector(a), Vector(b), Vector(side).normalized() * w / 2
    for s in (-1, 1):
        rod(a + side * s, b + side * s, .035, material, seg=8)
    n = int((b - a).length / .32)
    for i in range(1, n):
        p = a.lerp(b, i / n)
        rod(p - side, p + side, .022, material, seg=6)


def _truss(a, b, h, w, bays, material="hull"):
    """Lattice girder: four chords, posts and diagonals."""
    a, b = Vector(a), Vector(b)
    d = (b - a).normalized()
    s = d.cross(V(0, 0, 1)).normalized() * w / 2
    up = V(0, 0, h)
    for q in (s, -s, s + up, up - s):
        beam(a + q, b + q, (.24, .24), (.24, .24), material, bevel=.02)
    for i in range(bays + 1):
        p = a.lerp(b, i / bays)
        for k in (s, -s):
            beam(p + k, p + k + up, (.12, .12), (.12, .12), material, up=d, bevel=0)
        beam(p + s, p - s, (.12, .12), (.12, .12), "dark", bevel=0)
        beam(p + s + up, p - s + up, (.12, .12), (.12, .12), "dark", bevel=0)
        if i < bays:
            q = a.lerp(b, (i + 1) / bays)
            for k in (s, -s):
                lo, hi = (p, q) if i % 2 else (q, p)
                beam(lo + k, hi + k + up, (.10, .10), (.10, .10), material, up=s, bevel=0)


def gantry():
    """14 m walking harbour crane. The container it carries can be climbed and looted; its knees are its weak points."""
    top = 11.0
    part("body", (0, 0, top))
    for x in (-1.9, 1.9):
        _truss((x, -7.2, top), (x, 5.6, top), 1.25, .8, 10)
    for y in (-3.6, 3.6):
        beam((-3.3, y, top - .1), (3.3, y, top - .1), (1.0, .9), (1.0, .9), "hull", bevel=.06)
        beam((-2.6, y, top + 1.3), (2.6, y, top + 1.3), (.35, .3), (.35, .3), "dark", bevel=.03)
    for s in (-1, 1):
        text("88", (s * 2.36, 0, top + .62), 1.15, rot=(0, 0, s * 90))
        box((.05, 2.6, 1.2), (s * 2.32, 0, top + .62), "hull", bevel=.02)
        # walkway and rail
        box((.7, 12.4, .06), (s * 2.65, -.8, top + 1.33), "dark", bevel=0)
        for z in (1.85, 2.35):
            rod((s * 2.98, -7, top + z), (s * 2.98, 5.4, top + z), .028, "ochre", seg=6)
        for i in range(9):
            y = -7 + i * 1.55
            rod((s * 2.98, y, top + 1.33), (s * 2.98, y, top + 2.35), .028, "ochre", seg=6)
    # machine house and winch
    part("machine_house", (0, 4.3, top + 1.4), "body")
    prism([(-1.7, top + 1.4), (-1.7, top + 2.55), (-1.35, top + 2.95), (1.35, top + 2.95), (1.7, top + 2.55), (1.7, top + 1.4)], 2.5,
          "hull", axis="y", at=4.3, bevel=.05)
    for s in (-1, 1):
        vent((s * 1.72, 4.3, top + 1.95), 1.7, .8, 5, rot=(0, 0, s * 90), depth=.08)
    rod((.9, 4.9, top + 2.9), (.9, 4.9, top + 3.55), .16, "soot")
    part("weak_winch", (0, 5.6, top + 1.95), "machine_house")
    disc((0, 5.62, top + 1.98), (0, 1, 0), .62, .22, "dark", seg=32, bevel=.03)
    disc((0, 5.74, top + 1.98), (0, 1, 0), .50, .04, "amber", seg=32, bevel=0)
    for k in range(4):
        a = k * math.pi / 4
        rod((-.52 * math.cos(a), 5.78, top + 1.98 - .52 * math.sin(a)), (.52 * math.cos(a), 5.78, top + 1.98 + .52 * math.sin(a)), .035,
            "dark", seg=8)
    # driver's cab as the head
    part("head", (0, -6.4, top), "body")
    disc((0, -6.4, top - .12), (0, 0, 1), .75, .3, "steel", seg=32)
    beam((-1.9, -6.4, top + .05), (1.9, -6.4, top + .05), (.5, .4), (.5, .4), "dark", bevel=.03)
    prism([(-7.75, top - 1.35), (-7.55, top - .45), (-7.2, top - .22), (-5.6, top - .22), (-5.35, top - .6), (-5.35, top - 1.7),
           (-5.7, top - 2.05), (-7.0, top - 2.05)], 2.0, "hull", taper=.88, bevel=.05)
    prism([(-7.80, top - 1.30), (-7.62, top - .52), (-7.56, top - .55), (-7.70, top - 1.32)], 1.62, "glass", bevel=.01)
    for x in (-.55, 0, .55):
        beam((x, -7.79, top - 1.34), (x, -7.60, top - .50), (.07, .06), (.07, .06), "dark", up=(0, -1, 0), bevel=.008)
    lens((0, -7.45, top - 1.72), (0, -1, -.35), .30)
    empty("eye", (0, -7.8, top - 1.85))
    for s in (-1, 1):
        text("88", (s * 1.005, -6.4, top - 1.15), .75, rot=(0, 0, s * 90))
        lathe([(.12, 0), (.24, .10), (.26, .34), (.22, .34), (0, .30)], (s * 1.25, -7.0, top - .45), (s * .15, -1, -.45), "dark", seg=20)
        disc(V(s * 1.25, -7.0, top - .45) + V(s * .15, -1, -.45).normalized() * .33, (s * .15, -1, -.45), .20, .02, "amber", seg=20, bevel=0)
    # grab arm under the cab
    part("grab_arm", (0, -5.7, top - 2.0), "head")
    e1, e2 = V(0, -6.9, 7.0), V(0, -8.0, 4.7)
    joint((0, -5.8, top - 2.1), (1, 0, 0), .30, .8)
    beam((0, -5.8, top - 2.1), e1, (.45, .55), (.38, .45), "dark", bevel=.04)
    piston((0, -5.5, top - 2.3), V(0, -5.8, top - 2.1).lerp(e1, .75) + V(0, .35, -.1), .11)
    part("grab_forearm", e1, "grab_arm")
    joint(e1, (1, 0, 0), .30, .65)
    beam(e1, e2, (.38, .48), (.28, .34), "hull", bevel=.04)
    part("grab", e2, "grab_forearm")
    disc(e2, (0, -.4, -1), .42, .28, "dark", seg=28, bevel=.03)
    for k in range(4):
        a = math.radians(45 + 90 * k)
        u = V(math.cos(a), math.sin(a), 0)
        p0 = e2 + u * .36 + V(0, -.05, -.1)
        p1 = e2 + u * .98 + V(0, -.12, -.75)
        p2 = e2 + u * .42 + V(0, -.2, -1.7)
        joint(p0, V(-u.y, u.x, 0), .13, .30)
        beam(p0, p1, (.26, .24), (.30, .22), "ochre", up=u, bevel=.03)
        beam(p1, p2, (.30, .22), (.05, .06), "ochre", up=u, bevel=.02)
    empty("muzzle", e2 + V(0, -.2, -1.2))
    # trolley, cables and container
    part("trolley", (0, .4, top + .1), "body")
    box((3.4, 1.9, .35), (0, .4, top + .0), "dark", bevel=.04)
    for y in (-.3, 1.1):
        disc((0, y, top - .25), (1, 0, 0), .34, .5, "ochre", seg=24, bevel=.02)
    part("container", (0, .4, 8.6), "trolley")
    cz, L, W, H = 6.55, 6.06, 2.44, 2.59
    for x in (-.95, .95):
        for y in (-2.1, 2.9):
            rod((x * .8, .4 + (y - .4) * .32, top - .15), (x, y, cz + H / 2 + .42), .03, "steel", seg=6)
    box((2.3, 5.9, .22), (0, .4, cz + H / 2 + .30), "ochre", bevel=.03)
    for x in (-1.12, 1.12):
        for y in (-2.5, 3.3):
            box((.18, .18, .30), (x, y, cz + H / 2 + .10), "dark", bevel=.02)
    box((W - .08, L - .06, H - .06), (0, .4, cz), "teal", bevel=.01)
    for s in (-1, 1):
        for i in range(20):
            box((.05, .15, H - .36), (s * (W / 2 - .025), .4 - 2.76 + i * .29, cz), "teal", bevel=.012, seg=1)
        for z in (-H / 2 + .08, H / 2 - .08):
            box((.10, L, .16), (s * (W / 2 - .03), .4, cz + z), "teal", bevel=.012)
        for y in (-L / 2 + .06, L / 2 - .06):
            box((.16, .16, H), (s * (W / 2 - .06), .4 + y, cz), "teal", bevel=.012)
    for x in (-.60, .60):                          # doors at the front end, one ajar
        box((1.10, .06, 2.25), (x, .4 - L / 2 - .01, cz), "teal", bevel=.015)
        for q in (-.18, .22):
            rod((x + q, .4 - L / 2 - .07, cz - 1.05), (x + q, .4 - L / 2 - .07, cz + 1.05), .025, "steel", seg=8)
    _ladder((.95, .4 + L / 2 + .10, cz - H / 2 - 1.6), (.95, .4 + L / 2 + .10, cz + H / 2), (1, 0, 0), .45)
    text("WRACKLINE", (1.262, .4, cz + .1), .62, "barnacle", rot=(0, 0, 90))
    text("WRACKLINE", (-1.262, .4, cz + .1), .62, "barnacle", rot=(0, 0, -90))
    # legs
    for i, (x, y) in enumerate(((-1, -1), (1, -1), (1, 1), (-1, 1))):
        hip, knee, foot = V(x * 3.3, y * 3.6, top - .1), V(x * 4.7, y * 4.5, 6.1), V(x * 4.3, y * 4.9, .75)
        nm = "leg_%d" % (i + 1)
        part(nm, hip, "body")
        joint(hip, (0, 1, 0), .62, 1.25)
        for q in (-.32, .32):
            beam(hip + V(0, q, 0), knee + V(0, q, 0), (.34, .75), (.30, .55), "hull", up=(x, 0, 0), bevel=.04)
        for f in (.25, .5, .75):
            p = hip.lerp(knee, f)
            box((.45, .75, .16), p, "dark", bevel=.02)
        piston(hip + V(-x * .55, 0, -1.0), hip.lerp(knee, .82) + V(-x * .30, 0, 0), .14)
        part("weak_knee_%d" % (i + 1), knee, nm)
        rod(knee + V(0, y * .60, 0), knee + V(0, y * .98, 0), .40, "amber", seg=28)
        disc(knee + V(0, y * 1.02, 0), (0, 1, 0), .46, .12, "steel", seg=28, bevel=.02)
        for k in range(6):
            a = k * math.pi / 3
            o = V(.42 * math.cos(a), 0, .42 * math.sin(a))
            rod(knee + V(0, y * .58, 0) + o, knee + V(0, y * 1.0, 0) + o, .035, "dark", seg=8)
        part(nm + "_lower", knee, nm)
        disc(knee, (0, 1, 0), .62, 1.16, "dark", seg=32, bevel=.04)
        beam(knee, foot, (.85, .95), (.60, .62), "hull", up=(x, 0, 0), bevel=.06)
        for f in (.30, .62):
            p = knee.lerp(foot, f)
            box((1.02 - f * .35, 1.0 - f * .32, .18), p, "dark", bevel=.03)
        _ladder(V(x * 4.3, y * 4.9 + y * .42, 1.2), V(x * 4.7, y * 4.5 + y * .52, 5.5), (1, 0, 0))
        text("0%d" % (i + 1), knee.lerp(foot, .46) + V(x * .435, 0, 0), .62, rot=(0, 0, x * 90))
        part("foot_%d" % (i + 1), foot, nm + "_lower")
        ball(foot, .42, "steel", seg=24)
        lathe([(1.05, 0), (1.10, .12), (.95, .30), (.50, .48), (.42, .62)], (foot.x, foot.y, 0), (0, 0, 1), "dark", seg=28)
        for k in range(8):
            a = k * math.pi / 4 + .39
            u = V(math.cos(a), math.sin(a), 0)
            beam(V(foot.x, foot.y, .34) + u * .55, V(foot.x, foot.y, .10) + u * 1.18, (.16, .20), (.20, .14), "ochre", bevel=.02)


MODELS = {
    "locker": dict(build=locker, scale=.7, line=.72, insets=[("locker_closed", "hero"), ("locker", "front"), ("locker", "back")]),
    "locker_closed": dict(build=locker_closed, scale=.7, line=.32, layout="inset"),
    "kiln": dict(build=kiln, scale=1.0, line=.98),
    "bulwark": dict(build=bulwark, scale=1.2, line=.88, tex=3072, view=(.75, 1, .34)),
    "gantry": dict(build=gantry, scale=5.0, line=5.4, tex=4096, view=(.75, 1, .16)),
}

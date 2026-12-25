"""Drover, Picker, Lark and Plumb."""
import math

from kit import *  # noqa: F401,F403


# ------------------------------------------------------------------------------------------------ Drover
def drover():
    """2.1 m headless barrage-crew biped: the standard fighter. Gun right, barrier shield left, power drum on the back."""
    body, trim = "hull", "dark"
    part("body", (0, .02, 1.0))
    # pelvis
    box((.40, .30, .16), (0, .03, 1.0), trim, bevel=.03)
    box((.20, .36, .22), (0, .03, .96), "steel", bevel=.02)
    disc((0, .03, 1.12), (0, 0, 1), .15, .14, "rubber")
    part("torso", (0, .03, 1.14), "body")
    prism([(-.36, 1.60), (-.24, 1.84), (.08, 1.94), (.34, 1.80), (.36, 1.34), (.16, 1.15), (-.14, 1.15), (-.32, 1.32)],
          .56, trim, taper=.86, bevel=.03)
    # recessed visor: the machine has no head, only a slot under the brow
    box((.44, .06, .10), (0, -.355, 1.60), "glass", rot=(-10, 0, 0), bevel=.01)
    empty("eye", (0, -.40, 1.605))
    part("eye_lamp", (0, -.385, 1.605), "torso")
    box((.36, .03, .022), (0, -.385, 1.605), "amber", rot=(-10, 0, 0), bevel=.004)
    part("torso")
    for x in (-.13, .02, .15):
        disc((x, -.385, 1.572), (0, -1, 0), .013, .02, "steel", seg=10, bevel=0)
    part("plate_brow", (0, -.1, 1.9), "torso")
    prism([(-.50, 1.68), (-.42, 1.80), (-.22, 1.955), (.10, 2.02), (.22, 1.98), (.10, 1.945), (-.18, 1.86), (-.38, 1.72)],
          .66, body, taper=.9, bevel=.014)
    bolts((0, .06, 2.018), (0, -.1, 1), .10, 6, .013)
    part("plate_chest", (0, -.33, 1.35), "torso")
    prism([(-.47, 1.50), (-.40, 1.55), (-.34, 1.54), (-.31, 1.30), (-.17, 1.13), (-.24, 1.10), (-.38, 1.22)],
          .60, body, taper=.88, bevel=.014)
    text("07", (-.13, -.430, 1.372), .17, rot=(18, 0, 0))
    for s in (-1, 1):
        part("plate_side_" + "RL"[s > 0], (s * .3, .1, 1.5), "torso")
        prism([(-.20, 1.26), (-.24, 1.60), (-.10, 1.80), (.20, 1.80), (.30, 1.70), (.28, 1.38), (.12, 1.22)],
              .05, body, at=s * .315, bevel=.012)
        vent((s * .345, .10, 1.42), .24, .16, 4, rot=(0, 0, s * 90), depth=.02)
    # weak point: the power drum in its cradle
    part("weak_drum", (0, .42, 1.5), "torso")
    lathe([(.12, -.26), (.155, -.24), (.155, -.12)], (0, .45, 1.5), (0, 0, 1), "steel")
    lathe([(.138, -.12), (.138, .12)], (0, .45, 1.5), (0, 0, 1), "amber")
    lathe([(.155, .12), (.155, .24), (.12, .26), (.05, .27), (.05, .33)], (0, .45, 1.5), (0, 0, 1), "steel")
    for a in range(0, 360, 60):
        x, y = .15 * math.cos(math.radians(a)), .15 * math.sin(math.radians(a))
        rod((x, .45 + y, 1.37), (x, .45 + y, 1.63), .011, "dark", seg=8)
    part("torso")
    for z in (1.27, 1.73):
        box((.34, .16, .05), (0, .38, z), trim, bevel=.01)
    cable([(.12, .40, 1.80), (.24, .30, 1.90), (.30, .10, 1.86), (.33, .0, 1.74)], .018)
    cable([(-.12, .40, 1.80), (-.25, .28, 1.88), (-.33, .02, 1.74)], .018)
    # buoy lamp
    part("beacon", (-.18, .14, 2.0), "torso")
    lathe([(.065, 0), (.065, .03)], (-.18, .10, 2.0), (0, 0, 1), "dark")
    lathe([(.05, .03), (.052, .10), (.035, .135), (0, .145)], (-.18, .10, 2.0), (0, 0, 1), "amber")
    rod((.20, .16, 1.95), (.24, .22, 2.36), .006, "dark", seg=6)

    for s, side in ((-1, "R"), (1, "L")):
        hip, knee, ank = (s * .24, .03, .98), (s * .29, -.12, .55), (s * .29, .10, .13)
        part("thigh_" + side, hip, "body")
        joint(hip, (1, 0, 0), .115, .14)
        beam((s * .29, .02, .96), knee, (.13, .19), (.11, .14), trim, up=(0, -1, 0))
        piston((s * .29, .15, .88), (s * .29, .03, .54), .03)
        part("plate_thigh_" + side, hip, "thigh_" + side)
        beam((s * .325, -.055, .98), (s * .335, -.185, .66), (.17, .10), (.14, .07), body, up=(0, -1, 0))
        part("shin_" + side, knee, "thigh_" + side)
        joint(knee, (1, 0, 0), .09, .19)
        beam(knee, ank, (.10, .13), (.08, .10), trim, up=(0, -1, 0))
        part("plate_shin_" + side, knee, "shin_" + side)
        beam((s * .29, -.175, .58), (s * .29, -.02, .20), (.17, .09), (.20, .07), body, up=(0, -1, 0))
        box((.175, .03, .05), (s * .29, -.155, .42), "black", rot=(22, 0, 0), bevel=.005)
        part("foot_" + side, ank, "shin_" + side)
        joint(ank, (1, 0, 0), .06, .15)
        prism([(-.26, 0), (-.27, .05), (-.05, .13), (.16, .12), (.21, .05), (.20, 0)], .22, trim, at=s * .29, bevel=.012)
        box((.24, .16, .07), (s * .29, -.18, .05), body, rot=(18, 0, 0), bevel=.012)
        box((.23, .47, .025), (s * .29, -.03, .013), "rubber", bevel=.004)

        # shoulder
        sh = (s * .42, .04, 1.66)
        part("upperarm_" + side, sh, "torso")
        disc((s * .36, .04, 1.66), (1, 0, 0), .10, .14, "steel")
        joint(sh, (1, 0, 0), .115, .15)
        el = (s * .50, .10, 1.28)
        beam((s * .46, .05, 1.62), el, (.10, .13), (.09, .10), trim, up=(0, -1, 0))
        part("plate_shoulder_" + side, sh, "upperarm_" + side)
        prism([(-.17, 1.60), (-.15, 1.77), (.0, 1.85), (.17, 1.82), (.25, 1.68), (.20, 1.52), (.02, 1.47), (-.13, 1.50)],
              .17, body, at=s * .50, taper=.72, bevel=.014)

    # right arm: belt-fed gun
    el = (-.50, .10, 1.28)
    part("gun", el, "upperarm_R")
    joint(el, (1, 0, 0), .085, .15)
    box((.17, .46, .20), (-.51, -.17, 1.25), trim, bevel=.02)
    box((.19, .30, .13), (-.51, -.13, 1.32), body, bevel=.018)
    lathe([(.062, 0), (.062, .06), (.05, .07), (.05, .30), (.058, .31), (.058, .34)], (-.51, -.39, 1.25), (0, -1, 0), "steel")
    for k in range(5):
        disc((-.51, -.49 - k * .035, 1.25), (0, 1, 0), .062, .012, "dark", seg=20, bevel=0)
    rod((-.51, -.70, 1.25), (-.51, -.92, 1.25), .024, "steel")
    lathe([(.036, 0), (.042, .02), (.042, .10), (.03, .10), (.02, .06), (0, .06)], (-.51, -.90, 1.25), (0, -1, 0), "dark")
    rod((-.51, -.42, 1.34), (-.51, -.62, 1.34), .018, "dark")
    disc((-.63, -.10, 1.20), (1, 0, 0), .12, .10, "dark")
    disc((-.685, -.10, 1.20), (1, 0, 0), .085, .015, "ochre")
    empty("muzzle", (-.51, -1.01, 1.25))
    cable([(-.56, .05, 1.36), (-.60, .18, 1.50), (-.44, .28, 1.60), (-.28, .28, 1.62)], .022)

    # left arm: barrier plate
    el = (.50, .10, 1.28)
    part("forearm_L", el, "upperarm_L")
    joint(el, (1, 0, 0), .085, .15)
    beam(el, (.50, -.30, 1.18), (.10, .12), (.09, .10), trim)
    part("plate_shield", (.5, -.34, 1.18), "forearm_L")
    R = (0, 0, 10)
    m = lambda x, y, z: (.48 + x * .985 + y * -.17, -.40 + x * .17 + y * .985, z)  # noqa: E731
    box((.50, .035, .98), m(0, 0, 1.15), body, rot=R, bevel=.012)
    box((.54, .05, .05), m(0, 0, 1.65), "dark", rot=R, bevel=.01)
    box((.54, .05, .05), m(0, 0, .65), "dark", rot=R, bevel=.01)
    for x in (-.255, .255):
        box((.04, .05, .98), m(x, 0, 1.15), "dark", rot=R, bevel=.01)
    text("07", m(0, -.019, 1.34), .40, rot=R)
    text("KEEP CLEAR", m(0, -.019, 1.08), .062, "black", rot=R)
    for i, z in enumerate((1.0, .9, .8, .7)):       # ship's draught marks down the edge
        ink = "black" if z > .85 else "barnacle"
        text(str(10 - i), m(-.18, -.019, z), .055, ink, rot=R)
        box((.05, .004, .008), m(-.12, -.019, z), ink, rot=R, bevel=0)
    box((.16, .06, .22), m(0, .05, 1.18), "steel", rot=R, bevel=.012)


# ------------------------------------------------------------------------------------------------ Picker
def picker():
    """0.8 m litter-picking bird: grabs loot with its beak, drops it in the cage on its back and runs."""
    c = "hull"
    part("body", (0, .02, .42))
    prism([(-.17, .42), (-.13, .50), (.12, .52), (.20, .46), (.14, .37), (-.10, .36)], .17, "dark", taper=.8, bevel=.012)
    part("plate_belly", (0, -.1, .4), "body")
    prism([(-.215, .43), (-.17, .51), (-.05, .525), (-.03, .36), (-.12, .335)], .19, c, taper=.75, bevel=.01)
    text("3", (.0, -.170, .381), .07, rot=(45, 0, 0), depth=.006)
    # loot cage
    part("cage", (0, .12, .52), "body")
    B = [(-.13, -.02), (.13, -.02), (.13, .28), (-.13, .28)]
    T = [(-.17, -.06), (.17, -.06), (.17, .34), (-.17, .34)]
    for i in range(4):
        j = (i + 1) % 4
        b0, b1 = (*B[i], .53), (*B[j], .53)
        t0, t1 = (*T[i], .74), (*T[j], .74)
        rod(t0, t1, .011, c, seg=10)
        rod(b0, b1, .009, "dark", seg=8)
        rod(b0, t0, .010, c, seg=8)
        for k in range(1, 6):
            f = k / 6
            rod(Vector(b0).lerp(Vector(b1), f), Vector(t0).lerp(Vector(t1), f), .0045, "steel", seg=6)
        rod(Vector(b0).lerp(Vector(t0), .5), Vector(b1).lerp(Vector(t1), .5), .005, "steel", seg=6)
    box((.27, .31, .012), (0, .13, .53), "dark", bevel=.003)
    part("loot", (0, .13, .55), "cage")
    box((.13, .10, .10), (-.05, .06, .59), "red", rot=(0, 0, 20), bevel=.012)
    lathe([(.04, 0), (.045, .01), (.045, .13), (.025, .15), (.025, .17)], (.07, .06, .54), (0, 0, 1), "brass")
    box((.18, .12, .07), (.02, .22, .58), "canvas", rot=(8, 6, -12), bevel=.02)
    rod((-.10, .20, .60), (.05, .30, .80), .012, "steel")
    box((.05, .05, .09), (-.09, .27, .60), "teal", rot=(10, 0, 30), bevel=.008)
    # weak point: battery under the tail
    part("weak_battery", (0, .2, .42), "body")
    lathe([(.045, -.07), (.05, -.05), (.05, .05), (.045, .07)], (0, .20, .415), (1, 0, 0), "amber")
    for x in (-.055, .055):
        disc((x, .20, .415), (1, 0, 0), .06, .025, "steel")
    # neck, head and grabber beak
    part("neck", (0, -.13, .47), "body")
    pts = [(0, -.13, .47), (0, -.24, .56), (0, -.27, .68), (0, -.33, .78)]
    for i, p in enumerate(pts[:-1]):
        beam(p, pts[i + 1], (.05, .05), (.045, .045), "dark", up=(1, 0, 0), bevel=.006)
        joint(p, (1, 0, 0), .035, .075)
    cable([(.035, -.10, .50), (.05, -.23, .60), (.04, -.25, .70), (.03, -.30, .79)], .007)
    part("head", pts[-1], "neck")
    joint(pts[-1], (1, 0, 0), .04, .085)
    prism([(-.47, .755), (-.44, .80), (-.36, .845), (-.27, .84), (-.24, .79), (-.29, .745), (-.40, .74)], .10, c, taper=.7, bevel=.008)
    lens((0, -.425, .80), (0, -1, .28), .026)
    empty("eye", (0, -.45, .81))
    empty("muzzle", (0, -.67, .768))
    for s in (-1, 1):
        disc((s * .053, -.33, .80), (1, 0, 0), .026, .02, "dark", seg=16)
        rod((s * .026, -.30, .82), (s * .070, -.17, .93), .004, "dark", seg=6)
    for nm, up in (("beak_upper", 1), ("beak_lower", -1)):
        part(nm, (0, -.42, .765), "head")
        z = .768
        o = [(-.42, z + up * .004), (-.42, z + up * .034), (-.52, z + up * .058), (-.63, z + up * .036), (-.675, z - up * .004),
             (-.655, z + up * .004), (-.60, z + up * .022), (-.52, z + up * .032)]
        prism(o, .045, "ochre", bevel=.004)
        for k in range(3):
            box((.05, .012, .012), (0, -.60 + k * .035, z + up * (.024 + k * .003)), "rubber", bevel=.002)
    # legs
    for s, side in ((-1, "R"), (1, "L")):
        hip, knee, hock, ank = (s * .11, .04, .43), (s * .13, -.09, .31), (s * .13, .12, .165), (s * .13, .0, .03)
        part("thigh_" + side, hip, "body")
        joint(hip, (1, 0, 0), .052, .06)
        beam(hip, knee, (.04, .075), (.032, .045), c, up=(0, -1, 0), bevel=.008)
        part("shin_" + side, knee, "thigh_" + side)
        joint(knee, (1, 0, 0), .032, .055)
        beam(knee, hock, (.03, .04), (.026, .032), "dark", up=(0, 0, 1), bevel=.005)
        piston((s * .155, -.05, .325), (s * .155, .10, .20), .010)
        part("tarsus_" + side, hock, "shin_" + side)
        joint(hock, (1, 0, 0), .028, .05)
        beam(hock, ank, (.024, .03), (.02, .024), "steel", up=(0, -1, 0), bevel=.004)
        part("foot_" + side, ank, "tarsus_" + side)
        joint(ank, (1, 0, 0), .022, .045)
        for a in (-28, 0, 28, 180):
            r = math.radians(a)
            L = .13 if a != 180 else .07
            tip = (s * .13 + math.sin(r) * L, -math.cos(r) * L, .008)
            beam((s * .13, 0, .026), tip, (.024, .022), (.014, .012), "rubber", bevel=.003)


# ------------------------------------------------------------------------------------------------ Lark
def lark():
    """1 m flying siren: one big fan in a ring, a horn that calls others and a hanging sensor tail."""
    c, z = "green", 1.0
    part("body", (0, 0, z))
    S.parts["body"]["pivot"] = Vector((0, 0, z))
    lathe([(.47, -.075), (.50, -.06), (.52, 0), (.505, .05), (.47, .075), (.44, .065), (.425, 0), (.435, -.06), (.47, -.075)],
          (0, 0, z), (0, 0, 1), c, seg=56)
    torus((0, 0, z + .075), (0, 0, 1), .47, .012, "dark", seg=56, rseg=8)
    # ochre underside and big numbers on the ring
    lathe([(.433, -.055), (.437, -.063), (.47, -.079), (.503, -.064), (.522, -.012), (.516, -.010), (.47, -.07)], (0, 0, z),
          (0, 0, 1), "ochre", seg=56)
    for a in (-38, 38, 180):
        r = math.radians(a - 90)
        text("21", (.518 * math.cos(r), .518 * math.sin(r), z + .025), .06, rot=(0, 0, a))
    for a in (45, 135, 225, 315):
        r = math.radians(a)
        beam((.09 * math.cos(r), .09 * math.sin(r), z - .05), (.45 * math.cos(r), .45 * math.sin(r), z - .045),
             (.02, .05), (.016, .04), "dark", bevel=.004)
    part("fan", (0, 0, z + .02), "body")
    lathe([(.075, -.03), (.075, .03), (.05, .06), (0, .07)], (0, 0, z + .02), (0, 0, 1), "steel")
    for k in range(6):
        a = math.radians(k * 60 + 12)
        u = Vector((math.cos(a), math.sin(a), 0))
        t = Vector((-math.sin(a), math.cos(a), 0))
        bm_up = (t * .5 + Vector((0, 0, 1))).normalized()
        beam(Vector((0, 0, z + .02)) + u * .06, Vector((0, 0, z + .025)) + u * .405 + t * .05, (.07, .010), (.11, .006),
             "dark", up=bm_up, bevel=.002)
    # pod under the fan
    part("pod", (0, 0, z - .1), "body")
    lathe([(.05, .10), (.10, .07), (.115, 0), (.105, -.10), (.10, -.105)], (0, 0, z - .12), (0, 0, 1), c)
    lathe([(.106, -.098), (.072, -.16), (.03, -.18)], (0, 0, z - .12), (0, 0, 1), "ochre")
    torus((0, 0, z - .12), (0, 0, 1), .116, .008, "dark", rseg=8)
    lens((0, -.10, z - .17), (0, -1, -.35), .042)
    empty("eye", (0, -.15, z - .19))
    # siren horn: weak point glows in the throat
    part("horn", (0, .08, z - .17), "pod")
    for s in (-1, 1):
        d = Vector((s * .78, -.55, -.12)).normalized()
        o = Vector((s * .09, -.02, z - .15))
        lathe([(.028, 0), (.03, .05), (.045, .10), (.075, .15), (.115, .18), (.12, .185), (.108, .18), (.068, .145),
               (.03, .10), (0, .095)], o, d, "ochre", seg=28)
        disc(o + d * .11, d, .026, .02, "amber", seg=16, bevel=0)
    # rear battery
    part("weak_battery", (0, .15, z - .13), "pod")
    lathe([(.045, -.06), (.05, -.045), (.05, .045), (.045, .06)], (0, .16, z - .13), (1, 0, 0), "amber")
    for x in (-.06, .06):
        disc((x, .16, z - .13), (1, 0, 0), .058, .02, "dark")
    box((.05, .10, .05), (0, .10, z - .12), "dark", bevel=.008)
    # sensor tail
    prev, parent = Vector((0, .02, z - .29)), "pod"
    for k in range(9):
        nxt = Vector((.03 * math.sin(k * .9), .02 + .010 * k + .035 * math.sin(k * .55), z - .29 - .062 * (k + 1)))
        nm = "tail_%d" % (k + 1)
        part(nm, prev, parent)
        rk = .024 - k * .0014
        rod(prev, nxt, .007, "rubber", seg=8)
        lathe([(rk * .7, -.018), (rk, -.01), (rk, .01), (rk * .7, .018)], prev.lerp(nxt, .5), nxt - prev, "ochre" if k % 3 == 0 else "dark")
        prev, parent = nxt, nm
    part("tail_tip", prev, parent)
    ball(prev - Vector((0, 0, .012)), .028, "amber", seg=16)
    for k in range(3):
        a = k * 2.09
        rod(prev, prev + Vector((.06 * math.cos(a), .06 * math.sin(a), -.075)), .0035, "steel", seg=6)


# ------------------------------------------------------------------------------------------------ Plumb
def plumb():
    """3 m survey-tripod sniper. It plants three banded legs and aims a long gun; the hanging bob is its weak point."""
    hz = 2.12
    part("body", (0, 0, hz))
    lathe([(.10, -.16), (.19, -.12), (.23, -.05), (.23, .04), (.17, .07), (.15, .10)], (0, 0, hz), (0, 0, 1), "hull", seg=6,
          bevel=.012)
    disc((0, 0, hz + .13), (0, 0, 1), .13, .08, "steel")
    bolts((0, 0, hz + .17), (0, 0, 1), .10, 8, .010)
    for k in range(3):
        a = math.radians(-90 + 60 + k * 120)
        u = Vector((math.cos(a), math.sin(a), 0))
        t = Vector((-math.sin(a), math.cos(a), 0))
        hip = u * .21 + Vector((0, 0, hz - .05))
        foot = u * 1.02 + Vector((0, 0, 0))
        knee = hip.lerp(foot, .5)
        nm = "leg_%d" % (k + 1)
        part(nm, hip, "body")
        joint(hip, t, .07, .20)
        for sd in (-1, 1):
            o = t * sd * .062
            beam(hip + o, knee + o * .75, (.032, .055), (.028, .045), "dark", up=u, bevel=.005)
        for f in (.25, .55, .85):
            p = hip.lerp(knee, f)
            rod(p - t * .06, p + t * .06, .012, "steel", seg=8)
        box((.18, .10, .09), knee, "ochre", rot=(0, 0, math.degrees(a) + 90), bevel=.012)
        rod(knee - t * .11, knee + t * .11, .02, "steel", seg=12)
        part(nm + "_lower", knee, nm)
        d = (foot - knee)
        up = knee - d.normalized() * .30
        n = 7
        end = knee + d * .93
        for i in range(n):
            rod(up.lerp(end, i / n), up.lerp(end, (i + 1) / n), .030, "hull" if i % 2 == 0 else "black", seg=14)
        lathe([(.045, 0), (.045, .04), (.03, .05), (.004, .17)], knee + d * .90, d, "steel", seg=12)
        # foot peg the machine stamps down on
        p = knee + d * .86
        beam(p, p + u * .14 + Vector((0, 0, .01)), (.09, .025), (.07, .02), "dark", bevel=.005)
    # yoke
    part("yoke", (0, 0, hz + .17), "body")
    gz = hz + .50
    box((.42, .16, .06), (0, 0, hz + .20), "dark", bevel=.015)
    for s in (-1, 1):
        prism([(-.075, hz + .18), (.075, hz + .18), (.06, gz + .06), (.02, gz + .10), (-.02, gz + .10), (-.06, gz + .06)],
              .05, "ochre", at=s * .19, bevel=.01)
        joint((s * .20, 0, gz), (1, 0, 0), .06, .09)
    box((.05, .13, .13), (.255, .0, gz - .12), "dark", bevel=.01)
    # head and gun
    part("gun", (0, 0, gz), "yoke")
    rod((-.18, 0, gz), (.18, 0, gz), .035, "steel")
    prism([(-.30, gz - .07), (-.32, gz + .04), (-.22, gz + .10), (.24, gz + .10), (.34, gz + .05), (.34, gz - .06), (.22, gz - .10),
           (-.18, gz - .10)], .24, "hull", taper=.8, bevel=.014)
    lathe([(.052, 0), (.052, .10), (.036, .13), (.030, .75), (.024, .76), (.022, 1.30)], (0, -.30, gz - .01), (0, -1, 0), "dark")
    lathe([(.030, 0), (.044, .02), (.044, .13), (.034, .15), (.015, .15), (0, .10)], (0, -1.58, gz - .01), (0, -1, 0), "steel")
    for k in range(6):
        disc((0, -.50 - .06 * k, gz - .01), (0, 1, 0), .046, .014, "steel", bevel=0)
    # telescope and laser
    rod((0, .22, gz + .17), (0, -.22, gz + .17), .062, "dark", bevel=.008)
    lens((0, -.25, gz + .17), (0, -1, 0), .068)
    rod((0, .22, gz + .17), (0, .32, gz + .17), .035, "steel")
    for y in (-.12, .12):
        box((.05, .05, .08), (0, y, gz + .11), "dark", bevel=.006)
    rod((.085, -.12, gz + .16), (.085, -.34, gz + .16), .016, "steel")
    disc((.085, -.345, gz + .16), (0, 1, 0), .011, .01, "amber", seg=10, bevel=0)
    box((.07, .18, .12), (-.15, .12, gz), "dark", bevel=.01)
    for s in (-1, 1):
        text("12", (s * .121, .10, gz), .13, rot=(0, 0, s * 90))
    empty("eye", (0, -.30, gz + .17))
    empty("muzzle", (0, -1.74, gz - .01))
    rod((0, .28, gz + .06), (.02, .32, gz + .42), .006, "dark", seg=6)
    # weak point: the bob
    part("weak_bob", (0, 0, hz - .16), "body")
    rod((0, 0, hz - .14), (0, 0, hz - .58), .008, "steel", seg=8)
    lathe([(.02, .16), (.05, .13), (.07, .10)], (0, 0, hz - .74), (0, 0, 1), "brass")
    lathe([(.082, .10), (.092, .04), (.082, -.02)], (0, 0, hz - .74), (0, 0, 1), "amber")
    lathe([(.088, -.02), (.07, -.06), (.004, -.24)], (0, 0, hz - .74), (0, 0, 1), "brass")
    for a in range(4):
        r = a * math.pi / 2
        rod((.092 * math.cos(r), .092 * math.sin(r), hz - .75), (.088 * math.cos(r), .088 * math.sin(r), hz - .63), .008, "brass", seg=6)


MODELS = {
    "drover": dict(build=drover, scale=1.0, line=.84),
    "picker": dict(build=picker, scale=.4, line=.36),
    "lark": dict(build=lark, scale=.45, ground=False),
    "plumb": dict(build=plumb, scale=.9, line=1.1),
}

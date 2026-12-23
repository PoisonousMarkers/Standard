"""Crate and drum: what stands about in every yard."""
import marks
from box import *

PINE = wood("pine", "#5A4731", grey=.9, dirt=.8)
PINE2 = wood("pine2", "#4B3A27", grey=.75, dirt=.8)                                # inside and battens
DRUM = paint("drum_blue", "#1E3E46", rust=.9, wear=.8, rough=.5, fade=.5, dirt=.7)
DRUM_IN = paint("drum_in", "#4A3C30", rust=.7, wear=.4, dirt=.8)


def wool(lo, hi, z, seed=5, curls=170, material="straw"):
    """A bed of wood wool: a lumpy layer with curls lying on it."""
    r = random.Random(seed)
    w, d = hi[0] - lo[0], hi[1] - lo[1]
    bm = bmesh.new()
    bmesh.ops.create_grid(bm, x_segments=26, y_segments=16, size=.5)
    for v in bm.verts:
        x, y = lo[0] + (v.co.x + .5) * w, lo[1] + (v.co.y + .5) * d
        v.co = V(x, y, z - .012 + .022 * mnoise.noise(V(x * 9, y * 9, seed)) + .012 * mnoise.noise(V(x * 31, y * 31, seed)))
    kit._finish(bm, material, angle=80)
    for _ in range(curls):
        x, y, a = r.uniform(lo[0] + .05, hi[0] - .05), r.uniform(lo[1] + .05, hi[1] - .05), r.uniform(0, 6.3)
        L, bend, k = r.uniform(.05, .12), r.uniform(-60, 60), 5
        bm = bmesh.new()
        ring = []
        for i in range(k + 1):
            t = i / k - .5
            b = a + bend * t
            px = x + math.cos(a) * L * t + .012 * math.cos(b * .2 + i * 1.7)
            py = y + math.sin(a) * L * t + .012 * math.sin(b * .2 + i * 1.7)
            zz = z + .006 + .016 * mnoise.noise(V(px * 9, py * 9, seed)) + .010 * abs(math.sin(i * 1.3 + a))
            s = V(-math.sin(a), math.cos(a), r.uniform(-.8, .8)) * .0028
            ring.append((bm.verts.new(V(px, py, zz) - s), bm.verts.new(V(px, py, zz) + s), bm.verts.new(V(px, py, zz - .0016))))
        for p, q in zip(ring, ring[1:]):
            for i in range(3):
                j = (i + 1) % 3
                bm.faces.new((p[i], p[j], q[j], q[i]))
        kit._finish(bm, material, angle=80)


def wood_crate():
    """1.10 x 0.72 x 0.72. Planks on battens, two skids, rope handles, strap hinges at the back."""
    r = S.rng
    X, Y, foot, top, t = .53, .335, .085, .655, .018
    part("body")
    for y in (-.27, 0, .27):                                             # skids, along x so that a jack goes in from the ends
        board((1.06, .085, .062), (0, y, .031), PINE2)
    for i in range(5):                                                   # floor
        board((.206, .64, .02), (-.42 + i * .21, 0, foot - .013), PINE2, along="y")
    rows = [(.137, .0), (.142, .0), (.140, .0), (.139, .0)]
    for s in (-1, 1):                                                    # the long sides
        z = foot
        for k, (h, _) in enumerate(rows):
            board((2 * X + r.uniform(-.006, .004), t, h), (r.uniform(-.002, .002), s * Y, z + h / 2), PINE)
            z += h + .004
        for x in (-X + .035, X - .035) + ((0,) if s > 0 else ()):         # battens; none in the middle of the front, where the hasp is
            board((.072, .022, top - foot + .003), (x, s * (Y + .0205), (top + foot) / 2), PINE2, along="z")
            for z0 in (.12, .19, .26, .34, .41, .48, .55, .62):
                nail((x + r.uniform(-.018, .018), s * (Y + .0315), z0 + r.uniform(-.01, .01)), (0, s, 0))
    for s in (-1, 1):                                                    # the ends, framed, with a brace
        z = foot
        for h, _ in rows:
            board((t, 2 * Y - t - .002, h), (s * (X - t / 2 - .001), 0, z + h / 2), PINE, along="y")
            z += h + .004
        x = s * (X + .0105)
        for zz in (foot + .036, top - .036):
            board((.021, 2 * Y - .002, .070), (x, 0, zz), PINE2, along="y")
        L = math.hypot(.60, top - foot - .15)
        board((.0205, L, .062), (x, 0, (top + foot) / 2), PINE2, along="y", turn=s * 0 + math.degrees(math.atan2(top - foot - .15, .60)))
        for y in (-.27, .27):
            for zz in (foot + .036, top - .036):
                nail((x + s * .0105, y, zz + r.uniform(-.015, .015)), (s, 0, 0))
        for y in (-.09, .09):                                            # the rope goes through two holes
            rod((x + s * .004, y, .50), (x + s * .0125, y, .50), .013, "slot", seg=14)
        cable([(x, -.09, .50), (x + s * .030, -.088, .495), (x + s * .036, -.05, .455), (x + s * .036, 0, .438), (x + s * .036, .05, .455), (x + s * .030, .088, .495), (x, .09, .50)], .009, "cord", res=5)
    for sx in (-1, 1):                                                   # corner posts inside
        for sy in (-1, 1):
            board((.045, .045, top - foot - .02), (sx * (X - .044), sy * (Y - .033), (top + foot) / 2 - .01), PINE2, along="z")
    wool((-X + .02, -Y + .01), (X - .02, Y - .01), .335)
    # Hasp: the eye is on the box, the strap on the lid.
    box((.05, .003, .05), (0, -Y - .0105, .585), "zinc", bevel=.0008)
    for x in (-.017, .017):
        rivet((x, -Y - .012, .57), (0, -1, 0), .004)
    torus((0, -Y - .020, .592), (1, 0, 0), .012, .003, "zinc", seg=20, rseg=8)
    decal(PINE, marks.arrows(), (-.30, -Y - .01, .40), (0, -1, 0), (0, 0, 1), (.15, .15), "#231F1C", .55)
    decal(PINE, marks.glass(), (.31, -Y - .01, .40), (0, -1, 0), (0, 0, 1), (.15, .15), "#231F1C", .6)
    decal(PINE, marks.bars(8), (.0, Y + .01, .26), (0, 1, 0), (0, 0, 1), (.30, .06), "#231F1C", .7)
    decal(PINE, marks.band(), (X, .17, .27), (1, 0, 0), (0, 0, 1), (.10, .10), "#7C3A2C", .8)

    part("lid", g(*KINDS["wood_crate"]["opening"]["parts"][0]["hinge"]))
    z = .668
    for i in range(5):
        board((1.095 + r.uniform(-.008, .004), .136, .019), (r.uniform(-.003, .003), -.282 + i * .1405, z), PINE)
    for x in (-.40, .40):
        board((.075, .655, .021), (x, 0, z + .0205), PINE2, along="y")
        for i in range(5):
            for k in (-.018, .018):
                nail((x + k + r.uniform(-.006, .006), -.282 + i * .1405 + r.uniform(-.02, .02), z + .031), (0, 0, 1))
    for x in (-.40, .40):                                                # cleats below, they hold it in place
        board((.06, .56, .02), (x * .93, 0, z - .0205), PINE2, along="y")
    box((.044, .10, .003), (0, -.305, z + .0112), "zinc", bevel=.0008)
    box((.044, .003, .085), (0, -.3565, z - .031), "zinc", bevel=.0008)
    for y in (-.275, -.32):
        bolt((0, y, z + .0125), (0, 0, 1), .0055)
    for x in (-.30, .30):                                                # strap hinges
        box((.036, .25, .003), (x, .235, z + .0112), "iron", bevel=.0008)
        rod((x - .024, .354, z - .001), (x + .024, .354, z - .001), .0065, "iron", seg=12)
        for y in (.14, .20, .27):
            bolt((x, y, z + .0125), (0, 0, 1), .005, "iron")
        part("body")
        box((.036, .003, .11), (x, .3465, z - .062), "iron", bevel=.0008)
        for zz in (.585, .625):
            bolt((x, .3478, zz), (0, 1, 0), .005, "iron")
        part("lid")
    seal((0, -.3585, .592), "lid")


def steel_drum():
    """0.60 x 0.90. Rolled rings, a lid held by a clamp ring, the ring's lever at the front."""
    part("body")
    Rr, top = .286, .872
    prof = [(0, .022), (Rr - .012, .022), (Rr - .004, .012), (Rr - .003, .002), (Rr + .005, .0), (Rr + .007, .008), (Rr + .003, .018), (Rr, .028)]
    for z0 in (.292, .588):                                              # the two rolling hoops
        prof += [(Rr, z0 - .024), (Rr + .004, z0 - .014), (Rr + .012, z0 - .005), (Rr + .0135, z0), (Rr + .012, z0 + .005), (Rr + .004, z0 + .014), (Rr, z0 + .024)]
    for z0 in (.12, .17, .42, .47, .72, .77):                            # shallow beads between
        prof += [(Rr, z0 - .010), (Rr + .0025, z0), (Rr, z0 + .010)]
    prof = prof[:8] + sorted(prof[8:], key=lambda q: q[1])
    prof += [(Rr, top - .012), (Rr + .004, top - .006), (Rr + .005, top - .001), (Rr + .001, top + .001), (Rr - .003, top - .004)]
    inner = [(Rr - .004, top - .02), (Rr - .004, .50), (Rr - .004, .30)]
    ob = lathe(prof + inner[:1], (0, 0, 0), (0, 0, 1), DRUM, seg=64, angle=40)
    _open_top(ob, top - .021)
    lathe([(Rr - .0045, top - .020), (Rr - .0045, .72), (Rr - .0045, .60), (Rr - .0045, .48), (Rr - .0045, .40), (Rr - .0045, .28)], (0, 0, 0), (0, 0, 1), DRUM_IN, seg=64, angle=40)
    _no_caps(last())
    for a, z, rr, dd in ((-60, .44, .16, .020), (150, .70, .13, .014), (35, .15, .12, .016), (-120, .24, .10, .010), (90, .43, .18, .012)):
        q = V(math.cos(math.radians(a)) * Rr, math.sin(math.radians(a)) * Rr, z)
        for o in (ob, last()):
            dent(o, q, rr, dd, (q.x, q.y, 0))
    _cloth(.56, Rr - .006)
    rod((-Rr * .02, Rr - .001, .03), (-Rr * .02, Rr - .001, .86), .0022, DRUM, seg=6)      # the weld down the back
    decal(DRUM, marks.band(), (0, -Rr, .44), (0, -1, 0), (0, 0, 1), (.20, .15), "#C9C2AF", .62)
    decal(DRUM, marks.bars(4), (0, -Rr, .415), (0, -1, 0), (0, 0, 1), (.15, .04), "#2A2A28", .5)
    decal(DRUM, marks.ring(), (0, -Rr, .475), (0, -1, 0), (0, 0, 1), (.05, .05), "#8C3B27", .5)

    k = KINDS["steel_drum"]["opening"]["parts"]
    part("lid", g(*k[0]["hinge"]))
    z = top
    ob = lathe([(0, z + .001), (.055, z + .001), (.060, z + .004), (.13, z + .004), (.135, z + .001), (.21, z + .001), (.216, z + .005), (.255, z + .005), (.262, z - .002), (.274, z - .003),
                (.281, z + .004), (.288, z + .006), (.294, z + .003), (.295, z - .004), (.293, z - .008), (.288, z - .004), (.280, z - .001), (.272, z - .008), (0, z - .006)], (0, 0, 0), (0, 0, 1), DRUM, seg=64, angle=40)
    grid(ob, .07)
    dent(ob, (.09, -.06, z), .15, .006, (0, 0, 1))
    for x, y, q in ((-.17, .09, .030), (.19, .04, .016)):                # the two bungs
        lathe([(q * 1.35, .003), (q * 1.35, .008), (q * 1.1, .011), (q, .011), (q * .9, .006), (0, .006)], (x, y, z), (0, 0, 1), "zinc", seg=24, angle=40)
        box((q * 1.7, .005, .006), (x, y, z + .009), "zinc", rot=(0, 0, 35), bevel=.001)
    # The clamp ring lifts off with the lid: a U of steel round both rims, open where the lever pulls it together.
    n, gap = 60, math.radians(11)
    secs = [(.283, z + .009), (.297, z + .009), (.3005, z + .004), (.3005, z - .010), (.296, z - .014), (.292, z - .012), (.2965, z - .008), (.2965, z + .003), (.284, z + .006)]
    bm = bmesh.new()
    rows = []
    for i in range(n + 1):
        a = -math.pi / 2 + gap + (2 * math.pi - 2 * gap) * i / n
        rows.append([bm.verts.new((q * math.cos(a), q * math.sin(a), h)) for q, h in secs])
    for p, q in zip(rows, rows[1:]):
        for j in range(len(secs)):
            m = (j + 1) % len(secs)
            bm.faces.new((p[j], p[m], q[m], q[j]))
    bm.faces.new(rows[0])
    bm.faces.new(rows[-1])
    kit._finish(bm, "zinc", angle=40)
    for s in (-1, 1):
        box((.024, .012, .024), (s * .064, -.3005, z - .002), "zinc", rot=(0, 0, s * 12), bevel=.0015)
    part("lever", g(*k[1]["hinge"]))
    hx, hy, _ = g(*k[1]["hinge"])
    zz = z - .002
    prism([(hx, -.307), (hx + .06, -.316), (.10, -.322), (.135, -.327), (.150, -.337), (.152, -.330), (.137, -.319), (.10, -.314), (hx + .06, -.308), (hx, -.299)], .022, "zinc", axis="z", at=zz, bevel=.0015)
    rod((hx, -.303, zz - .015), (hx, -.303, zz + .015), .0045, "zinc", seg=12)
    seal((.128, -.330, zz - .010), "lever", turn=-6)


def _no_caps(ob):
    bm = bmesh.new()
    bm.from_mesh(ob.data)
    bmesh.ops.delete(bm, geom=[f for f in bm.faces if len(f.verts) > 8], context="FACES")
    for f in bm.faces:                                                   # an inside: it looks at the axis
        c = f.calc_center_median()
        if f.normal.x * c.x + f.normal.y * c.y > 0:
            f.normal_flip()
    bm.to_mesh(ob.data)
    bm.free()


def _open_top(ob, z):
    bm = bmesh.new()
    bm.from_mesh(ob.data)
    bmesh.ops.delete(bm, geom=[f for f in bm.faces if len(f.verts) > 8 and f.calc_center_median().z > z - .01], context="FACES")
    bm.to_mesh(ob.data)
    bm.free()


def _cloth(z, r):
    """Rags pushed down into it."""
    bm = bmesh.new()
    rows = [[bm.verts.new((0, 0, z))]]
    for i in range(1, 11):
        q = r * i / 10
        row = []
        for k in range(40):
            a = 2 * math.pi * k / 40
            p = V(q * math.cos(a), q * math.sin(a), 0)
            row.append(bm.verts.new((p.x, p.y, z + .035 * mnoise.noise(p * 7 + V(3, 1, 0)) + .020 * abs(mnoise.noise(p * 17)) - .02)))
        rows.append(row)
    for a, b in zip(rows, rows[1:]):
        for k in range(40):
            m = (k + 1) % 40
            bm.faces.new([a[0], b[k], b[m]] if len(a) == 1 else [a[k], b[k], b[m], a[m]])
    kit._finish(bm, "rag", angle=80)


LIB["straw"]["col"] = "#94866A"
LIB["rag"] = dict(kind="soft", col="#5B5F5C", rough=.96, grain=.0025, bump=.6, dirt=.5)
SHOTS = {
    "wood_crate": [(0, (-1.15, -1.75, 1.25), (0, 0, .34), 50), (1, (-.75, -1.35, 1.65), (0, 0, .42), 40), (0, (-.05, -1.05, .75), (.0, -.36, .47), 60), (0, (1.35, .95, .75), (.1, .0, .36), 50)],
    "steel_drum": [(0, (-.75, -1.55, 1.25), (0, 0, .45), 50), (1, (-.45, -1.0, 1.65), (.02, 0, .70), 40), (0, (.12, -.85, 1.05), (.02, -.20, .82), 50), (0, (1.2, .8, .5), (0, .0, .45), 45)],
}

"""Crate and drum: what stands about in every yard."""
import marks
from box import *
from tech import *

PINE = wood("pine", "#5A4731", grey=.9, dirt=.8)
PINE2 = wood("pine2", "#4B3A27", grey=.75, dirt=.8)                                # inside and battens
SAND = armour("sand", "#6A6250")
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
    """1.10 x 0.72 x 0.72. A freight crate: a dark tub, sand coloured plates bolted round it, a loose lid with two pulls."""
    X, Y, top = .55, .36, .648                                           # half width and depth of it all; the rim
    part("body")
    hull([(1.00, .62, .055, .050), (1.03, .65, .060, .085), (1.03, .65, .060, top - .03), (1.05, .67, .062, top - .02), (1.05, .67, .062, top),
          (.985, .605, .045, top), (.975, .595, .042, top - .03), (.955, .575, .040, .318), (.955, .575, .040, .310)], GRAPHITE)
    hull([(.955, .575, .040, .300), (.955, .575, .040, .334), (.915, .535, .036, .340)], "foam", bevel=.003)
    for s in (-1, 1):                                                    # runners with room for a fork between them
        for x in (-.36, .36):
            hull([(.25, .085, .02, 0), (.27, .105, .02, .014), (.27, .105, .02, .052)], "rubber", at=(x, s * .245, 0), bevel=.003)
    long = .150
    for n, y in (("-y", -.325), ("+y", .325)):                           # each long side: two plates and a bare field between
        out = -1 if n == "-y" else 1
        for s in (-1, 1):
            w, h, mid = .405, .455, .345
            big, small = .085, .022
            o = outline(w, h, *((small, big, small, .05) if s < 0 else (big, small, .05, small)))
            vent = [slot(s * (-.02) + i * .034, -.150, .012, .062, .018) for i in range(-2, 3)] if s > 0 else []
            panel(o, .020, (s * .262 * -out, y + out * .010, mid), SAND, n, bevel=.0045, holes=vent)
            if vent:
                box((.20, .004, .09), (s * .262 * -out - .02 * -out, y + out * .0025, mid - .150), "slot", bevel=0)
            bolts([(s * .175, .195 if s * 1 > 0 else .195), (-s * .165, -.200), (s * .175, -.165)], (s * .262 * -out, y + out * .020, mid), n)
        for z in (.18, .25, .32, .39):                                   # ribs in the bare field
            hull([(.095, .022, .006, 0), (.080, .010, .003, .012)], GRAPHITE, at=(0, y - (.0 if out < 0 else 0), z), bevel=.0015, face="-y") if out < 0 else None
    for n, x in (("+x", .515), ("-x", -.515)):                           # the ends: one plate with a pull in it
        s = 1 if n == "+x" else -1
        hole = slot(0, .085, .190, .092)
        panel(outline(.475, .455, .07, .07, .03, .03), .020, (x + s * .010, 0, .345), SAND, n, bevel=.0045, holes=[hole])
        pull((x + s * .012, 0, .430), .165, .066, .030, normal=n)
        bolts([(-.205, .13), (.205, .13), (-.205, -.195), (.205, -.195)], (x + s * .020, 0, .345), n)
    for sx in (-1, 1):                                                   # corner posts in metal, the chamfer goes on in them
        for sy in (-1, 1):
            o = [(0, 0), (.075, 0), (.075, .012), (.012, .075), (0, .075)]
            p = kit.prism([(-.047, -.010), (.047, -.010), (.036, .006), (-.036, .006)], .545, FRAME, axis="z", bevel=0)
            p.data.transform(Matrix.Translation((sx * .4925, sy * .3025, .3425)) @ Matrix.Rotation(math.radians({(1, -1): 45, (1, 1): 135, (-1, 1): 225, (-1, -1): 315}[sx, sy]), 4, "Z"))
            finish(p, .002)
            nx = V(sx, sy, 0).normalized()
            for z in (.115, .575):
                bolt(V(sx * .4925, sy * .3025, z) + nx * .0105, nx, .007)
    # Catch: an eye on the rim, the lid's tongue goes over it.
    hull([(.110, .075, .014, 0), (.100, .062, .012, .014)], FRAME, at=(0, -.334, .565), bevel=.002, face="-y")
    torus((0, -.355, .572), (1, 0, 0), .012, .0035, "steel", seg=20, rseg=8)
    decal(SAND, register(4), (-.300, -.345, .270), (0, -1, 0), (0, 0, 1), (.16, .05), "#17191A", .5)
    decal(SAND, marks.arrows(), (.355, -.345, .455), (0, -1, 0), (0, 0, 1), (.085, .085), "#17191A", .5)
    decal(SAND, chevrons(3), (.535, .0, .215), (1, 0, 0), (0, 0, 1), (.17, .055), "#17191A", .6)
    decal(SAND, marks.band(), (-.262, -.345, .555), (0, -1, 0), (0, 0, 1), (.42, .030), "#54301F", .6)

    part("lid", g(*KINDS["wood_crate"]["opening"]["parts"][0]["hinge"]))
    z = top + .002
    hull([(.965, .585, .040, z - .030), (.970, .590, .042, z), (1.075, .695, .068, z), (1.080, .700, .070, z + .020), (1.030, .650, .066, z + .046), (1.015, .635, .064, z + .046)], GRAPHITE)
    for s in (-1, 1):
        panel(outline(.455, .52, *((.03, .10, .03, .06) if s > 0 else (.10, .03, .06, .03))), .016, (s * .252, .0, z + .052), SAND, "+z", bevel=.0045)
        bolts([(-.19, .20 if s > 0 else .13), (.19, .13 if s > 0 else .20), (.19, -.20), (-.19, -.15)], (s * .252, 0, z + .060), "+z")
        hull([(.150, .032, .009, 0), (.140, .024, .007, .016)], FRAME, at=(s * .30, -.348, z + .012), bevel=.002, face="-y")   # what the hands take
        box((.115, .010, .006), (s * .30, -.358, z - .002), "slot", bevel=0)
    for y in (-.17, 0, .17):                                             # the middle of the lid: a ribbed spine
        box((.034, .10, .010), (0, y, z + .050), GRAPHITE, bevel=.003)
    hull([(.050, .115, .010, 0), (.044, .108, .008, .006)], FRAME, at=(0, -.3565, z - .030), bevel=.0015, face="-y")
    bolts([(-.012, .036), (.012, .036)], (0, -.3625, z - .030), r=.005)
    seal((0, -.3660, .574), "lid", turn=6)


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

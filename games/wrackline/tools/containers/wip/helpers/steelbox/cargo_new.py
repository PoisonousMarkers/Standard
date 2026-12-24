# ------------------------------------------------------------------------------------------------ plates that stand on a skin
def on(at, normal, *obs):
    """Puts what was made lying on the plane y = 0, u to the right and v up, on a face."""
    m = Matrix.Translation(at) @ TURN[normal]
    for o in obs:
        o.data.transform(m)
    return obs[0]


def slab(o, t, at, material, normal="-y", bevel=.0045, holes=()):
    """panel() with its back on `at` instead of its middle."""
    return panel(o, t, Vector(at) + TURN[normal].to_3x3() @ V(0, -t / 2, 0), material, normal, bevel, holes)


def step(u, v, w, h, out, at, material, normal="-y", c=.018, ramp=.011, bevel=.0025):
    """A raised field with slanting sides, as pressed or milled out of the plate below it."""
    return on(at, normal, hull([(w, h, c, -.002), (w, h, c, 0), (w - 2 * ramp, h - 2 * ramp, max(.002, c - ramp * .5), out)], material, at=(u, 0, v), bevel=bevel, face="-y"))


def vent(u, v, w, h, n, at, normal="-y", lean=.022, frame_=None):
    """A dark frame let into a plate, with slanting slots in it."""
    pitch = (w - .036) / n
    ob = kit.prism(outline(w, h, .022, .008, .022, .008), .012, frame_ or FRAME, axis="y", bevel=0)
    cut(ob, *(kit.prism(slot((i - (n - 1) / 2) * pitch, 0, pitch * .46, h - .044, lean), .05, "slot", axis="y", bevel=0) for i in range(n)), bevel=.0015)
    back = kit.box((w - .02, .002, h - .02), (0, .003, 0), "slot", bevel=0)
    for o in (ob, back):
        o.data.transform(Matrix.Translation((u, -.002, v)))
    on(at, normal, ob, back)
    bolts([(u + s * (w / 2 - .010), v + q * (h / 2 - .011)) for s, q in ((1, 1), (-1, -1))], Vector(at) + TURN[normal].to_3x3() @ V(0, -.008, 0), normal, r=.0042)


# ------------------------------------------------------------------------------------------------ cargo box
def cargo_box():
    """2.00 x 1.20 x 1.20. A freight pod: a dark space frame with corner castings, stepped plates bolted into it, one door with a locking bar."""
    part("body")
    _frame()
    _walls()
    _roof()
    _hold()
    _door()
    _cargo_wear()


FX, FY = .985, .585                                                     # the frame's faces; the castings stand 15 mm further out
SX, SY = .945, .545                                                     # the dark skin the plates are bolted on


def _casting(sx, sy, up):
    """A corner casting: a chamfered block with a slot in each face that looks out."""
    w, d, h = .150, .140, .140
    c = V(sx * (1 - w / 2), sy * (.60 - d / 2), 1.170 - h / 2 if up else h / 2)
    ob = finish(kit.box((w, d, h), c, FRAME, bevel=0), .026, seg=1)
    hole = lambda a, b: slot(0, 0, a, b)  # noqa: E731
    cuts = [kit.prism(hole(.070, .036), .06, "slot", axis="y", bevel=0), kit.prism(hole(.062, .036), .06, "slot", axis="x", bevel=0)]
    cuts[0].data.transform(Matrix.Translation((c.x, sy * .60, c.z)))
    cuts[1].data.transform(Matrix.Translation((sx * 1.0, c.y, c.z)))
    if up:
        cuts.append(kit.prism(hole(.070, .040), .06, "slot", axis="z", bevel=0))
        cuts[2].data.transform(Matrix.Translation((c.x, c.y, 1.170)))
    cut(ob, *cuts, bevel=.0030)


def _frame():
    for sx in (-1, 1):
        for sy in (-1, 1):
            _casting(sx, sy, 0)
            _casting(sx, sy, 1)
            o = [(.044, 0), (.112, 0), (.112, .055), (.055, .112), (0, .112), (0, .044)]
            prism([(sx * (FX - a), sy * (FY - b)) for a, b in o], .91, FRAME, axis="z", at=.585, bevel=.0035)
            m = Matrix.Rotation(math.radians({(1, -1): 45, (1, 1): 135, (-1, 1): 225, (-1, -1): 315}[sx, sy]), 4, "Z")
            for z, h in ((.275, .15), (.895, .15)):                       # a splice plate on the slanted face, bolted
                p = kit.prism(outline(.046, h, .010, .010, .010, .010), .007, FRAME, axis="y", bevel=0)
                p.data.transform(Matrix.Translation((sx * (FX - .022), sy * (FY - .022), z)) @ m @ Matrix.Translation((0, -.0035, 0)))
                finish(p, .0015, seg=1)
                nx = V(sx, sy, 0).normalized()
                for q in (-.050, .050):
                    bolt(V(sx * (FX - .022), sy * (FY - .022), z + q) + nx * .0072, nx, .0075)
    long = 2 * FX - .24
    for s in (-1, 1):
        y = lambda a: s * (FY - a)  # noqa: E731
        # The foot rail with two pockets for a fork, running through from front to back.
        rail = kit.prism([(y(.012), .024), (y(0), .036), (y(0), .124), (y(.012), .136), (y(.075), .136), (y(.075), .024)], long, FRAME, axis="x", bevel=0)
        cut(rail, *(kit.prism([(px + a, b) for a, b in slot(0, .078, .230, .066)], .4, "pocket", axis="y", at=s * FY, bevel=0) for px in (-.52, .52)), bevel=.0035)
        if s < 0:
            for px in (-.52, .52):                                       # a thick lip round each
                on((px, s * FY, .078), "-y", finish(cut(kit.prism(outline(.268, .100, .026, .026, .026, .026), .010, FRAME, axis="y", bevel=0), kit.prism(slot(0, 0, .230, .066), .05, FRAME, axis="y", bevel=0), bevel=0), .003, seg=1))
        prism([(y(0), 1.071), (y(0), 1.114), (y(.042), 1.156), (y(.095), 1.156), (y(.095), 1.071)], long, FRAME, axis="x", bevel=.0035)
        x = lambda a: s * (FX - a)  # noqa: E731
        prism([(x(.012), .024), (x(0), .036), (x(0), .124), (x(.012), .136), (x(.075), .136), (x(.075), .024)], 2 * FY - .22, FRAME, axis="y", bevel=.0035)
        prism([(x(0), 1.071), (x(0), 1.114), (x(.042), 1.156), (x(.095), 1.156), (x(.095), 1.071)], 2 * FY - .22, FRAME, axis="y", bevel=.0035)
        tie((s * FX, -.34, .082), "+x" if s > 0 else "-x")
        tie((s * FX, .34, .082), "+x" if s > 0 else "-x")
    for px in (-.52, .52):
        ob = box((.238, 2 * FY - .10, .074), (px, 0, .078), "pocket", bevel=0)
        cut(ob, box((.230, 2, .066), (px, 0, .078), "pocket", bevel=0), bevel=0)


def _walls():
    lo, hi = .130, 1.075
    mid, tall = (lo + hi) / 2, hi - lo
    for s in (-1, 1):                                                    # the skin, and the lining behind it
        box((.022, 2 * SY, tall), (s * (SX - .011), 0, mid), GRAPHITE, bevel=0)
        box((.008, 2 * SY - .04, tall), (s * (SX - .026), 0, mid), LINER, bevel=0)
        for y in (-.30, 0, .30):
            step(y, mid, .09, tall - .10, .022, (s * (SX - .030), 0, 0), LINER, "-x" if s > 0 else "+x", ramp=.016)
        w = SX - .500
        box((w, .022, tall), (s * (.500 + w / 2), -SY + .011, mid), GRAPHITE, bevel=0)
        box((w, .008, tall), (s * (.500 + w / 2), -SY + .026, mid), LINER, bevel=0)
    box((2 * SX, .022, tall), (0, SY - .011, mid), GRAPHITE, bevel=0)
    box((2 * SX - .04, .008, tall), (0, SY - .026, mid), LINER, bevel=0)
    for x in (-.75, -.25, .25, .75):
        step(x, mid, .12, tall - .10, .022, (0, SY - .030, 0), LINER, "-y", ramp=.016)
    # The ends: one large plate with upright steps in it, as a freight box has, and a vent let into its corner.
    for s, n in ((1, "+x"), (-1, "-x")):
        at = (s * SX, 0, .605)
        slab(outline(.900, .890, *((.050, .170, .050, .110) if s > 0 else (.170, .050, .110, .050))), .018, at, BRICK, n)
        out = (s * (SX + .018), 0, .605)
        for i in range(6):
            u = (-.340 + i * .136)
            top = .355 if (i < 4 if s > 0 else i > 1) else .155            # they stop short below the vent
            step(u, (top - .235) / 2, .096, top + .235, .012, out, BRICK, n, c=.016, ramp=.012)
        vent(s * .255, .285, .250, .120, 7, out, n)
        bolts([(-s * .425, .350), (-s * .425, -.350), (s * .425, .22), (s * .33, -.415), (0, -.415), (-s * .20, .418)], out, n, r=.0085)
    # Left and right of the door: a tall stepped plate and a smaller one below it, along a slanting gap.
    for s in (-1, 1):
        at = (s * .6975, -SY, .605)
        o = lambda p: [(u * s, v) for u, v in p] if s > 0 else [(u * s, v) for u, v in p][::-1]  # noqa: E731
        slab(o([(-.1675, -.130), (-.075, -.130), (.045, -.215), (.1675, -.215), (.1675, .375), (.095, .445), (-.130, .445), (-.1675, .408)]), .018, at, BRICK)
        slab(o([(-.1675, -.445), (.110, -.445), (.1675, -.388), (.1675, -.230), (.040, -.230), (-.080, -.145), (-.1675, -.145)]), .018, at, PATCH if s > 0 else BRICK)
        out = (s * .6975, -SY - .018, .605)
        for i in range(2):
            step(s * (-.090 + i * .118), .215, .088, .330, .012, out, BRICK, c=.016, ramp=.012)
        bolts([(-s * .148, .425), (s * .148, .355), (s * .148, -.190), (-s * .148, -.110), (-s * .148, -.165), (s * .148, -.255), (s * .100, -.425), (-s * .148, -.425)], out, r=.0085)
        # The posts of the door and what its rubber shuts against.
        x = s * .4885 - (.001 if s < 0 else 0)
        box((.066, .068, .951), (x, -FY + .034, .6035), FRAME, bevel=.0035)
        block((.052, .012, 1.071 - .136), (s * .440, -.518, (1.071 + .136) / 2), FRAME, bevel=.002)
    block((.827, .012, .042), (0, -.518, 1.052), FRAME, bevel=.002)
    block((.827, .012, .036), (0, -.518, .152), FRAME, bevel=.002)
    for z, up in ((.112, -1), (1.095, 1)):
        _keeper(z, up)
    for x in (-.62, 0, .62):                                             # the back
        slab(outline(.590, .890, .05, .14, .05, .05), .018, (x, SY, .605), BRICK, "+y")
        for u in (-.16, 0, .16):
            step(u, .02, .10, .62, .012, (x, SY + .018, .605), BRICK, "+y", c=.016, ramp=.012)
    decal(BRICK, sling(), (.755, -SY - .018, .475), (0, -1, 0), (0, 0, 1), (.105, .105), INK, .55)
    decal(BRICK, register(8), (-.700, -SY - .018, .285), (0, -1, 0), (0, 0, 1), (.21, .066), INK, .6)
    for s in (-1, 1):
        decal(BRICK, chevrons(3), (s * (SX + .018), s * -.27, .272), (s, 0, 0), (0, 0, 1), (.21, .062), INK, .65)
    decal(FRAME, marks.hazard(512, 96, 64), (0, -FY, 1.092), (0, -1, 0), (0, 0, 1), (.40, .038), "#6F6A5A", .55)


def _keeper(z, up):
    """Holds a cam of the bar. The hook on the right stands before the cam's lobe when it is shut; turned, the cam has left it
    and comes out between the two horns."""
    x, y = .300, -.594
    finish(kit.box((.128, .028, .060), (x, y + .014, z + up * .008), FRAME, bevel=0), .006, seg=1)
    bar([(x + .0265, y), (x + .0265, y - .0265), (x + .0145, y - .0265), (x + .0145, y - .045), (x + .021, y - .054), (x + .040, y - .054), (x + .046, y - .046), (x + .046, y)], .036, "cast", axis="z", at=z, bevel=.002)
    bar([(x - .046, y), (x - .046, y - .040), (x - .041, y - .050), (x - .035, y - .050), (x - .030, y - .042), (x - .030, y)], .036, "cast", axis="z", at=z, bevel=.002)
    for s in (-1, 1):
        bolt((x + s * .0555, y - .0002, z + up * .008), (0, -1, 0), .0052)


def _roof():
    """Three stepped plates let in between the rails."""
    box((2 * SX, 2 * SY, .020), (0, 0, 1.108), GRAPHITE, bevel=0)
    box((2 * SX - .05, 2 * SY - .05, .006), (0, 0, 1.095), LINER, bevel=0)
    for i, x in enumerate((-.588, 0, .588)):
        cuts = ((.12, .03, .03, .03), (.03, .03, .03, .03), (.03, .12, .03, .03))[i]
        slab(outline(.570, .960, *cuts), .016, (x, 0, 1.118), PATCH if i == 0 else BRICK, "+z")
        for u in (-.165, 0, .165):
            step(u, -.02 if i != 1 else 0, .115, .74, .010, (x, 0, 1.134), PATCH if i == 0 else BRICK, "+z", c=.020, ramp=.012)
        bolts([(-.255, -.445), (.255, -.445), (-.255, .34), (.255, .34), (0, -.448), (0, .448)], (x, 0, 1.134), "+z", r=.0085)


def _hold():
    """What is seen past the open door: a ribbed floor, a freight cradle with a mat to lay things on, lashing rails."""
    box((2 * SX - .03, 2 * SY - .03, .012), (0, 0, .138), LINER, bevel=0)
    for i in range(9):
        y = -.44 + i * .11
        block((1.80, .034, .005), (0, y, .1465), LINER, bevel=.002)
    top, cy = .42, -.075
    # The cradle: two runners, a dark tub, a rim round the mat. The mat is where found things lie.
    for x in (-.30, .30):
        hull([(.16, .70, .012, .144), (.18, .72, .014, .156), (.18, .72, .014, .215)], "rubber", at=(x, cy, 0), bevel=.003)
    hull([(.800, .700, .050, .205), (.850, .750, .060, .240), (.850, .750, .060, .385), (.870, .770, .064, .400), (.870, .770, .064, .432), (.840, .740, .056, .432), (.832, .732, .055, .412), (.60, .50, .05, .412)], GRAPHITE, at=(0, cy, 0))
    hull([(.822, .722, .052, .409), (.822, .722, .052, .4165), (.814, .714, .050, .4185)], "mat", at=(0, cy, 0), bevel=0)
    for i in range(11):                                                  # its ribs
        block((.68, .020, .0030), (0, cy - .30 + i * .06, .4187), "mat", bevel=.0012)
    for s in (-1, 1):
        slab(outline(.300, .120, *((.03, .012, .012, .012) if s < 0 else (.012, .03, .012, .012))), .012, (s * .225, cy - .375, .315), PATCH, bevel=.003)
        bolts([(-s * .125, .035), (s * .125, -.035)], (s * .225, cy - .387, .315), r=.0065)
    pull((0, cy - .377, .320), .105, .060, .024)
    # Lashing rails: along the back wall and the ends, with slots for the hooks.
    for z in (.62, .92):
        rail = kit.prism(outline(1.74, .070, .012, .012, .012, .012), .014, "cast", axis="y", bevel=0)
        cut(rail, *(kit.prism(slot(-.80 + i * .16, 0, .060, .024), .05, "slot", axis="y", bevel=0) for i in range(11)), bevel=.0020)
        on((0, SY - .057, z), "-y", rail)
    for i, x in enumerate((-.16, .32)):                                  # a strap left hanging from the upper one
        if i:
            continue
        box((.036, .005, .30), (x, SY - .071, .770), "webbing", bevel=.0015)
        finish(kit.box((.056, .022, .070), (x, SY - .078, .700), "cast", bevel=0), .005, seg=1)
    # Left by the last who loaded it: a coil of black cable in the left corner, two spare plates against the back wall on the right.
    for k in range(6):
        torus((-.68 + .007 * math.sin(k * 2.2), .20 + .007 * math.cos(k * 1.7), .162 + k * .021), (.03 * math.sin(k), .03 * math.cos(k), 1), .150 - .008 * (k % 2), .0125, "rubber", seg=22, rseg=6)
    for i, (x, h, turn) in enumerate(((.62, .62, 3), (.70, .50, -4))):
        ob = panel(outline(.26, h, .05, .02, .02, .02), .018, (0, 0, 0), (BRICK, PATCH)[i], bevel=.003, holes=[slot(0, h / 2 - .09, .09, .030)])
        ob.data.transform(Matrix.Translation((x, .455 - i * .035, .152 + h / 2)) @ Matrix.Rotation(math.radians(-5), 4, "X") @ Matrix.Rotation(math.radians(turn * .4), 4, "Y"))


def _door():
    k = KINDS["cargo_box"]["opening"]["parts"]
    hx, hy, hz = g(*k[0]["hinge"])
    lx, ly, lz = g(*k[1]["hinge"])
    part("door", (hx, hy, hz))
    # A dark leaf 8 mm from its frame all round, the brown plates on it, a strip left free for the bar.
    x0, x1, z0, z1 = -.4495, .4475, .144, 1.063
    face, back = -.5655, -.534
    cx, cz, w, h = (x0 + x1) / 2, (z0 + z1) / 2, x1 - x0, z1 - z0
    ob = kit.box((w, back - face, h), (cx, (face + back) / 2, cz), FRAME, bevel=0)
    cup = (.110, lz, .250, .150)                                          # a hollow behind the handle, so that a glove finds room
    cut(ob, kit.prism([(x + cup[0], z + cup[1]) for x, z in slot(0, 0, cup[2] - .012, cup[3] - .012)], .036, "slot", axis="y", at=face, bevel=0), bevel=.0035)
    a0, a1, b0, b1 = -.402, .240, .172, 1.036
    u0, v0 = (a0 + a1) / 2, (b0 + b1) / 2
    W, H = a1 - a0, b1 - b0
    split = .385                                                         # the seam between the lower and the large upper plate
    up = [(a0, split + .008), (.02, split + .008), (.075, split + .063), (a1, split + .063), (a1, b1 - .030), (a1 - .030, b1), (a0 + .105, b1), (a0, b1 - .105)]
    dn = [(a0, b0 + .025), (a0 + .025, b0), (a1 - .075, b0), (a1, b0 + .075), (a1, split + .048), (.081, split + .048), (.026, split - .007), (a0, split - .007)]
    flat = lambda p: [(x - u0, z - v0) for x, z in p]  # noqa: E731
    slab(flat(up), .018, (u0, face, v0), BRICK, holes=[[(x + cup[0] - u0, z + cup[1] - v0) for x, z in slot(0, 0, cup[2], cup[3])]])
    slab(flat(dn), .018, (u0, face, v0), BRICK, holes=[slot(-.225 + i * .036 - u0, .268 - v0, .014, .075, .024) for i in range(6)])
    box((.24, .003, .10), (-.135, face - .001, .268), "slot", bevel=0)
    out = (0, face - .018, 0)
    step(-.080, .905, .500, .170, .012, out, BRICK, c=.030, ramp=.012)
    step(-.235, .590, .190, .330, .012, out, BRICK, c=.030, ramp=.012)
    bolts([(a0 + .030, .450), (a0 + .030, .885), (a1 - .030, b1 - .055), (-.265, b1 - .020), (a1 - .028, .490), (a0 + .030, .350), (a0 + .055, b0 + .024), (a1 - .085, b0 + .024), (a1 - .028, .405)], out, r=.0085)
    decal(BRICK, register(5), (.085, face - .018, .235), (0, -1, 0), (0, 0, 1), (.155, .048), INK, .55)
    for z in (.20, .53, .70, .90, 1.02):                                   # the free strip right of the bar
        bolt((.412, face - .0002, z), (0, -1, 0), .0060)
    # The inside of the leaf: a lining with one raised field.
    slab(outline(.780, .800, .03, .03, .03, .03), .010, (cx, back, cz), LINER, "+y", bevel=.002)
    for q in (-.255, 0, .255):
        step(0, q, .70, .200, .012, (cx, back + .010, cz), LINER, "+y", c=.030, ramp=.014)
    # The rubber: flat on the leaf's back, with a lip that comes round its edge into the gap.
    rim, lip, seam = .0045, -.557, -.5258
    for s, x in ((-1, x0), (1, x1)):
        prism([(x - s * .030, back), (x - s * .026, seam), (x + s * (rim - .001), seam), (x + s * rim, seam - .002), (x + s * rim, lip + .003), (x + s * .002, lip), (x, lip), (x, back)], h + 2 * rim, "rubber", axis="z", at=cz, bevel=0)
    for s, z in ((-1, z0), (1, z1)):
        prism([(back, z - s * .030), (seam, z - s * .026), (seam, z + s * (rim - .001)), (seam - .002, z + s * rim), (lip + .003, z + s * rim), (lip, z + s * .002), (lip, z), (back, z)], w - .056, "rubber", axis="x", at=cx, bevel=0)
    # Three hinges: chamfered blocks on the leaf and on the post, the pin where the game turns the door.
    for z in (.26, .605, .95):
        bar([(hx + .006, face), (hx + .034, face), (hx + .034, face - .012), (hx + .018, face - .030), (hx - .008, face - .030), (hx - .0135, face - .022), (hx - .0135, face - .010), (hx - .004, face - .001)], .052, "cast", axis="z", at=z, bevel=.002)
        part("body")
        for s in (-1, 1):
            bar([(-.520, -FY + .002), (-.520, -FY - .008), (-.510, -FY - .014), (hx + .006, -FY - .0135), (hx + .0135, -FY - .006), (hx + .0135, hy + .008), (hx - .0175, hy + .008), (hx - .0175, -FY + .002)], .034, "cast", axis="z", at=z + s * .0445, bevel=.002)
            bolt((-.496, -FY - .0140, z + s * .0445), (0, -1, 0), .0070)
        rod((hx, hy, z - .066), (hx, hy, z + .066), .0060, "worn", seg=10)
        part("door")
    # The guides of the bar: a foot bolted to the leaf and a cap that goes round.
    for z in (.235, .44, .80, .975):
        finish(kit.box((.108, .014, .052), (lx, face - .007, z), "cast", bevel=0), .004, seg=1)
        a, b = .0275, .0125
        bar([(lx - .034, face - .010), (lx - .034, ly + .004), (lx - .034 + .016, ly - a), (lx + .034 - .016, ly - a), (lx + .034, ly + .004), (lx + .034, face - .010), (lx + .0200, face - .010), (lx + .0200, ly + .002), (lx + b, ly - .0190), (lx - b, ly - .0190), (lx - .0200, ly + .002), (lx - .0200, face - .010)], .030, "cast", axis="z", at=z, bevel=.002)
        for x in (-.044, .044):
            bolt((lx + x, face - .014, z), (0, -1, 0), .0058)
    # The catch: a spring clip on a stem. The handle is pressed in between its jaws and pulled out of them.
    kx, ky = -.046, -.640
    f2 = face - .018
    finish(kit.box((.052, .010, .100), (kx, f2 - .003, lz), "cast", bevel=0), .004, seg=1)
    for z in (-.040, .040):
        bolt((kx, f2 - .008, lz + z), (0, -1, 0), .0058)
    bar([(f2, lz - .022), (f2 - .012, lz - .013), (ky + .019, lz - .013), (ky + .019, lz + .013), (f2 - .012, lz + .013), (f2, lz + .022)], .024, "cast", axis="x", at=kx, bevel=.0015)
    q = [(ky + .020, 0), (ky + .020, .0275), (ky - .004, .0275), (ky - .0095, .0240), (ky - .0150, .0300), (ky - .0185, .0285), (ky - .0105, .0193), (ky - .0015, .0232), (ky + .0140, .0232), (ky + .0140, 0)]
    for s in (-1, 1):
        bar([(y, lz + s * v) for y, v in q], .034, "cast", axis="x", at=kx, bevel=.0008)

    # All of this turns with the bar: the bar, a cam at each end, what runs in the guides, the clamp and the handle.
    part("lever", (lx, ly, lz))
    r = .0125
    rod((lx, ly, .088), (lx, ly, 1.119), r, "bar", seg=20)
    turn = lambda a, q: (lx + q * math.cos(math.radians(a)), ly + q * math.sin(math.radians(a)))  # noqa: E731
    for z in (.112, 1.095):
        bar([turn(3 + 107 * i / 8, .0243) for i in range(9)] + [turn(110 + 253 * i / 12, .0138) for i in range(13)], .030, "worn", axis="z", at=z, bevel=.0012)
        s = 1 if z < .5 else -1
        rod((lx, ly, z + s * .022), (lx, ly, z + s * .031), .0185, "bar", seg=16)
    for z in (.235, .44, .80, .975):
        rod((lx, ly, z - .0205), (lx, ly, z + .0205), .0165, "worn", seg=18)
    # The clamp: an eight-sided block round the bar, drawn together by two bolts, its arm goes into the flat handle.
    o = [(lx - x, ly + y) for x, y in octagon(.050, .046, .013)]
    prism(o, .070, "bar", axis="z", at=lz, bevel=.002)
    for z in (-.021, .021):
        bolt((lx, ly - .0232, lz + z), (0, -1, 0), .0062, stains=None)
    y1, t = ky, .0055
    way = [(lx - .020, ly - .004), (lx - .055, ly - .004), (lx - .085, y1), (lx - .345, y1), (lx - .358, y1 + .010)]
    prism([(x, y - t) for x, y in way] + [(x + (0 if i else 0), y + t) for i, (x, y) in reversed(list(enumerate(way)))], .036, "bar", axis="z", at=lz, bevel=.0025)
    box((.030, .013, .050), (lx - .037, ly - .004, lz), "bar", bevel=.0025)
    grip = [(lx - .105, -.0185, .0085), (lx - .265, -.0185, .0085)]
    ob = kit.box((grip[0][0] - grip[1][0], .022, .046), ((grip[0][0] + grip[1][0]) / 2, y1, lz), "grip", bevel=0)
    finish(finish(ob, .006, seg=1), .0012, seg=1)
    for i in range(6):                                                   # what the glove holds on to
        block((.010, .0245, .036), (grip[1][0] + .030 + i * .020, y1, lz), "grip", bevel=.0015)
    ex = lx - .333
    eye = kit.prism([(ex - .011, lz - .014), (ex - .011, lz - .026), (ex - .006, lz - .032), (ex + .006, lz - .032), (ex + .011, lz - .026), (ex + .011, lz - .014)], .005, "bar", axis="y", at=y1, bevel=0)
    cut(eye, kit.rod((ex, y1 - .02, lz - .0245), (ex, y1 + .02, lz - .0245), .0042, "steel", seg=12), bevel=.0006)
    seal((ex, y1 - .0045, lz - .028), "lever", turn=-6)


def _cargo_wear():
    """Years on quays: the foot and the corners are knocked down to grey metal, dirty water has run from slots, seams and bolts."""
    z = -.60
    r = Rust((0, -.577, .60), (0, -1, 0), 2.0, 1.20, 31)
    r.line((-.86, z + .130), (.86, z + .130), .020, .9, even=.0)
    r.line((-.86, z + .030), (.86, z + .030), .030, 1.0, even=.1)
    for s in (-1, 1):
        r.spot(s * .955, z + .030, .080, 1.0)
        r.spot(s * .975, z + 1.13, .050, .85)
        for q in (-1, 1):                                                # forks go in and out here
            r.line((s * .52 + q * .128, z + .045), (s * .52 + q * .128, z + .115), .020, .95)
        r.line((s * .52 - .11, z + .122), (s * .52 + .11, z + .122), .018, 1.0)
        r.line((s * .54, z + .165), (s * .86, z + .165), .016, .85, even=.0)
    r.line((-.235, z + .230), (-.035, z + .230), .014, .85, even=.3)      # below the slots
    r.line((-.38, z + .176), (.16, z + .176), .012, .9, even=.0)
    r.scrape((-.38, z + .505), (-.17, z + .560), .0040, .75)
    r.scrape((.56, z + .345), (.84, z + .300), .0045, .85)
    r.scrape((-.85, z + .52), (-.66, z + .47), .0040, .7, 2)
    r.scrape((-.30, z + .860), (.12, z + .905), .0030, .55, 2)
    r.scrape((.62, z + .74), (.80, z + .80), .0030, .55, 2)
    r.lay((BRICK, FRAME), ran="#16130F", fresh="#4A4C4B", run=.20, stain=.62)
    for s in (-1, 1):
        r = Rust((s * .968, 0, .60), (s, 0, 0), 1.20, 1.20, 40 + s)
        r.line((-.44, z + .165), (.44, z + .165), .018, .95, even=.0)
        r.line((-.45, z + .030), (.45, z + .030), .028, 1.0, even=.1)
        for q in (-1, 1):
            r.spot(q * .55, z + .03, .075, 1.0)
        r.line((s * .255 - .11, z + .838), (s * .255 + .11, z + .838), .016, .95, even=.5)     # what drips from the vent
        r.scrape((-.38, z + .42), (.20, z + .36), .0045, .75)
        r.scrape((.05, z + .69), (.34, z + .73), .0030, .55, 2)
        r.lay((BRICK, FRAME), ran="#16130F", fresh="#4A4C4B", run=.22, stain=.62)



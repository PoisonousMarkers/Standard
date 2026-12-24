# ------------------------------------------------------------------------------------------------ the mechanic's
FRONTS = (.157, [.200, .140, .107, .085, .085, .163], .004)              # from below: where they start, how high each is, the gap


def rows():
    z, out = FRONTS[0], []
    for h in FRONTS[1]:
        out.append((z, z + h))
        z += h + FRONTS[2]
    return out


# Where each drawer is taken hold of, from below: the middle, half the width, how much of the paint is gone.
HELD = ((.09, .10, .45), (-.13, .12, .72), (.06, .15, 1.0), (-.03, .09, .50), (.16, .115, .80), (-.07, .15, 1.15))


def rubbed(i, p):
    """More than 0 where hands have taken the paint off rail i: its two bends go first."""
    cx, half, much = HELD[i]
    top = rows()[i][1]
    u = (p.x - cx) / half
    along = 1 - abs(u + .35 * mnoise.noise(V(i * 3.1, 0, p.z * 90))) ** 1.7
    upper, lower = math.hypot(p.y + .270, p.z - top + .007), math.hypot(p.y + .270, p.z - top + .016)
    bend = math.exp(-(upper / .0070) ** 2) + .8 * math.exp(-(lower / .006) ** 2) + .30 * much
    q = V(p.x * 30, (p.z - p.y) * 95, i * 7.3)
    return max(0, along) ** .8 * bend * (.55 + .45 * much) - .58 + .62 * mnoise.noise(q) + .16 * mnoise.noise(q * 2.3) + min(0, along) * 2


def front(i, z0, z1, half=.303):
    """A drawer's front: a dark carrier, a green plate on it, and over the plate a groove for the fingers with a rail above."""
    box((2 * half - .002, .010, z1 - z0), (0, -.239, (z0 + z1) / 2), GRAPHITE, bevel=0)
    rail = kit.prism([(-.244, z1), (-.262, z1), (-.270, z1 - .007), (-.270, z1 - .016), (-.265, z1 - .020), (-.260, z1 - .018), (-.260, z1 - .012), (-.244, z1 - .008)],
                     2 * half - .020, RAIL, axis="x", bevel=0)
    cx, w, _ = HELD[i]
    finish(rail, .0012, seg=1)
    gone(rail, "handled", lambda p: rubbed(i, p), (cx - w * 1.2, -.2715, z1 - .0195), (cx + w * 1.2, -.243, z1 + .001), .0095, V(0, -.7, .7))
    for s in (-1, 1):                                                    # what holds the rail at its ends
        o = [(-.243, z1), (-.263, z1), (-.2715, z1 - .008), (-.2715, z1 - .030), (-.262, z1 - .0415), (-.243, z1 - .0415)]
        kit.prism(o, .013, GRAPHITE, axis="x", at=s * (half - .0065), bevel=0)
        finish(last(), .0015, seg=1)
    h = z1 - z0 - .041
    small = min(.012, h * .2)
    low = [(.034, small), (small, .030), (small, small), (.022, small), (small, .022), (.034, .034)][i]
    ob = facet(outline(2 * half, h, small, small, *low), .020, (0, -.2442, z0 + h / 2), GREEN, ch=.006)
    y = -.2642
    if h < .06:
        bolts([(-half + .016, 0), (half - .016, 0)], (0, y, z0 + h / 2), r=.0042, material="cap")
    else:
        bolts([(-half + .018, h / 2 - .020), (half - .018, h / 2 - .020), (-half + .05, -h / 2 + .016), (half - .05, -h / 2 + .016)], (0, y, z0 + h / 2), r=.0050, material="cap")
    return ob


def castor(brake):
    """A wheel in an armoured fork, with a guard over it."""
    r = .047
    lathe([(r * .60, -.0165), (r * .84, -.0165), (r * .95, -.012), (r, -.007), (r, -.0015), (r * .95, -.0015), (r * .95, .0015), (r, .0015), (r, .007), (r * .95, .012), (r * .84, .0165), (r * .60, .0165)],
          (0, .014, r), (1, 0, 0), "tyre", seg=20, angle=40)
    lathe([(0, -.014), (r * .24, -.014), (r * .30, -.010), (r * .56, -.010), (r * .61, -.0155), (r * .61, .0155), (r * .56, .010), (r * .30, .010), (r * .24, .014), (0, .014)], (0, .014, r), (1, 0, 0), "zinc", seg=16, angle=40)
    for s in (-1, 1):
        fork = [(.014 - .016, r - .016), (.014 + .012, r - .016), (.014 + .022, r - .004), (.052, .088), (.040, .108), (-.034, .108), (-.034, .090), (-.006, r + .012)]
        kit.prism(fork, .005, FRAME, axis="x", at=s * .0215, bevel=0)
        finish(last(), .0012, seg=1)
        bolt((s * .0240, .014, r), (s, 0, 0), .0070, stains=None)
    sheet([(-.046, .064), (-.040, .088), (-.022, .1045), (.038, .1045), (.058, .088), (.064, .060)], .0045, .052, FRAME, r=.001, k=1)
    finish(last(), .0010, seg=1)
    box((.080, .080, .012), (0, 0, .1125), FRAME, bevel=.003)
    if brake:
        prism([(-.044, .082), (-.066, .070), (-.074, .062), (-.075, .066), (-.067, .076), (-.044, .088)], .030, "iron", bevel=.0008)


def tool_drawers():
    """0.70 x 1.05 x 0.50. A robot mechanic's cart: dark chassis on armoured castors, six drawers behind green plates, a composite worktop with a clamp rail."""
    r = S.rng
    part("body")
    base, top = .118, 1.006
    for sx in (-1, 1):
        for sy in (-1, 1):                                               # posts with their outer corner cut off
            o = [(.307, .195), (.307, .250), (.316, .250), (.338, .228), (.338, .195), (.330, .187), (.315, .187)]
            kit.prism([(sx * x, sy * y) for x, y in o], top - base - .030, FRAME, axis="z", at=(base + top + .030) / 2, bevel=0)
            finish(last(), .0020)
            n = V(sx, sy, 0).normalized()
            for z in (.190, .880):
                bolt(V(sx * .327, sy * .239, z), n, .0060, "cap", "paint") if sy < 0 else None
    hull([(.640, .460, .040, base), (.676, .496, .040, base + .012), (.676, .496, .040, base + .030), (.660, .480, .036, base + .035)], GRAPHITE, bevel=.002)
    facet(outline(.440, .022, .006, .006, .006, .006), .005, (0, -.2475, base + .0205), FRAME, ch=.002)     # a bumper
    box((.644, .003, top - base - .03), (0, .2380, (top + base) / 2), GRAPHITE, bevel=0)
    for s in (-1, 1):                                                    # the sides: sheet, and armour on it
        nn = "+x" if s > 0 else "-x"
        box((.006, .420, top - base - .03), (s * .327, 0, (top + base) / 2), GRAPHITE, bevel=0)
        a = facet(outline(.366, .345, *((.022, .070, .022, .045) if s > 0 else (.070, .022, .045, .022))), .013, (s * .330, 0, .335), GREEN, nn)
        vents = [slot(s * -.085 + k * .026, .060, .0095, .060, .016) for k in range(-2, 3)]
        b = facet(outline(.366, .325, *((.022, .022, .070, .022) if s > 0 else (.022, .022, .022, .070))), .013, (s * .330, 0, .6845), GREEN if s > 0 else SPARE, nn, holes=vents)
        box((.004, .150, .076), (s * .3315, -.085, .7445), "slot", bevel=0)
        for k in range(-2, 3):
            drip((s * .3435, s * (s * -.085 + k * .026), .715), (s, 0, 0), .0035, "paint")
        for o, at, rr, dd in ((a, (s * .343, .06 * s, .30), .13, .007), (b, (s * .343, .10, .62), .11, .003 if s > 0 else .008)):
            grid(o, .07)
            dent(o, at, rr, dd, (s, 0, 0))
        bolts([(-.150, .130), (.150, .110 if s > 0 else .150), (-.150, -.110 if s > 0 else -.150), (.150, -.150)] if s > 0 else [(-.150, .150), (.150, .130), (-.150, -.150), (.150, -.110)], (s * .343, 0, .335), nn, material="cap", stains="paint")
        bolts([(-.160, .140), (.160, .140), (s * -.160, -.140), (s * .105, -.140)], (s * .343, 0, .6845), nn, material="cap", stains="paint")
    box((.606, .004, .034), (0, -.2175, .9485), "slot", bevel=0)         # closes the gap over the top drawer; its back passes below
    box((.612, .002, .640), (0, -.222, .467), "slot", bevel=0)           # the dark between the lower fronts
    box((.640, .440, .002), (0, .010, .783), GREY, bevel=0)              # what one looks down on behind the top drawer
    for s in (-1, 1):                                                    # its slides, the half that stays
        sheet([(s * .2955, .834), (s * .3055, .834), (s * .3055, .876), (s * .2955, .876)], .0012 * s, .455, "zinc", axis="y", at=-.004, r=.002)
        box((.020, .440, .200), (s * .3165, .012, .885), GRAPHITE, bevel=0)
    z0 = rows()
    for i, (a, b) in enumerate(z0[:-1]):
        n = len(S.parts["body"]["objs"])
        ob = front(i, a, b)
        out = {1: .010, 3: .004}.get(i, 0)                               # two that nobody pushed home
        if i == 0:
            grid(ob, .045)
            dent(ob, (.13, -.264, .25), .10, .008, (0, -1, 0))
        for o in S.parts["body"]["objs"][n:]:
            o.data.transform(Matrix.Translation((0, -out, 0)))
    for x in (-.283, .283):
        for y, turn in ((-.183, r.uniform(-60, 60)), (.183, r.uniform(165, 200))):
            placed(Matrix.Translation((x, y, 0)) @ Matrix.Rotation(math.radians(turn), 4, "Z"), castor, y < 0)

    # Over the drawers a dark band with slots and the latch that locks them all. The tag hangs in its eye.
    box((.612, .020, .0405), (0, -.232, .98575), GRAPHITE, bevel=0)
    facet(outline(.400, .034, .010, .003, .003, .010), .011, (-.100, -.242, .986), FRAME, ch=.003, holes=[slot(-.150 + k * .017, 0, .0070, .020, .007) for k in range(6)])
    box((.120, .003, .024), (-.2075, -.2435, .986), "slot", bevel=0)
    lx, lz = .205, .986
    facet(outline(.180, .034, .003, .010, .010, .003), .009, (lx, -.242, lz), GRAPHITE, ch=.003)
    lathe([(.0150, 0), (.0150, .005), (.0125, .008), (.0060, .008), (.0060, .0095), (0, .0095)], (lx, -.251, lz), (0, -1, 0), "zinc", seg=16, angle=35)
    kit.prism([(lx - .010, lz - .0085), (lx + .012, lz - .0095), (lx + .062, lz - .006), (lx + .068, lz), (lx + .062, lz + .006), (lx + .012, lz + .0095), (lx - .010, lz + .0085)], .008, "handled", axis="y", at=-.2640, bevel=0)
    finish(last(), .0020)
    bolt((lx, -.2682, lz), (0, -1, 0), .0052, stains=None)
    eye = V(lx + .020, -.2765, lz - .010)
    torus(eye + V(0, .0035, .003), (1, 0, 0), .0085, .0022, "steel", seg=18, rseg=8)
    k = eye + V(0, -.004, -.004)
    seal(k, turn=7, loop=[k + V(-.0045, -.003, -.010), k + V(-.0040, .003, -.0015), k + V(.0040, .003, -.0015), k + V(.0045, -.003, -.010)])

    # The worktop: a dark composite slab. Saws have been into its front edge, to the right of the clamp rail.
    ob = hull([(.684, .484, .018, 1.006), (.700, .500, .024, 1.013), (.700, .500, .024, 1.041), (.682, .482, .018, 1.050)], TOP, bevel=0)
    cut(ob, *[kit.box((w, .05, .05), (x, -.250 + L - .025, 1.050 - d + .025), TOP, rot=(-14, 0, a), bevel=0) for x, w, d, L, a in
              ((.118, .0034, .010, .026, 9), (.171, .0060, .013, .020, -5), (.183, .0030, .007, .034, -14), (.262, .0040, .011, .024, 4))], bevel=.0014)
    rail = [(-.249, 1.017), (-.260, 1.017), (-.264, 1.020), (-.264, 1.0245), (-.257, 1.0245), (-.257, 1.0315), (-.264, 1.0315), (-.264, 1.036), (-.260, 1.039), (-.249, 1.039)]
    kit.prism(rail, .360, "zinc", axis="x", at=-.130, bevel=0)
    finish(last(), .0008, seg=1)
    for x in (-.295, -.130, .035):
        disc((x, -.2572, 1.028), (0, 1, 0), .0030, .0012, "iron", seg=6, bevel=0)
    # A small clamp that still sits on it.
    cx = -.052
    kit.prism([(-.2505, 1.0135), (-.270, 1.0135), (-.276, 1.0195), (-.276, 1.044), (-.264, 1.0605), (-.206, 1.0605), (-.198, 1.056), (-.198, 1.0503), (-.246, 1.0503), (-.2505, 1.046)], .030, FRAME, axis="x", at=cx, bevel=0)
    finish(last(), .0018)
    rod((cx, -.276, 1.029), (cx, -.281, 1.029), .0055, "steel", seg=12)
    lathe([(.0110, 0), (.0125, .0020), (.0125, .0090), (.0105, .0110), (0, .0110)], (cx, -.281, 1.029), (0, -1, 0), "rubber", seg=8, angle=30)

    # To push it by, on the right; on the left a rack for the drivers that are gone.
    hz = .925
    for yy in (-.135, .135):
        kit.prism([(.330, hz - .024), (.340, hz - .024), (.3765, hz - .010), (.3765, hz + .010), (.340, hz + .018), (.330, hz + .018)], .022, FRAME, axis="y", at=yy, bevel=0)
        finish(last(), .0020)
    kit.prism([(.3585, hz - .008), (.3625, hz - .012), (.3725, hz - .012), (.3765, hz - .008), (.3765, hz + .008), (.3725, hz + .012), (.3625, hz + .012), (.3585, hz + .008)], .252, "handled", axis="y", bevel=0)
    finish(last(), .0010, seg=1)
    lip = [(-.330, .948), (-.334, .948), (-.336, .934), (-.368, .934), (-.3755, .927), (-.3755, .914), (-.371, .914), (-.371, .924), (-.366, .928), (-.330, .928)]
    st = kit.prism(lip, .330, FRAME, axis="y", bevel=0)
    cut(st, *[kit.rod((-.3525, -.135 + i * .034, .90), (-.3525, -.135 + i * .034, .96), .0085 if i % 3 else .0110, FRAME, seg=12) for i in range(9)], bevel=0)

    part("drawer")
    a, b = z0[-1]
    front(5, a, b)
    hi, back = .930, .200
    box((.576, .430, .0015), (0, -.016, .8035), GREY, bevel=0)
    for s in (-1, 1):
        sheet([(s * .2820, .8035), (s * .2885, .8035), (s * .2885, hi), (s * .2825, hi), (s * .2825, hi - .008)], .0014 * s, .432, GREY, axis="y", at=-.0165, r=.002, k=2)
        # The half of the slide that comes out with it, with its stops and screws.
        sheet([(s * .2905, .838), (s * .3005, .838), (s * .3005, .842), (s * .2940, .842), (s * .2940, .868), (s * .3005, .868), (s * .3005, .872), (s * .2905, .872)], .0010 * s, .430, "steel", axis="y", at=-.016, r=.001, k=1)
        for yy in (-.19, -.03, .14):
            rivet((s * .2942, yy, .855), (s, 0, 0), .0042, "zinc", None)
        for yy in (-.11, .06):
            disc((s * .2942, yy, .855), (1, 0, 0), .0042, .0008, "slot", seg=12, bevel=0)
        box((.007, .012, .020), (s * .2965, .188, .855), "rubber", bevel=.001)
    sheet([(back - .010, .8035), (back, .8035), (back, hi), (back - .006, hi), (back - .006, hi - .008)], -.0014, .576, GREY, r=.002, k=2)
    n, y0, y1 = 44, -.2325, back - .006                                  # a ribbed mat; its ribs end where found things lie. One corner is gone
    prof = []
    for i in range(n):
        q, d = y0 + (y1 - y0) * i / n, (y1 - y0) / n
        prof += [(q + d * .12, .8085), (q + d * .28, .8100), (q + d * .72, .8100), (q + d * .88, .8085)]
    mat = kit.prism([(y0, .8045)] + prof + [(y1, .8045)], .569, "ribbed", bevel=0)
    cut(mat, kit.box((.09, .06, .02), (-.2845, back - .006, .808), "ribbed", rot=(0, 0, 38), bevel=0), bevel=0)
    crumple((.215, .165, .8100), .050, .024, "rag_oily")
    for x, yy, q in ((-.248, -.2205, .0075), (.236, -.2195, .0060), (-.10, .172, .010)):
        lathe([(q, 0), (q, .0016), (q * .5, .0016), (q * .5, 0), (q, 0)], (x, yy, .8101), (0, 0, 1), "zinc", seg=18, angle=40)
    signs()


def crumple(at, w, h, material, seed=4):
    """A rag thrown down."""
    bm = bmesh.new()
    bmesh.ops.create_grid(bm, x_segments=14, y_segments=11, size=1)
    for v in bm.verts:
        x, y = v.co.x, v.co.y
        d = min(1, math.hypot(x, y))
        q = V(x * 2.3, y * 2.3, seed)
        v.co = V(at[0] + w * (x + .18 * mnoise.noise(q)), at[1] + w * .55 * (y + .25 * mnoise.noise(q + V(5, 0, 0))), at[2] + .001 + h * (1 - d * d) * (.45 + abs(mnoise.noise(q * 1.4)) * 1.5))
    return kit._finish(bm, material, angle=80)


def tool_sign(kind, k=256):
    """What is in a drawer, as a picture: a spanner, a nut, a drill bit, a cog."""
    im = Image.new("L", (k, k), 0)
    d = ImageDraw.Draw(im)
    c = k / 2
    star = lambda n, q, turn=0.0: [(c + q * math.cos(math.tau * i / n + turn), c + q * math.sin(math.tau * i / n + turn)) for i in range(n)]  # noqa: E731
    if kind == "spanner":
        d.line([(k * .30, k * .70), (k * .70, k * .30)], fill=255, width=int(k * .15))
        for x, y, mx, my in ((.27, .73, .16, .84), (.73, .27, .84, .16)):
            d.ellipse([k * (x - .19), k * (y - .19), k * (x + .19), k * (y + .19)], fill=255)
            d.line([(k * x, k * y), (k * (2 * mx - x), k * (2 * my - y))], fill=0, width=int(k * .13))
    elif kind == "nut":
        d.polygon(star(6, k * .46), fill=255)
        d.ellipse([k * .28, k * .28, k * .72, k * .72], fill=0)
    elif kind == "drill":
        d.polygon([(k * .40, 0), (k * .60, 0), (k * .60, k * .80), (k * .50, k * .98), (k * .40, k * .80)], fill=255)
        for i in range(4):
            y = k * (.26 + .16 * i)
            d.line([(k * .36, y + k * .08), (k * .64, y - k * .04)], fill=0, width=int(k * .05))
    else:
        for i in range(8):
            a = math.tau * i / 8
            d.line([(c, c), (c + k * .47 * math.cos(a), c + k * .47 * math.sin(a))], fill=255, width=int(k * .15))
        d.ellipse([k * .18, k * .18, k * .82, k * .82], fill=255)
        d.ellipse([k * .36, k * .36, k * .64, k * .64], fill=0)
    return im


def signs():
    """Signs, the black that oily fingers leave under the rails, and what the worktop has been through."""
    r = random.Random(12)
    up, out = (0, 0, 1), (0, -1, 0)
    z0 = rows()
    for i, s in ((1, "cog"), (2, "nut"), (3, "drill"), (4, "spanner")):
        a, b = z0[i]
        q = .036 if i < 3 else .028
        decal(GREEN, tool_sign(s), (-.200, -.264, a + (b - a - .041) / 2), out, up, (q, q), "#53564C", .55)
    decal(GREEN, register(9), (.185, -.264, z0[5][0] + .034), out, up, (.115, .036), "#53564C", .55)
    decal(GREEN, chevrons(3), (.343, -.095, .220), (1, 0, 0), up, (.13, .042), "#53564C", .6)
    lo, hi, w, k = .150, .970, .640, 1500
    W, H = int(w * k), int((hi - lo) * k)
    oil = Image.new("L", (W, H), 0)
    o = ImageDraw.Draw(oil)
    for (a, b), (cx, half, much) in zip(z0, HELD):
        for _ in range(int(22 * much)):
            x, y = (r.gauss(cx, half * .55) + w / 2) * k, (hi - b + .040) * k
            blobs(o, r, 5, (x - 24, y, x + 24, y + min(.030, (b - a) * .3) * k), 20, r.randint(60, 130))
    decal(GREEN, oil.filter(ImageFilter.GaussianBlur(12)), (0, -.262, (lo + hi) / 2), out, up, (w, hi - lo), "#080A08", .1)
    im = Image.new("L", (1400, 1000), 0)
    d = ImageDraw.Draw(im)
    blobs(d, r, 14, (0, 420, 1400, 1000), 90, 90)                        # oil, most of it where the work was done
    blobs(d, r, 16, (560, 600, 1250, 1000), 80, 170)
    im = im.filter(ImageFilter.GaussianBlur(22))
    d = ImageDraw.Draw(im)
    for x, y, q in ((250, 330, 92), (330, 420, 92), (560, 260, 64)):     # where tins stood
        d.ellipse([x - q, y - q, x + q, y + q], outline=220, width=14)
    decal(TOP, im.filter(ImageFilter.GaussianBlur(4)), (0, 0, 1.050), up, (0, 1, 0), (.70, .50), "#070707", .25)
    im = Image.new("L", (2100, 1500), 0)
    d = ImageDraw.Draw(im)
    for _ in range(26):                                                  # long cuts along a rule, and many short ones
        x, y, a, L = r.uniform(300, 1700), r.uniform(500, 1450), r.choice((0, 1.571)) + r.gauss(0, .10), r.uniform(200, 700)
        d.line([(x, y), (x + math.cos(a) * L, y - math.sin(a) * L)], fill=r.randint(120, 230), width=r.randint(2, 3))
    for _ in range(130):
        x, y, a, L = r.uniform(900, 2100), 1500 - abs(r.gauss(0, 380)), r.gauss(1.5, .5), r.uniform(20, 160)
        d.line([(x, y), (x + math.cos(a) * L, y - math.sin(a) * L)], fill=r.randint(90, 220), width=r.randint(2, 4))
    decal(TOP, im, (0, 0, 1.050), up, (0, 1, 0), (.70, .50), "#5F5D55", .3)



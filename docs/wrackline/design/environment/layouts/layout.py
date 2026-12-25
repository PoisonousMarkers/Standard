"""WRACKLINE grey layouts as data. Metres. +X east, +Y up, +Z south (toward the Barrage). y = 0 is the site's own ground."""
import math

class Site:
    def __init__(s, key, title, datum, x0, x1, z0, z1, floor=-2.6):
        s.key, s.title, s.datum = key, title, datum
        s.x0, s.x1, s.z0, s.z1, s.floor = x0, x1, z0, z1, floor
        s.solids, s.cuts, s.marks, s.routes, s.zones = [], [], [], [], []

    # kinds: ground concrete thin walk roof hull loot small ramp
    def box(s, name, kind, x0, x1, z0, z1, y0, y1, **k):
        s.solids.append(dict(name=name, kind=kind, lo=(min(x0, x1), y0, min(z0, z1)), hi=(max(x0, x1), y1, max(z0, z1)), **k))

    def at(s, name, kind, x, z, w, d, h, y=0, **k):
        s.box(name, kind, x - w / 2, x + w / 2, z - d / 2, z + d / 2, y, y + h, **k)

    def ramp(s, name, x0, x1, z0, z1, ya, yb, axis, base=None):
        """Top runs from ya at the low-coordinate end to yb at the high-coordinate end of `axis`."""
        lo = min(ya, yb) - .4 if base is None else base
        s.solids.append(dict(name=name, kind="ramp", lo=(x0, lo, z0), hi=(x1, max(ya, yb), z1), ramp=(axis, ya, yb)))

    def cut(s, x0, x1, z0, z1, y, roofed=False):
        s.cuts.append((x0, x1, z0, z1, y, roofed))

    def low(s, x, z, along="x", n=2): s.at("env_block_low", "concrete", x, z, n if along == "x" else .6, .6 if along == "x" else n, 1.2)
    def high(s, x, z, along="x", n=2): s.at("env_block_high", "concrete", x, z, n if along == "x" else .8, .8 if along == "x" else n, 2.5)
    def pad(s, x, z, w=4, d=4, h=1.0): s.at("env_pad", "concrete", x, z, w, d, h)
    def drum(s, x, z, axis="x"): s.at("env_cable_drum", "concrete", x, z, 1.2 if axis == "x" else 2.4, 2.4 if axis == "x" else 1.2, 2.4, drum=axis)
    def rack(s, x, z, along="z", n=4): s.at("env_cable_rack", "thin", x, z, 1.0 if along == "z" else n, n if along == "z" else 1.0, 2.4)
    def mark(s, what, x, z, y=0, face=0, **k): s.marks.append(dict(what=what, x=x, y=y, z=z, face=face, **k))
    def canopy(s, x, z, w=6, d=5, along="x"):
        """Two concrete walls and a slab: cover from above, open at both ends."""
        for sg in (-1, 1):
            if along == "x": s.at("env_canopy_wall", "concrete", x, z + sg * (d / 2 - .4), w, .8, 3)
            else: s.at("env_canopy_wall", "concrete", x + sg * (d / 2 - .4), z, .8, w, 3)
        a, b = (w, d) if along == "x" else (d, w)
        s.at("env_canopy_slab", "roof", x, z, a + .8, b, .5, 3)
    def loot(s, piece, x, z, y=0, turn=False, tier=1, label=""):
        w, d, h = dict(loot_case=(1.2, .8, .8), loot_cabinet=(.8, .5, 1.8), loot_crate=(2, 1.2, 1.2), loot_drawer=(.6, .6, .2))[piece]
        if turn: w, d = d, w
        s.at(piece, "loot", x, z, w, d, h, y); s.mark("loot", x, z, y, tier=tier, label=label)

    def wall(s, name, x0, x1, z0, z1, h, doors=(), t=.6, y=0, kind="concrete"):
        """A straight wall centred on its line. doors: (position along the wall, width, height, sill)."""
        alongx = abs(x1 - x0) > abs(z1 - z0)
        a0, a1 = (min(x0, x1), max(x0, x1)) if alongx else (min(z0, z1), max(z0, z1))
        c = z0 if alongx else x0
        def put(a, b, ya, yb):
            if b - a < .01 or yb - ya < .01: return
            if alongx: s.box(name, kind, a, b, c - t / 2, c + t / 2, ya, yb)
            else: s.box(name, kind, c - t / 2, c + t / 2, a, b, ya, yb)
        at = a0
        for p, w, dh, *sill in sorted(doors):
            sill = sill[0] if sill else 0
            put(at, p - w / 2, y, y + h); put(p - w / 2, p + w / 2, y + dh, y + h); put(p - w / 2, p + w / 2, y, y + sill)
            at = p + w / 2
        put(at, a1, y, y + h)

    def ground(s):
        xs = sorted({s.x0, s.x1, *[c[0] for c in s.cuts], *[c[1] for c in s.cuts]}); zs = sorted({s.z0, s.z1, *[c[2] for c in s.cuts], *[c[3] for c in s.cuts]})
        out = []
        for i in range(len(xs) - 1):
            run = None
            for j in range(len(zs) - 1):
                cx, cz = (xs[i] + xs[i + 1]) / 2, (zs[j] + zs[j + 1]) / 2
                hit = next((c for c in s.cuts if c[0] < cx < c[1] and c[2] < cz < c[3]), None)
                key = None if hit is None else hit[4:]
                if run and run[2] == key: run[1] = zs[j + 1]
                else:
                    run = [zs[j], zs[j + 1], key]; out.append((xs[i], xs[i + 1], run))
        for xa, xb, (za, zb, key) in out:
            g = lambda ya, yb: dict(name="ground", kind="ground", lo=(xa, ya, za), hi=(xb, yb, zb))
            if key is None: yield g(s.floor, 0)
            else:
                yield g(s.floor, key[0])
                if key[1]: yield g(-.3, 0)

    def all(s): return list(s.ground()) + s.solids


def cable_halls():
    s = Site("cable-halls", "Cable Halls", -4, -60, 60, -48, 48)
    H = 10
    # ---- trench, splice vault and the crawl ducts (floor 1.6 m down) ----
    s.cut(-11.5, -8.5, 4, 48, -1.6)            # trench from the sea side, 3 m clear
    s.cut(-13.1, -11.5, 12, 48, -2.1)          # gutter beside it for three 0.5 m cables, so the walking strip stays clear
    s.cut(19.5, 22.5, 20, 48, -1.6)            # cable channel into Hall B, under its south wall
    s.cut(-8.5, 6, 14, 17, -1.6)               # branch east to the vault
    s.cut(6, 12, 11, 20, -1.6)                 # splice vault, open topped, half roofed below
    s.cut(-10.8, -9.2, -38, 4, -1.6, True)     # long duct north
    s.cut(-11.5, -8.5, -41, -38, -1.6)         # its north mouth
    s.cut(-11.5, -8.5, -17, -14, -1.6)         # a way out half way
    s.cut(-25, -11.5, 9.2, 10.8, -1.6, True)   # duct west into Hall A
    s.cut(-28, -25, 8.5, 11.5, -1.6)           # its mouth inside Hall A
    # steps of 0.8 out of the trench and the mouths
    for x, z, w, d in ((-10, 43, 3, 2), (-9.1, 6, 1.2, 2), (-9.1, -39.5, 1.2, 1.6), (-10.9, -15.5, 1.2, 1.6), (-27.4, 10, 1.2, 1.6), (11.4, 12, 1.2, 2), (6.6, 19, 1.2, 2)):
        s.at("env_step", "concrete", x, z, w, d, .8, -1.6)
    s.ramp("env_ramp", -11.5, -8.5, 44, 48, -1.6, -.6, "z", base=-2); s.ramp("env_ramp", 19.5, 22.5, 44, 48, -1.6, -.6, "z", base=-2)
    s.at("env_step", "concrete", 21, 21, 3, 2, .8, -1.6)
    s.box("env_slab", "concrete", 19.2, 22.8, 22, 26, -.3, 0); s.box("env_slab", "concrete", 19.2, 22.8, 39, 41.4, -.3, 0)      # 4 m for vehicles, 2.4 m open footbridge
    s.box("env_slab", "concrete", -13.4, -8.2, 23, 26.2, -.3, 0); s.box("env_slab", "concrete", -13.4, -8.2, 37, 39.4, -.3, 0); s.box("env_slab", "concrete", -2.6, .6, 13.7, 17.3, -.3, 0)
    for i in range(3): s.box("sea_cable", "small", -13.05 + i * .52, -12.55 + i * .52, 12, 48, -2.1, -1.6)
    s.box("vault_roof", "roof", 5.6, 12.4, 14.6, 20.4, 0, .3)
    # ---- Hall A, west: racks, close range, whole roof ----
    s.wall("hall_wall", -44, -20, -32, -32, H, [(-32, 2, 2.4)])
    s.wall("hall_wall", -44, -20, 32, 32, H, [(-38, 2, 2.4)])
    s.wall("hall_wall", -44, -44, -32, 32, H, [(2, 1.2, 2.2)])
    s.wall("hall_wall", -20, -20, -32, 32, H, [(-20, 2, 2.4), (16, 1.2, 2.2)] + [(-4, 2.4, 6.2, 3.6)])
    s.box("hall_roof", "roof", -44.3, -19.7, -32.3, 32.3, H, H + .5)
    for x, zs in ((-40, (-22, -10.5, 4, 20)), (-35.5, (-16, 0, 14, 26)), (-31, (-22, -10.5, 6, 20)), (-26.5, (-15, 1, 18.5))):
        for z in zs:
            for dz in (-2, 2): s.rack(x, z + dz)
    for x, z in ((-36.7, -24), (-38.7, 8), (-37.5, -10), (-32.2, 20), (-28.7, -20), (-27.7, 13.5), (-24.4, -8), (-24.4, 6.5), (-24.4, 23.5), (-24.4, -23.5), (-34.6, 9)):
        s.at("hall_pier", "concrete", x, z, 1.2, 1.2, H)
    # fire wall across the hall: it cuts the 62 m view, two offset doors below and one on the gallery
    s.wall("fire_wall", -43.7, -20.3, -6, -6, H, [(-38, 2, 2.4), (-28.1, 2, 2.4), (-22.6, 1.6, 6.2, 3.6)], t=.5)
    s.box("gallery_screen", "concrete", -23.7, -21.7, 7.6, 8, 3.6, 6); s.box("gallery_screen", "concrete", -22.1, -20.3, 16, 16.4, 3.6, 6)
    s.box("env_walkway", "walk", -23.7, -20.3, -30, 30, 3.4, 3.6)
    for z0, z1 in ((-30, -5.4), (-2.6, 30)): s.box("walk_rail", "thin", -23.8, -23.7, z0, z1, 3.6, 4.6)
    for z in (-29, 28):                         # climbs up to the gallery
        s.at("env_step", "concrete", -25.9, z, 1.6, 2, 1.2); s.at("env_step", "concrete", -24.5, z, 1.4, 2, 2.4)
    s.solids = [q for q in s.solids if not (q["name"] == "walk_rail")]
    for z0, z1 in ((-27.6, -5.4), (-2.6, 26.6)): s.box("walk_rail", "thin", -23.8, -23.7, z0, z1, 3.6, 4.6)
    s.rack(-22.2, 22, "z", 2)
    # ---- Hall B, east: open floor, roof fallen in ----
    s.wall("hall_wall", 16, 40, -20, -20, H, [(30, 2, 2.4)])
    s.wall("hall_wall", 16, 40, 36, 36, H, [(25, 4, 4)])
    s.wall("hall_wall", 40, 40, -20, 36, H, [(6, 1.2, 2.2), (-12, 1.2, 2.2), (20.5, 3, 2.6)])
    s.box("alcove", "concrete", 40.3, 43, 18.4, 19, 0, 3.2); s.box("alcove", "concrete", 40.3, 43, 22, 22.6, 0, 3.2); s.box("alcove", "concrete", 42.4, 43, 19, 22, 0, 3.2); s.box("alcove_roof", "roof", 40.3, 43, 18.4, 22.6, 3.2, 3.6)
    for z in (-16, -8, 0, 8, 16): s.box("portal_leg", "concrete", 38.5, 39.7, z - .4, z + .4, 0, H); s.box("portal_leg", "concrete", 16.3, 17.1, z - .4, z + .4, 3.6, H) if z < 18 else None
    for z in (-16, -8, 0, 8, 16): s.box("portal_beam", "roof", 16.3, 39.7, z - .4, z + .4, H - 1, H)
    s.wall("hall_wall", 16, 16, -20, 36, H, [(-12, 2, 2.4), (24, 4, 4)] + [(-4, 2.4, 6.2, 3.6)])
    s.box("hall_roof", "roof", 15.7, 40.3, -20.3, -1, H, H + .5)
    s.box("hall_roof", "roof", 15.7, 40.3, 19, 36.3, H, H + .5)
    s.box("env_walkway", "walk", 16.3, 19.3, -19.7, 18, 3.4, 3.6)
    s.box("walk_rail", "thin", 19.3, 19.4, -16.8, 18, 3.6, 4.6)
    s.at("env_step", "concrete", 21, -18.4, 1.4, 2, 2.4); s.at("env_step", "concrete", 22.5, -18.4, 1.6, 2, 1.2)
    s.at("env_step", "concrete", 17.6, 19.2, 2.2, 1.4, 2.4); s.at("env_step", "concrete", 17.6, 20.6, 2.2, 1.4, 1.2)
    s.at("roof_slab", "concrete", 30, 8, 6, 4, 1.0); s.at("roof_slab", "concrete", 32, 8.4, 2, 3, 2.2)     # fallen roof, climbable, wheels can't
    s.at("roof_slab", "concrete", 24.5, 14, 3, 2, 1.2)
    s.drum(25, -10, "x"); s.drum(34, -9, "z"); s.drum(36, 17, "x"); s.drum(26.3, 2, "z")
    s.high(29, -3, "x", 4); s.low(36, 0, "z"); s.low(27, 20, "x"); s.high(25.6, 28.5, "z")
    s.rack(38.6, -5); s.rack(38.6, 12)
    # switch room: the best loot, two doors, roof you can stand on
    s.wall("switch_wall", 28, 39.7, 25, 25, 3.2, [(31, 1.2, 2.2)], t=.4)
    s.wall("switch_wall", 28, 28, 25, 35.7, 3.2, [(33, 1.2, 2.2)], t=.4)
    s.box("switch_roof", "roof", 27.8, 39.7, 24.8, 35.7, 3.2, 3.6)
    s.at("env_cable_rack", "thin", 34, 30.4, 5, 1, 2.4)
    s.at("env_step", "concrete", 26.8, 28, 1.6, 2.4, 1.2); s.at("env_step", "concrete", 37.6, 23.8, 3, 1.6, 2.4); s.at("env_step", "concrete", 35, 23.8, 2, 1.6, 1.2)
    # ---- yard between the halls ----
    s.box("env_walkway", "walk", -20.3, 16.3, -5.2, -2.8, 3.4, 3.6)
    for z in (-5.2, -2.9): s.box("walk_rail", "thin", -20, 16, z, z + .1, 3.6, 4.6)
    for x in (-6, 14): s.at("env_walkway_post", "concrete", x, -4, 1.2, 1.2, 3.4)
    s.high(-14, -24, "x", 4); s.high(3, -20, "x", 4); s.canopy(-6, -31); s.low(11, -27, "z"); s.low(-16, -11, "x"); s.drum(-1.2, -11, "x"); s.drum(14.2, -10, "x")
    s.high(-3, 4, "x", 4); s.low(13.6, 5, "z"); s.low(-15.5, 3, "z"); s.high(0, 21.5, "z", 4); s.low(.4, 8, "z"); s.canopy(-4, 9.2, 5, 5); s.drum(-15, 22, "z"); s.canopy(-4.4, 31.6, 5, 5)
    # ---- north apron ----
    s.high(-24, -40, "x", 4); s.low(-34, -39, "x"); s.low(4, -38, "x"); s.high(18, -34, "x", 4); s.low(30, -30, "x"); s.pad(24, -40); s.low(-46, -38, "z"); s.high(42, -36, "z")
    # ---- south landing, where the sea cables come in ----
    s.pad(6, 40, 6, 4); s.high(7, 33.5, "x", 4); s.high(-18, 40, "x", 4); s.low(-3, 36, "x"); s.low(15, 43, "x"); s.high(30, 42, "x", 4); s.low(-29, 42, "x"); s.high(-42, 40, "z"); s.low(40, 42, "z")
    
    # ---- outside the halls ----
    for x in (-52,): s.low(x, -24, "z"); s.high(x, -8, "z", 4); s.low(x, 8, "x"); s.high(x, 24, "z", 4)
    for x in (50,): s.high(x, -20, "z", 4); s.low(x, -4, "z"); s.pad(x + 1, 10); s.high(x, 26, "z", 4)
    # ---- loot, robots, exits ----
    s.loot("loot_cabinet", -43.3, -26, turn=True, label="copper, tools"); s.loot("loot_cabinet", -43.3, 14, turn=True, label="copper, tools"); s.loot("loot_case", -22, 20, y=3.6, label="ammunition")
    s.loot("loot_case", 41.6, 20.5, turn=True, tier=2, label="gun coils"); s.loot("loot_case", 38.8, -18.4, turn=True, label="tools"); s.loot("loot_crate", 0, 25.8, label="copper cable", tier=1); s.loot("loot_case", 17.2, -8, y=3.6, turn=True, label="any"); s.loot("loot_case", 32.5, -40, label="any"); s.loot("loot_case", -41, 30.5, label="any"); s.loot("loot_case", -6, -31, label="any")
    s.loot("loot_cabinet", 39.2, 28, turn=True, tier=2, label="optics"); s.loot("loot_cabinet", 39.2, 33, turn=True, tier=2, label="optics"); s.loot("loot_case", 30, 34.9, tier=2, label="optics")
    s.loot("loot_case", 11.2, 16.4, y=-1.6, turn=True, tier=3, label="splice optics"); s.loot("loot_case", 9.6, 19.4, y=-1.6, tier=3, label="splice optics")
    for x, z, f in ((-37.8, 2, 0), (-28.7, 3, 180), (-33.3, 26.5, 90)): s.mark("Picker", x, z, face=f)
    s.mark("Drover", 5, -15.5, face=-60); s.mark("Drover", 28, 14, face=180); s.mark("Lark", 28, 6, y=12, face=40); s.mark("Lark", 34, 12, y=12, face=60); s.mark("Locker", 7, 29, face=0)
    s.mark("hatch", -42, -30)
    s.routes = [("open", "Quick and open", [(0, -47), (-1, -24), (6.5, -15), (6, 8), (-2, 20), (2, 33), (0, 47)]),
                ("covered", "Covered and slow", [(-32, -47), (-32, -30), (-25.9, -29, 1.2), (-22, -27, 3.6), (-22.6, -7.5, 3.6), (-22.6, -4.5, 3.6), (0, -4, 3.6), (18, -4, 3.6), (18.2, 17, 3.6), (17.6, 20.6, 1.2), (24, 24), (25, 37), (26, 47)]),
                ("low", "Low water only", [(-10, -47), (-10, -39.5, -1.6), (-10, -28, -1.6), (-10, -15.5, -1.6), (-10, -5, -1.6), (-10, 20, -1.6), (-10, 47, -.9)])]
    s.lanes = [(1, 13, -18, 27)]; s.upper = [("Hall A gallery", -23.6, -20.4, -29.8, 29.8, 5.1), ("Hall B gallery", 16.4, 19.2, -19.6, 18, 5.1)]
    s.zones = [("Hall A", -43.4, -20.6, -31.4, 31.4), ("Hall B", 16.6, 39.4, -19.4, 24.6), ("Yard", -19.6, 15.6, -30, 30)]
    s.labels = [("HALL A", -32, -28.2), ("HALL B", 30, -14.5), ("YARD", -1, -33), ("SWITCH ROOM", 34, 27.6), ("SPLICE VAULT", 9, 22.4), ("SOUTH LANDING", 0, 45.5), ("NORTH APRON", 6, -44)]
    s.section = ("z", -4)
    return s


def keelyard():
    s = Site("keelyard", "Keelyard", -6, -70, 106, -50, 50, floor=-2.8)
    # ---- dry dock: floor 2 m down, walls 3 m up, stepped sides of 1 m ----
    s.cut(-12, 12, -20, 36, -2)
    s.box("dock_wall", "concrete", -16, -12, -30, 36, 0, 3); s.box("dock_wall", "concrete", 12, 16, -30, 36, 0, 3)
    s.box("dock_head", "concrete", -12, 12, -30, -20, 0, 3)
    for i, top in enumerate((2, 1, 0, -1)):
        a = 12 - .8 * i
        for sg in (-1, 1): s.box("dock_step", "concrete", sg * a, sg * (a - .8), -20, 33, -2, top)
    for i, top in enumerate((2, 1, 0, -1)): s.box("dock_step", "concrete", -8.8, 8.8, -20 + .8 * i, -19.2 + .8 * i, -2, top)
    # gate with one leaf stuck open, and the ramp out to the sea side
    s.cut(-3, 5, 37, 47, -2)
    s.cut(-12, 12, 36, 37, -2)
    s.box("dock_gate", "concrete", -12, -2, 36, 37, -2, 3); s.box("dock_gate", "concrete", 4, 12, 36, 37, -2, 3)
    s.ramp("env_ramp", -3, 5, 37, 47, -2, 0, "z", base=-2.8)
    # climbs from the yard to the wall top: 1.2, 1.2, 0.6
    for x, sg in ((-16, -1), (16, 1)):
        for z in (-12, 22):
            s.at("env_step", "concrete", x + sg * .8, z, 1.6, 3, 2.4); s.at("env_step", "concrete", x + sg * 2.4, z, 1.6, 3, 1.2)
    for x0, x1 in ((-16, -15.8), (15.8, 16)):
        for z0, z1 in ((-29, -15), (-9, 0), (10, 19)): s.box("wall_parapet", "concrete", x0, x1, z0, z1, 3, 4.0)
    # ---- the barge on keel blocks ----
    for z in range(-14, 24, 4):
        for x in (-3.6, 0, 3.6): s.at("env_keel_block", "concrete", x, z, 1.2, 1.6, 1.4, -2)
    s.box("barge_floor", "hull", -6, 6, -16, 24, -.6, 0)
    s.wall("barge_side", -5.8, -5.8, -16, 24, 7, [(-8, 3, 3), (12, 3, 2.6), (2, 2.4, 6.2, 3)], t=.4, kind="hull")
    s.wall("barge_side", 5.8, 5.8, -16, 24, 7, [(16, 3, 3), (-6, 3, 2.6), (2, 2.4, 6.2, 3)], t=.4, kind="hull")
    s.box("barge_end", "hull", -5.6, 5.6, -16, -15.6, 0, 7); s.box("barge_end", "hull", -5.6, 5.6, 23.6, 24, 0, 7)
    s.wall("barge_bulkhead", -5.6, 5.6, -3, -3, 7, [(-3.6, 1.6, 2.4), (3.6, 1.2, 5.4, 3)], t=.4, kind="hull"); s.wall("barge_bulkhead", -5.6, 5.6, 9, 9, 7, [(3.6, 1.6, 2.4), (-3.6, 1.2, 5.4, 3)], t=.4, kind="hull")
    s.box("barge_deck", "roof", -6, 6, -16, 6, 7, 7.3)
    s.box("env_walkway", "walk", -5.6, 5.6, -1, 5, 2.8, 3)       # the middle deck, joined to both walls
    s.box("env_walkway", "walk", 2.4, 5.6, -12, -1, 2.8, 3); s.box("env_walkway", "walk", -5.6, -2.4, 5, 18, 2.8, 3)
    for sg in (-1, 1): s.box("env_walkway", "walk", sg * 5.6, sg * 12, .8, 3.2, 2.8, 3)
    s.box("env_walkway", "walk", -9.8, -6, -9.5, -6.5, -.2, 0); s.box("env_walkway", "walk", 6, 9.8, 14.5, 17.5, -.2, 0)   # planks into the hold
    s.box("env_walkway", "walk", 6, 9.8, -7.5, -4.5, -.2, 0); s.box("env_walkway", "walk", -9.8, -6, 10.5, 13.5, -.2, 0)
    s.at("env_step", "concrete", -3.9, 19, 2, 1.8, 1.2); s.at("env_step", "concrete", 4.2, -13.3, 2, 1.8, 1.2)
    s.at("hold_crate", "thin", 2, 14, 2, 2, 2.4); s.at("hold_crate", "thin", -2, -10, 2, 2, 2.4); s.low(0, 20.5, "x"); s.low(-3.8, 2.5, "z")
    # ---- control cabin on the dock head ----
    s.wall("cabin_wall", -5, 5, -28.8, -28.8, 3, [(-3, 1.2, 2.2)], t=.4, y=3); s.wall("cabin_wall", -5, 5, -22.2, -22.2, 3, [(3, 1.2, 2.2), (-2, 2.4, 2.2, 1.2)], t=.4, y=3)
    s.wall("cabin_wall", -5, -5, -28.6, -22.4, 3, t=.4, y=3); s.wall("cabin_wall", 5, 5, -28.6, -22.4, 3, t=.4, y=3)
    s.box("cabin_roof", "roof", -5.2, 5.2, -29, -22, 6, 6.3)
    s.at("cabin_desk", "thin", -1, -25.5, 3, 1, 1.2, 3)
    # ---- repair bays, west ----
    bx0, bx1 = -64, -48
    s.wall("bay_back", bx0, bx0, -36, 12, 8, [(-28, 1.2, 2.2), (4, 1.2, 2.2)])
    for z in (-36, 12): s.wall("bay_wall", bx0, bx1, z, z, 8)
    for z in (-20, -4): s.wall("bay_wall", bx0, bx1, z, z, 8, [(-60 if z < -10 else -55, 1.6, 2.4)])
    s.box("bay_roof", "roof", bx0 - .3, bx1, -36.3, 12.3, 8, 8.5)
    for z in (-36, -20, -4, 12): s.at("bay_pier", "concrete", bx1 + .6, z, 1.2, 1.6, 8.5)
    s.pad(-58, -28, 5, 4); s.pad(-57, 5, 5, 4); s.rack(-52, -33, "x"); s.rack(-62.6, -12, "z"); s.at("bay_bench", "thin", -55, -8, 4, 1.2, 1.2); s.low(-52, -14, "z"); s.high(-51, 0, "z"); s.high(-58, -14, "x"); s.low(-51, -26, "z")
    s.box("crane_rail", "roof", -48, -16, -12.6, -11.4, 7.6, 8.5); s.at("crane_post", "concrete", -30, -12, 1.2, 1.2, 7.6)
    # ---- west yard ----
    s.cut(-27, -24, -50, -6, -1.6)
    for z in (-34, -18): s.box("env_slab", "concrete", -27.4, -23.6, z - 2, z + 2, -.3, 0)
    for z, x in ((-7, -25.5), (-25, -26.4), (-41, -24.6)): s.at("env_step", "concrete", x, z, 3 if z == -7 else 1.2, 2, .8, -1.6)
    s.ramp("env_ramp", -27, -24, -50, -46, -.6, -1.6, "z", base=-2.8)
    s.low(-40, -30, "z"); s.high(-36, -22, "z", 4); s.low(-42, -16, "x"); s.high(-38, -5, "x", 4); s.low(-20.5, -22, "z"); s.pad(-30, 3); s.low(-47.6, 6, "z"); s.high(-24, 5, "z", 4); s.low(-20.5, 13, "x")
    s.at("scrap_row", "thin", -30, 18, 8, 2, 2.4); s.at("scrap_row", "thin", -48, 24, 2, 8, 2.4); s.high(-27, 26, "x", 4); s.low(-34.4, 27, "z"); s.pad(-60, 38); s.low(-24, 36, "x"); s.high(-44, 42, "x", 4); s.low(-20, -38, "x"); s.high(-50, -42, "x", 4); s.low(-56, -43, "x"); s.low(-60, 22, "x")
    s.high(-14, 43, "x", 4); s.low(-7, -38, "x"); s.high(6, -42, "x", 4); s.low(12, 44, "x")
    # ---- east apron: the Bulwark's ground ----
    for x, z, a in ((26, -36, "x"), (40, -34, "z"), (22.5, -20, "z"), (34, -20, "x"), (47, -19, "x"), (27, -6, "x"), (40, -4, "z"), (22.5, 8, "z"), (48, 7, "z"), (33, 9, "x"), (42, 22, "x"), (32, 30, "x"), (49.4, 33, "z"), (34, 41, "x")): s.low(x, z, a, 4 if (x + z) % 4 == 0 else 2)
    for x, z, a in ((32, -29, "x"), (45, -27, "z"), (28, -13, "z"), (39, -13, "z"), (33, 0, "z"), (46, -1, "x"), (27, 15, "x"), (38, 15, "z"), (31, 23, "z"), (47, 27, "x"), (39, 32, "x"), (22, 40, "z")): s.high(x, z, a, 4)
    s.canopy(44, 14); s.canopy(35, -38); s.canopy(26, 4, 5, 5, "z"); s.canopy(26, 36.5); s.canopy(46, -11)
    s.canopy(-31, 11); s.canopy(-30, 32); s.canopy(46, 41); s.canopy(-40, -36); s.canopy(-35.6, -13, 5, 5, "z"); s.canopy(-54, 28)
    # ---- the Gantry's ground: 40 x 40 m open, cover round the edge ----
    for x, z, a, hi in ((64, -16, "z", 1), (64, -6, "z", 0), (64, 5, "z", 1), (64, 16, "z", 0), (70, -21.5, "x", 0), (98, -21.5, "x", 1), (70, 21.5, "x", 1), (98, 21.5, "x", 0), (105, -12, "z", 1), (105, 1, "z", 0), (105, 13, "z", 1)):
        (s.high if hi else s.low)(x, z, a, 4)
    s.canopy(69, -28); s.canopy(100, 28); s.canopy(69, 28); s.canopy(100, -28)
    s.low(72, -40, "x"); s.high(97, -40, "x", 4); s.low(72, 40, "x"); s.high(98, 41, "x", 4); s.high(57, -30, "x", 4); s.low(57, -41, "x"); s.high(57, 40, "x", 4)
    # ---- loot, robots, exits ----
    s.loot("loot_cabinet", -4.4, -26, y=3, turn=True, tier=3, label="weapon plans, ledger pages"); s.loot("loot_case", 3.6, -28.1, y=3, tier=3, label="weapon plans")
    s.loot("loot_case", -4.4, 22, y=0, turn=True, tier=2, label="gun parts"); s.loot("loot_case", 0, -14.6, y=0, tier=2, label="gun parts")
    s.loot("loot_crate", -6.5, 31, y=-2, tier=3, label="power cells"); s.loot("loot_crate", 7, 28, y=-2, tier=3, label="power cells")
    for z in (-31, -10, 9.5): s.loot("loot_cabinet", -63.3, z, turn=True, tier=1, label="motors, tools")
    s.loot("loot_crate", 44, 14, tier=1, label="scrap, ammunition"); s.loot("loot_case", 35, -38, tier=1, label="any"); s.loot("loot_case", 69, 28, tier=2, label="any"); s.loot("loot_case", 100, -28, tier=2, label="any"); s.loot("loot_case", -31, 11, label="any"); s.loot("loot_case", -58, -28, y=1, label="any"); s.loot("loot_case", -7.8, 34.5, y=-2, tier=3, label="any")
    s.mark("Drover", -44, -26, face=-90); s.mark("Drover", -42, 0, face=-60); s.mark("Drover", 0, 32, y=-2, face=180); s.mark("Locker", -41, 37.5, face=0); s.mark("Locker", 56.5, 27, face=0)
    s.mark("Picker", -1.8, 0, y=-2, face=180); s.mark("Picker", 1.8, 8, y=-2, face=0); s.mark("Lark", 0, 14, y=13, face=20); s.mark("Lark", -34, -8, y=12, face=-70)
    s.mark("Bulwark", 40, 4.5, face=70); s.mark("Gantry", 84, -4, face=0)
    s.routes = [("open", "Quick and open", [(-6, -49), (18.5, -33), (25, -25), (37, -16), (43.5, 3), (36, 19), (30, 28), (20, 45), (18, 49)]),
                ("covered", "Covered and slow", [(-25.5, -49, -.8), (-25.5, -20, -1.6), (-25.5, -7, -.8), (-19, -12), (-18.4, -12, 1.2), (-14, -10, 3), (-14, 2, 3), (-4, 2, 3), (4, 2, 3), (14, 2, 3), (14, 20, 3), (18.4, 22, 1.2), (20, 36), (18, 49)]),
                ("low", "Low water only", [(-4, -49), (-18.5, -34), (-19, -12), (-18.4, -12, 1.2), (-14, -12, 3), (-7.6, -12, -2), (-1.8, -5, -2), (-1.8, 18, -2), (0, 30, -2), (1, 49)])]
    s.zones = [("Barge hold", -5.6, 5.6, -15.6, 23.6), ("West yard", -47, -17, -40, 40), ("East apron", 17, 50, -40, 42), ("Gantry ground", 64, 104, -20, 20), ("Repair bays", -63.6, -48.5, -35.6, 11.6)]
    s.lane = dict(x0=76, x1=92, z0=-50, z1=50, arena=(64, 104, -20, 20))
    s.lanes = [(-46.7, -34.7, -3, 35), (50.5, 62.5, -22, 23)]
    s.labels = [("REPAIR BAYS", -56, -38.2), ("WEST YARD", -37, 36.5), ("DRY DOCK AND BARGE", 0, 34.6), ("CONTROL CABIN", 0, -31.6), ("EAST APRON", 34, 46.5), ("GANTRY GROUND", 84, 24)]
    s.section = ("z", 2)
    return s

SITES = {"cable-halls": cable_halls, "keelyard": keelyard}

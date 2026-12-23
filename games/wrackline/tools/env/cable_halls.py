"""Cable Halls: two big halls with a yard between, ducts and trenches below, a covered bridge above. Ground -4 m."""
import numpy as np
from place import Site
import dress as D


def layout():
    s = Site("cable-halls", "Cable Halls", -4, -60, 60, -48, 48)
    H = 10
    # --- Trench, splice vault and the crawl ducts, 1.6 m down. Of two that overlap the first counts ---
    s.cut(-11.5, -8.5, -17, -14, -1.6)                      # the way out half way along the long duct, open to the sky
    s.cut(-11.5, -8.5, 4, 48, -1.6)                         # trench from the sea side, 3 m clear
    s.cut(-13.1, -11.5, 12, 48, -2.1)                       # gutter beside it for three sea cables
    s.cut(19.5, 22.5, 20, 48, -1.6)                         # cable channel into Hall B, under its south wall
    s.cut(-8.5, 6, 14, 17, -1.6)                            # branch east to the vault
    s.cut(6, 12, 11, 20, -1.6)                              # splice vault, half roofed
    s.cut(-10.8, -9.2, -38, 4, -1.6, True)                  # long duct north
    s.cut(-11.5, -8.5, -41, -38, -1.6)                      # its north mouth
    s.cut(-25, -11.5, 9.2, 10.8, -1.6, True)                # duct west into Hall A
    s.cut(-28, -25, 8.5, 11.5, -1.6)                        # its mouth in there
    for x, z, w, d in ((-9.1, 6, 1.2, 2), (-9.1, -39.5, 1.2, 1.6), (-10.9, -15.5, 1.2, 1.6), (-27.4, 10, 1.2, 1.6), (11.4, 12, 1.2, 2), (6.6, 19, 1.2, 2)):
        s.at("step", "concrete", x, z, w, d, .8, -1.6)
    s.ramp("ramp", -11.5, -8.5, 41.5, 48, -1.6, 0, "z", base=-2); s.ramp("ramp", 19.5, 22.5, 41.5, 48, -1.6, 0, "z", base=-2)
    s.ramp("cable_ramp", -13.1, -11.5, 41.5, 48, -1.6, 0, "z", base=-2.4)
    s.at("step", "concrete", 21, 21, 3, 2, .8, -1.6)
    for x0, x1, z0, z1 in ((19.2, 22.8, 22, 26), (19.2, 22.8, 39, 41.4), (-13.4, -8.2, 23, 26.2), (-13.4, -8.2, 37, 39.4), (-2.6, .6, 13.7, 17.3)):
        s.box("slab", "concrete", x0, x1, z0, z1, -.3, 0)   # 4 m for machines, 2.4 m for feet
    s.box("lintel", "concrete", 19.0, 23.0, 35.7, 36.3, -.6, 0)          # carries Hall B's wall over the channel
    for i in range(3): s.box("sea_cable", "small", -13.05 + i * .52, -12.55 + i * .52, 12, 41.5, -2.1, -1.6)
    s.box("vault_roof", "roof", 5.6, 12.4, 14.6, 20.4, 0, .3)

    # --- Hall A, west: racks, close range, a whole roof ---
    s.surface(-60, 60, -36, 48, "floor"); s.surface(-60, -47, -48, 48, "silt"); s.surface(44, 60, -48, 48, "silt")
    s.wall("hall_wall", -44, -20, -32, -32, H, [(-32, 2, 2.4)])
    s.wall("hall_wall", -44, -20, 32, 32, H, [(-38, 2, 2.4)])
    s.wall("hall_wall", -44, -44, -32, 32, H, [(2, 1.2, 2.2)])
    s.wall("hall_wall", -20, -20, -32, 32, H, [(-20, 2, 2.4), (16, 1.2, 2.2), (-4, 2.4, 6.2, 3.6)])
    s.box("hall_roof", "roof", -44.3, -19.7, -32.3, 32.3, H, H + .5)
    for x, zs in ((-40, (-22, -10.5, 4, 20)), (-35.5, (-16, 0, 14, 26)), (-31, (-22, -10.5, 6, 20)), (-26.5, (-15, 1, 18.5))):
        for z in zs:
            for dz in (-2, 2): s.rack(x, z + dz)
    for x, z in ((-36.7, -24), (-38.7, 8), (-37.5, -10), (-32.2, 20), (-28.7, -20), (-27.7, 13.5), (-24.4, -8), (-24.4, 6.5), (-24.4, 23.5), (-24.4, -23.5), (-34.6, 9)):
        s.at("hall_pier", "concrete", x, z, 1.2, 1.2, H)
    # a fire wall cuts the 62 m view: two offset doors below, one on the gallery
    s.wall("fire_wall", -43.7, -20.3, -6, -6, H, [(-38, 2, 2.4), (-28.1, 2, 2.4), (-22.6, 1.6, 6.2, 3.6)], t=.5)
    s.box("gallery_screen", "concrete", -23.7, -21.7, 7.6, 8, 3.6, 6); s.box("gallery_screen", "concrete", -22.1, -20.3, 16, 16.4, 3.6, 6)
    s.box("walkway", "walk", -23.7, -20.3, -30, 30, 3.4, 3.6)
    for z in (-29, 28):                                     # climbs up to the gallery
        s.at("step", "concrete", -25.9, z, 1.6, 2, 1.2); s.at("step", "concrete", -24.5, z, 1.4, 2, 2.4)
    for z0, z1 in ((-27.6, -5.4), (-2.6, 26.6)): s.box("walk_rail", "thin", -23.8, -23.7, z0, z1, 3.6, 4.6)
    s.rack(-22.2, 22, "z", 2)

    # --- Hall B, east: open floor, the roof fallen in ---
    s.wall("hall_wall", 16, 40, -20, -20, H, [(30, 2, 2.4)])
    s.wall("hall_wall", 16, 40, 36, 36, H, [(25, 4, 4)])
    s.wall("hall_wall", 40, 40, -20, 36, H, [(6, 1.2, 2.2), (-12, 1.2, 2.2), (20.5, 3, 2.6)])
    s.wall("hall_wall", 16, 16, -20, 36, H, [(-12, 2, 2.4), (24, 4, 4), (-4, 2.4, 6.2, 3.6)])
    s.box("alcove", "concrete", 40.3, 43, 18.4, 19, 0, 3.2); s.box("alcove", "concrete", 40.3, 43, 22, 22.6, 0, 3.2); s.box("alcove", "concrete", 42.4, 43, 19, 22, 0, 3.2); s.box("alcove_roof", "roof", 40.3, 43.1, 18.3, 22.7, 3.2, 3.6)
    for z in (-16, -8, 0, 8, 16):
        s.box("portal_leg", "concrete", 38.5, 39.7, z - .4, z + .4, 0, H); s.box("portal_leg", "concrete", 16.3, 17.1, z - .4, z + .4, 3.6, H)
        s.box("portal_beam", "roof", 16.3, 39.7, z - .4, z + .4, H - 1, H, leg=(.8, 1.2))
    s.box("hall_roof", "roof", 15.7, 40.3, -20.3, -1, H, H + .5)
    s.box("hall_roof", "roof", 15.7, 40.3, 19, 36.3, H, H + .5)
    s.box("walkway", "walk", 16.3, 19.3, -19.7, 18, 3.4, 3.6)
    s.box("walk_rail", "thin", 19.3, 19.4, -16.8, 18, 3.6, 4.6)
    s.at("step", "concrete", 21, -18.4, 1.4, 2, 2.4); s.at("step", "concrete", 22.5, -18.4, 1.6, 2, 1.2)
    s.at("step", "concrete", 17.6, 19.2, 2.2, 1.4, 2.4); s.at("step", "concrete", 17.6, 20.6, 2.2, 1.4, 1.2)
    s.at("fallen_slab", "concrete", 30, 8, 6, 4, 1.0); s.at("fallen_slab", "concrete", 32, 8.4, 2, 3, 2.2); s.at("fallen_slab", "concrete", 24.5, 14, 3, 2, 1.2)
    s.drum(25, -10, "x"); s.drum(34, -9, "z"); s.drum(36, 17, "x"); s.drum(26.3, 2, "z")
    s.high(29, -3, "x", 4); s.low(36, 0, "z"); s.low(27, 20, "x"); s.high(25.6, 28.5, "z")
    s.rack(38.0, -5); s.rack(38.0, 12)
    # switch room: the best loot, two doors, a roof to stand on
    s.wall("switch_wall", 28, 39.7, 25, 25, 3.2, [(31, 1.2, 2.2)], t=.4)
    s.wall("switch_wall", 28, 28, 25, 35.7, 3.2, [(33, 1.2, 2.2)], t=.4)
    s.box("switch_roof", "roof", 27.8, 39.7, 24.8, 35.7, 3.2, 3.6)
    s.at("switch_bank", "thin", 34, 30.4, 5, 1, 2.4)
    s.at("step", "concrete", 26.8, 28, 1.6, 2.4, 1.2); s.at("step", "concrete", 37.6, 23.8, 3, 1.6, 2.4); s.at("step", "concrete", 35, 23.8, 2, 1.6, 1.2)

    # --- The yard, and the covered bridge over it: 2.4 m clear between the rails, 3 m to its roof ---
    s.box("walkway", "walk", -20.3, 16.3, -5.3, -2.7, 3.4, 3.6)
    for z in (-5.3, -2.8): s.box("walk_rail", "thin", -19.7, 15.7, z, z + .1, 3.6, 4.6)
    s.box("bridge_roof", "roof", -19.7, 15.7, -5.7, -2.3, 6.6, 6.9)
    for x in (-6, 14): s.at("walkway_post", "concrete", x, -4, 1.2, 1.2, 3.4)
    for x in (-18, -12, -6, 0, 6, 14):
        for z in (-5.4, -2.6): s.at("bridge_post", "thin", x, z, .16, .16, 3.0, 3.6)
    s.high(-14, -24, "x", 4); s.high(3, -20, "x", 4); s.canopy(-6, -31); s.low(11, -27, "z"); s.low(-16, -11, "x"); s.drum(-1.2, -11, "x"); s.drum(14.2, -10, "x")
    s.high(-3, 4, "x", 4); s.low(13.6, 5, "z"); s.low(-15.5, 3, "z"); s.high(0, 21.5, "z", 4); s.low(.4, 8, "z"); s.canopy(-4, 9.2, 5, 5); s.drum(-15, 22, "z"); s.canopy(-4.4, 31.6, 5, 5)
    # north apron
    s.high(-24, -40, "x", 4); s.low(-34, -39, "x"); s.low(4, -38, "x"); s.high(18, -34, "x", 4); s.low(30, -30, "x"); s.pad(24, -40); s.low(-46, -38, "z"); s.high(42, -36, "z")
    # south landing, where the sea cables come in
    s.pad(6, 40, 6, 4); s.high(7, 33.5, "x", 4); s.high(-18, 40, "x", 4); s.low(-3, 36, "x"); s.low(15, 43, "x"); s.high(30, 42, "x", 4); s.low(-29, 42, "x"); s.high(-42, 40, "z"); s.low(40, 42, "z")
    # outside the halls
    s.low(-52, -24, "z"); s.high(-52, -8, "z", 4); s.low(-52, 8, "x"); s.high(-52, 24, "z", 4); s.high(50, -20, "z", 4); s.low(50, -4, "z"); s.pad(51, 10); s.high(50, 26, "z", 4)

    # --- Loot, machines, ways out ---
    W, E, N, S = 90, -90, 0, 180                            # the way a piece looks
    s.loot("loot_cabinet", -43.3, -26, yaw=E, label="copper, tools"); s.loot("loot_cabinet", -43.3, 14, yaw=E, label="copper, tools"); s.loot("loot_case", -22, 20, y=3.6, label="ammunition")
    s.loot("loot_case", 41.6, 20.5, yaw=W, tier=2, label="gun coils"); s.loot("loot_case", 38.8, -18.4, yaw=W, label="tools"); s.loot("loot_crate", 0, 25.8, label="copper cable"); s.loot("loot_case", 17.0, -11.6, y=3.6, yaw=E, label="any")
    s.loot("loot_case", 32.5, -40, label="any"); s.loot("loot_case", -41, 30.5, label="any"); s.loot("loot_case", -6, -31, label="any")
    s.loot("loot_cabinet", 39.2, 28, yaw=W, tier=2, label="optics"); s.loot("loot_cabinet", 39.2, 33, yaw=W, tier=2, label="optics"); s.loot("loot_case", 30, 34.9, tier=2, label="optics")
    s.loot("loot_case", 11.2, 16.4, y=-1.6, yaw=W, tier=3, label="splice optics"); s.loot("loot_case", 9.6, 19.4, y=-1.6, tier=3, label="splice optics")
    s.thing("bodkin_round", -29, -29.5, count=24); s.thing("limpet_charge", 36, 27, count=2); s.thing("stim", 9, 13); s.thing("bandage", -5, 31.6, count=2); s.thing("bodkin_round", 22, 30, count=24); s.thing("fog_pot", -22.4, -20, 3.6)
    s.post("cable halls picker 1", "Picker", -37.8, 2, yaw=S, route=[(-37.8, 13), (-33.3, 20), (-33.3, 3)])
    s.post("cable halls picker 2", "Picker", -28.7, 3, yaw=N, route=[(-28.7, 9.5), (-28.9, 25)])
    s.post("cable halls picker 3", "Picker", -33.3, -14, yaw=S, route=[(-33.3, -26), (-26.2, -26), (-28.7, -9)])
    s.post("cable halls yard drover", "Drover", 5, -15.5, yaw=S, route=[(6, 9), (-7.5, .5), (-6.5, -19)])
    s.post("cable halls hall drover", "Drover", 28, 13.5, yaw=N, route=[(34.5, 12), (33, 2.8), (22, -4), (22, 10)])
    s.post("cable halls lark 1", "Lark", 28, 6, 12); s.post("cable halls lark 2", "Lark", 34, 12, 12, yaw=60)
    s.post("cable halls locker", "Locker", 7, 28.5, yaw=N, route=[(3.4, 28.5), (12.5, 28.5)])
    s.exit("Hatch", "Service hatch", -42, -30)

    # --- Rooms, lamps ---
    s.room("Hall A", -43.7, -20.3, -31.7, 31.7, 0, 10); s.room("Hall B, north", 16.3, 39.7, -19.7, -1, 0, 10, "dim"); s.room("Hall B, south", 16.3, 39.7, 19, 35.7, 0, 10, "dim"); s.room("Switch room", 28.2, 39.7, 25.2, 35.7, 0, 3.2)
    s.room("Long duct", -10.8, -9.2, -38, 4, -1.6, -.3); s.room("Duct to Hall A", -25, -11.5, 9.2, 10.8, -1.6, -.3); s.room("Splice vault", 6, 12, 14.6, 20, -1.6, 0)
    for z in (-26, -14, 1, 12, 24):
        s.lamp(-33.3, 7.4, z, 9, 17); s.lamp(-22, 7.4, z + 4, 5, 10)
    for z in (-14, -5): s.lamp(29, 7.9, z, 9, 16)
    s.lamp(33, 2.98, 28, 5, 9); s.lamp(24, 7.9, 28, 9, 15); s.lamp(41.7, 2.98, 20.5, 3, 6); s.lamp(-6, 2.8, -31, 3, 6)
    for x, z, y, w in ((-20 + .47, -17.6, 3.1, E), (-20 + .47, 13.6, 3.1, E), (16 - .47, -14.4, 3.1, W), (16 - .47, 20.6, 3.1, W), (-29.6, -32.47, 3.1, N), (32.4, -20.47, 3.1, N), (21.6, 36.47, 3.1, S), (-35.6, 32.47, 3.1, S), (9, 19.95, -.5, N), (-39.5, -6.42, 3.1, N), (-26.4, -5.58, 3.1, S)):
        s.lamp(x, y, z, 3, 8, down=False, mount="wall", yaw=w)
    # --- For check.py ---
    s.routes = [("open", "Quick and open", [(0, -47), (-1, -24), (6.5, -15), (6, 8), (-2, 20), (2, 33), (0, 47)]),
                ("covered", "Covered and slow", [(-32, -47), (-32, -30), (-25.9, -29, 1.2), (-22, -27, 3.6), (-22.6, -7.5, 3.6), (-22.6, -4.5, 3.6), (0, -4, 3.6), (18, -4, 3.6), (18.2, 17, 3.6), (17.6, 20.6, 1.2), (24, 24), (25, 37), (26, 47)]),
                ("low", "Low water only", [(-10, -47), (-10, -39.5, -1.6), (-10, -28, -1.6), (-10, -15.5, -1.6), (-10, -5, -1.6), (-10, 20, -1.6), (-10, 47, -.2)])]
    s.lanes = [(1, 13, -18, 27)]; s.upper = [("Hall A gallery", -23.6, -20.4, -29.8, 29.8, 5.1), ("Hall B gallery", 16.4, 19.2, -19.6, 18, 5.1)]
    s.zones = [("Hall A", -43.4, -20.6, -31.4, 31.4), ("Hall B", 16.6, 39.4, -19.4, 24.6), ("Yard", -19.6, 15.6, -30, 30)]
    s.shot("yard", (8, 1.7, 26), (-3, 2.4, -14), 65, 9); s.shot("hall b", (22.5, 1.7, 32), (31, 3.2, -8), 65, 9); s.shot("hall a", (-33.4, 1.7, 29), (-32.6, 2.2, -6), 62, 9)
    s.shot("trench", (-10.2, -.4, 34), (-9.6, .6, 0), 65, 9); s.shot("bridge", (-17, 5.3, -4), (10, 4.9, -4), 65, 9); s.shot("over", (52, 26, 46), (0, 0, -4), 55, 9)
    return s


@D.look("cable_ramp")
def cable_ramp(m, lo, hi, q):
    """The three sea cables come up out of the gutter and go under the sand."""
    m.face([(lo[0], -2.1, lo[2]), (hi[0], -2.1, lo[2]), (hi[0], -.45, hi[2]), (lo[0], -.45, hi[2])], (0, 1, 0), "deep")
    for i in range(3):
        x = lo[0] + .3 + i * .52
        m.tube([(x, -1.86, lo[2] - .2), (x, -1.8, lo[2] + .8), (x + .04, -1.1, lo[2] + 3.4), (x - .03, -.42, lo[2] + 5.8), (x - .1, -.12, hi[2] + .5), (x - .5, -.1, hi[2] + 2.5), (x - 1.0, -.25, hi[2] + 4.5)], .245, 12, "cable")


@D.look("switch_bank")
def switch_bank(m, lo, hi, q):
    """A row of sealed steel cabinets."""
    n = 5; w = (hi[0] - lo[0]) / n
    m.box((lo[0], lo[1], lo[2]), (hi[0], lo[1] + .12, hi[2]), .02, "seal")
    for i in range(n):
        a = lo[0] + i * w
        m.box((a + .01, lo[1] + .1, lo[2] + .04), (a + w - .01, hi[1], hi[2] - .04), .04, "steel", skip="")
        for z, sg in ((lo[2] + .04, -1), (hi[2] - .04, 1)):
            for y0, y1 in ((.25, 1.3), (1.4, 2.25)): m.box((a + .1, y0, z - .015), (a + w - .1, y1, z + .015), .012, "steel", skip="", near=True)
            m.box((a + w - .2, 1.05, z - .05), (a + w - .16, 1.2, z + .05), .008, "seal", near=True)
            for k in range(4): m.box((a + .2, 1.95 + k * .06, z - .022), (a + w - .2, 1.975 + k * .06, z + .022), .004, "seal", near=True)


@D.look("bridge_post")
def bridge_post(m, lo, hi, q): m.box(lo, hi, .03, "steel")


def extras(s, m):
    """What belongs to this place alone."""
    H = 10
    for z in (-28, -20, -12, 4, 12, 20, 28): D.portal(m, "x", z, .8, -43.7, -20.3, H, .9, 1.7)      # Hall A's frames
    for w in s.walls:
        if w["name"] != "hall_wall": continue
        D.pilasters(m, w)
        if w["at"] in (16, 40): D.coping(m, w)
    for z, out in ((-1, 1), (19, -1)): D.broken_edge(m, 15.9, 40.1, H, H + .5, z, out, 1.5)
    # pipes and boxes along the halls
    for x, sg, z0, z1 in ((-43.7, 1, -31, 0), (-43.7, 1, 4, 31), (39.7, -1, -19, 17)):
        for k, y in enumerate((3.3, 3.45, 3.6)): D.conduit(m, [(x + sg * .06, y, z0), (x + sg * .06, y, z1)], .04 if k else .055)
    for x, y, z, yaw in ((-43.7, 1.5, -12, -90), (-43.7, 1.5, 24, -90), (39.7, 1.5, 3, 90), (-19.7, 1.5, -8, -90), (-19.7, 1.5, 24, -90), (15.7, 1.5, 0, 90), (15.7, 1.5, 12, 90), (-27, 1.5, 31.7, 0), (22, 1.5, -20.3, 0)): D.junction(m, x, y, z, yaw)
    for x, sg, z in ((-19.7, 1, -10), (-19.7, 1, 6), (-19.7, 1, 26), (15.7, -1, 4), (15.7, -1, 30)):  # down pipes
        D.conduit(m, [(x + sg * .1, 9.8, z), (x + sg * .1, .25, z), (x + sg * .14, .08, z)], .075, 3)
    # the cables that go from the splice vault up into the racks and drums
    for i in range(3): m.tube([(-8.4 + i * .1, -1.45, 14.4 + i * .32), (-2, -1.47, 14.5 + i * .3), (5.5, -1.47, 14.4 + i * .3), (8, -1.4, 15.2 + i * .3), (10.4, -1.3, 17.2 + i * .25)], .11, 8, "cable")
    m.tube([(25.2, .12, -8.9), (24.0, .1, -6.4), (23.6, .1, -2), (22.4, .1, 3), (22.8, .1, 9), (21.6, .1, 16), (21.2, -.1, 19.8), (21, -1.3, 23), (21, -1.45, 34)], .1, 8, "cable")
    m.tube([(-1.1, .12, -9.9), (.4, .1, -7), (1.0, .1, -2), (-.4, .1, 1.4), (-6, .1, 2.0), (-9.2, .1, 3.2), (-9.4, -.6, 4.4), (-9.0, -1.45, 9), (-9.0, -1.47, 20)], .1, 8, "cable")
    # silt blown and washed into corners: walked over
    for x, z, rx, rz, h, a in ((-18.4, -28, 1.6, 4, .20, 0), (-18.6, 8, 1.3, 5, .16, 0), (14.6, 14, 1.3, 4, .16, 0), (14.4, -16, 1.4, 3, .15, 0), (-42.6, -18, 1.1, 5, .10, 0), (-32, 30.6, 6, 1.2, .12, 0), (30, 13, 5, 3, .14, 20), (37.6, 9, 1.8, 6, .14, 0), (22, 0, 2, 4, .10, 10), (-2, 40, 7, 2, .16, 5),
                              (-26, 35, 8, 2.4, .2, 0), (34, 38.5, 6, 2, .2, 0), (-8, -44, 10, 2.5, .2, 0), (24, -25, 9, 3, .2, 0), (-34, -35.4, 9, 2.4, .2, 0), (5, -4, 3, 1.4, .1, 30)): m.heap(x, z, rx, rz, h, 0, "silt", a)
    m.rubble(29, 7, 7, 90, 0); m.rubble(26, 17, 5, 40, 0); m.rubble(28, 0, 5, 30, 0)

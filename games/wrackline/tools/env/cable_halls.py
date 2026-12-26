"""Cable Halls: two big halls with a yard between, ducts and trenches below, a covered bridge above. Ground -4 m."""
import math
import numpy as np
from place import Site
from inland_lights import hang_lights
from kit import unit
import dress as D
import pieces
import kit
kit.PLAIN["iron"] = dict(color=(.036, .030, .026), rough=.8)      # under the open sky the common tone turned pink
import halls_kit as W
from pieces import spin
from props import put

H = 10
# where the buttresses stand on the outside of the halls: the wall's face, the way it looks, the places along it
BUTTS = (("E", -19.7, (-23.6, -13.9, -8.2, .6, 7, 22.6, 29.4)), ("W", -44.3, (-30.6, -23, -15, -7, 9, 17, 25, 31)), ("N", -32.3, (-42.6, -36.4, -27.4, -21.4)), ("S", 32.3, (-42.6, -33.4, -27.4, -21.4)),
         ("W", 15.7, (-17.2, -7.75, 0, 8, 16, 31, 35)), ("E", 40.3, (-18.6, -6.6, 0, 11.6, 27.4, 34.6)), ("N", -20.3, (17.6, 24, 34.6, 39)), ("S", 36.3, (17.4, 29.8, 34.8, 39.2)))
# great portals: the way it looks, the wall's face, the middle, how wide, how high it looks, how high it is open, its jambs
PORTALS = (("E", -19.7, 16, 4, 6.3, 3.3, 1.05), ("W", 15.7, 24, 4, 6.6, 4, 1.05), ("S", 36.3, 25, 4, 6.4, 4, .5))
HANGING = ((-33.3, 5.5, -25), (-33.3, 5.5, -12.6), (-34.4, 4.5, 7.0), (-33.3, 5.5, 18.6), (-28.7, 5.5, 2.6))      # Hall A's lamps on rods
TOWER = (-19.7, -17.0, -31, -25.4, 13.2)                    # the stair tower at Hall A's corner: x, x, z, z, top


def kiosk(s, x, z, w=6, d=5, along="x"):
    """A site shelter: like Site.canopy, but heavier, with lamps under both its edges. You go through it along `along`."""
    for sg in (-1, 1): s.at("kiosk_wall", "concrete", *((x, z + sg * (d / 2 - .4), w, .8) if along == "x" else (x + sg * (d / 2 - .4), z, .8, w)), 3, side=sg, along=along)
    s.at("kiosk_slab", "roof", x, z, *((w + .8, d) if along == "x" else (d, w + .8)), .5, 3, along=along); s.lamp(x, 2.7, z, 4, 8, mount="none")


def turned(q, lo, hi, m):
    """Pushes a frame in which a piece that runs along z runs along x; gives its corners there. Pop it afterwards."""
    if q["along"] == "x": m.push(0, 0, 0); return lo, hi
    m.push(0, 0, 0, 90); return np.array([-hi[2], lo[1], lo[0]]), np.array([-lo[2], hi[1], hi[0]])


def layout():
    s = Site("cable-halls", "Cable Halls", -4, -60, 60, -48, 48)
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
    s.ramp("ramp", -11.47, -8.5, 41.5, 48, -1.6, 0, "z", base=-2); s.ramp("ramp", 19.5, 22.5, 41.5, 48, -1.6, 0, "z", base=-2)
    s.ramp("cable_ramp", -13.1, -11.5, 41.5, 48, -1.6, 0, "z", base=-2.4)
    s.at("step", "concrete", 21, 21, 3, 2, .8, -1.6)
    for x0, x1, z0, z1 in ((19.2, 22.8, 22, 26), (19.2, 22.8, 39, 41.4), (-13.4, -8.2, 29.2, 32.4), (-13.4, -8.2, 37, 39.4), (-2.6, .6, 13.7, 17.3)):
        s.box("slab", "concrete", x0, x1, z0, z1, -.3, .02)   # 4 m for machines, 2.4 m for feet
    s.box("lintel", "concrete", 19.0, 23.0, 35.7, 36.3, -.6, 0)          # carries Hall B's wall over the channel
    for i in range(3): s.box("sea_cable", "small", -13.05 + i * .52, -12.55 + i * .52, 12, 41.5, -2.1, -1.6)
    s.box("vault_roof", "roof", 5.6, 12.4, 14.6, 20.4, 0, .3)

    # --- Hall A, west: racks, close range, a whole roof ---
    s.surface(-60, 60, -36, 48, "floor"); s.surface(-60, -47, -48, 48, "silt"); s.surface(44, 60, -48, 48, "silt")
    s.wall("hall_wall", -44, -20, -32, -32, H, [(-32, 2, 2.4)])
    s.wall("hall_wall", -44, -20, 32, 32, H, [(-38, 2, 2.4)])
    s.wall("hall_wall", -44, -44, -32, 32, H, [(2, 1.2, 2.2)])
    s.wall("hall_wall", -20, -20, -32, 32, H, [(-20, 2, 2.4), (16, 4, 3.3), (-4, 2.4, 6.2, 3.58)])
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
        s.at("bed_step", "concrete", -25.9, z, 1.6, 2, 1.2); s.at("bed_step", "concrete", -24.5, z, 1.4, 2, 2.4)
    for z0, z1 in ((-27.6, -5.4), (-2.6, 26.6)): s.box("walk_rail", "thin", -23.8, -23.7, z0, z1, 3.6, 4.6)
    s.rack(-22.2, 22, "z", 2)

    # --- Hall B, east: open floor, the roof fallen in ---
    s.wall("hall_wall", 16, 40, -20, -20, H, [(30, 2, 2.4)])
    s.wall("hall_wall", 16, 40, 36, 36, H, [(25, 4, 4)])
    s.wall("hall_wall", 40, 40, -20, 36, H, [(6, 1.2, 2.2), (-12, 1.2, 2.2), (20.5, 3, 2.6)])
    s.wall("hall_wall", 16, 16, -20, 36, H, [(-12, 2, 2.4), (24, 4, 4), (-4, 2.4, 6.2, 3.58)])
    s.box("alcove", "concrete", 40.3, 43, 18.4, 19, 0, 3.2); s.box("alcove", "concrete", 40.3, 43, 22, 22.6, 0, 3.2); s.box("alcove", "concrete", 42.4, 43, 19, 22, 0, 3.2); s.box("alcove_roof", "roof", 40.3, 43.1, 18.3, 22.7, 3.2, 3.6)
    for z in (-16, -8, 0, 8, 16):
        s.box("portal_leg", "concrete", 38.5, 39.7, z - .4, z + .4, 0, H); s.box("portal_leg", "concrete", 16.3, 17.1, z - .4, z + .4, 3.6, H)
        if z != 8: s.box("portal_beam", "roof", 16.3, 39.7, z - .4, z + .4, H - 1, H, leg=(.8, 1.2)); continue
        for x0, x1 in ((16.3, 21.4), (34.2, 39.7)): s.box("beam_stub", "roof", x0, x1, z - .4, z + .4, H - 1, H, draw=False)      # this one came down with the roof
    s.box("hall_roof", "roof", 15.7, 40.3, -20.3, -1, H, H + .5)
    s.box("hall_roof", "roof", 15.7, 40.3, 19, 36.3, H, H + .5)
    s.box("walkway", "walk", 16.3, 19.3, -19.7, 18, 3.4, 3.6)
    s.box("walk_rail", "thin", 19.3, 19.4, -16.8, 12.9, 3.6, 4.6); s.box("walk_rail", "thin", 19.3, 19.4, 16.7, 18, 3.6, 4.6)
    s.at("bed_step", "concrete", 21, -18.4, 1.4, 2, 2.4); s.at("bed_step", "concrete", 22.5, -18.4, 1.6, 2, 1.2)
    s.at("bed_step", "concrete", 17.6, 19.2, 2.2, 1.4, 2.4); s.at("bed_step", "concrete", 17.6, 20.6, 2.2, 1.4, 1.2)
    put(s, "prop_roof_fall", 30, 8, 0)                       # the heap in the middle: up its long side in steps
    s.solids.append(dict(name="leaning_slab", kind="ramp", lo=(20.4, -.3, 13.0), hi=(26.0, 2.4, 16.6), ramp=("x", 2.4, 0)))      # a piece of roof against the gallery: up it, and a pull to the rail's gap
    s.drum(25, -10, "x"); s.drum(34, -9, "z"); s.drum(36, 17, "x"); s.drum(26.3, 2, "z")
    pieces.wall(s, "duct_stack", 29, -3, "x", 4); put(s, "prop_concrete_a", 27, 20.2, 6); pieces.wall(s, "duct_stack", 25.6, 28.5, "z", 2)
    s.rack(38.0, -5); s.rack(38.0, 12)
    # switch room: the best loot, two doors, a roof to stand on
    s.wall("switch_wall", 28, 39.7, 25, 25, 3.2, [(31, 1.2, 2.2)], t=.4)
    s.wall("switch_wall", 28, 28, 25, 35.7, 3.2, [(33, 1.2, 2.2)], t=.4)
    s.box("switch_roof", "roof", 27.8, 39.7, 24.8, 35.7, 3.2, 3.6)
    s.at("switch_bank", "thin", 34, 30.4, 5, 1, 2.4)
    s.cut(31.4, 36.8, 26.7, 28.7, -.35)                     # the cable floor, its plates up
    s.box("switch_row", "thin", 28.2, 28.9, 25.6, 31.2, 0, 2.1, looks="E"); s.box("switch_row", "thin", 32.4, 38.0, 25.2, 25.9, 0, 2.1, looks="S")
    for x, z, yaw in ((29.18, 27.3, 68), (29.16, 29.9, 112), (34.55, 26.2, 24)): s.turn("switch_door", "thin", x, z, .64, .04, 1.86, yaw, .14)
    s.at("bed_step", "concrete", 26.8, 28, 1.6, 2.4, 1.2); s.at("bed_step", "concrete", 37.6, 23.8, 3, 1.6, 2.4); s.at("bed_step", "concrete", 35, 23.8, 2, 1.6, 1.2)

    # --- The yard, and the covered bridge over it: 2.4 m clear between the rails, 3 m to its roof ---
    s.box("walkway", "walk", -20.3, 16.3, -5.3, -2.7, 3.4, 3.6)
    for z in (-5.3, -2.8): s.box("walk_rail", "thin", -19.7, 15.7, z, z + .1, 3.6, 4.6)
    s.box("bridge_roof", "roof", -19.7, 15.7, -5.7, -2.3, 6.6, 6.9)
    for x in (-6, 14): s.at("walkway_post", "concrete", x, -4, 1.2, 1.2, 3.4)
    for x in (-18, -12, -6, 0, 6, 14):
        for z in (-5.4, -2.6): s.at("bridge_post", "thin", x, z, .16, .16, 3.0, 3.6)
    pieces.wall(s, "duct_stack", -13.4, -24, "x", 4); pieces.wall(s, "rib", 3, -20, "x", 4); kiosk(s, -6, -26); s.drum(-1.2, -11, "x"); s.drum(14.2, -10, "x")
    pieces.wall(s, "duct_stack", -2.6, 3.4, "x", 4); pieces.wall(s, "broken", 0, 21.5, "z", 4); put(s, "prop_concrete_c", .5, 8, 84); kiosk(s, -4, 9.2, 5, 5, "z"); s.drum(-6.5, 4.7, "x"); kiosk(s, -4.4, 31.6, 5, 5)
    # north apron
    put(s, "prop_concrete_d", -24, -40, 4); pieces.wall(s, "course", 18.5, -31, "x", 4); s.at("plinth", "concrete", 24, -40, 4, 4, 1.0, carries="drum"); put(s, "prop_concrete_f", 42, -36, 90)
    # south landing, where the sea cables come in
    s.at("plinth", "concrete", 6, 40, 6, 4, 1.0, carries="saddles"); pieces.wall(s, "duct_stack", 7, 33.5, "x", 4); pieces.wall(s, "broken", -18, 40, "x", 4); pieces.wall(s, "rib", 30, 42, "x", 4); put(s, "prop_concrete_f", -42, 40, 8)
    # outside the halls
    put(s, "prop_concrete_e", -52, -8, 86); pieces.wall(s, "sunk", -52, 24, "z", 4); pieces.wall(s, "broken", 50, -20, "z", 4); s.at("plinth", "concrete", 51, 10, 4, 4, 1.0, carries="drum"); put(s, "prop_concrete_d", 50, 26, 95)

    s.at("tensioner", "hull", -35.5, 7.1, 1.1, 2.8, 1.2)
    for q in s.solids:
        if q["name"] == "cable_rack": q["name"] = "hall_rack"
    # --- What was left standing. The shore drum is the landmark: 23 m, over both roofs, with a lane under it along x ---
    put(s, "landmark_shore_drum", 2, -40)
    for x, z, k in ((22.4, -45.9, 0), (28.8, -44.6, 1)): s.at("dolphin", "thin", x, z, 1.7, 1.7, 2.6, -.1, seed=k)
    for x in (-4.13, 4.13):
        for z in (-6.46, 6.46): s.at("footing", "concrete", 2 + x, -40 + z, 4.7, 3.2, .34, -.02)
    for name, x, z, yaw in (("hall_valve_block", 11, -26.6, 80), ("hall_tensioner", -16, -11, 0), ("hall_duct_covers", 14.4, 5, 90), ("prop_pipe_straight", -15.8, 3, 90),       # yard
                            ("prop_slab", -34, -39.4, 12), ("prop_sinker_c", 30, -30.4, -8), ("prop_bollard", -46.6, -38, 90), ("prop_pipe_bend", 36, -43, 30), ("prop_anchor", -14.6, -44.6, 35),  # north
                            ("hall_cable_coil", -2.6, 36.6, 0), ("prop_bollard", 15, 43.4, 180), ("prop_slab", -29, 42, -6), ("prop_pump", 40.6, 42, 80), ("prop_cable_end", -16.4, 45.4, 70),   # south landing
                            ("relic_pod", -53, 9, 75), ("relic_wave", -53, -25, 86), ("prop_container", 51.6, -5, 84), ("prop_ship_engine", 54, 40, -20), ("prop_junction_box", -46.2, 34, -90), ("old_gantry_wheel", -55, 37, 25),
                            ("hall_winch", 36.2, .2, 90), ("hall_drain_pump", 22.8, 33.6, 180), ("hall_sheave", 18.2, 33.4, -90), ("old_drover_hull", 32.6, 13.9, 40), ("hall_cable_trolley", 23.6, -14.4, 82),      # Hall B
                            ("hall_switch_cabinet_a", -34.6, 31.2, 0), ("hall_switch_cabinet_b", -33.0, 31.2, 0), ("hall_test_desk", -30.4, 31.0, 0), ("hall_cable_coil", -24.6, -17.6, 0), ("hall_splice_bench", -33.2, -29.8, 180),   # Hall A
                            ("hall_test_desk", 37.6, 34.6, 0), ("hall_tide_board", -18.9, -15.6, -90), ("trace_tool_cart", 9.4, -11.4, 25), ("trace_workbench", 15.2, 28.9, 90), ("hall_sheave", 14.6, -20, 90)):
        put(s, name, x, z, yaw)
    put(s, "hall_splice_bench", 7.2, 16.6, 90, -1.6); put(s, "trace_ladder", -9.2, 27.5, 90, -1.6, solid=False); put(s, "old_picker", -10.4, -6, 60, -1.6, solid=False)
    for name, x, z, yaw in (("old_shells", 27.6, 11.4, 10), ("trace_lamp_stand", 13.6, 27.8, 0), ("trace_meal", 14.2, 30.2, 20), ("trace_plate_arrow", -7.9, 40.6, 200), ("trace_plate_tally", -21.0, 30.9, 0), ("prop_chain_pile", 11.8, 38.6, 0),
                            ("relic_scrap", 43.6, 38.4, 30), ("trace_plate_water", 14.4, -31.4, 180)):
        put(s, name, x, z, yaw, solid=name.startswith("prop_barrel"))

    s.at("lockers", "thin", -20.98, -13.4, .57, 1.92, 2.0); s.at("canisters", "thin", -45.8, 6, 1.13, 1.62, .4); s.at("canisters", "thin", 14.6, -6.4, .57, .56, .82)
    # --- Loot, machines, ways out ---
    W, E, N, S = 90, -90, 0, 180                            # the way a piece looks
    s.loot("tool_drawers", -43.44, -26, yaw=E, label="copper, tools"); s.loot("crew_locker", -43.44, 14, yaw=E, label="copper, tools")
    s.loot("stores_box", -20.65, 18.4, 3.6, yaw=W, label="ammunition", supply=True); s.loot("sealed_case", 41.95, 20.5, yaw=W, tier=2, label="gun coils", supply=True)
    s.loot("tool_drawers", 39.44, -18.4, yaw=W, label="tools", supply=True); s.loot("cargo_box", -.2, 25.8, yaw=8, label="copper cable")
    s.loot("crew_locker", 16.56, -11.6, 3.6, yaw=E, label="any", supply=True); s.loot("steel_drum", 32.5, -40, yaw=35, label="any", supply=True)
    s.loot("wood_crate", -41.6, 31.2, yaw=4, label="any", supply=True); s.loot("steel_drum", -6.6, -24.75, yaw=14, label="any", supply=True)
    s.loot("switch_cabinet", 39.44, 28, yaw=W, tier=2, label="optics"); s.loot("safe", 39.39, 33, yaw=W, tier=2, label="optics")
    s.loot("sealed_case", 30.2, 35.25, yaw=-4, tier=2, label="optics", supply=True); s.loot("sealed_case", 11.5, 16.4, -1.6, yaw=95, tier=3, label="splice optics", supply=True)
    s.loot("safe", 9.8, 19.69, -1.6, yaw=N, tier=3, label="splice optics", supply=True)
    s.thing("bodkin_round", -29, -29.5, count=24); s.thing("limpet_charge", 36, 27.6, -.35, count=2); s.thing("stim", 9, 13); s.thing("bandage", -5, 31.6, count=2); s.thing("bodkin_round", 22, 30, count=24); s.thing("fog_pot", -22.4, -20, 3.6)
    s.post("cable halls picker 1", "Picker", -37.8, 2, yaw=S, route=[(-37.8, 13), (-33.3, 20), (-33.3, 3)])
    s.post("cable halls picker 2", "Picker", -28.7, 3, yaw=N, route=[(-28.7, 9.5), (-28.9, 25)])
    s.post("cable halls picker 3", "Picker", -33.3, -14, yaw=S, route=[(-33.3, -26), (-26.2, -26), (-28.7, -9)])
    s.post("cable halls yard drover", "Drover", 5, -15.5, yaw=S, route=[(6, 9), (-7.5, .5), (-6.5, -19)])
    s.post("cable halls hall drover", "Drover", 28, 13.5, yaw=N, route=[(34.5, 12), (33, 2.8), (22, -4), (22, 10)])
    s.post("cable halls lark 1", "Lark", 28, 6, 12); s.post("cable halls lark 2", "Lark", 34, 12, 12, yaw=60)
    s.post("cable halls locker", "Locker", 7, 28.5, yaw=N, route=[(3.4, 28.5), (12.5, 28.5)])
    s.exit("Hatch", "Service hatch", -42, -30)

    # --- What stands out of the halls' walls: buttresses, the jambs of the portals, the stair tower ---
    for f, at, us in BUTTS:
        sg = 1 if f in "ES" else -1
        for u in us:
            for d, y0, y1 in ((.8, 0, 3), (.45, 3, H)): s.box("buttress", "concrete", *((at, at + sg * d, u - .6, u + .6) if f in "EW" else (u - .6, u + .6, at, at + sg * d)), y0, y1, draw=False)
    for f, at, u, w, h, o, sd in PORTALS:
        sg = 1 if f in "ES" else -1; J = lambda a, b, y0, y1: s.box("portal_jamb", "concrete", *((at, at + sg * .9, a, b) if f in "EW" else (a, b, at, at + sg * .9)), y0, y1, draw=False)
        J(u - w / 2 - sd, u - w / 2, 0, h + .8); J(u + w / 2, u + w / 2 + sd, 0, h + .8); J(u - w / 2, u + w / 2, h, h + .9)
    s.box("stair_tower", "concrete", *TOWER[:4], 0, TOWER[4], draw=False)

    # --- Rooms, lamps ---
    s.room("Hall A", -43.7, -20.3, -31.7, 31.7, 0, 10); s.room("Hall B, north", 16.3, 39.7, -19.7, -1, 0, 10, "dim"); s.room("Hall B, south", 16.3, 39.7, 19, 35.7, 0, 10, "dim"); s.room("Switch room", 28.2, 39.7, 25.2, 35.7, 0, 3.2)
    s.room("Long duct", -10.8, -9.2, -38, 4, -1.6, -.3); s.room("Duct to Hall A", -25, -11.5, 9.2, 10.8, -1.6, -.3); s.room("Splice vault", 6, 12, 14.6, 20, -1.6, 0)
    for x, y, z in HANGING: s.lamp(x, y, z, 9, 17)           # on rods between the racks, where their light reaches the floor and the racks' ends
    for z in (-26, -14, 1, 12, 24): s.lamp(-22, 7.4, z + 4, 5, 10)
    for z in (-14, -5): s.lamp(29, 7.9, z, 9, 16)
    s.lamp(32.6, 3.04, 30.0, 7, 10); s.lamp(37.4, 2.9, 27.2, 3, 7, mount="none"); s.lamp(24, 7.9, 28, 9, 15); s.lamp(41.7, 2.98, 20.5, 3, 6)
    for f, at, u, w, h, o, sd in PORTALS:                   # the strips on their reveals
        d = .55; x, z = {"E": (at + d, u - w / 2 + .5), "W": (at - d, u + w / 2 - .5), "S": (u + w / 2 - .5, at + d)}[f]; s.lamp(x, h - .7, z, 7, 13, mount="none")
    for x, z, y, w in ((-20 + .47, -17.6, 3.1, E), (-20 + .47, 10.6, 3.1, E), (16 - .47, -14.4, 3.1, W), (16 - .47, 20.6, 3.1, W), (-29.6, -32.47, 3.1, N), (32.4, -20.47, 3.1, N), (21.6, 36.47, 3.1, S), (-35.6, 32.47, 3.1, S), (9, 19.95, -.5, N), (-39.5, -6.42, 3.1, N), (-26.4, -5.58, 3.1, S)):
        s.lamp(x, y, z, 3, 8, down=False, mount="wall", yaw=w)
    for x, y, z, w in ((-38.05, 2.75, 8.2, E), (-35.25, 2.75, 8.7, W), (-32.2, 2.75, 20.65, S), (-37.5, 2.75, -9.35, S), (-28.7, 2.75, -19.35, S), (-36.7, 2.75, -23.35, S), (33.0, 2.62, 35.66, N)): s.lamp(x, y, z, 3.6, 10, down=False, mount="wall", yaw=w)      # on the piers, at the ends of the aisles, and one in the switch room
    # --- For check.py ---
    s.routes = [("open", "Quick and open", [(-13, -47), (-12, -30), (-1, -22.6), (6.5, -15), (6, 8), (-2, 20), (2, 33), (0, 47)]),
                ("covered", "Covered and slow", [(-32, -47), (-32, -30), (-25.9, -29, 1.2), (-22, -27, 3.6), (-22.6, -7.5, 3.6), (-22.6, -4.5, 3.6), (0, -4, 3.6), (18, -4, 3.6), (18.2, 17, 3.6), (17.6, 20.6, 1.2), (24, 24), (25, 37), (26, 47)]),
                ("low", "Low water only", [(-10, -47), (-10, -39.5, -1.6), (-10, -28, -1.6), (-10, -15.5, -1.6), (-10, -5, -1.6), (-10, 20, -1.6), (-10, 47, -.2)])]
    s.lanes = [(1, 13, -18, 27)]; s.upper = [("Hall A gallery", -23.6, -20.4, -29.8, 29.8, 5.1), ("Hall B gallery", 16.4, 19.2, -19.6, 18, 5.1)]
    s.zones = [("Hall A", -43.4, -20.6, -31.4, 31.4), ("Hall B", 16.6, 39.4, -19.4, 24.6), ("Yard", -19.6, 15.6, -30, 30)]
    s.shot("drum", (-17, 1.7, -6), (2, 9, -40), 68, 9); s.shot("from the bank", (-20.5, 1.8, -57), (4.5, 6.6, -36), 66, 9); s.shot("landing", (16, 1.7, 46), (-6, 4, 4), 65, 9); s.shot("switch room", (29.6, 1.7, 27.4), (38, 1.2, 34), 70, 9)
    s.shot("way", (-15.4, 1.8, 13.2), (-11.6, 1.9, 42), 60, 9)
    s.shot("yard", (-14.5, 1.75, 27.6), (-12.6, 2.5, 0), 52, 9); s.shot("yard east", (3.2, 1.75, 38.4), (12.6, 3.0, 6), 55, 9); s.shot("hall b", (22.5, 1.7, 32), (31, 3.2, -8), 65, 9); s.shot("hall a", (-33.4, 1.7, 29), (-32.6, 2.2, -6), 62, 9); s.shot("line", (-38.0, 1.7, 10.4), (-35.0, .5, 5.8), 62, 9)
    s.shot("trench", (-10.2, -.4, 34), (-9.6, .6, 0), 65, 9); s.shot("bridge", (-17, 5.3, -4), (10, 4.9, -4), 65, 9); s.shot("over", (52, 26, 46), (0, 0, -4), 55, 9)
    s.hall = [w for w in s.walls if w["name"] == "hall_wall"]; s.walls = [w for w in s.walls if w["name"] != "hall_wall"]      # drawn below
    return s


def rack_cable(m, x, y, length, radius, ends, drift):
    """Keep both ends on the bearers, just inside the next rack."""
    # A five-sided tube rests on its bottom face, with one vertex at the top.
    height = y + radius * math.cos(math.pi / 5)
    reach = length / 2 - ends
    start = np.array((x, height, -reach[0]))
    finish = np.array((x + drift, height, reach[1]))
    axis = unit(finish - start)
    up = np.array((0, 1, 0))
    side = np.cross(axis, up)
    rim = [radius * (up * math.cos(a) + side * math.sin(a)) for a in np.arange(5) * math.tau / 5]
    m.tube([start, finish], radius, 5, "cable")
    m.face(start + rim, -axis, "cable")
    m.face(finish + rim, axis, "cable")


@D.look("hall_rack")
def hall_rack(m, lo, hi, q):
    """Steel uprights with arms, and lengths of cable on them, some levels full, some robbed. You can see and shoot through."""
    al = q["along"]; L = (hi[2] - lo[2]) if al == "z" else (hi[0] - lo[0]); c = (lo + hi) / 2; r = m.rng; m.push(c[0], lo[1], c[2], 0 if al == "z" else 90); H = hi[1] - lo[1]; w = .5; zs = np.linspace(-L / 2 + .08, L / 2 - .08, max(2, round(L / 2.6) + 1))
    for z in zs:
        for x in (-w + .05, w - .05): m.box((x - .05, 0, z - .05), (x + .05, H, z + .05), 0, "steel", skip="b")
        m.box((-w, H - .08, z - .04), (w, H, z + .04), 0, "steel", skip=""); m.box((-w - .06, 0, z - .1), (w + .06, .05, z + .1), 0, "steel")
        for y in (.42, .92, 1.42, 1.92): m.box((-w + .1, y - .06, z - .035), (w - .1, y, z + .035), 0, "steel", skip="we")
    for y in (.42, .92, 1.42, 1.92):
        x = -w + .13; full = r.choice((.95, .8, .35))
        while x < w - .14:
            q_ = float(r.choice((.05, .07, .09, .12)));
            if r.uniform() < full and x + 2 * q_ < w - .06:
                ends = r.uniform(.005, .05, 2)
                drift = r.uniform(-.007, .007)
                if x + 2 * q_ + max(0, drift) <= w - .1:
                    rack_cable(m, x + q_, y, L, q_, ends, drift)
            x += 2 * q_ + .015
    m.pop(); D.fringe(m, lo, hi, .3, 1.5)


@D.look("tensioner")
def tensioner(m, lo, hi, q):
    """The tensioning machine of the cable line: two short tracks that grip the cable between pale flanks, a drive on one side, a lit strip."""
    c = (lo + hi) / 2; m.push(c[0], lo[1], c[2]); w, d, h = (hi[0] - lo[0]) / 2, (hi[2] - lo[2]) / 2, hi[1] - lo[1]; r = np.random.default_rng(3)
    with W.Clean(m, 31) as k:
        for sg in (-1, 1):
            n = (sg, 0, 0); k.box((sg * w - sg * .16, 0, -d), (sg * w, .14, d), .03, "slate", "y-"); x = sg * (w - .15); k.box((sg * (w - .20), .12, -d + .12), (x, h - .02, d - .12), .02, "mech", "y-")
            Z = (-d + .16, -.42, .50, d - .16)
            for i, (a, b) in enumerate(zip(Z, Z[1:])):
                a, b = a + .008, b - .008; e = .10; k.plate([(x, .20, a), (x, .20, b - e * (i == 2)), (x, .20 + e, b), (x, h - .08 - e, b), (x, h - .08, b - e), (x, h - .08, a + e * (i == 0)), (x, h - .08 - e * (i == 0), a)], n, .05, .016, "shell" if i != 1 else "slate")
                X = x + sg * .05
                if i == 1: k.vent((X, .55, (a + b) / 2), n, (0, 1, 0), .6, .42, 5, .03); k.poly([(X + sg * .003, 1.0, a + .15), (X + sg * .003, 1.0, b - .15), (X + sg * .003, 1.03, b - .15), (X + sg * .003, 1.03, a + .15)], "lamp", n=n)
                else: k.hatch((X, .62, (a + b) / 2), n, (0, 1, 0), .42, .5, "slate" if i else "shell", .02)
        for z0, z1 in ((-d + .1, -d + .34), (-.16, .16), (d - .34, d - .1)): k.box((-w + .05, h - .07, z0), (w - .05, h, z1), .02, "shell", "")
        for y0 in (.42, .88):
            for z in (-d + .42, d - .42): k.turned((-.15, y0, z), (1, 0, 0), [(0, 0, "slate"), (0, .15, "edge2"), (.02, .16, "mech"), (.28, .16, "edge2"), (.30, .15, "slate"), (.30, 0)], "mech", 12)
            for z in np.linspace(-d + .8, d - .8, 4): k.drum((-.13, y0, z), (.13, y0, z), .09, "steel", .01, 8)
            P = [(-d + .42 - .17 * math.sin(t), y0 + .17 * math.cos(t)) for t in np.linspace(0, math.pi, 5)] + [(d - .42 + .17 * math.sin(t), y0 - .17 * math.cos(t)) for t in np.linspace(0, math.pi, 5)]
            for (z0, a), (z1, b) in zip(P, P[1:] + P[:1]):
                n = max(1, round(math.hypot(z1 - z0, b - a) / .16))
                for i in range(n): f, g = (i + .06) / n, (i + .92) / n; k.beam((0, a + (b - a) * f, z0 + (z1 - z0) * f), (0, a + (b - a) * g, z0 + (z1 - z0) * g), .34, .05, "rubber", (0, 1, 0) if abs(z1 - z0) > .05 else (0, 0, 1))
        for z in (-.75, .75): k.drum((0, h - .10, z), (0, h + .0, z), .09, "steel", .01, 10)
    m.pop(); D.fringe(m, lo, hi, .25, 2)


@D.look("cable_ramp")
def cable_ramp(m, lo, hi, q):
    """The three sea cables come up out of the gutter and go under the sand."""
    m.face([(lo[0], -2.1, lo[2]), (hi[0], -2.1, lo[2]), (hi[0], -.45, hi[2]), (lo[0], -.45, hi[2])], (0, 1, 0), "deep")
    for i in range(3):
        x = lo[0] + .3 + i * .52
        m.tube([(x, -1.86, lo[2] - .2), (x, -1.8, lo[2] + .8), (x + .04, -1.1, lo[2] + 3.4), (x - .03, -.42, lo[2] + 5.8), (x - .1, -.12, hi[2] + .5), (x - .5, -.1, hi[2] + 2.5), (x - 1.0, -.25, hi[2] + 4.5)], .245, 12, "cable")


@D.look("switch_bank")
def switch_bank(m, lo, hi, q):
    """A row of sealed cabinets that still hum: pale, a lit line on some."""
    W.stack(m, lo, hi, 44, row=3, unit_=1.0, slack=.008)


@D.look("bridge_post")
def bridge_post(m, lo, hi, q): m.box(lo, hi, .03, "steel")


@D.look("duct_stack")
def duct_stack(m, lo, hi, q):
    """Paired ways in precast concrete. A bell mouth protects the cable where it leaves its sleeve."""
    L, d, h = pieces.frame(m, lo, hi)
    cols, rows = max(1, round(2 * L)), 4 if h > 2 else 2
    w, H_ = 2 * L / cols, (h - .1) / rows
    r, wear = m.rng, kit.at_random(*lo)
    # Three arcs to a side. Smooth normals on the bore, a hard break at the lip.
    angles = math.pi / 4 + np.arange(13) * math.tau / 12
    ring = np.column_stack((np.cos(angles), np.sin(angles), np.zeros(13)))

    def way(cx, cy, f, sg, hw, hh):
        centre = np.array([cx, cy, f])
        rim = centre + .144 * ring
        if wear.random() < .35:                             # an occasional nick where a cable was hauled out
            k = wear.integers(6, 11)
            rim[k] += ring[k] * wear.uniform(.008, .019)
        outer = [centre + (u * hw, v * hh, 0) for u, v in ((1, 1), (-1, 1), (-1, -1), (1, -1))]
        for side in range(4):
            A, B = outer[side], outer[(side + 1) % 4]
            p0, p1, p2, p3 = rim[3 * side:3 * side + 4]
            for tri in ((A, p0, p1), (A, p1, p2), (A, p2, B), (B, p2, p3)):
                m.face(tri, (0, 0, sg), style="block")

        throat = centre + .118 * ring - (0, 0, sg * .028)
        back = throat.copy()
        back[:, 2] = sg * (d - .27)                       # into the common dark backing
        idx = [(k, k + 1, k + 14, k, k + 14, k + 13) for k in range(12)]
        if sg < 0: idx = [t[::-1] for t in idx]
        for front, end, slope, mat in ((rim, throat, .026 / .028, "cast"), (throat, back, 0, "iron")):
            normals = (-ring + (0, 0, sg * slope)) / math.sqrt(1 + slope * slope)
            uv = [(cx + t * .13 / 8, (cy + z) / 8) for z in (0, np.linalg.norm(front[0] - end[0])) for t in angles]
            m.raw(np.vstack((front, end)), np.vstack((normals, normals)), uv, idx, mat)

    for i in range(cols):
        x = -L + (i + .5) * w
        m.box((x - .10, 0, -d + .06), (x + .10, .1, d - .06), 0, "rubber")
        for j in range(rows):
            y, e = .1 + j * H_, r.uniform(-.008, .008) if j else 0
            a, b, c = w / 2 - .008, H_ - .006, wear.uniform(.014, .025)
            m.box((x - a, y, -d + .05 + e + c), (x + a, y + b, d - .05 + e - c), 0, base=0, skip="ns")
            for sg in (-1, 1):
                f = sg * (d - .05) + e
                # A chamfer all round the end of the block. The two faces meet at the central web.
                corners = [(1, 1), (-1, 1), (-1, -1), (1, -1)]
                edges = [[(x + u * (a - t), y + b / 2 + v * (b / 2 - t), f - sg * (c - t)) for u, v in corners] for t in (0, c)]
                for k in range(4):
                    m.face([edges[0][k-1], edges[0][k], edges[1][k], edges[1][k-1]], (0, 0, sg), style="block")
                for o in (-1, 1): way(x + o * (a - c) / 2, y + b / 2, f, sg, (a - c) / 2, b / 2 - c)
    m.box((-L + .06, .14, -d + .26), (L - .06, h - .06, d - .26), 0, "seal", skip="")

    # The straps pass between the ways. Folded clips and the heads of their rivets are seen up close.
    for x in ((-L + w / 2, L - w / 2) if cols > 1 else (0,)):
        for sg in (-1, 1):
            m.box((x - .03, .08, sg * (d - .054)), (x + .03, h + .006, sg * (d - .033)), 0, "iron", skip="")
            y = .1 + (rows - 1.5) * H_ + wear.uniform(-.12, .12)
            m.box((x - .046, y - .08, sg * (d - .042)), (x + .046, y + .08, sg * (d - .017)), 0, "iron", skip="", near=True)
            for dy in (-.045, .045):
                m.lathe((x, y + dy, sg * (d - .017)), "z", [(0, .017), (sg * .012, .012), (sg * .012, 0)][::sg], 6, "iron", True)
        m.box((x - .03, .076, -d + .038), (x + .03, .093, d - .038), 0, "iron", skip="")
        m.box((x - .03, h - .008, -d + .038), (x + .03, h + .01, d - .038), 0, "iron", skip="")

    used = set()
    for _ in range(3):                                       # same draws as before for the rest of the hall
        i, j, sg = r.integers(cols), r.integers(rows), r.choice((-1, 1))
        k = i * 2 + r.integers(2)
        while (k, j, sg) in used:
            k = (k + 1) % (2 * cols)
            if k == 0: j = (j + 1) % rows
        used.add((k, j, sg))
        x, y = -L + (k + .5) * w / 2, .1 + (j + .5) * H_ - .003
        m.tube([(x, y - .032, sg * (d - .27)), (x, y - .032, sg * d), (x, y - .057, sg * (d + .05)), (x, y - .057, sg * (d + .08))], .078, 8, "cable")
        m.face([(x + .078 * math.cos(t), y - .057 + .078 * math.sin(t), sg * (d + .08)) for t in np.arange(8) * math.tau / 8], (0, 0, sg), "iron")
    m.pop(); D.fringe(m, lo, hi, .5, 4)


@D.look("kiosk_wall")
def kiosk_wall(m, lo, hi, q):
    """The wall of a site shelter: a plinth, a lean outside, cut ends, a groove under the slab."""
    lo, hi = turned(q, lo, hi, m); sg = q["side"]; zi, zo = (hi[2], lo[2]) if sg < 0 else (lo[2], hi[2]); x0, x1, k = lo[0], hi[0], .16; Z = lambda o: zi + sg * o            # o: from the inner face outward
    prof = [(0, .80), (.32, .80), (.40, .74), (2.62, .66), (2.66, .60), (2.76, .60), (2.80, .66), (3.0, .66)]
    for (y0, o0), (y1, o1) in zip(prof, prof[1:]):
        for a, b in D.segments(x0 + k, x1 - k, 2.4): m.face([(a + .006, y0, Z(o0)), (b - .006, y0, Z(o0)), (b - .006, y1, Z(o1)), (a + .006, y1, Z(o1))], (0, .3 if o1 < o0 else -.1, sg), base=0, style="block")
        for x, e in ((x0, 1), (x1, -1)):
            m.face([(x + e * k, y0, Z(o0)), (x, y0, Z(o0 - k)), (x, y1, Z(o1 - k)), (x + e * k, y1, Z(o1))], (-e, 0, sg), base=0, style="block"); m.face([(x, y0, Z(o0 - k)), (x, y0, Z(.1)), (x, y1, Z(.1)), (x, y1, Z(o1 - k))], (-e, 0, 0), base=0, style="block")
    for x, e in ((x0, 1), (x1, -1)): m.face([(x, 0, Z(.1)), (x + e * .1, 0, Z(0)), (x + e * .1, 3, Z(0)), (x, 3, Z(.1))], (-e, 0, -sg), base=0, style="block")
    for a, b in D.segments(x0 + .1, x1 - .1, 2.4): m.face([(a + .006, 0, zi), (b - .006, 0, zi), (b - .006, 3, zi), (a + .006, 3, zi)], (0, 0, -sg), base=0, style="block")
    a, b = sorted((Z(.05), Z(.58))); m.box((x0 + .12, 0, a), (x1 - .12, 2.99, b), 0, "seal", skip="b")      # no daylight through the joints
    with W.On(m, zi, "S" if sg < 0 else "N") as o:           # inside: conduits, a box, a shelf bracket
        c = o.u((x0 + x1) / 2); W.bundle(m, c - 1.1, .1, 2.9, 3, .03, .085); W.box(m, c + .5, 1.55, .7, .9, .14); W.bundle(m, c + .5, 2.0, 2.95, 2, .025, .1)
    with W.On(m, zo - sg * .10, "N" if sg < 0 else "S") as o:      # outside: what feeds it, a box, a vent, irons up to the slab
        c = o.u((x0 + x1) / 2); e = 1 if sg < 0 else -1; W.bundle(m, c - e * 1.45, .1, 2.62, 3, .03, .09); W.box(m, c - e * 1.45, 1.5, .5, .7, .13); W.box(m, c + e * .2, 2.0, .95, .5, .10); W.rungs(m, c + e * 1.6, .5, 2.6, .4, .10)
    D.fringe(m, lo, hi, .6, 5); m.pop()


@D.look("kiosk_slab")
def kiosk_slab(m, lo, hi, q):
    """Its roof: a deep rim whose lower corner is cut, a turned-up edge, silt and weed on top, a lamp strip under each open side."""
    lo, hi = turned(q, lo, hi, m); y0, y1 = lo[1], hi[1]; a, b = lo.copy(), hi.copy(); a[1], b[1] = y0 - .0, y1 - .02; r = m.rng
    o = [(a[0], y0 + .2), (a[0] + .22, y0), (b[0] - .22, y0), (b[0], y0 + .2), (b[0], y1 + .16), (b[0] - .1, y1 + .2), (a[0] + .1, y1 + .2), (a[0], y1 + .16)]
    m.prism([(p[0], p[1]) for p in o], "z", a[2] - .12, b[2] + .12, base=-9, style="clean")
    for x in (lo[0] + .34, hi[0] - .34): m.box((x - .02, y0 - .02, lo[2]), (x + .02, y0 + .01, hi[2]), 0, "seal", skip="t")      # drip groove
    for x, e in ((lo[0] + .75, 1), (hi[0] - .75, -1)):
        for z in ((lo[2] + hi[2]) / 2 - .95, (lo[2] + hi[2]) / 2 + .95): m.box((x - .07, y0 - .07, z - .6), (x + .07, y0 + .01, z + .6), .015, "steel", skip="t"); m.box((x - .045, y0 - .092, z - .53), (x + .045, y0 - .06, z + .53), .012, "lamp", skip="t")
    m.box((lo[0] + .3, y1 + .185, lo[2] + .25), (hi[0] - .3, y1 + .205, hi[2] - .25), 0, "floor", skip="b"); m.heap((lo[0] + hi[0]) / 2 + r.uniform(-.8, .8), (lo[2] + hi[2]) / 2, (hi[0] - lo[0]) * .34, (hi[2] - lo[2]) * .3, .1, y1 + .2, "silt", r.uniform(0, 90))
    for x in (lo[0] + 1.1, hi[0] - 1.1):
        for z in (lo[2] + .7, hi[2] - .7): m.tube([(x - .1, y1 + .18, z), (x - .06, y1 + .34, z), (x + .06, y1 + .34, z), (x + .1, y1 + .18, z)], .02, 5, "iron", True)
    m.pop()


@D.look("bed_step")
def bed_step(m, lo, hi, q):
    """The cast bed of a winch that went for scrap: a foot, an iron nosing, toe holes, bolts cut off short."""
    h = hi[1] - lo[1]; r = m.rng; m.box(lo, (hi[0], lo[1] + .26, hi[2]), .06, base=lo[1]); m.box(lo + (.07, .24, .07), hi - (.07, .0, .07), .05, base=lo[1]); y = hi[1]
    for a, b in (((lo[0] + .05, lo[2] + .05), (hi[0] - .05, lo[2] + .13)), ((lo[0] + .05, hi[2] - .13), (hi[0] - .05, hi[2] - .05)), ((lo[0] + .05, lo[2] + .13), (lo[0] + .13, hi[2] - .13)), ((hi[0] - .13, lo[2] + .13), (hi[0] - .05, hi[2] - .13))): m.box((a[0], y - .10, a[1]), (b[0], y + .008, b[1]), .006, "steel", skip="b")
    for x in (lo[0] + .32, hi[0] - .32):
        for z in (lo[2] + .32, hi[2] - .32): m.lathe((x, y, z), "y", [(0, .06), (.012, .06), (.012, .028), (.07, .028), (.07, 0)], 7, "iron", True)
    m.box((lo[0] + .2, y - .01, lo[2] + .2), (hi[0] - .2, y + .006, hi[2] - .2), 0, "floor", skip="b")
    for yy in np.arange(lo[1] + .5, y - .3, .55):
        for f, at, c in (("W", lo[0] + .07, (lo[2] + hi[2]) / 2), ("E", hi[0] - .07, (lo[2] + hi[2]) / 2), ("N", lo[2] + .07, (lo[0] + hi[0]) / 2), ("S", hi[2] - .07, (lo[0] + hi[0]) / 2)):
            with W.On(m, at, f) as o: u = o.u(c); m.box((u - .2, yy, -.006), (u + .2, yy + .13, .02), 0, "seal", skip="s"); m.box((u - .24, yy - .05, -.05), (u + .24, yy, .02), 0, "iron", skip="s")
    D.fringe(m, lo, hi, .45, 4)


@D.look("plinth")
def plinth(m, lo, hi, q):
    """The bed of a machine that is gone, or of what was landed here: sole plates, bolts, and what it still carries."""
    c = (lo + hi) / 2; y = hi[1]; w, d = (hi[0] - lo[0]) / 2, (hi[2] - lo[2]) / 2; r = m.rng
    m.box(lo, (hi[0], lo[1] + .24, hi[2]), .07, base=lo[1]); m.box((lo[0] + .1, lo[1] + .22, lo[2] + .1), (hi[0] - .1, y, hi[2] - .1), .11, base=lo[1])
    m.box((lo[0] + .42, y - .02, lo[2] + .42), (hi[0] - .42, y + .012, hi[2] - .42), .01, "floor"); D.fringe(m, lo, hi, .5, 4)
    if q["carries"] == "saddles":                            # two saddles with lengths of sea cable, cut
        for x in (c[0] - w * .55, c[0], c[0] + w * .55): m.box((x - .16, y, c[2] - .95), (x + .16, y + .16, c[2] + .95), .03, "rubber")
        for z, r_, a, b in ((-.62, .15, .92, .8), (-.28, .15, .7, .95), (.06, .15, .97, .9), (.42, .17, .85, .6), (-.44, .15, .5, .75), (-.10, .15, .8, .4)):
            up = y + .16 + r_ + (.265 if z in (-.44, -.10) else 0); m.tube([(c[0] - w * a, up, c[2] + z), (c[0], up + .005, c[2] + z + .01), (c[0] + w * b, up, c[2] + z)], r_, 10, "cable")
            for x, s_ in ((c[0] - w * a, -1), (c[0] + w * b, 1)): m.lathe((x, up, c[2] + z), "x", [(0, 0), (s_ * .004, r_ * .95)][::-s_], 10, "steel"); m.tube([(x, up, c[2] + z), (x + s_ * .1, up - .02, c[2] + z)], .05, 6, "iron", True)
        for x in (c[0] - w * .55, c[0] + w * .55): m.tube([(x, y + .05, c[2] - .98), (x, y + .5, c[2] - .6), (x, y + .62, c[2] - .2), (x, y + .5, c[2] + .55), (x, y + .05, c[2] + .98)], .02, 5, "iron")
    else:                                                    # trestles of a drum: two A frames, the axle between, a few turns of cable at their feet
        for sg in (-1, 1):
            x = c[0] + sg * .95
            for e in (-1, 1): W.beam(m, [(c[2] + e * 1.15, y - .02), (c[2] + e * .12, y + 1.42)], .2, .16, lambda a, yy, k: (x + k, yy, a), (False, False), c=.02)
            m.box((x - .13, y + 1.28, c[2] - .3), (x + .13, y + 1.62, c[2] + .3), .06, "steel", skip=""); m.box((x - .22, y, c[2] - 1.35), (x + .22, y + .05, c[2] + 1.35), .012, "steel")
            for e in (-1.2, 1.2): m.lathe((x, y + .05, c[2] + e), "y", [(0, .045), (.05, .045), (.05, 0)], 6, "iron", True)
        m.lathe((c[0] - 1.35, y + 1.46, c[2]), "x", [(0, 0), (0, .11), (2.7, .11), (2.7, 0)], 12, "steel"); m.lathe((c[0] - .35, y + 1.46, c[2]), "x", [(0, .11), (0, .27), (.5, .27), (.5, .11)], 14, "steel")
        for k in range(4): t = np.linspace(0, math.tau, 19)[:-1]; R = .95 - .13 * (k % 2); m.tube([(c[0] + .05 * k + R * math.cos(a) * .72, y + .07 + .12 * (k // 2) + .01 * math.sin(3 * a), c[2] + R * math.sin(a)) for a in t], .06, 7, "cable", closed=True)


@D.look("leaning_slab")
def leaning_slab(m, lo, hi, q):
    """A piece of the roof that slid down against the gallery. You can walk up it."""
    L = hi[0] - lo[0]; h = hi[1]; a = math.atan2(h, L); t = .42; c = ((lo[0] + hi[0]) / 2, h / 2, (lo[2] + hi[2]) / 2)
    spin(m, c[0] - math.sin(a) * t, c[1] - math.cos(a) * t, c[2], 0, 0, -math.degrees(a)); W.broken_slab(m, math.hypot(L, h) / 2 + .22, (hi[2] - lo[2]) / 2 + .06, t, bars=13, long=.8); m.pop()
    W.debris(m, lo[0] + 1.7, c[2], 1.7, 1.75, 1.15, 34); W.debris(m, lo[0] + 3.4, c[2], 1.5, 1.8, .45, 16, size=(.12, .5)); m.heap(hi[0] - .2, c[2], 1.1, 1.9, .16, 0, "silt")


@D.look("switch_row")
def switch_row(m, lo, hi, q):
    """Switch cabinets along a wall: pale doors, some open on their boards, conduits pulled out of them onto the floor."""
    f = q["looks"]; i = 2 if f == "E" else 0; r = m.rng; n = round((hi[i] - lo[i]) / .7); w = (hi[i] - lo[i]) / n; dp = hi[2 - i] - lo[2 - i]; h = hi[1]
    with W.On(m, hi[2 - i], f) as o:
        a0 = min(o.u(lo[i]), o.u(hi[i]))
        with W.Clean(m, 40 + i) as k:
            k.box((a0, 0, .02), (a0 + n * w, .12, dp), .01, "mech", "y-")
            for j in range(n):
                a, b = a0 + j * w + .008, a0 + (j + 1) * w - .008; opened = j in ((2, 5) if f == "E" else (3, 6)); gone = j == (4 if f == "E" else 1); c = (a + b) / 2; N = (0, 0, -1)
                for x0, x1 in ((a, a + .03), (b - .03, b)): k.box((x0, .1, .032), (x1, h - .05, dp), 0, "slate", "y-y+")
                k.box((a, h - .05, .03), (b, h, dp), 0, "slate", ""); k.poly([(a, .1, dp - .05), (b, .1, dp - .05), (b, h, dp - .05), (a, h, dp - .05)], "black", n=N)
                if not (opened or gone):
                    P = lambda y0, y1, e: [(a + .014 + e, y0, .035), (b - .014, y0, .035), (b - .014, y1 - e, .035), (b - .014 - e, y1, .035), (a + .014, y1, .035), (a + .014, y0 + e, .035)]
                    k.plate(P(.14, 1.30, .05), N, .035, .012, "shell"); k.plate(P(1.32, h - .06, .05), N, .035, .012, "slate" if j % 2 else "shell"); k.vent((c, 1.80, 0), N, (0, 1, 0), w * .55, .22, 4, .02); k.grip((b - .09, .95, 0), (b - .09, 1.17, 0), N, .01, .03)
                    if j % 3 != 1: k.poly([(a + .10, 1.45, -.002), (a + .10 + (.2 if j % 3 else .38), 1.45, -.002), (a + .10 + (.2 if j % 3 else .38), 1.47, -.002), (a + .10, 1.47, -.002)], "lamp", n=N)
                    continue
                for y in (.42, .78, 1.14, 1.5):                # boards on their rails
                    k.box((a + .05, y, dp - .24), (b - .05, y + .03, dp - .05), 0, "mech", "")
                    for e in range(4):
                        if r.uniform() < .25: continue
                        x = a + .07 + e * (w - .14) / 4; k.box((x, y + .03, dp - .32), (x + .10, y + .26, dp - .08), 0, ("slate", "shell", "slate", "mech")[int(r.integers(4))], "y-z+")
                        if r.uniform() < .3 and opened: k.poly([(x + .02, y + .21, dp - .323), (x + .045, y + .21, dp - .323), (x + .045, y + .225, dp - .323), (x + .02, y + .225, dp - .323)], "lamp", n=N)
                for e in range(5 if opened else 8):
                    x = a + r.uniform(.12, w - .12); y = r.uniform(.5, 1.6); s_ = r.uniform(-.3, .3); far = r.uniform(.12, .75); q_ = r.uniform(.010, .022)
                    m.tube([(x, y, dp - .25), (x + s_ * .2, y + .05, .10), (x + s_ * .4, y * .6, -.06), (x + s_ * .6, .1, -.12), (x + s_, .02 + q_, -.2 - far * .5), (x + s_ * 1.6, .02 + q_, -.2 - far)], q_, 5, "cable", True)
        for k in range(0, n, 2): W.bundle(m, a0 + (k + .5) * w, h - .02, 3.18, 3, .024, .075, clips=9)
    D.fringe(m, lo, hi, .2, 1)


@D.look("switch_door")
def switch_door(m, lo, hi, q):
    with W.Clean(m, 45) as k:
        x0, y0, z0 = lo; x1, y1, z1 = hi; e = .06; O = [(x0 + e, y0), (x1, y0), (x1, y1 - e), (x1 - e, y1), (x0, y1), (x0, y0 + e)]; k.box((x0 + .01, y0 + .01, z0 + .012), (x1 - .01, y1 - .01, z1 - .012), 0, "mech")
        k.plate([(x, y, z0 + .012) for x, y in O], (0, 0, -1), .012, .01, "shell"); k.plate([(x, y, z1 - .012) for x, y in O], (0, 0, 1), .012, .01, "slate"); k.vent(((x0 + x1) / 2, 1.66 - .14, z0), (0, 0, -1), (0, 1, 0), .36, .22, 4, .02)


# --- The outside of the halls ---------------------------------------------------------------------------------------------
def side(m, s, f, at, us, u0, u1, plan, rim=H):
    """One long wall: buttresses, and in the fields between them what `plan` says, letter by letter. L louvre, l two small ones, P down pipe, B a broken one,
    T tray on brackets, C conduits and a box, - nothing. The gutter runs from buttress to buttress and has lost some lengths."""
    holes = [h for w in s.hall if abs(w["at"] + (w["t"] / 2 if f in "ES" else -w["t"] / 2) - at) < .01 for h in w["holes"]]
    with W.On(m, at, f) as o:
        for u in us: W.buttress(m, o.u(u), rim, 1.2, .8)
        ends = [u0, *[u for u in us], u1]
        for k, (a, b) in enumerate(zip(ends, ends[1:])):
            a, b = a + (.7 if k else .1), b - (.7 if k < len(ends) - 2 else .1); c = (a + b) / 2; w = b - a; low = [h for h in holes if h[2] < 3 and h[0] - .5 < b and h[1] + .5 > a]; high = [h for h in holes if h[3] > 4 and h[0] - .5 < b and h[1] + .5 > a]
            if w < 1: continue
            for q in plan[k % len(plan)]:
                if q == "L" and not high and w > 2.6: W.louvre(m, o.u(c), 6.9, min(2.8, w - 1.4), 1.5, k % 4)
                if q == "l" and not high and w > 2.6:
                    for e in (-1, 1): W.louvre(m, o.u(c + e * min(1.25, w * .24)), 7.4, .9, .7)
                if q in "PB": x = o.u(b - .35 if not any(abs(h[1] - b) < .9 for h in low) else a + .35); W.downpipe(m, x, rim - .75, 0, .085, q == "B")
                if q == "T" and not high: x0, x1 = sorted((o.u(a - .6), o.u(b + .6))); W.tray(m, x0, x1, 4.3, 5, .62)
                if q == "C" and not low: x = o.u(a + .7); W.bundle(m, x, .1, 3.9, 4, .032, .095); W.box(m, x + .02, 1.55, .62, .85)
            if k % 5 != 3: x0, x1 = sorted((o.u(a), o.u(b))); W.gutter(m, x0, x1, rim - .62, .02, (1,) if k % 3 == 1 else ())


def tower(m):
    """The stair tower: a box with cut corners that goes through the roof, slits that climb with the stairs, a steel door shut for good."""
    x0, x1, z0, z1, top = TOWER; k = .45; z = (z0 + z1) / 2
    out = [(x0 - .5, z0), (x1 - k, z0), (x1, z0 + k), (x1, z1 - k), (x1 - k, z1), (x0 - .5, z1)]
    for y0, y1 in ((0, 4), (4, 8), (8, top - .9)):
        for (a, b), (c, d) in zip(out, out[1:]): n = (b * 0 + (d - b), 0, a - c); n = (abs(n[0]) if (a + c) / 2 > x0 else 0, 0, -1 if (b + d) / 2 < z else 1) if abs(b - d) < k + .01 else (1, 0, 0); m.face([(a, y0, b), (c, y0, d), (c, y1, d), (a, y1, b)], n)
    m.box((x0 - 2.6, top - .95, z0 - .12), (x1 + .12, top - .55, z1 + .12), .12, style="clean", skip=""); m.box((x0 - 2.5, 10.4, z0 - .0), (x0 - .4, top - .9, z1), .05, style="clean", skip="b")
    for a, b, c, d in ((x0 - 2.6, x1 + .1, z0 - .1, z0 + .2), (x0 - 2.6, x1 + .1, z1 - .2, z1 + .1), (x1 - .2, x1 + .1, z0 + .2, z1 - .2)): m.box((a, top - .6, c), (b, top, d), .05, style="clean", skip="b")
    with W.On(m, x1, "E") as o:
        for i, (u, y) in enumerate(((z - 1.3, 3.6), (z + 1.3, 5.4), (z - 1.3, 7.2), (z + 1.3, 9.0), (z - 1.3, 10.8))): W.louvre(m, o.u(u), y, .7, 1.1)
        W.downpipe(m, o.u(z), top - 1.4, 0, .07, True); m.box((o.u(z + 1.3) - .62, 0, -.05), (o.u(z + 1.3) + .62, 2.3, .01), .02, "steel", skip="sb"); m.box((o.u(z + 1.3) - .5, .08, -.09), (o.u(z + 1.3) + .5, 2.2, -.03), .015, "steel", skip="s")
        for y in (.4, 1.7): m.box((o.u(z + 1.3) - .5, y, -.12), (o.u(z + 1.3) + .5, y + .07, -.08), .008, "iron", near=True)
        m.weed((o.u(z0), -.02), (o.u(z1), -.02), (0, -1), 0, .7, 5)
    m.tube([(x0 - 1.4, top - .1, z - 1), (x0 - 1.4, top + 3.2, z - 1)], .05, 6, "steel"); m.tube([(x0 - 1.9, top + 2.6, z - 1), (x0 - .9, top + 2.6, z - 1)], .025, 5, "steel"); m.tube([(x0 - 1.4, top + 2.9, z - 1), (x0 - .4, top + .1, z + 1.4)], .012, 4, "iron")


def shells(m, s):
    """The halls' walls: cast panels, great portals and small doors, coping stones, and Hall B's rim broken where its roof came down."""
    great = {(f, at): u for f, at, u, *_ in PORTALS}
    for w in s.hall:
        holes = []
        for h in w["holes"]:
            p = next((p for p in PORTALS if abs(w["at"] + (.3 if p[0] in "ES" else -.3) - p[1]) < .01 and abs((h[0] + h[1]) / 2 - p[2]) < .01), None)
            holes.append((h[0], h[1], h[2], p[4]) if p else h)
            if not p: m.frame(w["axis"], w["at"], w["t"], *h, 0, mat="steel")
        kw = dict(base=0, bay=4.0, frame=None, haunch=0); broken = w["at"] in (16, 40); a, b = w["a0"], w["a1"]
        for u0, u1, top in ((a, -2, H), (-2, 20, 8.2), (20, b, H)) if broken else ((a, b, H),):
            m.wall(w["axis"], w["at"], w["t"], u0, u1, 0, top, [h for h in holes if u0 <= h[0] < u1], first=a, **kw)
        f, face = {("z", True): ("E", .3), ("z", False): ("W", -.3), ("x", True): ("S", .3), ("x", False): ("N", -.3)}[(w["axis"], w["at"] in (-20, 40, 32, 36))]
        with W.On(m, w["at"] + face, f) as o:
            if broken:
                n = 26; g = np.random.default_rng(int(w["at"])); t = np.linspace(0, 1, n); tops = 9.95 - 1.45 * np.clip(np.sin(t * math.pi) * 1.5, 0, 1) * (.55 + .45 * np.sin(t * 9 + w["at"])) - g.uniform(0, .42, n); tops[[0, -1]] = H; tops = np.maximum(tops, 8.3)
                x0, x1 = sorted((o.u(-2), o.u(20))); W.parapet(m, x0, x1, 8.2, tops if f == "E" else tops[::-1]); spans = ((a - .1, -2.2), (20.2, b + .1))
            else: spans = ((a - .1, b + .1),)
            for u0, u1 in spans: x0, x1 = sorted((o.u(u0), o.u(u1))); W.coping(m, x0, x1, H + .02, .6, .1, .36, 3.0, () if broken else (int(abs(w["at"])) % 7 + 2,))
        c = w["at"]; stops = [w["a0"], *[e for h in w["holes"] if h[2] < .1 for e in h[:2]], w["a1"]]
        for sg in (-1, 1):
            for p, q in zip(stops[::2], stops[1::2]): P, Q = (((p, c + sg * .31), (q, c + sg * .31)) if w["axis"] == "x" else ((c + sg * .31, p), (c + sg * .31, q))); m.weed(P, Q, (0, sg) if w["axis"] == "x" else (sg, 0), 0, .7, 4.5)
    for f, at, u, w, h, o_, sd in PORTALS:
        with W.On(m, at, f) as o: W.great_portal(m, o.u(u), w, h, .9, .6, sd, .85, 1.2, o_ + .02, splay=.16)


def fallen_roof(m):
    """The middle of Hall B: the frames that carried its raised roof still stand over the walls, broken at different lengths."""
    for z in (-1, 19): m.box((16.35, H - .05, z - .16), (39.65, H + .05, z + .16), 0, style="clean", skip="")      # no daylight through the seam
    X = lambda z: (lambda a, y, k: (a, y, z + k)); r = m.rng
    for z, pts, e in ((0, [(15.75, 8.6), (15.75, 11.3), (17.2, 12.75), (20.6, 13.35)], 9), (8, [(15.75, 8.6), (15.75, 11.6), (17.4, 13.1), (21.2, 13.7), (24.6, 13.6)], 10), (16, [(15.75, 8.6), (15.75, 11.2), (16.7, 12.3)], 9)): W.beam(m, pts, .95, .9, X(z), bars=e, long=1.2)
    for z, pts, e in ((0, [(40.25, 8.6), (40.25, 11.4), (38.8, 12.8), (34.6, 13.4)], 10), (8, [(40.25, 8.6), (40.25, 11.0)], 8), (16, [(40.25, 8.6), (40.25, 11.5), (38.8, 12.9), (36.4, 13.3)], 9)): W.beam(m, pts, .95, .9, X(z), bars=e, long=1.1)
    W.beam(m, [(.3, 11.0), (5.3, 11.2)], .5, .5, lambda a, y, k: (15.75 + k, y, a), (False, True), 6, long=.8)      # a purlin from the first frame, broken off before the second
    # the frame that came down: two stubs, and its middle over the heap
    for x0, x1, k in ((16.2, 21.4, 1), (39.8, 34.2, -1)):
        W.beam(m, [(x0, 9.5), (x1 - k * .3, 9.46)], 1.0, .8, X(8), bars=11, long=1.4); m.prism([(x0, 9.05), (x0 + k * 2.6, 9.05), (x0 + k * .8, 7.2), (x0, 7.2)], "z", 7.6, 8.4, style="clean")
    spin(m, 27.4, .55, 10.2, 24, 0, 12); W.beam(m, [(-1.9, 0), (1.9, 0)], .7, .7, lambda a, y, k: (a, y, k), (True, True), 9, long=1.0); m.pop()
    # slabs that hang by their bars from the two edges of the roof, too high to touch
    for x, z, sg, a, b, tilt, yaw in ((20.6, -.7, 1, 2.3, 1.5, 66, 5), (26.2, -.6, 1, 1.5, .8, 84, -4), (34.0, -.7, 1, 2.6, 1.8, 52, -6), (36.0, 18.7, -1, 2.4, 1.7, 58, 7), (30.8, 18.6, -1, 1.1, .6, 80, -10), (22.6, 18.6, -1, 2.1, 1.3, 71, -5)):
        t = math.radians(tilt); y, zz = 10.28 - b * math.sin(t), z + sg * b * math.cos(t); spin(m, x, y, zz, yaw, sg * tilt, 0); W.broken_slab(m, a, b, .28, bars=12, long=.9); m.pop()
        for k in range(9): u = x + r.uniform(-.92, .92) * a; m.tube([(u, 10.3, z - sg * .5), (u, 10.36, z - sg * .1), (u + r.uniform(-.08, .08), 10.2, z + sg * .14), (u + r.uniform(-.1, .1), 9.86, z + sg * .22)], .016, 4, "iron")
    for x, y, z, l in ((21.6, 9.6, 8.1, 2.6), (34.1, 9.5, 7.9, 3.3), (26.5, 10.0, 18.6, 1.8), (28.6, 10.0, -.6, 2.4)): m.tube([(x, y, z), (x + .15, y - l * .4, z + .1), (x - .1, y - l * .8, z), (x + .12, y - l, z + .06)], .014, 4, "iron")
    # crumbs in rings round the heap, low enough to walk over
    W.debris(m, 30, 8.2, 4.6, 3.6, .10, 60, size=(.08, .34)); W.debris(m, 27.2, 10.0, 1.6, .9, .22, 16, size=(.15, .45)); W.debris(m, 24, 3.0, 3.2, 3.0, .05, 26, size=(.07, .28)); W.debris(m, 36, 12, 2.4, 3.4, .06, 26, size=(.07, .3))
    m.heap(30, 8.4, 5.2, 4.2, .17, 0, "silt", 8, 24, 5); m.heap(23, 14.8, 3.4, 2.8, .12, 0, "silt", 0, 18)


def lantern(m):
    """Over Hall A stood a row of frames too, for a roof light. Three are left, the far ones shorter, and the kerb they stood on."""
    X = lambda z: (lambda a, y, k: (a, y, z + k))
    for a, b in D.segments(-13.4, 8.4, 3.6): m.box((-20.62, H + .4, a + .01), (-19.98, H + .98 + m.rng.uniform(-.1, .05), b - .01), .07, style="clean", skip="b")
    # each frame stood on the wall with one arm over the hall and one over the yard; the arms broke at different lengths
    for z, foot, west, east in ((7.0, 12.7, [(-20.3, 12.4), (-21.7, 14.1), (-25.8, 14.7)], [(-20.3, 12.4), (-18.9, 13.8), (-15.9, 14.35)]), (.6, 12.9, [(-20.3, 12.6), (-21.6, 14.2), (-23.4, 14.5)], [(-20.3, 12.6), (-19.0, 13.9), (-17.6, 14.2)]), (-6.0, 13.2, None, [(-20.3, 12.5), (-18.8, 13.9), (-15.2, 14.5)]), (-12.6, 12.0, None, None), (13.2, 11.6, None, None)):
        W.beam(m, [(-20.3, 10.2), (-20.3, foot)], .95, .8, X(z), (False, west is None or east is None), 9, long=1.0)
        for arm in (west, east):
            if arm: W.beam(m, arm, .85, .8, X(z), bars=11, long=1.5)
        for sg in ((-1, 1) if foot > 12.5 else ()): m.prism([(-20.3 + sg * .4, 10.5), (-20.3 + sg * (1.7 if sg < 0 else .62), 10.5), (-20.3 + sg * .4, 12.0)], "z", z - .22, z + .22, style="clean")
    W.beam(m, [(7.0, 14.45), (2.2, 14.2)], .5, .45, lambda a, y, k: (-17.2 + k, y, a), (False, True), 8, long=1.0); W.beam(m, [(.6, 14.0), (-3.6, 13.7)], .5, .45, lambda a, y, k: (-18.4 + k, y, a), (False, True), 7, long=.9)


def cable_store(m):
    """Hall A: a travelling crane on its rails, a second tier of cable over the racks, trays under the roof, the pit where it all came up."""
    r = m.rng
    # rails on corbels, the bridge of two girders, the crab, its hook with a coil
    for x, sg in ((-43.7, 1), (-20.3, -1)):
        for z0, z1 in ((-31.7, -6.3), (-5.7, 31.7)): m.box((x + sg * .28, 7.3, z0), (x + sg * .62, 7.72, z1), .03, style="clean", skip=""); m.box((x + sg * .41, 7.72, z0), (x + sg * .49, 7.84, z1), .01, "steel", skip="b")
        for z in np.arange(-30, 31, 4.0):
            if abs(z + 6) > .6: m.prism([(x, 7.32), (x + sg * .66, 7.32), (x + sg * .66, 7.1), (x, 6.5)], "z", z - .2, z + .2, style="clean")
    z = 15.0
    for e in (-.9, .9):
        m.box((-43.1, 7.98, z + e - .13), (-20.9, 8.62, z + e + .13), .02, "steel", skip="")
        for y in (7.96, 8.62): m.box((-43.1, y - .02, z + e - .24), (-20.9, y + .03, z + e + .24), .01, "steel", skip="")
        for x in np.arange(-42.4, -21, 1.6): m.box((x - .015, 8.0, z + e - .22), (x + .015, 8.6, z + e + .22), 0, "steel", skip="tb")
        m.box((-43.0, 8.65, z + e - .03), (-21.0, 8.72, z + e + .03), 0, "steel", skip="b")
    for x in (-43.25, -20.75):
        m.box((x - .2, 7.86, z - 1.6), (x + .2, 8.3, z + 1.6), .05, "steel", skip="")
        for e in (-1.25, 1.25): m.lathe((x, 7.98, z + e), "x", [(-.07, 0), (-.07, .17), (.07, .17), (.07, 0)], 14, "steel")
    x = -33.4; m.box((x - .9, 8.75, z - 1.15), (x + .9, 8.95, z + 1.15), .03, "steel", skip=""); m.lathe((x - .6, 9.2, z - .3), "x", [(0, 0), (0, .3), (.06, .3), (.06, .22), (1.1, .22), (1.1, .3), (1.16, .3), (1.16, 0)], 16, "steel"); m.box((x - .9, 8.95, z + .45), (x - .1, 9.45, z + .95), .08, "steel", skip="")
    for e in (-.13, .13):
        for g in (-.1, .1): m.tube([(x + e, 9.1, z - .3 + g), (x + e * .8, 5.5, z + g * .7)], .012, 4, "iron")
    m.box((x - .26, 5.15, z - .16), (x + .26, 5.7, z + .16), .08, "steel", skip=""); m.lathe((x, 5.5, z - .19), "z", [(0, 0), (0, .19), (.38, .19), (.38, 0)], 14, "steel")
    m.tube([(x, 5.2, z), (x, 5.0, z)] + [(x + .17 * math.sin(t), 4.82 + .17 * math.cos(t), z) for t in np.linspace(.2, 4.3, 9)], .045, 7, "steel")
    for k in range(3): R = .62 - .06 * k; m.tube([(x + (.05 * k - .05), 4.02 + R * math.cos(t), z + R * .8 * math.sin(t)) for t in np.linspace(0, math.tau, 21)[:-1]], .06, 7, "cable", closed=True)
    # second tier over the racks: high enough to walk under
    for x, zs in ((-40, (-22, -10.5, 4, 20)), (-35.5, (-16, 0, 14, 26)), (-31, (-22, -10.5, 6, 20)), (-26.5, (-15, 1, 18.5))):
        for zc in zs:
            for z_ in (zc - 3.9, zc - .1, zc + 3.9):
                for sg in (-1, 1): m.box((x + sg * .45 - .06, 2.38, z_ - .06), (x + sg * .45 + .06, 4.75, z_ + .06), 0, "steel", skip="b")
                for y in (2.62, 3.42, 4.22): m.box((x - .5, y - .08, z_ - .05), (x + .5, y, z_ + .05), 0, "steel", skip="we")
                m.box((x - .5, 4.68, z_ - .05), (x + .5, 4.75, z_ + .05), 0, "steel", skip="")
            for y in (2.62, 3.42, 4.22):
                u = -.38
                while u < .34:
                    q = r.choice((.06, .08, .11, .13)); u += q
                    if r.uniform() < .74 and u < .4: a, b = zc - 4 - r.uniform(-.2, .5), zc + 4 + r.uniform(-.2, .5); m.tube([(x + u, y + q, a), (x + u, y + q, b)], q, 6, "cable")
                    u += q + .015
            if r.uniform() < .7: e = r.choice((-1, 1)); m.tube([(x + e * .42, 3.5, zc - 2.4), (x + e * .6, 3.05, zc - 1.6), (x + e * .62, 2.72, zc - .6), (x + e * .56, 3.1, zc + .7), (x + e * .42, 3.5, zc + 1.4)], .045, 6, "cable")
    # the tensioning line: out of the rack, through the machine, over two rollers and into the next rack
    m.tube([(-35.5, .62, 10.6), (-35.5, .64, 9.4), (-35.5, .65, 8.4), (-35.5, .65, 5.8), (-35.5, .60, 4.7), (-35.5, .53, 3.4)], .07, 9, "cable")
    for z_ in (9.35, 4.75): m.lathe((-35.5, .5, z_), "x", [(-.3, 0), (-.3, .11), (-.24, .06), (.24, .06), (.3, .11), (.3, 0)], 10, "steel"); [m.box((-35.5 + e - .025, 0, z_ - .05), (-35.5 + e + .025, .58, z_ + .05), 0, "steel") for e in (-.33, .33)]
    # trays along the west wall and under the roof, and what drops from them into the racks
    with W.On(m, -43.7, "E") as o:
        for a, b in ((-31.4, -6.4), (-5.6, 31.4)): W.tray(m, a, b, 5.2, 6, .7, .07); W.tray(m, a, b, 6.1, 4, .5, .05)
    for x, z0, z1 in ((-29, -5.6, 31.4), (-37.8, -31.4, -6.4)):
        for e in (-.35, .35): m.box((x + e - .03, 8.86, z0), (x + e + .03, 8.96, z1), 0, "steel", skip="")
        for z_ in np.arange(z0 + .5, z1, 1.2): m.box((x - .35, 8.86, z_ - .03), (x + .35, 8.9, z_ + .03), 0, "steel", skip="we", near=True)
        for z_ in np.arange(z0 + 1, z1, 4): [m.tube([(x + e, 8.9, z_), (x + e, 10, z_)], .014, 4, "iron") for e in (-.35, .35)]
        for k in range(5): m.tube([(x - .26 + k * .13, 8.95 + r.uniform(0, .02), z_) for z_ in np.linspace(z0, z1, 7)], r.uniform(.035, .06), 6, "cable")
    for x, z_, x1, z1 in ((-29.2, 2.5, -30.8, 3.4), (-28.8, 13, -26.7, 15.2), (-37.6, -14, -39.8, -12.4), (-38, -21, -35.7, -19.4)): m.tube([(x, 8.98, z_ - 1.2), (x, 8.9, z_ - .2), (x + (x1 - x) * .3, 7.6, z_ + .2), (x + (x1 - x) * .8, 5.6, (z_ + z1) / 2), (x1, 4.5, z1), (x1, 4.36, z1 + 1.2)], .06, 7, "cable")
    # the pit: an angle round it, a roller frame on its edge, five cables up and over into the racks
    for a, b in (((-28.06, 8.44), (-24.94, 8.54)), ((-28.06, 11.46), (-24.94, 11.56)), ((-28.06, 8.54), (-27.96, 11.46)), ((-25.04, 8.54), (-24.94, 11.46))): m.box((a[0], -.14, a[1]), (b[0], .02, b[1]), .01, "steel", skip="")
    with W.On(m, -28, "E") as o: W.rungs(m, o.u(11.0), -1.55, 0, .4, .13)
    for k in range(5): z_ = 8.9 + k * .3; m.tube([(-24.9, -1.42, z_), (-26.2, -1.40, z_), (-27.2, -1.0, z_), (-27.72, -.2, z_), (-28.1, .16, z_), (-29.0, .09, z_ + .06 * k), (-30.0, .08, z_ - .4 + .1 * k)], .062, 7, "cable")
    m.lathe((-27.96, .0, 8.6), "z", [(0, 0), (0, .07), (1.9, .07), (1.9, 0)], 10, "steel")


def switch_room(m):
    """The ladder of cables under the ceiling, the open floor with its props and wiring."""
    r = m.rng
    for z_, x0, x1 in ((32.6, 28.3, 39.6), (28.4, 28.9, 38.6)):   # ladders under the ceiling, one end down
        for e in (-.25, .25): m.box((x0, 2.86, z_ + e - .02), (x1, 2.94, z_ + e + .02), 0, "steel", skip="")
        for u in np.arange(x0 + .2, x1, .4): m.box((u - .02, 2.86, z_ - .25), (u + .02, 2.89, z_ + .25), 0, "steel", skip="ns", near=True)
        for k in range(6): m.tube([(u, 2.92 + r.uniform(0, .03), z_ - .19 + k * .075) for u in np.linspace(x0, x1, 6)], r.uniform(.018, .032), 5, "cable")
        for u in np.arange(x0 + 1, x1, 2.6): m.box((u - .02, 2.9, z_ - .27), (u + .02, 3.2, z_ - .23), 0, "iron", near=True); m.box((u - .02, 2.9, z_ + .23), (u + .02, 3.2, z_ + .27), 0, "iron", near=True)
    for k in range(7): a = 33.6 + k * .5 + r.uniform(-.1, .1); l = r.uniform(.2, .5); m.tube([(a, 2.92, 32.5), (a + .08, 2.8, 32.3), (a + .1, 2.8 - l * .6, 32.24), (a + r.uniform(-.1, .2), 2.8 - l, 32.2)], r.uniform(.010, .02), 5, "cable", True)
    x0, x1, z0, z1 = 31.4, 36.8, 26.7, 28.7; m.face([(x0, -.342, z0), (x1, -.342, z0), (x1, -.342, z1), (x0, -.342, z1)], (0, 1, 0), "deep")
    for a, b, c, d in ((x0 - .05, x1 + .05, z0 - .05, z0 + .02), (x0 - .05, x1 + .05, z1 - .02, z1 + .05), (x0 - .05, x0 + .02, z0, z1), (x1 - .02, x1 + .05, z0, z1)): m.box((a, -.06, c), (b, .015, d), .005, "steel", skip="")
    for a in np.arange(x0 + .6, x1 - .2, .6):
        for c in (z0 + .66, z0 + 1.33): m.box((a - .025, -.35, c - .025), (a + .025, -.05, c + .025), 0, "steel", near=True); m.box((a - .06, -.35, c - .06), (a + .06, -.33, c + .06), 0, "steel", near=True)
    for a in (z0 + .66, z0 + 1.33): m.box((x0, -.075, a - .02), (x0 + 2.2, -.04, a + .02), 0, "steel", skip="", near=True)
    for k in range(22):                                      # laid side by side, some wandered
        q = r.uniform(.012, .034); c = z0 + .1 + (z1 - z0 - .2) * (k + .5) / 22; ph = r.uniform(0, 6); w = .02 if k % 5 else .16; m.tube([(x_, -.335 + q + .016 * (k % 2), np.clip(c + w * math.sin(x_ * 1.4 + ph) + .03 * math.sin(x_ * 3.1 + ph), z0 + .05, z1 - .05)) for x_ in np.linspace(x0, x1, 14)], q, 6, "cable", True)
    for k in range(4): a = 32.2 + k * .23; q = r.uniform(.015, .03); m.tube([(a - .5, -.29, 27.0 + .1 * k), (a, -.24, 26.9), (a + .06, -.1, 26.6), (a + .1, .03 + q, 26.2), (a + .14, .02 + q, 25.95)], q, 6, "cable", True)
    for x_, z_, y_, n in ((30.6, 28.9, 0, 4), (37.6, 29.2, 0, 2)):    # the plates, piled and one on its own
        for k in range(n): m.push(x_ + r.uniform(-.04, .04), y_ + k * .035, z_ + r.uniform(-.04, .04), r.uniform(-9, 9)); m.box((-.3, 0, -.3), (.3, .032, .3), .004, "steel", skip=""); m.pop()


def bridge(m):
    """The covered way: a clean casing under its roof on both sides that carries the conduits, ribs between them, a line of light, one casing open."""
    r = m.rng; xs = (-19.7, -18, -12, -6, 0, 6, 14, 15.7)
    with W.Clean(m, 50) as k:
        for z, sg in ((-5.4, 1), (-2.6, -1)):
            for i, (a, b) in enumerate(zip(xs, xs[1:])):
                for j, (u, v) in enumerate(D.segments(a, b, 3.0)):
                    bare = (i, j, sg) in ((2, 1, 1), (4, 0, -1)); z0, z1 = sorted((z - sg * .03, z + sg * .46)); k.box((u + .012, 6.06, z0), (v - .012, 6.12, z1), 0, "slate")
                    if not bare:
                        k.box((u + .012, 6.12, z0), (v - .012, 6.60, z1), .035, "shell" if (i + j) % 4 else "slate", "y+y-"); k.box((u + .3, 6.24, z0 - .012), (u + .8, 6.45, z1 + .012), 0, "slate", "y-y+")
                    else:
                        for e in range(4): k.tube([(u, 6.2 + .1 * (e // 2), z + sg * (.12 + .15 * (e % 2))), ((u + v) / 2, 6.17 + .1 * (e // 2), z + sg * (.12 + .15 * (e % 2))), (v, 6.2 + .1 * (e // 2), z + sg * (.12 + .15 * (e % 2)))], .045, "rubber", 6)
                    if (i + j) % 3 == 1 and not bare: c = z + sg * .30; k.poly([(u + .5, 6.056, c - .03), (v - .5, 6.056, c - .03), (v - .5, 6.056, c + .03), (u + .5, 6.056, c + .03)], "lamp", n=(0, -1, 0))
        for x in xs[1:-1]:
            k.box((x - .10, 6.38, -5.0), (x + .10, 6.58, -3.0), .03, "slate", "y+")
            for z, sg in ((-5.4, 1), (-2.6, -1)): k.box((x - .12, 3.62, z - .12), (x + .12, 3.95, z + .12), .02, "slate", "y-"); k.box((x - .11, 4.0, z - .11), (x + .11, 6.06, z + .11), .035, "shell", "y-y+"); k.beam((x, 5.75, z + sg * .1), (x, 6.42, z + sg * .85), .12, .14, "slate", (1, 0, 0))
        for u, v in D.segments(-19.6, 15.6, 3.0): k.box((u + .02, 6.545, -4.75), (v - .02, 6.59, -3.25), 0, "shell", "y+")      # a light lid over the way
    for a, b in ((-18, -12), (-6, 0), (6, 14)):              # braces under the deck, and a pipe that crosses with it
        for z in (-5.1, -2.9): m.tube([(a, 3.3, z), ((a + b) / 2, 2.72, z), (b, 3.3, z)], .04, 6, "steel")
    W.pipe(m, [(-19.7, 3.02, -4.4), (15.7, 3.02, -4.4)], .13, 4.4); W.pipe(m, [(-19.7, 3.06, -3.6), (15.7, 3.06, -3.6)], .09, 4.4)
    m.tube([(-7.4, 6.2, -5.2), (-7.35, 6.0, -5.6), (-7.38, 5.4, -5.66), (-7.3, 4.8, -5.6)], .03, 6, "cable")


@D.look("footing")
def footing(m, lo, hi, q):
    """What a foot of the great drum stands on: a slab the tide has half laid bare."""
    r = m.rng; m.box((lo[0], -.5, lo[2]), hi, .09, base=-.5); D.fringe(m, np.array([lo[0], 0, lo[2]]), hi, .5, 6)
    for x in (lo[0] + .22, hi[0] - .22):
        for z in (lo[2] + .24, hi[2] - .24): m.lathe((x, hi[1], z), "y", [(0, .075), (.02, .075), (.02, .04), (.11, .04), (.11, 0)], 8, "iron", True)
    c = (lo + hi) / 2; m.heap(c[0] + r.uniform(-.5, .5), hi[2] + .3, 2.6, 1.3, .24, 0, "sand", r.uniform(-9, 9), 18, 4); m.heap(hi[0] + .2, c[2], 1.1, 1.7, .18, 0, "sand", r.uniform(-9, 9), 14, 3)


@D.look("dolphin")
def dolphin(m, lo, hi, q):
    """Where the cable barge made fast: three raked legs with pale sleeves over graphite, a collar where they meet, wrack to the height of the tide."""
    c = (lo + hi) / 2; m.push(c[0], 0, c[2], 25 + 50 * q["seed"]); top = (6.4, 5.6)[q["seed"]]
    with W.Clean(m, 60 + q["seed"], True) as k:
        A = []
        for i in range(3):
            a = i * math.tau / 3; P = lambda f: np.array([.72 * math.cos(a) * (1 - .78 * f), top * f - .3, .72 * math.sin(a) * (1 - .78 * f)]); A.append(P); k.beam(P(0), P(.98), .24, .24, "mech", (math.cos(a), 0, math.sin(a)), c=.05)
            for f0, f1 in ((.10, .30), (.33, .60), (.63, .80)): k.beam(P(f0), P(f1), .36 - .05 * f0, .36 - .05 * f0, "shell", (math.cos(a), 0, math.sin(a)), c=.08)
        k.turned((0, top * .84 - .3, 0), (0, 1, 0), [(0, 0, "mech"), (0, .42, "edge2"), (.04, .46, "slate"), (.30, .46, "edge"), (.36, .40, "shell"), (.95, .30, "edge"), (1.0, .24, "slate"), (1.0, 0)], "slate", 14)
        k.turned((0, top * .84 + .70, 0), (0, 1, 0), [(0, .10, "slate"), (.10, .10, "lamp"), (.18, .10, "slate"), (.24, .06, "slate"), (.24, 0)], "slate", 10)
        k.turned((0, top * .30 - .3, 0), (0, 1, 0), [(-.06, .60, "mech"), (-.06, .74, "mech"), (.06, .74, "mech"), (.06, .60)], "mech", 12)
    W.tress(m, [((p[0] + .2 * math.cos(b), p[1] + d, p[2] + .2 * math.sin(b)), (math.cos(b), 0, math.sin(b)), k) for P in A for p, k, d in ((P(.25), .8, 0), (P(.25), 1, -.35), (P(.25), .8, -.7), (P(.25), .9, -1.0)) for b in np.arange(0, 6.2, 1.2)], (.3, .7), (.07, .13), 1); m.pop()


def bend(pts, n=5):
    """A line through points (x, y, z) without corners."""
    P = np.array(pts, float); P = np.vstack([2 * P[0] - P[1], P, 2 * P[-1] - P[-2]]); out = []
    for a, b, c, d in zip(P, P[1:], P[2:], P[3:]):
        for k in range(n): t = k / n; out.append(.5 * (2 * b + (c - a) * t + (2 * a - 5 * b + 4 * c - d) * t * t + (3 * b - a - 3 * c + d) * t ** 3))
    return [tuple(p) for p in [*out, P[-2]]]


def coil(m, x, z, R, turns, q, y=0.0, squash=.8, yaw=0.0, mat="cable"):
    """Turns of heavy cable as they fell: each a little off the last, sagging to the ground between crossings."""
    r = m.rng; n = 26; pts = []; ca, sa = math.cos(math.radians(yaw)), math.sin(math.radians(yaw))
    for k in range(int(turns * n)):
        a = k * math.tau / n; i = k / n; e = R * (1 + .10 * math.sin(i * 2.4 + 1) + .05 * math.sin(3 * a + i)); u, v = e * math.cos(a) + .35 * q * 4 * math.sin(i * 3.1), e * squash * math.sin(a) + .25 * q * 4 * math.cos(i * 2.2); pts.append((x + u * ca - v * sa, y + q + .5 * q * (1 + math.sin(a * 1.0 + i * 5)) * min(1, i), z + u * sa + v * ca))
    m.tube(pts, q, 8, mat); return pts


def drum_face(m):
    """The great drum near by: twelve pale ribs from a graphite hub to its rim on both faces, plates between them, ladder, a few lights that never went out."""
    cx, cy, cz = 2, 11.5, -40; R = lambda a, r, z: (cx + r * math.cos(a), cy + r * math.sin(a), z); g = np.random.default_rng(4)
    with W.Clean(m, 70) as k:
        for sg in (-1, 1):
            z0 = cz + sg * 5.43; n = (0, 0, sg)
            for i in range(12):
                a = (i + .5) * math.tau / 12; k.beam(R(a, 2.3, z0 + sg * .16), R(a, 10.7, z0 + sg * .10), .62, .34, "shell" if i % 3 else "slate", n, .42, .22, .07); k.beam(R(a, 9.9, z0 + sg * .1), R(a, 11.3, z0 + sg * .1), .9, .30, "slate", n, c=.06)
                b = a + math.tau / 24; w = math.tau / 12
                for r0, r1, mat, gone in ((3.0, 6.0, "slate", .15), (6.12, 9.6, "slate", .30)):      # what lies between the ribs, bolted on, some lost
                    if g.uniform() < gone: continue
                    e0, e1 = .34 / r0 + .03, .30 / r1 + .03; q = [R(a + e0, r0, z0), R(a + w - e0, r0, z0), R(a + w - e1, r1, z0), R(b, r1 * 1.012, z0), R(a + e1, r1, z0)]; k.plate(q, n, .07, .035, mat)
                    if r0 > 5 and i % 4 == 1: p = np.array(R(b, 7.7, z0 + sg * .07)); k.hatch(p, n, (math.cos(b), math.sin(b), 0), 1.5, 1.7, "shell", .05)
                if i % 4 == 0: p = np.array(R(a, 8.9, z0 + sg * .285)); t = np.array([math.cos(a), math.sin(a), 0]); u = np.array([-t[1], t[0], 0]); k.poly([p - t * .35 - u * .05, p + t * .35 - u * .05, p + t * .35 + u * .05, p - t * .35 + u * .05], "lamp", n=n)
            for i in range(24): a, b = i * math.tau / 24 + .006, (i + 1) * math.tau / 24 - .006; k.plate([R(a, 10.85, z0), R(b, 10.85, z0), R(b, 11.6, z0), R(a, 11.6, z0)], n, .10, .05, "shell")
            k.turned((cx, cy, z0), n, [(.0, 2.7, "slate"), (.30, 2.6, "edge2"), (.36, 2.4, "slate"), (.36, 1.75, "slate")], "slate", 24)
    m.weed((cx - 5, cz + 5.5), (cx + 5, cz + 5.5), (0, 1), 0, .4, 2)


def drum_track(m):
    """The drum was rolled here from the water: two rails on sleepers, half under the sand, stop blocks at their ends. The tide has laid the
    sleepers bare on one side and buried them on the other."""
    r = np.random.default_rng(8)
    for z in (-44.9, -35.1):
        bury = lambda x: .06 * math.sin(x * .33 + z) + .05 * math.sin(x * .81 + 2 * z)
        for x in np.arange(-15.4, 25, .92):
            if -11.9 < x < -8.1 and z < -40 or -3.4 < x < 7.4 or r.uniform() < .10: continue
            low = bury(x) - .10 + r.uniform(-.02, .02); low += .03 if abs(low + .16) < .018 else 0; m.push(x + r.uniform(-.05, .05), low, z + r.uniform(-.08, .08), r.uniform(-5, 5)); l = r.uniform(.62, .80); m.box((-.12, -.05, -l), (.12, .17, l), .03, "concrete", base=-.05, skip="b"); m.pop()
        for a, b in ((-15.8, -12.2), (-7.9, -3.2), (7.2, 15.1), (15.3, 21.6)) if z < -40 else ((-15.8, -9), (-8.8, -3.2), (7.2, 13.0), (13.2, 24.8)):
            for y0, y1, w in ((.09, .115, .075), (.115, .20, .012), (.20, .24, .038)): m.box((a, y0, z - w), (b, y1, z + w), 0, "iron", skip="")
            for x in np.arange(a + .3, b, 1.84): m.box((x - .05, .10, z - .12), (x + .05, .135, z + .12), 0, "iron", near=True)
    # one length was torn up and lies across
    m.push(18.4, .30, -42.6, 24); [m.box((-3, y0, -w), (3, y1, w), 0, "iron", skip="") for y0, y1, w in ((-.06, -.04, .075), (-.04, .05, .012), (.05, .09, .038))]; m.pop()


def shore(m):
    """North of the halls, round the great drum: its last turns on the ground, the cable that came with it out of the sea, a brake band."""
    r = np.random.default_rng(21); drum_track(m); drum_face(m)
    coil(m, 11.2, -39.6, 2.3, 3.6, .15, 0, .72, 20); coil(m, 12.6, -37.6, 1.5, 1.7, .15, 0, .8, 70)
    m.tube(bend([(5.6, 4.8, -40.4), (7.6, 3.1, -40.6), (8.6, 1.5, -40.8), (9.3, .42, -40.9), (10.2, .16, -41.0), (11.6, .16, -41.6)]), .15, 9, "cable")      # from the drum to its fallen turns
    for q, pts in ((.17, [(25, -.2, -47.9), (22, .12, -47.4), (17.4, .15, -46.7), (13.6, .15, -46.4), (10.4, .15, -44.9), (8.4, .15, -42.6), (6.8, .5, -41.2), (5.2, 2.2, -40.9), (4.9, 4.9, -40.8)]), (.17, [(20, -.2, -47.9), (17, .13, -47.5), (12.6, .15, -47.2), (9.6, .15, -45.7), (7.6, .15, -43.0), (5.6, .15, -41.2), (2.6, .15, -40.6), (-1.8, .15, -40.9), (-5, .1, -40.2)])): m.tube(bend(pts), q, 9, "cable")
    # a brake band off the drum's rim: a long bow of steel with its lining, its eye at one end
    B = [(18.6 + 5.2 * math.sin(a), .04 + .22 * math.sin((a + .7) * 2.1), -33.4 - 2.6 * math.cos(a)) for a in np.linspace(-.7, .8, 15)]
    for p, q in zip(B, B[1:]):
        p, q = np.array(p), np.array(q); up = np.array([0, .30, 0]); o = np.cross(q - p, (0, 1, 0)); o = o / np.linalg.norm(o) * .02
        for s_ in (1, -1): m.face([p + o * s_, q + o * s_, q + up + o * s_, p + up + o * s_], o * s_, "iron" if s_ > 0 else "seal")
        m.face([p + up - o, q + up - o, q + up + o, p + up + o], (0, 1, 0), "iron")
    # stones and wrack in knots along the feet and the track, sand that the tide combed behind them
    st = [];
    for x, z, n, k in ((-2.4, -43.2, 16, 1.0), (7.6, -48.0, 18, 1.5), (13, -44.2, 14, 1.2), (-13.4, -45.4, 16, 1.1), (20, -36.8, 14, 1.3), (26.6, -42.8, 12, 1.2)):
        for _ in range(n): st.append((x + r.normal(0, k), 0, z + r.normal(0, k * .6), .10 + .34 * r.random() ** 3))
    W.cobbles(m, [(x, y - .03 - .18 * d, z, d) for x, y, z, d in st if -47.9 < z < -36.4])
    for x, z, a, b, h, yaw in ((-4, -35.6, 4.2, 1.1, .16, 6), (9.5, -45.4, 5, 1.0, .18, -5), (-13, -44.0, 3, .9, .16, 8), (16.5, -34.6, 4.4, .9, .14, -4), (3, -40, 3.2, 1.4, .10, 80)): m.heap(x, z, a, b, h, 0, "sand", yaw, 20, 4)
    mats(m, [(-3, -36.4), (5.4, -34.4), (9.6, -36.2), (14.6, -40.6), (-8.4, -44.4), (0, -45.6), (21, -45.0), (-15, -36), (24, -37.2), (-1.5, -31)])


def mats(m, at, y=.012, size=(.5, 1.2)):
    """Wrack that the ebb left lying: flat mats of blades, long in one direction."""
    r = m.rng; spots = []
    for x, z in at:
        a, L = r.uniform(0, math.pi), r.uniform(*size); c, s_ = math.cos(a), math.sin(a); q = r.uniform(0, 6.28, 3)
        R = lambda t: 1 + .28 * math.sin(3 * t + q[0]) + .2 * math.sin(5 * t + q[1]) + .12 * math.sin(9 * t + q[2]); ring = [(L * .55 * R(t) * math.cos(t), L * .2 * R(t) * math.sin(t)) for t in np.linspace(0, math.tau, 17)[:-1]]; P = lambda u, v, h: (x + u * c - v * s_, h, z + u * s_ + v * c)
        for (u0, v0), (u1, v1) in zip(ring, ring[1:] + ring[:1]):      # a wet lump in the middle, blades that stick out of it
            m.face([P(0, 0, y + .028), P(u0 * .6, v0 * .6, y + .02), P(u1 * .6, v1 * .6, y + .02)], (0, 1, 0), "weed", near=True); m.face([P(u0 * .6, v0 * .6, y + .02), P(u0, v0, y - .012), P(u1, v1, y - .012), P(u1 * .6, v1 * .6, y + .02)], ((u0 * c - v0 * s_), .4 * L, (u0 * s_ + v0 * c)), "weed", near=True)
            for _ in range(2): f = r.uniform(.7, 1.0); X, _, Z = P(u0 * f, v0 * f, 0); spots.append(((X, y + .02, Z), (r.normal(0, .25), 1, r.normal(0, .25)), r.uniform(.2, .7)))
    W.tress(m, spots, (.12, .32), (.03, .07), 1)


def landing(m):
    """South of the halls: the sea cables come in over roller stands to the shelter; marks and leavings of the last work."""
    r = np.random.default_rng(5)
    stands = [(1.2, 44.6), (-.2, 41.6), (-1.6, 38.6), (-2.3, 35.6)]
    for x, z in stands:                                      # low stands with two rollers in a V, bolted to the floor
        m.push(x, 0, z, 14); m.box((-.62, 0, -.17), (.62, .06, .17), .012, "steel", skip="b")
        for sg in (-1, 1): m.box((sg * .55 - .03, .05, -.10), (sg * .55 + .03, .36, .10), .008, "steel", skip="b"); m.tube([(0, .10, 0), (sg * .55, .30, 0)], .062, 9, "steel"); m.lathe((sg * .50, .05, .12), "y", [(0, .03), (.03, .03), (.03, 0)], 6, "iron", True)
        m.box((-.05, .05, -.09), (.05, .14, .09), 0, "steel", skip="b"); m.pop()
    m.tube(bend([(2.9, -.18, 48.4), (2.4, .10, 47.2), (1.9, .22, 46.0), (1.2, .295, 44.6), (.5, .23, 43.1), (-.2, .295, 41.6), (-.9, .23, 40.1), (-1.6, .295, 38.6), (-2.0, .23, 37.1), (-2.3, .295, 35.6), (-2.5, .16, 34.4), (-2.7, .12, 33.4), (-3.3, .12, 32.4), (-4.3, .12, 31.9), (-5.2, .13, 31.7)], 3), .115, 10, "cable")
    m.lathe((-5.2, .13, 31.7), "x", [(-.35, 0), (-.35, .09), (-.12, .16), (.05, .16), (.05, 0)], 12, "steel")
    m.tube(bend([(4.6, -.2, 48.4), (4.2, .10, 46.9), (3.6, .11, 45.0), (2.3, .11, 42.2), (1.9, .11, 39.4), (3.0, .11, 37.2), (4.4, .11, 35.9), (4.7, .11, 34.6), (3.6, .11, 33.9)], 3), .11, 9, "cable")      # a second one that never was led in
    m.lathe((3.6, .11, 33.9), "x", [(-.004, .10), (-.004, 0)], 9, "steel"); [m.tube([(3.6, .11 + .07 * math.sin(a), 33.9 + .07 * math.cos(a)), (3.45, .11 + .12 * math.sin(a), 33.9 + .12 * math.cos(a)), (3.32, .13 + .20 * math.sin(a), 33.88 + .2 * math.cos(a))], .008, 4, "iron", True) for a in np.linspace(0, math.tau, 9)[:-1]]
    m.tube(bend([(14.75, 1.18, 43.0), (14.3, .86, 42.72), (13.9, .30, 42.5), (13.4, .06, 42.4), (12.3, .055, 42.6), (11.3, .055, 43.3), (10.9, .055, 44.2), (11.5, .055, 44.8), (12.4, .075, 44.5), (12.7, .12, 43.6), (12.1, .16, 42.9), (10.8, .07, 42.6), (9.7, .055, 43.1), (9.3, .055, 44.3), (10.2, .055, 45.5)]), .05, 8, "timber")
    with W.On(m, 36.3, "S") as o:                            # Hall B's end wall: a riser with its valve, conduits to a box, a tray over them, a ring
        W.tray(m, *sorted((o.u(18.2), o.u(22.6))), 4.9, 4, .6); W.bundle(m, o.u(19.0), .1, 4.7, 4, .034, .10); W.box(m, o.u(19.02), 1.55, .66, .9, .14); W.pipe(m, [(o.u(20.7), 0, -.13), (o.u(20.7), 6.6, -.13), (o.u(20.7), 6.6, .1)], .10, 2.1); m.lathe((o.u(20.7), 3.4, -.13), "y", [(0, .1), (0, .19), (.05, .19), (.05, .13), (.28, .13), (.28, .19), (.33, .19), (.33, .1)], 12, "iron"); W.ring_plate(m, o.u(22.0), 1.1); W.rungs(m, o.u(21.9), 2.6, 9.6, .44, .14)
    for x, z in ((3.3, 44.3), (1.95, 40.4)): m.box((x - .5, 0, z - .1), (x + .5, .09, z + .1), .012, "rubber", skip="b")
    mats(m, [(11, 41), (13.6, 41.2), (10.6, 46.4), (4, 47), (-5, 43.4), (13.4, 37.6), (9, 46.4), (-7, 38), (17.6, 39.6), (-15, 34), (-21, 44), (31, 45), (12.6, 31.5)])
    st = [(x + r.normal(0, .5) * k, -.01, z + r.normal(0, .16) * k, .05 + .16 * r.random() ** 3) for x, z, n, k in ((12.6, 47.0, 16, 1.6), (.4, 47.0, 14, 1.5), (8.6, 42.15, 8, .8)) for _ in range(n)]; W.cobbles(m, st)
    for x, z, a, b, h, yaw in ((12, 47.2, 5, .9, .15, 0), (6, 42.5, 4, .7, .12, 4), (-2, 47, 4, .8, .14, 0)): m.heap(x, z, a, b, h, 0, "sand", yaw, 18, 3)


def chase(m):
    """The way of the cables from the great drum to the yard, let into the floor under plates; some were lifted, and lie beside it."""
    r = np.random.default_rng(3); x = -.7; n = 21
    for k in range(n):
        z = -33.2 + k * .95
        if k in (4, 5, 11, 12, 13, 18):
            m.face([(x - .5, .018, z - .475), (x + .5, .018, z - .475), (x + .5, .018, z + .475), (x - .5, .018, z + .475)], (0, 1, 0), "seal"); continue
        m.push(x + r.uniform(-.015, .015), r.uniform(0, .008), z, r.uniform(-1.2, 1.2)); m.box((-.5, -.01, -.465), (.5, .024, .465), .008, "steel", skip="b"); [m.box((e - .05, .022, -.02), (e + .05, .026, .02), 0, "seal", skip="b", near=True) for e in (-.32, .32)]; m.pop()
    for a, b in ((-29.9, -27.95), (-23.25, -20.4), (-16.6, -15.6)):
        for k, q in enumerate((.055, .05, .06, .045, .05)): m.tube([(x - .34 + .16 * k + .03 * math.sin(z * 2 + k), -.006 + q * .5 + .02 * math.sin(z * 1.3 + 2 * k), z) for z in np.linspace(a, b, 5)], q, 6, "cable")
    for sg in (-1, 1): m.box((x + sg * .56 - .05, -.02, -33.7), (x + sg * .56 + .05, .03, -13.8), .008, "iron", skip="b")
    for a, z, yaw, h in ((.7, -28.6, 14, 0), (.76, -28.5, 24, .03), (-2.0, -21.6, 71, 0), (.75, -22.4, -8, 0), (.72, -15.7, 33, 0)): m.push(a, h + .012, z, yaw); m.box((-.5, -.012, -.465), (.5, .02, .465), .008, "steel", skip="b"); m.pop()


def vents(m):
    """What stands on the roofs against the sky: three cast cowls, a hatch house, the stay of a mast that fell."""
    for x, z, k in ((-37, -21, 1.0), (-37, 3, 1.0), (-37, 23, .7)):
        m.lathe((x, H + .4, z), "y", [(0, 1.0), (1.1 * k, .92), (1.1 * k, 1.25), (1.35 * k, 1.45), (1.6 * k, 1.35), (1.85 * k, .7), (1.95 * k, 0)], 12, "concrete"); m.box((x - 1.25, H + .4, z - 1.25), (x + 1.25, H + .68, z + 1.25), .05, style="clean", skip="b")
    m.box((-31.4, H + .4, 27.2), (-28.4, H + 2.7, 30.2), .10, style="clean", skip="b"); m.box((-31.7, H + 2.65, 26.9), (-28.1, H + 2.95, 30.5), .06, style="clean", skip=""); m.box((-30.4, H + .5, 30.18), (-29.4, H + 2.4, 30.24), .01, "steel", skip="n")
    m.tube([(-42.6, H + .6, 26), (-34, H + 1.0, 26.8), (-24, H + .62, 28.4)], .07, 7, "steel")
    for x, z in ((21, -10), (35, -14), (29, 28)): m.box((x - .8, H + .4, z - .8), (x + .8, H + 1.15, z + .8), .06, style="clean", skip="b"); m.box((x - .95, H + 1.1, z - .95), (x + .95, H + 1.25, z + .95), .04, "steel", skip="")


def extras(s, m):
    """What belongs to this place alone."""
    shore(m); landing(m); vents(m); chase(m)
    hang_lights(s, m)
    for z in (-28, -20, -12, 4, 12, 20, 28): D.portal(m, "x", z, .8, -43.7, -20.3, H, .9, 1.7)      # Hall A's frames
    m.wear = .5; shells(m, s); m.wear = 1.0; tower(m); lantern(m); fallen_roof(m); cable_store(m); switch_room(m); bridge(m)
    plans = {("E", -19.7): ("-", "PL", "L", "TB", "l", "C", "-", "PL", "C"), ("W", -44.3): ("P", "L", "TC", "L", "B", "L", "P", "l", "C"), ("N", -32.3): ("-", "P", "TL", "TC", "-"), ("S", 32.3): ("-", "TP", "TL", "C", "-"),
             ("W", 15.7): ("P", "LC", "TB", "TC", "P", "T", "TCP", "l", "B", "-"), ("E", 40.3): ("-", "P", "L", "C", "B", "L", "P"), ("N", -20.3): ("-", "TL", "TP", "C", "-"), ("S", 36.3): ("-", "P", "L", "C", "-")}
    span = {-19.7: (-32.3, 32.3), -44.3: (-32.3, 32.3), -32.3: (-44.3, -19.7), 32.3: (-44.3, -19.7), 15.7: (-20.3, 36.3), 40.3: (-20.3, 36.3), -20.3: (15.7, 40.3), 36.3: (15.7, 40.3)}
    for f, at, us in BUTTS: side(m, s, f, at, us, *((-25.4, 32.3) if at == -19.7 else span[at]), plans[(f, at)])
    for z, out in ((-1, 1), (19, -1)): D.broken_edge(m, 15.9, 40.1, H, H + .5, z, out, 1.5)
    with W.On(m, 39.7, "W") as o:
        for a, b in ((-19.4, -1), (1, 16.8), (19.4, 24.4)): x0, x1 = sorted((o.u(a), o.u(b))); W.tray(m, x0, x1, 5.1, 5, .6, .06)
    # beside the portal at the end of the trench: conduits down the jamb with a box, and up over the frame
    with W.On(m, -19.7, "E") as o:
        W.bundle(m, o.u(20.0), .05, 8.4, 3, .05, .17, (-1, 2.4), 1.6); W.box(m, o.u(20.02), 1.55, .72, 1.0, .15); W.pipe(m, [(o.u(21.0), .1, -.1), (o.u(21.0), 9.3, -.1)], .075, 2.2)
    with W.On(m, 15.7, "W") as o: W.bundle(m, o.u(27.9), .05, 8.6, 3, .05, .17, (1, 2.4), 1.6); W.box(m, o.u(27.9), 1.55, .72, 1.0, .15)
    # pipes and boxes along the inside
    for x, sg, z0, z1 in ((-43.7, 1, -31, 0), (-43.7, 1, 4, 31), (39.7, -1, -19, 17)):
        for k, y in enumerate((3.3, 3.45, 3.6)): D.conduit(m, [(x + sg * .06, y, z0), (x + sg * .06, y, z1)], .04 if k else .055)
    for x, y, z, yaw in ((-43.7, 1.5, -12, -90), (-43.7, 1.5, 24, -90), (39.7, 1.5, 3, 90), (-27, 1.5, 31.7, 0)): D.junction(m, x, y, z, yaw)
    # the trench: a tray of cables on its west wall above the sea cables, a worn rim, irons to climb by
    with W.On(m, -13.1, "E") as o:
        for a, b in ((12.2, 29.0), (32.6, 36.8)):
            for y, n in ((-.62, 3), (-1.12, 4)):
                for u in np.arange(a + .4, b, 1.5): m.box((o.u(u) - .03, y - .12, -.46), (o.u(u) + .03, y - .07, .02), 0, "steel", skip="s"); m.box((o.u(u) - .03, y - .3, -.05), (o.u(u) + .03, y + .14, .01), 0, "steel", skip="s", near=True); m.box((o.u(u) - .03, y - .12, -.46), (o.u(u) + .03, y + .03, -.43), 0, "steel", skip="", near=True)
                for k in range(n): q = (.075, .06, .055, .05)[k]; m.tube([(o.u(u), y - .07 + q - .02 * abs(math.sin(u * 2.1)), -.09 - .105 * k - .01 * math.sin(u * 1.3 + k)) for u in np.arange(a, b + .1, .75)], q, 7, "cable")
    with W.On(m, -8.5, "W") as o:                            # the runs on the other wall, clamped flat to it
        for a, b in ((4.2, 13.6), (17.4, 40.5)):
            us = np.arange(a, b + .1, .72)
            for y, q in ((-.60, .062), (-.76, .062), (-.91, .05), (-1.03, .05)): m.tube([(o.u(u), y - .02 * abs(math.sin(u * 2.2)), -.072) for u in us], q, 8, "cable")
            for u in np.arange(a + .5, b, 2.16): m.box((o.u(u) - .05, -1.12, -.142), (o.u(u) + .05, -.50, -.0), .018, "steel", skip="s"); m.box((o.u(u) - .08, -.5, -.05), (o.u(u) + .08, -.4, 0), .01, "steel", skip="s")
    for x0, x1, z0, z1 in ((-13.42, -13.0, 12, 29.2), (-8.56, -8.2, 17.0, 29.2), (-8.56, -8.2, 4, 14), (-13.42, -13.0, 32.4, 37), (-8.56, -8.2, 32.4, 37), (-11.86, -11.44, 4, 12)):      # kerbs, low enough to step over
        for a, b in D.segments(z0, z1, 3.0): m.box((x0, -.16, a + .012), (x1, .09 + m.rng.uniform(-.012, .012), b - .012), .045, "floor", skip="b")
    for x, o, a, b in ((-8.5, -1, 4.3, 13.8), (-8.5, -1, 17.2, 40.5), (-11.5, 1, 4.3, 12)):      # wrack at the foot of the trench, shells over it
        m.weed((x, a), (x, b), (o, 0), -1.6, .7, 9); W.barnacles(m, (x, -1.55, a), (x, -1.0, b), (o, 0, 0), int(4.5 * (b - a)), (.014, .038), .16)
    # the cables that go from the splice vault up into the racks and drums
    for i in range(3): m.tube([(-8.4 + i * .1, -1.45, 14.4 + i * .32), (-2, -1.47, 14.5 + i * .3), (5.5, -1.47, 14.4 + i * .3), (8, -1.4, 15.2 + i * .3), (10.4, -1.3, 17.2 + i * .25)], .11, 8, "cable")
    m.tube([(25.2, .12, -8.9), (24.0, .1, -6.4), (23.6, .1, -2), (22.4, .1, 3), (22.8, .1, 9), (25.6, .1, 11.9), (27.0, .1, 14.4), (26.2, .1, 18.0), (23.4, .1, 19.4), (21.4, -.1, 20.0), (21, -1.3, 23), (21, -1.45, 34)], .1, 8, "cable")
    m.tube([(-1.1, .12, -9.9), (.4, .1, -7), (1.0, .1, -2), (-.4, .1, 1.4), (-6, .1, 2.0), (-9.2, .1, 3.2), (-9.4, -.6, 4.4), (-9.0, -1.45, 9), (-9.0, -1.47, 20)], .1, 8, "cable")
    # silt blown and washed into corners: walked over
    for x, z, rx, rz, h, a in ((-16.4, -27, .9, 3, .20, 0), (-18.4, 5, 1.3, 5, .16, 0), (14.6, 14, 1.3, 4, .16, 0), (14.4, -16, 1.4, 3, .15, 0), (-42.6, -18, 1.1, 5, .10, 0), (-32, 30.6, 6, 1.2, .12, 0), (37.6, 9, 1.8, 6, .14, 0), (22, 0, 2, 4, .10, 10), (-2, 40, 7, 2, .16, 5),
                              (-26, 35, 8, 2.4, .2, 0), (34, 38.5, 6, 2, .2, 0), (-8, -44, 10, 2.5, .2, 0), (24, -25, 9, 3, .2, 0), (-34, -35.4, 9, 2.4, .2, 0), (5, -4, 3, 1.4, .1, 30)): m.heap(x, z, rx, rz, h, 0, "silt", a)
    # the last cable off the great drum, down into the long duct
    m.tube(bend([(-4.7, 7.2, -40), (-7.2, 5.6, -39.9), (-9.0, 3.2, -39.7), (-9.9, .6, -39.5), (-10.2, -.9, -38.9), (-10.2, -1.42, -37.4), (-10.3, -1.45, -30)], 3), .16, 10, "cable")
    mats(m, [(-16.4, 22.8), (-17.8, 12.6), (-14.4, 8), (-6.6, 20.6), (3.4, 23), (8, 6.4), (12.8, 21), (-3, -14), (7.4, -20), (-15, -20), (10.6, -3), (-7.4, 27)], size=(.35, .9))
    mats(m, [(-15.0, 16.5), (-16.9, 19.4), (-14.6, 26.2), (-17.2, 30.4), (-15.6, 34.2), (-6.2, 24.4), (-4.8, 13.0), (9.2, 24.8), (11.4, 9.6), (-14.2, -1.2), (6.0, -8.4)], size=(.6, 1.5))      # long strands, as the last tide combed them
    for f, at, u, w, h, o_, sd in PORTALS:                   # shells on the feet of the great portals
        with W.On(m, at, f) as o:
            for e in (-1, 1): c = o.u(u) + e * (w / 2 + sd / 2); W.barnacles(m, (c - sd * .45, .02, -.92), (c + sd * .45, .7, -.92), (0, 0, -1), 50, (.012, .036), .14); m.weed((c - sd * .55, -.92), (c + sd * .55, -.92), (0, -1), 0, .9, 9); m.weed((c - e * sd * .5, -.9), (c - e * sd * .5, 0), (-e, 0), 0, .9, 9); m.weed((c + e * sd * .5, -.9), (c + e * sd * .5, 0), (e, 0), 0, .9, 9)
    m.traffic = [w for w in m.traffic if not (-12 < w[0][0] < -8 and w[0][1] > 4)]      # nobody drives in the trench: it grows there right to the way
    # the yard: a slot drain along the foot of either hall, wrack and shells thick at their walls and at the trench
    W.drain(m, -17.75, -8.8, 8.9, gone=(4,)); W.drain(m, -17.75, 11.1, 30.2, gone=(7,)); W.drain(m, 12.9, -18.6, 13.6, gone=(3, 15)); W.drain(m, 12.9, 17.4, 34.6, gone=(6,))
    for x, sg, a, b in ((-19.7, 1, 7.7, 13.0), (-19.7, 1, 18.9, 22.0), (-19.7, 1, 23.2, 28.8), (-19.7, 1, .0, 6.4), (15.7, -1, 8.6, 15.4), (15.7, -1, 16.6, 20.9), (15.7, -1, 27.1, 30.4), (15.7, -1, 31.6, 34.4), (15.7, -1, .6, 7.4)): W.crusts_on(m, (x, 0, a), (x, 0, b), (sg, 0, 0), int(1.8 * (b - a)), .06, .85, .36, 18)
    for z in (.6, 7, 22.6, 29.4): W.crusts_on(m, (-18.8, 0, z - .6), (-18.8, 0, z + .6), (1, 0, 0), 5, .05, .8, .3, 20)
    for z in (0, 8, 16, 31): W.crusts_on(m, (14.8, 0, z - .6), (14.8, 0, z + .6), (-1, 0, 0), 5, .05, .8, .3, 20)
    for x, o, a, b in ((-8.5, -1, 17.4, 40), (-13.1, 1, 12.2, 29)): W.crusts_on(m, (x, -1.6, a), (x, -1.6, b), (o, 0, 0), int(1.5 * (b - a)), .05, .5, .34, 18)
    for x, sg, a, b in ((-19.62, 1, 7.6, 12.6), (-19.62, 1, 19.2, 28.8), (15.62, -1, 8.6, 21), (15.62, -1, 27.2, 34.4)): m.weed((x, a), (x, b), (sg, 0), 0, .95, 9)
    for x, sg, a, b in ((-19.7, 1, 18.9, 22.0), (-19.7, 1, 23.2, 28.8), (-19.7, 1, 7.7, 12.8), (15.7, -1, 9.0, 15.2), (15.7, -1, 27.1, 30.4)):      # over it, hanging from the wall
        for y, l in ((1.35, .5), (.95, .55), (.55, .5)): W.hanging(m, (x, a), (x, b), (sg, 0), y, l, 13)
    yard = [("", "", [(-16.5, 31), (-16.5, 0)]), ("", "", [(12.5, 34), (12.5, 0)])]
    W.by_the_way(m, [*s.routes, *yard], 5.0, .08, 15000)

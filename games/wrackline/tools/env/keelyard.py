"""Keelyard: a dry dock with a grounded barge, repair bays, the Bulwark's apron and the Gantry's open ground. Ground -6 m."""
import math
import numpy as np
from types import SimpleNamespace
from place import Site
from kit import unit
import dress as D
import halls_kit as W
import keel_parts as K
from props import put
import pieces as PC
import kit
kit.PLAIN["iron"] = dict(color=(.036, .030, .026), rough=.8)      # under the open sky of the dock the common tone turned pink
from causeway import DRIFT, chains, cover, foot, lean, pipe_piles, pipes, settle, shelter, shelters, track

BAYS = (-36, -20, -4, 12)
BRIDGES = (-34, -18)                                        # over the trench, at these z
STEPS = (2, 1, 0, -1)                                       # tops of the dock's steps
HULL_FOOT, HULL_TOP = -.6, 7.0
HATCH = (-2.2, 2.2, -11, -6.6)                              # x0, x1, z0, z1 of the opening in the deck
DECK_END = 6.0                                              # where the barge's deck broke off


def layout():
    s = Site("keelyard", "Keelyard", -6, -70, 106, -50, 50, floor=-2.8); DRIFT[0] = "sand"
    # --- Dry dock: floor 2 m down, walls 3 m up, steps of 1 m whose corners are cut 45 degrees ---
    s.cut(-12, 12, -20, 36, -2); s.cast_cuts = True        # a dock's bottom is cast; what lies on it was washed in
    s.box("dock_wall", "concrete", -16, -12, -30, 36, 0, 3); s.box("dock_wall", "concrete", 12, 16, -30, 36, 0, 3)
    s.box("dock_head", "concrete", -12, 12, -30, -20, 0, 3)
    for i, top in enumerate(STEPS):
        a, zf = 12 - .8 * i, -20 + .8 * i
        for sg in (-1, 1): s.box("dock_step", "concrete", sg * a, sg * (a - .8), -20, 33, -2, top, draw=False)
        s.box("dock_step", "concrete", -a, a, zf, zf + .8, -2, top, draw=False)
        for sg in (-1, 1):                                  # the cut corner: 1.6 m along each side
            k = 1.6 / (2 * math.sqrt(2)) / math.sqrt(2)
            s.turn("dock_corner", "concrete", sg * (a - .8 - k), zf + .8 + k, 1.6 * math.sqrt(2), 1.6 / math.sqrt(2), top + 2, sg * 45, -2, draw=False)
    # gate: one leaf shut, the other stuck open, and the ramp out to the sea side
    s.cut(-3, 5, 37, 47, -2); s.cut(-12, 12, 36, 37, -2)
    s.box("dock_gate", "concrete", -12, -2, 36, 37, -2, 3, edge=1); s.box("dock_gate", "concrete", 4, 12, 36, 37, -2, 3, edge=-1)
    s.ramp("ramp", -3, 5, 37, 47, -2, 0, "z", base=-2.8)
    for sg in (-1, 1): s.at("gate_winch", "concrete", sg * 14.8, 34.8, 1.4, 1.4, 1.2, 3)
    # climbs from the yard to the wall top: 1.2, 1.2, 0.6
    for x, sg in ((-16, -1), (16, 1)):
        for z in (-12, 22): s.at("step", "concrete", x + sg * .8, z, 1.6, 3, 2.4); s.at("step", "concrete", x + sg * 2.4, z, 1.6, 3, 1.2)
    for x0, x1 in ((-16, -15.6), (15.6, 16)):
        for z0, z1 in ((-29, -15), (-9, 0), (10, 19)): s.box("wall_parapet", "concrete", x0, x1, z0, z1, 3, 4.0)
    for sg in (-1, 1):
        for z in (-17, 7, 14, 29): s.at("bollard", "concrete", sg * 12.7, z, .6, .6, .7, 3)
    for z in K.PIERS: s.at("runway_pier", "concrete", -15.0, z, 1.0, 1.0, K.RUNWAY - 3, 3)
    # --- The barge on its keel blocks. 1.4 m under it: room to crawl ---
    for z in range(-14, 24, 4):
        for x in (-3.6, 0, 3.6): s.at("keel_block", "concrete", x, z, 1.2, 1.6, 1.4, -2)
    s.box("barge_floor", "hull", -6, 6, -16, 24, HULL_FOOT, 0, draw=False)
    s.wall("barge_side", -5.8, -5.8, -16, 24, 7, [(-8, 3, 3), (12, 3, 2.6), (2, 2.4, 6.2, 3)], t=.4, kind="hull")
    s.wall("barge_side", 5.8, 5.8, -16, 24, 7, [(16, 3, 3), (-6, 3, 2.6), (2, 2.4, 6.2, 3)], t=.4, kind="hull")
    s.box("barge_end", "hull", -5.6, 5.6, -16, -15.6, 0, 7, draw=False); s.box("barge_end", "hull", -5.6, 5.6, 23.6, 24, 0, 7, draw=False)
    s.box("barge_bow", "hull", -5, 5, 24, 24.7, 2.6, 7.6, draw=False)
    for z, u in ((-3, 1), (9, -1)): s.wall("barge_bulkhead", -5.6, 5.6, z, z, 7, [(-3.6 * u, 1.6, 2.4), (3.6 * u, 1.2, 5.4, 3)], t=.4, kind="hull")
    x0, x1, z0, z1 = HATCH                                  # the deck, with its cargo hatch open to the sky
    for a, b, c, d in ((-6, 6, -16, z0), (-6, x0, z0, z1), (x1, 6, z0, z1), (-6, 6, z1, DECK_END)): s.box("barge_deck", "roof", a, b, c, d, 7, 7.3)
    s.box("walkway", "walk", -5.6, 5.6, -1, 5, 2.8, 3)      # the middle deck, joined to both walls
    s.box("walkway", "walk", 2.4, 5.6, -12, -1, 2.8, 3); s.box("walkway", "walk", -5.6, -2.4, 5, 18, 2.8, 3)
    for sg in (-1, 1):
        s.box("walkway", "walk", sg * 5.6, sg * 12, .8, 3.2, 2.8, 3)
        for z in (.7, 3.2): s.box("walk_rail", "thin", sg * 6.1, sg * 12, z, z + .1, 3, 4)
    s.box("walkway", "walk", -9.8, -6, -9.5, -6.5, -.2, 0); s.box("walkway", "walk", 6, 9.8, 14.5, 17.5, -.2, 0)      # planks into the hold
    s.box("walkway", "walk", 6, 9.8, -7.5, -4.5, -.2, 0); s.box("walkway", "walk", -9.8, -6, 10.5, 13.5, -.2, 0)
    s.at("hold_step", "hull", -3.9, 19, 2, 1.8, 1.2); s.at("hold_step", "hull", 4.2, -13.3, 2, 1.8, 1.2)
    s.at("hold_crate", "thin", 2, 14, 2, 2, 2.4); s.at("hold_crate", "thin", -2, -10, 2, 2, 2.4); s.at("drum_flat", "concrete", .4, 19.4, 2.3, 2.3, 1.2); cover(s, "low_pigs", -3.8, 2.5, "z", 2, .7); s.drum(4.35, 22.1, "x"); s.drum(4.35, 19.6, "x"); s.at("cargo_cases", "hull", 4.75, 12.2, 1.35, 2.8, 2.4); s.at("cargo_cases", "hull", .2, -3.95, 2.8, 1.3, 2.3); s.at("cargo_cases", "hull", 4.8, -9.7, 1.3, 2.7, 1.2)
    for z in (-14.5, -12.45): s.at("bunk", "thin", -5.12, z, .92, 1.95, 1.95)
    s.at("mess_table", "thin", 1.0, -12.4, 1.9, .8, .8); s.at("stove", "thin", 2.3, -15.0, .7, .7, 1.05)
    # --- Control cabin on the dock head ---
    s.wall("cabin_wall", -5, 5, -28.8, -28.8, 3, [(-3, 1.2, 2.2)], t=.4, y=3, foot=0); s.wall("cabin_wall", -5, 5, -22.2, -22.2, 3, [(3, 1.2, 2.2), (-2, 2.4, 2.2, 1.2)], t=.4, y=3, foot=0)
    for x in (-5, 5): s.wall("cabin_wall", x, x, -28.6, -22.4, 3, t=.4, y=3, foot=0)
    s.box("cabin_roof", "roof", -5.4, 5.4, -29.2, -21.8, 6, 6.3)
    s.at("cabin_desk", "thin", -1, -25.5, 3, 1, 1.2, 3)
    # --- Repair bays, west ---
    s.surface(-66, -16, -42, 38, "floor"); s.surface(-16, 50, -32, 36, "floor"); s.surface(16, 50, -40, 42, "floor")
    s.surface(62, 106, -46, 46, "sand"); s.surface(76, 92, -50, 50, "road"); s.surface(-70, 106, -50, -46, "silt"); s.surface(76, 92, -50, -46, "road"); s.surface(-70, -66, -50, 50, "silt")
    bx0, bx1 = -64, -48
    s.wall("bay_back", bx0, bx0, -36, 12, 8, [(-28, 1.2, 2.2), (4, 1.2, 2.2)])
    for z in (-36, 12): s.wall("bay_wall", bx0, bx1, z, z, 8)
    for z in (-20, -4): s.wall("bay_wall", bx0, bx1, z, z, 8, [(-60 if z < -10 else -55, 1.6, 2.4)])
    s.box("bay_roof", "roof", bx0 - .3, bx1 + 1.2, -36.8, 12.8, 8, 8.5)
    for z in BAYS: s.at("hall_pier", "concrete", bx1 + .6, z, 1.2, 1.6, 8)
    for a, b in zip(BAYS, BAYS[1:]): s.box("bay_lintel", "roof", bx1 + .2, bx1 + 1.0, a + .8, b - .8, 7, 8)
    s.pad(-58, -28, 5, 4); s.pad(-57, 5, 5, 4); s.rack(-52, -33, "x"); s.rack(-62.6, -12, "z"); s.at("bay_bench", "thin", -55, -8, 4, 1.2, 1.2)
    s.at("plate_rolls", "thin", -56.0, -20.95, 3.6, 1.2, 1.2)
    for z in (-17.7, -15.9): s.at("pump_riser", "concrete", -63.2, z, .7, .7, 3.4, draw=False)
    # in the bays: a pump housing opened up, a drover that somebody took apart, shores and a shaft put by
    cover(s, "low_stack", -52, -14, "z", 2, .8); put(s, "hall_winch", -51.6, .4, 82); put(s, "site_pump_housing", -58.6, -14.2, 8); put(s, "site_keel_shores", -51.2, -26, 88); put(s, "old_drover_hull", -54.6, -16.2, 32); put(s, "trace_tool_cart", -56.6, -11.0, -24); put(s, "trace_lamp_stand", -53.0, -18.2, 40); put(s, "old_shells", -56.2, -17.6, 20, solid=False)
    put(s, "site_keel_shaft", -59.4, -34.2, 0); s.at("lockers", "thin", -60.6, 11.3, 1.92, .57, 2.0); put(s, "trace_workbench", -52.6, 10.9, 0); put(s, "hall_sheave", -62.9, -1.2, 90); put(s, "trace_meal", -54.4, -8.1, 8, 1.23, solid=False); put(s, "trace_plate_tally", -47.2, -20.9, 0)
    s.box("pipe_run", "hull", -62, -50, -38.5, -37.5, 0, 1.0)
    # crane rail from the bays to the dock, on a post in the yard and a portal on the dock wall
    s.box("crane_rail", "roof", bx1 + 1.2, -8.6, -12.6, -11.4, 7.6, 8.5); s.at("crane_post", "concrete", -30, -12, 1.2, 1.2, 7.6)
    for z in (-14.6, -9.4): s.at("crane_leg", "concrete", -14.9, z, .8, .8, 4.6, 3)
    s.box("crane_yoke", "roof", -15.3, -14.5, -14.2, -9.8, 6.7, 7.6)
    # --- West yard. The trench is only 0.8 m deep behind kerbs of 0.8, so that this way stays dry longer than the dock ---
    s.cut(-27, -24, -50, -6, -.8)
    for z in BRIDGES:                                        # humps: 1.3 m clear under them
        s.box("bridge_deck", "concrete", -27.6, -23.4, z - 2, z + 2, .5, .8)
        s.box("bridge_foot", "concrete", -27.6, -27, z - 2, z + 2, 0, .5); s.box("bridge_foot", "concrete", -24, -23.4, z - 2, z + 2, 0, .5)
        s.ramp("bridge_ramp", -31.2, -27.6, z - 2, z + 2, 0, .8, "x"); s.ramp("bridge_ramp", -23.4, -19.8, z - 2, z + 2, .8, 0, "x")
    for x0, x1, gap in ((-27.5, -27, -25), (-24, -23.5, -41)):
        stops = sorted([(z - 2, z + 2) for z in BRIDGES] + [(gap - 1, gap + 1)]); a = -45.5
        for b, c in stops + [(-8, 0)]: s.box("kerb", "concrete", x0, x1, a, b, 0, .8); a = c
    for z, x in ((-7, -25.5), (-25, -26.4), (-41, -24.6)): s.at("step", "concrete", x, z, 3 if z == -7 else 1.2, 2, .4, -.8)
    s.ramp("ramp", -27, -24, -50, -45.5, 0, -.8, "z", base=-2.8)
    keel = lambda x, z, a="x", n=2, h=1.2: s.at("keel_stack", "concrete", x, z, n if a == "x" else .8, .8 if a == "x" else n, h)
    put(s, "prop_sinker_c", -40, -30, 84); cover(s, "high_section", -36, -22, "z", 4, 1.0); cover(s, "low_torn", -42, -16, "x", 2.4, .8); cover(s, "high_stem", -34.4, -5, "x", 4, 1.2); cover(s, "low_torn", -18.4, -25, "z", 2.4); s.pad(-30, 3); put(s, "prop_ship_engine", -30.2, 3.1, 18, 1.0); put(s, "prop_sinker_b", -47.8, 6, 0); cover(s, "high_posts", -22.6, 5, "z", 4, 1.1); put(s, "prop_pipe_bend", -20.6, 12.4, 200)
    s.at("scrap_row", "thin", -30, 18, 8, 2, 2.4); s.at("scrap_row", "thin", -48, 24, 2, 8, 2.4); pipes(s, -27.4, 27, "x", 4); cover(s, "low_heap", -33.7, 27, "z", 2.4, 1.1); s.pad(-60, 38); put(s, "prop_rudder", -60, 38.2, 16, 1.0); cover(s, "low_sunk", -24, 36, "x", 2); cover(s, "high_torn", -44, 42, "x", 4); put(s, "prop_sinker_a", -20, -38, 12); cover(s, "high_crib", -50, -42, "x", 3, 1.1); put(s, "prop_slab", -56, -43, 6); cover(s, "low_heap", -60, 22, "x", 2.6, 1.2)
    cover(s, "high_crib", -14, 43, "x", 4, 1.2); put(s, "prop_pipe_straight", -7.4, -38.4, 9); cover(s, "high_torn", 6, -42, "x", 4); put(s, "prop_bollard", 12, 44, 0); put(s, "prop_bollard", 9.2, 42.6, 0)
    put(s, "trace_tool_cart", -33.6, 6.0, 140); put(s, "old_picker", -32.6, 23.6, 70); s.at("service_unit", "thin", -50.0, 18.6, 1.24, 1.03, .85); cover(s, "high_crib", -29.4, -2.6, "x", 4, 1.1); s.at("canisters", "thin", -36.2, 21.6, 1.62, 1.13, .4); put(s, "trace_plate_arrow", -21.6, -45.4, 170); s.at("service_unit", "thin", -26.4, -37.4, .75, 1.14, .9, -.8); put(s, "relic_scrap", -25.2, -42.6, 30, -.8, solid=False); put(s, "trace_ladder", -22.4, -28.8, 84, solid=False)
    # --- East apron: the Bulwark's ground. Two pieces of a ship's side stand shored up here, a boom came down across it ---
    side_piece(s, 29.6, -29.2, "x", 10, -1); side_piece(s, 31.4, 20, "z", 8, 1)
    side_piece(s, -44.2, -32.6, "x", 6, -1); side_piece(s, -20.8, 28.6, "x", 6, 1); cover(s, "high_stem", 18.9, -27.0, "x", 3, 1.2)      # these stand in what was 82 m of open view
    cover(s, "low_crib", 26, -36.4, "x", 3, .9); cover(s, "high_torn", 45.4, -35.2, "x", 3); cover(s, "low_pigs", 22.4, -20, "z", 2.4, .8); put(s, "site_causeway_barrier", 34, -20.4, 6); cover(s, "low_sunk", 48, -17.6, "x", 4); keel(25.6, -10.4); cover(s, "low_torn", 40, -4, "z", 4); cover(s, "low_section", 20.6, 9.4, "z", 2.4, .9); cover(s, "low_heap", 48.4, 7, "z", 2.4, 1.1)
    cover(s, "low_stack", 42.4, 22, "x", 3, .9); cover(s, "high_section", 34.4, 29.4, "x", 3, 1.0); put(s, "prop_sinker_a", 38.8, 37.0, 28); cover(s, "high_stem", 25.4, -7.6, "x", 3, 1.2); cover(s, "high_posts", 20.2, -7.6, "x", 4, 1.1); cover(s, "low_heap", 48.6, 37, "x", 2.4, 1.2); cover(s, "high_torn", 34.2, 40.4, "x", 4)
    cover(s, "high_section", 45.4, -27, "z", 4, 1.1); pipes(s, 28, -13, "z", 4); cover(s, "high_crib", 38.8, -13, "z", 4, 1.0); cover(s, "high_torn", 32.4, .2, "x", 4, 1.0); cover(s, "high_section", 48.0, -1, "x", 4, 1.2); cover(s, "high_posts", 26, 15.4, "x", 4, 1.1); cover(s, "high_torn", 38, 15, "z", 4); cover(s, "high_crib", 46.8, 26.6, "x", 3.6, 1.0); cover(s, "high_torn", 21.4, 39.6, "z", 4)
    s.turn("boom", "thin", 42.6, 32, 12, 1.1, 1.2, -24); put(s, "prop_chain_pile", 37.6, 28.4, 0, solid=False)
    put(s, "site_keel_shaft", 33.6, 8.5, -16); put(s, "prop_propeller", 31.1, 9.5, 74); put(s, "site_keel_shores", 23.6, -26.4, 74); put(s, "site_keel_shores", 35.6, 22.4, 96); put(s, "trace_tool_cart", 26.8, -26.6, 200); put(s, "trace_lamp_stand", 33.4, -27.6, 40); put(s, "trace_workbench", 33.6, -40.1, 180); put(s, "trace_meal", 47.4, -9.4, 100, solid=False)
    put(s, "old_bulwark_wheels", 47.6, -21.4, 24); put(s, "old_shells", 45.0, -20.4, 60, solid=False); put(s, "old_drover_hull", 20.2, 25.6, -40); s.at("canisters", "thin", 19.4, -30.8, .57, .56, .82)
    shelter(s, "culvert", 44, 14.2); shelter(s, "sheets", 35, -38); shelter(s, "fallen", 26, 3.6, 5, 5, "z"); shelter(s, "sheets", 26, 36.5); shelter(s, "sheets", 46, -11, 6, 4.6)
    shelter(s, "sheets", -31, 11); shelter(s, "culvert", -30, 32.4); shelter(s, "boat", 46, 42); s.shelters.pop(); s.canopy(-40, -36); s.canopy(-35.6, -13, 5, 5, "z"); shelter(s, "fallen", -54, 28)
    # --- The Gantry's ground: 40 x 40 m open, cover round the edge ---
    for look, x, z, a, w in (("high_torn", 64, -16, "z", .8), ("low_sunk", 64, -6, "z", .6), ("high_stem", 64, 5, "z", 1.2), ("low_heap", 64, 16, "z", 1.2), ("low_section", 70, -21.5, "x", .9), ("high_torn", 98, -21.5, "x", .8), ("high_posts", 70, 21.5, "x", 1.1), ("low_torn", 98, 21.5, "x", .6), ("high_stem", 104.8, -12, "z", 1.2), ("low_stack", 104.8, 1, "z", .9), ("high_crib", 104.8, 13, "z", 1.1)): cover(s, look, x, z, a, 4, w)
    s.canopy(69, -28); shelter(s, "fallen", 100, 28); shelter(s, "culvert", 69, 28); shelter(s, "sheets", 100, -28)
    put(s, "prop_sinker_a", 72, -40, 10); cover(s, "high_torn", 97, -40, "x", 4); put(s, "prop_slab", 72, 40, 8); cover(s, "high_stem", 98, 41, "x", 4, 1.2); pipes(s, 57, -31, "x", 4); put(s, "prop_sinker_c", 57, -41, 5); cover(s, "high_posts", 57, 40, "x", 4, 1.1)
    # an older one lost a wheel here; what it fired lies about
    put(s, "old_gantry_wheel", 71.4, 13.0, 34); put(s, "old_shells", 73.8, 15.6, 15, solid=False); put(s, "old_shells", 95.6, -16.4, 70, solid=False); put(s, "old_gantry_wheel", 99.6, -15.6, -60); put(s, "old_picker", 77.6, -22.6, 30); put(s, "trace_plate_water", 66.0, -11.6, 100)
    for x in (73.5, 94.5):                                  # tall marks where the Gantry's lane enters its ground
        for z in (-26, 26): s.at("lane_mark", "concrete", x, z, 1.6, 1.6, 7)
    s.at("propeller", "hull", -57, 5, 1.6, 1.6, .9, 1); s.at("anchor", "hull", 17.0, 7, 1.6, 2.4, 1.6)
    # in the dock, on its walls and in the cabin
    put(s, "trace_tool_cart", 9.6, 34.9, 170, -2); put(s, "trace_lamp_stand", -10.4, 34.6, 40, -2); put(s, "trace_ladder", 7.6, -11.4, 86, -2, solid=False); put(s, "prop_chain_pile", -13.0, 11.2, 0, 3, solid=False); put(s, "trace_tool_cart", -14.6, 7.6, 100, 3); s.at("canisters", "thin", -14.9, 5.6, .57, .56, .82, 3)
    s.at("lockers", "thin", .6, -28.25, 1.92, .57, 2.0, 3); put(s, "hall_test_desk", 4.3, -25.4, 90, 3); put(s, "trace_meal", -1.9, -25.4, 82, 4.23, solid=False); put(s, "trace_workbench", 4.6, 10.4, 90)
    for x, z, yaw in ((-18.4, 33, 90), (18.6, -16, -90), (18.6, 14, -90), (-45.6, -39, -90), (66, -24.5, -90), (66, 24.5, -90)):    # lamp posts
        a = math.radians(yaw); s.at("lamp_post", "thin", x, z, .3, .3, 5.4); s.lamp(x - 1.1 * math.sin(a), 5.12, z - 1.1 * math.cos(a), 9, 16, mount="none")

    # --- Loot, machines ---
    W, E, N, S = 90, -90, 0, 180                            # the way a piece looks
    s.loot("chart_drawers", -4.415, -26, 3, yaw=E, tier=3, label="weapon plans, ledger pages"); s.loot("safe", 3.7, -28.29, 3, yaw=S, tier=3, label="weapon plans", supply=True)
    s.loot("sealed_case", -5.05, 21.9, yaw=-86, tier=2, label="gun parts", supply=True); s.loot("tool_drawers", .5, -15.34, yaw=S, tier=2, label="gun parts", supply=True)
    s.loot("cargo_box", -6.2, 31, -2, yaw=176, tier=3, label="power cells"); s.loot("stores_box", 8.42, 28.2, -2, yaw=92, tier=3, label="power cells")
    s.loot("sealed_case", -7.9, 35.2, -2, yaw=-6, tier=3, label="any", supply=True); s.loot("tool_drawers", -63.44, -31, yaw=E, label="motors, tools")
    s.loot("stores_box", -63.35, -6.4, yaw=E, label="motors, tools"); s.loot("crew_locker", -63.44, 9.5, yaw=E, label="motors, tools")
    s.loot("wood_crate", 43.4, 15.6, yaw=6, label="scrap, ammunition"); s.loot("steel_drum", 34.7, -36.65, yaw=-12, label="any", supply=True)
    s.loot("sealed_case", 69.4, 29.25, yaw=8, tier=2, label="any", supply=True); s.loot("cargo_box", 100.3, -26.6, yaw=5, tier=2, label="any", supply=True)
    s.loot("wood_crate", -30.4, 12.7, yaw=-7, label="any", supply=True); s.loot("stores_box", -58, -28, 1, yaw=-78, label="any", supply=True)
    s.thing("ledger_page", -.4, -25.5, 4.2); s.thing("workshop_drawing", -55.8, -8, 1.2); s.thing("tools", -54, -8, 1.2); s.thing("limpet_charge", 0, 8, -2, 2); s.thing("bodkin_round", -4.4, 7, 3, 24); s.thing("bandage", 46, -11, count=2)
    s.thing("stim", -30, 32); s.thing("halyard_round", 26, 4, count=30); s.thing("longshore_round", 100, 28, count=6); s.thing("decoy_bell", -40, -36); s.thing("fog_pot", 13.9, -26, 3)
    s.post("keelyard yard drover", "Drover", -44, -26, yaw=E, route=[(-44.3, -10), (-39.5, -8), (-39.5, -26.5)])
    s.post("keelyard scrap drover", "Drover", -42, 0, yaw=-60, route=[(-42, 20.8), (-22.6, 21), (-22.6, 15.25), (-38, 15.25)])
    s.post("keelyard dock drover", "Drover", 0, 32, -2, yaw=S, route=[(3, 29), (-3, 28)])
    s.post("keelyard yard locker", "Locker", -41, 37.5, yaw=N, route=[(-37, 37.5), (-44, 36.5)]); s.post("keelyard apron locker", "Locker", 56.5, 27, yaw=N, route=[(53, 27), (60, 27)])
    s.post("keelyard keel picker 1", "Picker", -1.8, 0, -2, yaw=S, route=[(-1.8, 20), (1.8, 20), (1.8, 0)]); s.post("keelyard keel picker 2", "Picker", 1.8, 8, -2, yaw=N, route=[(1.8, -12), (-1.8, -12), (-1.8, 8)])
    s.post("keelyard bay picker", "Picker", -54, -29.5, yaw=E, route=[(-54, -23), (-61, -22.6), (-54, -23.4)])
    s.post("keelyard lark 1", "Lark", 0, 14, 13, yaw=20); s.post("keelyard lark 2", "Lark", -34, -8, 12, yaw=-70)
    s.post("keelyard bulwark", "Bulwark", 40, 4.5, yaw=70, route=[(42.1, 1.5), (42.1, -6.5), (41.1, -9.4), (41.1, -24), (41.1, -9.4), (42.1, -6.5), (42.1, 1.5)]); s.post("keelyard gantry", "Gantry", 84, -4, yaw=N, route=[(84, -34), (84, 34)])

    # --- Rooms, lamps ---
    for i, (a, b) in enumerate(zip(BAYS, BAYS[1:])):
        s.room(f"Repair bay {i + 1}", -63.7, -48, a + .3, b - .3, 0, 8, "dim"); z = (a + b) / 2
        s.lamp(-60, 7.86, z - 1, 14, 17); s.lamp(-52, 7.86, z + 2, 12, 16); s.lamp(-63.68, 3.9, z + 4.4, 3, 8, down=False, mount="wall", yaw=E); s.lamp(-46.7, 3.4, a, 3, 8, down=False, mount="wall", yaw=E)
    s.lamp(-46.7, 3.4, 12, 3, 8, down=False, mount="wall", yaw=E)
    s.room("Barge hold", -5.6, 5.6, -15.6, DECK_END, 0, 7); s.room("Under the barge", -6, 6, -16, 24, -2, -.6); s.room("Control cabin", -4.8, 4.8, -28.6, -22.4, 3, 6)
    s.lamp(-2.6, 6.55, -13.2, 10, 12); s.lamp(4.9, 6.55, -9.6, 9, 12); s.lamp(3.6, 6.55, -5.2, 13, 15); s.lamp(-3.8, 6.55, -8.6, 9, 13); s.lamp(-5.4, 2.6, -12.5, 4, 8, down=False, mount="wall", yaw=E); s.lamp(-1, 3.4, -3.34, 4, 8, down=False, mount="wall", yaw=N); s.lamp(0, 3.2, -2.66, 4, 8, down=False, mount="wall", yaw=S); s.lamp(-3.5, 2.6, .5, 5, 8); s.lamp(1, 6.55, 1.5, 9, 13); s.lamp(3.2, 2.6, 3.6, 5, 8); s.lamp(2.2, 5.86, -25.4, 10, 10); s.lamp(-2.6, 5.86, -24.2, 10, 10); s.lamp(4.78, 5.2, -27.4, 3, 7, down=False, mount="wall", yaw=W)
    for x, y, z, yaw in ((-16.02, 2.7, -20, W), (-16.02, 2.7, 6, W), (16.02, 2.7, -6, E), (16.02, 2.7, 28, E), (3, 5.72, -21.98, S), (-3, 5.72, -29.02, N), (-5.46, 4.6, 14.5, E), (5.46, 4.2, 12, W), (-3.6, 3.0, 8.78, N)): s.lamp(x, y, z, 3, 8, down=False, mount="wall", yaw=yaw)
    for x, z in ((44, 14), (-31, 11), (-40, -36), (69, 28), (100, -28), (35, -38)): s.lamp(x, 2.6, z, 3, 6, mount="ceiling" if x == -40 else "none")
    # --- For check.py ---
    s.routes = [("open", "Quick and open", [(-6, -49), (18.5, -33), (25, -25), (37, -16), (43.5, 3), (36, 19), (30, 28), (20, 45), (18, 49)]),
                ("covered", "Covered and slow", [(-25.5, -49, -.2), (-25.5, -20, -.8), (-25.5, -7, -.4), (-19, -12), (-18.4, -12, 1.2), (-13.8, -12, 3), (-13.8, 2, 3), (-4, 2, 3), (4, 2, 3), (14, 2, 3), (14, 20, 3), (18.4, 22, 1.2), (20, 36), (18, 49)]),
                ("low", "Low water only", [(-4, -49), (-18.5, -31), (-19, -12), (-18.4, -12, 1.2), (-14, -12, 3), (-7.6, -12, -2), (-1.8, -5, -2), (-1.8, 18, -2), (0, 30, -2), (1, 49)])]
    s.zones = [("Barge hold", -5.6, 5.6, -15.6, 23.6), ("West yard", -47, -17, -40, 40), ("East apron", 17, 50, -40, 42), ("Gantry ground", 64, 104, -20, 20), ("Repair bays", -63.6, -48.5, -35.6, 11.6)]
    s.lanes = [(-46.7, -34.7, -3, 35), (50.5, 62.5, -22, 23)]
    s.shot("way", (8.3, .5, -17.6), (5.9, .1, 6), 68, 9)      # as the third picture of the design
    s.shot("dock", (-8.0, -.3, 28.5), (-7.2, 1.9, -6), 65, 9); s.shot("stern", (8.0, -.3, -14), (6.6, .7, 20), 65, 9); s.shot("gate", (-7.6, -.3, 24), (2.4, .7, 37), 65, 9); s.shot("hold", (-1.6, 1.7, 23.0), (1.4, 2.1, 8), 74, 9)
    s.shot("bays", (-33.5, 1.7, 1), (-56, 3.6, -14), 65, 9); s.shot("cabin", (4.2, 4.7, -23.4), (-3.4, 4.0, -26.6), 70, 9); s.shot("wall top", (-14, 4.7, 17), (-7.5, 4.3, -14), 65, 9)
    s.shot("apron", (29, 1.7, 13), (43, 1.5, -2), 62, 9); s.shot("gantry ground", (67.5, 1.7, 17.5), (88, 1.6, -18), 62, 9); s.shot("trench", (-26.2, .85, -39.4), (-25.1, .2, -22), 68, 9)
    s.shot("scrap", (-22, 1.7, 23), (-46, 1.6, 12), 62, 9); s.shot("keel", (-7.6, -1.0, 27), (2, -1.2, 4), 65, 9)
    s.shot("forehold", (4.7, 4.7, -11.3), (-1.8, 2.7, -3), 72, 9)
   
    s.shot("over", (62, 34, 62), (-4, 0, -2), 50, 9)
    s.hull = [w for w in s.walls if w["kind"] == "hull"]; s.walls = [w for w in s.walls if w["kind"] != "hull"]      # drawn below, plate by plate
    return s


# --- Pieces of a ship's side, cut out and shored up -------------------------------------------------------------------------
def side_piece(s, x, z, along, L, back):
    """A standing piece of plating, 6 m high. `back`: the side (+1 or -1 across it) where its frames and the shores are."""
    A = lambda u, v, w, d, h, y=0, k="hull": s.at("side_piece", k, x + (u if along == "x" else v), z + (v if along == "x" else u), w if along == "x" else d, d if along == "x" else w, h, y, draw=False)
    A(0, 0, L, .7, 6); s.sides = getattr(s, "sides", []) + [(x, z, along, L, back)]
    for u in (-L * .32, L * .32): A(u, back * 2.5, .3, 1.5, 2.1, 0, "thin")


def upturned(m, x, z, w, d):
    """A shelter: the flank shells of something big, stood on their edges, a lid over them. Two walls, a roof, open at both ends."""
    m.push(x, 0, z); a, b = w / 2, d / 2; r = np.random.default_rng(6)
    with W.Clean(m, 16, True) as k:
        for sg in (-1, 1):
            W.housing(k, (-a, 0, sg * (b - .2) - .2), (a, 2.6, sg * (b - .2) + .2), r, ("plain", "vent", "hatch", "light"), sides="nswe", post=.12)
        k.box((-a - .1, 2.6, -b - .05), (a + .1, 2.75, b + .05), .03, "slate", ""); P = [(-b - .05, 2.75), (-b + .55, 3.05), (b - .55, 3.05), (b + .05, 2.75)]
        for (z0, y0), (z1, y1) in zip(P, P[1:]):
            for u0, u1 in D.segments(-a - .1, a + .1, 1.6): k.plate([(u0 + .01, y0, z0), (u1 - .01, y0, z0), (u1 - .01, y1, z1), (u0 + .01, y1, z1)], (0, abs(z1 - z0), -(y1 - y0) if z0 < 0 else (y0 - y1)), .04, .015, "shell")
        for e in (-1, 1): k.poly([(e * (a + .1), y, z_) for z_, y in P], "mech", n=(e, 0, 0))
        for u in (-1.6, 1.2): k.box((u, 2.35, -b + .5), (u + .1, 2.6, b - .5), .02, "slate", "y+")
        k.poly([(-1.0, 2.595, -.05), (.8, 2.595, -.05), (.8, 2.595, .05), (-1.0, 2.595, .05)], "lamp", n=(0, -1, 0))
    m.heap(0, b + .1, a * .9, .8, .3, 0, "silt", 3, sides=12, rings=2); m.heap(-a, 0, 1.0, b * .7, .16, 0, "silt", 0, sides=12, rings=2); m.pop()


def dock_service(m, y):
    """What feeds a dock where machines did the work: pale floor pads in graphite rims, sealed conduits from one to the next, a rail for the
    crawlers that cleaned the hull. All of it flat enough to run over."""
    pads = ((-6.35, -11.0), (-6.3, 1.0), (-6.4, 13.0), (6.35, -5.0), (6.3, 8.0), (0.2, 31.6))
    with W.Clean(m, 17, near=False) as k:
        for i, (x, z) in enumerate(pads):
            o = lambda a, h, c=.2: [(x + u * a, y + h, z + v * a) for u, v in ((-1 + c, -1), (1 - c, -1), (1, -1 + c), (1, 1 - c), (1 - c, 1), (-1 + c, 1), (-1, 1 - c), (-1, -1 + c))]
            k.plate(o(.62, 0), (0, 1, 0), .035, .02, "slate"); k.plate(o(.47, .03), (0, 1, 0), .02, .01, "shell"); k.drum((x, y + .04, z), (x, y + .075, z), .15, "mech", .01, 14)
            for e in (-.34, .34): k.poly([(x + e - .008, y + .053, z - .1), (x + e + .008, y + .053, z - .1), (x + e + .008, y + .053, z + .1), (x + e - .008, y + .053, z + .1)], "lamp" if i in (1, 3) else "black", n=(0, 1, 0))
        for sg in (-1, 1):                                   # the crawler rail: two flat strips, sleepers let in between
            for a, b in ((-15.0, -2.6), (-2.2, 9.6), (10.0, 24.2)):
                if sg > 0 and a > 9: continue
                for e in (4.25, 4.55): k.box((sg * e - .035, y - .01, a), (sg * e + .035, y + .035, b), .008, "steel", "y-")
                for z in np.arange(a + .4, b, 2.6): k.box((sg * 4.4 - .24, y - .01, z - .06), (sg * 4.4 + .24, y + .018, z + .06), .005, "mech", "y-")
    for x, zs in ((-6.95, (-15.6, -11.0, 1.0, 13.0, 26.0)), (6.95, (-15.6, -5.0, 8.0, 20.0, 29.5))):
        for a, b in zip(zs, zs[1:]): W.conduit_run(m, [(x, y + .05, a + .3), (x + .06, y + .05, a + (b - a) * .3), (x - .05, y + .05, a + (b - a) * .7), (x, y + .05, b - .3)], .042, 2, 18)
        with W.Clean(m, 19) as k: [k.box((x - .12, y - .01, z - .3), (x + .12, y + .15, z + .3), .03, "shell", "y-") for z in zs]


def side_pieces(m, s):
    r = m.rng.uniform
    def painted(q):                                          # her red foot and grey side, as on the hull in the dock: the same picture
        n = np.cross(np.subtract(q[1], q[0]), np.subtract(q[2], q[0])); n = unit(n if n[2] < 0 else -n); at_ = (x * .37 + z * .61) / 16; I = [0, 1, 2, 0, 2, 3]
        if np.cross(np.subtract(q[1], q[0]), np.subtract(q[2], q[0])) @ n < 0: I = I[::-1]
        m.raw(q, [n] * 4, [(at_ + p[0] / 16, (p[1] + 1.1) / 9) for p in q], I, "barge")
    for x, z, along, L, back in getattr(s, "sides", []):
        m.push(x, 0, z, {("x", 1): 0, ("x", -1): 180, ("z", 1): 90, ("z", -1): -90}[(along, back)]); a = L / 2; n = round(L / 1.25); us = np.linspace(-a, a, n + 1); f = lambda y: -.3 - .0 * y + .42 * max(0, 1.5 - y) ** 2 / 2.25 * .9      # turn of the bilge at the foot
        ys = [-.1, .5, 1.0, 1.5, 2.6, 3.8, 5.0]; top = 5.9 + r(-.45, .3, n + 1); cut = lambda i: float(top[i])
        for j in range(len(ys)):
            for i in range(n):
                ya0 = ya1 = ys[j]; yb0, yb1 = (ys[j + 1],) * 2 if j < len(ys) - 1 else (cut(i), cut(i + 1)); e = .014 * ((j + i // 3) % 2); yb0, yb1 = (yb0 + .03, yb1 + .03) if j < len(ys) - 1 else (yb0, yb1)
                if (i, j) in ((n - 2, 4),): continue           # a plate is missing: you see through
                for d, k in ((-1, -e), (1, .05 - e)): m.face([(us[i], ya0, f(ya0) + k), (us[i + 1], ya1, f(ya1) + k), (us[i + 1], yb1, f(yb1) + k), (us[i], yb0, f(yb0) + k)], (0, 0, d), "steel", 0) if d > 0 else painted([(us[i], ya0, f(ya0) + k), (us[i + 1], ya1, f(ya1) + k), (us[i + 1], yb1, f(yb1) + k), (us[i], yb0, f(yb0) + k)])
        for i in range(n): m.face([(us[i], cut(i), -.31), (us[i + 1], cut(i + 1), -.31), (us[i + 1], cut(i + 1), -.25), (us[i], cut(i), -.25)], (0, 1, 0), "steel")
        for i, u in enumerate(us):                           # frames, with a flange
            u = min(max(u, -a + .08), a - .08); t = cut(i) - r(0, .5); P = [(u, y, f(y) + .03) for y in (0, .5, 1.0, 1.5, 3.8, t)]
            for p, q in zip(P, P[1:]):
                for d in (-1, 1): m.face([(p[0] + d * .02, p[1], p[2]), (q[0] + d * .02, q[1], q[2]), (q[0] + d * .02, q[1], q[2] + .3), (p[0] + d * .02, p[1], p[2] + .3)], (d, 0, 0), "steel")
                m.face([(p[0] - .09, p[1], p[2] + .3), (p[0] + .09, p[1], p[2] + .3), (q[0] + .09, q[1], q[2] + .3), (q[0] - .09, q[1], q[2] + .3)], (0, 0, 1), "steel")
        m.box((-a, 2.9, -.27), (a, 3.02, .32), .01, "steel", skip=""); m.box((-a * .7, 4.35, -.27), (a * .86, 4.43, .93), .01, "steel", skip=""); torn(m, -a * .7, a * .86, 4.35, 4.43, .95, 1, .7)      # a stringer, and what is left of a deck
        for y in (1.62, 3.4): m.box((-a, y, -.37), (a, y + .09, -.3), .02, "steel", skip="s")
        for u in (-L * .32, L * .32):                        # the shores
            m.tube([(u, .1, 3.3), (u, 3.85, .15)], .14, 8, "steel"); m.box((u - .35, -.05, 3.05), (u + .35, .34, 3.7), .06, base=0); m.tube([(u, 1.4, 2.2), (u, 1.4, .1)], .06, 6, "steel"); m.box((u - .3, 3.62, .02), (u + .3, 4.05, .2), .03, "steel", skip="")
        for u in (-a * .8, -a * .1, a * .7): m.box((u - .45, -.05, -.62), (u + .45, .36, -.28), .06, base=0)
        for u in (-a * .55, a * .35): m.tube([(u, 5.55, -.34), (u, 5.8, -.5), (u, 5.55, -.55)], .03, 5, "steel", True)      # lifting lugs
        m.heap(-.5, -.75, a * .95, .7, .34, 0, "silt", 2); m.heap(0, .9, a * .8, 1.0, .16, 0, "silt", -3); m.weed((-a, -.3), (a, -.3), (0, -1), 0, .5, 3); m.pop()


@D.look("boom")
def boom(m, lo, hi, q):
    """The jib of the yard's crane, where it fell: four chords and their lacing, bent once."""
    L, H, W = hi - lo; a = L / 2; bend_ = lambda u: -.12 + .22 * abs(u / a) + (.1 if u > 0 else 0); w = lambda u: W / 2 - .08 - .16 * max(0, abs(u / a) - .7) / .3
    us = np.linspace(-a, a, round(L / .95) + 1); C = lambda u, i, j: (u, bend_(u) + (.08 if not j else H - .1 - .2 * max(0, abs(u / a) - .7)), (i - .5) * 2 * w(u))
    for i in (0, 1):
        for j in (0, 1): m.tube([C(u, i, j) for u in us], .065, 6, "steel")
        for k, (u, v) in enumerate(zip(us, us[1:])): m.tube([C(u, i, k % 2), C(v, i, 1 - k % 2)], .03, 5, "steel")
    for j in (0, 1):
        for k, (u, v) in enumerate(zip(us, us[1:])): m.tube([C(u, k % 2, j), C(v, 1 - k % 2, j)], .026, 5, "steel", j == 0)
    for u in (us[0], us[-1]): m.tube([C(u, 0, 0), C(u, 0, 1), C(u, 1, 1), C(u, 1, 0)], .06, 6, "steel", closed=True)
    m.lathe((a - .3, .72, 0), "z", [(-.07, 0), (-.07, .42), (-.03, .36), (.03, .36), (.07, .42), (.07, 0)], 18, "steel"); m.tube([(a - .3, 1.1, 0), (a * .4, 1.18, .1), (0, .9, .5), (-a * .4, .1, .9), (-a, .03, 1.6), (-a - 1.2, .03, 1.2)], .02, 5, "steel")
    m.heap(-a * .2, W * .5, a * .7, .7, .3, 0, "silt"); m.heap(a * .7, -W * .3, 1.2, .8, .24, 0, "silt"); m.weed((-a, -W / 2), (a, -W / 2), (0, -1), 0, .35, 2)


# --- Tools of this place ---------------------------------------------------------------------------------------------
def along(axis, at):
    """(u along the wall, y, k across it) to a point."""
    return (lambda u, y, k=0.0: (u, y, at + k)) if axis == "x" else (lambda u, y, k=0.0: (at + k, y, u))


def skin(m, axis, at, side, u0, u1, y0, y1, holes=(), mat="hull", base=0.0, step=8.0):
    """One face of a plate wall, with its openings left out."""
    P = along(axis, at); us = sorted({u0, u1, *[u for h in holes for u in h[:2] if u0 < u < u1], *[u for u in np.arange(-80, 80, step) if u0 + .5 < u < u1 - .5]}); ys = sorted({y0, y1, *[y for h in holes for y in h[2:] if y0 < y < y1]})
    n = np.subtract(P(0, 0, side), P(0, 0, 0))
    for a, b in zip(us, us[1:]):
        for c, d in zip(ys, ys[1:]):
            if any(h[0] < (a + b) / 2 < h[1] and h[2] < (c + d) / 2 < h[3] for h in holes): continue
            m.face([P(a, c), P(b, c), P(b, d), P(a, d)], n, mat, base)


def grate(m, x, z0, z1, y=0.0, w=.26):
    """A covered drain along z, flush with the floor."""
    m.face([(x - w, y + .016, z0), (x + w, y + .016, z0), (x + w, y + .016, z1), (x - w, y + .016, z1)], (0, 1, 0), "seal")
    for e in (-w - .06, w): bar(m, (x + e, y - .01, z0), (x + e + .06, y + .034, z1), skip="b")
    for z in np.arange(z0, z1 - .07, .17): m.face([(x - w, y + .027, z), (x + w, y + .027, z), (x + w, y + .027, z + .07), (x - w, y + .027, z + .07)], (0, 1, 0), "steel", near=True)


def bar(m, lo, hi, mat="steel", near=False, skip=""): m.box(lo, hi, 0, mat, style="clean", skip=skip, near=near)


def plate(m, w, h, bent=.12, near=False, mat="steel"):
    """A torn sheet standing on the ground in the plane z = 0, seen from both sides."""
    r = m.rng.uniform; n = 5; xs = np.linspace(-w / 2, w / 2, n); top = h * r(.72, 1.0, n); low = r(0, .05, n); z = r(-bent, bent, n) * .5
    for i in range(n - 1):
        q = [(xs[i], low[i], z[i] * .3), (xs[i + 1], low[i + 1], z[i + 1] * .3), (xs[i + 1], top[i + 1], z[i + 1]), (xs[i], top[i], z[i])]
        for sg in (-1, 1): m.face([np.add(p, (0, 0, sg * .008)) for p in q], (0, 0, sg), mat, near=near)


def torn(m, x0, x1, y0, y1, z, out, reach, droop=.5):
    """Where a steel deck ripped off along x: jagged tongues that hang down."""
    n = max(3, int(abs(x1 - x0) / .7)); us = np.linspace(x0, x1, n + 1); us[1:-1] += m.rng.uniform(-.22, .22, n - 1); d = m.rng.uniform(.05, 1, n + 1) ** 1.6 * reach; f = d * m.rng.uniform(.1, droop, n + 1)
    for i in range(n):
        (a, da, fa), (b, db, fb) = (us[i], d[i], f[i]), (us[i + 1], d[i + 1], f[i + 1])
        m.face([(a, y1, z), (b, y1, z), (b, y1 - fb, z + out * db), (a, y1 - fa, z + out * da)], (0, 1, 0), "steel")
        m.face([(a, y1 - .03, z), (b, y1 - .03, z), (b, y1 - fb - .03, z + out * db), (a, y1 - fa - .03, z + out * da)], (0, -1, 0), "steel")
    m.face([(x0, y0, z), (x1, y0, z), (x1, y1, z), (x0, y1, z)], (0, 0, out), "steel")


def smooth_path(pts, step=2.1):
    """Points along a rounded line through pts (x, z)."""
    P = [np.array(p, float) for p in pts]; P = [2 * P[0] - P[1], *P, 2 * P[-1] - P[-2]]; out = []
    for a, b, c, d in zip(P, P[1:], P[2:], P[3:]):
        n = max(1, int(np.linalg.norm(c - b) / step))
        for i in range(n): t = i / n; out.append(.5 * (2 * b + (c - a) * t + (2 * a - 5 * b + 4 * c - d) * t * t + (3 * b - a - 3 * c + d) * t ** 3))
    return np.array(out + [P[-2]])


def rut(m, pts, w, shift=0.0, y=0.0, lip=.05, lips="silt", bed="deep"):
    """A wheel's track along pts: a dark bed between two low lips. Low enough to walk over."""
    c = smooth_path(pts); t = np.gradient(c, axis=0); t /= np.linalg.norm(t, axis=1, keepdims=True); side = np.c_[-t[:, 1], t[:, 0]]; c = c + side * shift; L = np.r_[0, np.cumsum(np.linalg.norm(np.diff(c, axis=0), axis=1))]
    for part, mat in (((-.78, -.02), (-.56, 1), (-.42, .3)), lips), (((-.42, .3), (.42, .3)), bed), (((.42, .3), (.56, 1), (.78, -.02)), lips):
        for i in range(0, len(c) - 1, 12):                   # short pieces, so that they fall into their own chunks
            seg = range(i, min(i + 13, len(c))); pos, nrm, uv, idx = [], [], [], []; k = len(part)
            for j in seg:
                for e, (o, h) in enumerate(part):
                    p = c[j] + side[j] * w * (o + .05 * math.sin(L[j] * 1.3 + 9 * o)); pos.append((p[0], y + (h * lip + .014 if h > 0 else -.02) * (.8 + .4 * math.sin(L[j] * .9 + o)), p[1]))
                    g = -np.sign(o) * (0 if k == 2 else (.35, 0, -.35)[e] if o < 0 else (-.35, 0, .35)[e]); nrm.append(unit((side[j][0] * -g, 1, side[j][1] * -g))); uv.append((p[0] / 8, -p[1] / 8))
            for a in range(len(seg) - 1):
                for e in range(k - 1): q = a * k + e; idx += [q, q + 1, q + k + 1, q, q + k + 1, q + k]
            P = np.array(pos); tri = P[idx[:3]]
            if np.cross(tri[1] - tri[0], tri[2] - tri[0])[1] < 0: idx = [v for q in range(0, len(idx), 3) for v in (idx[q], idx[q + 2], idx[q + 1])]
            q = m.ground_at(*c[(seg[0] + seg[-1]) // 2]) if m.ground_at is not None else None; hard = q is not None and q[1] == "floor"      # on a cast floor: a wet lane between two smears of mud
            m.raw(pos, nrm, uv, idx, {bed: "floor", lips: "drift"}[mat] if hard else mat)


def turntable(m, x, z, r):
    """A round steel plate in the apron, flush, where the heavy machines are turned."""
    n = 40; P = lambda k, q, y: (x + q * math.cos(k * math.tau / n), y, z + q * math.sin(k * math.tau / n))
    for k in range(n):
        for a, b, y, mat in ((0, r, .028, "steel"), (r, r + .1, .020, "seal"), (r + .1, r + .4, .032, "steel")): m.face([P(k, a, y), P(k, b, y), P(k + 1, b, y), P(k + 1, a, y)] if a else [P(k, b, y), P(k + 1, b, y), P(k, 0, y)], (0, 1, 0), mat)
    for k in range(0, n, 5): c, s_ = math.cos(k * math.tau / n), math.sin(k * math.tau / n); m.face([(x + c * a - s_ * w, .044, z + s_ * a + c * w) for a, w in ((.5, -.03), (r - .1, -.03), (r - .1, .03), (.5, .03))], (0, 1, 0), "seal")
    m.lathe((x, 0, z), "y", [(.0, .5), (.045, .46), (.045, 0)], 20, "steel")


def puddle(m, x, z, rx, rz, yaw=0.0, y=0.0, lip="silt"):
    """A shallow hollow that holds water. On a cast floor it is the floor itself that is wet, and it ends softly; in sand it is dark mud inside a low rim."""
    q = m.ground_at(x, z) if m.ground_at is not None and y > -.5 else (y, "floor")
    if q is not None and q[1] == "floor": m.heap(x, z, rx * 1.35, rz * 1.35, .03, y, "floor", yaw); return
    n = 22; ph = m.rng.uniform(0, 6.28, 3); ca, sa = math.cos(math.radians(yaw)), math.sin(math.radians(yaw)); ring = []
    for i in range(n):
        a = i * math.tau / n; e = 1 + .2 * math.sin(2 * a + ph[0]) + .12 * math.sin(3 * a + ph[1]) + .07 * math.sin(5 * a + ph[2]) + .03 * math.sin(9 * a + ph[0]); px, pz = rx * e * math.cos(a), rz * e * math.sin(a); ring.append((px * ca - pz * sa, px * sa + pz * ca))
    at = lambda p, k, h: (x + p[0] * k, y + h, z + p[1] * k)
    for a, b in zip(ring, ring[1:] + ring[:1]):
        m.face([at(a, 0, .030), at(a, 1, .030), at(b, 1, .030)], (0, 1, 0), "deep")
        m.face([at(a, 1, .030), at(b, 1, .030), at(b, 1.16, .042), at(a, 1.16, .042)], (0, 1, 0), lip); m.face([at(a, 1.16, .042), at(b, 1.16, .042), at(b, 1.7, -.004), at(a, 1.7, -.004)], (0, 1, 0), lip)


# --- Dry dock --------------------------------------------------------------------------------------------------------
@D.look("dock_wall", "dock_head")
def dock_wall(m, lo, hi, q):
    """Cast panels outside, a floor on top with a steel mooring edge toward the water."""
    head = q["name"] == "dock_head"; sg = 1 if lo[0] < 0 else -1     # sg: the way the water lies
    if head:
        for a, b in D.segments(lo[0], hi[0], 4.0): m.panel("x", lo[2], -1, a, b, 0, 3, (1, 1, 0, 1), .05)
    else:
        for a, b in D.segments(lo[2], hi[2], 4.0): m.panel("z", lo[0] if sg > 0 else hi[0], -sg, a, b, 0, 3, (1, 1, 0, 1), .05)
        x = hi[0] if sg > 0 else lo[0]
        import castings
        for z in (-16, -8, 0, 8, 16, 24, 31):
            castings.face(m, "z", z, 1.9, x, sg)
            castings.plate(m, 0, .55, .58, .94, -.025, .052, cut=.095)
            for u in (-.19, .19):
                for v in (.24, .86): castings.tie(m, u, v, .052)
            castings.strip(m, 0, .55, .2, .76, .046, .144, "rubber")
            m.pop()
        for a, b in D.segments(-20, 33, 4.0): m.panel("z", x, sg, a, b, 1.9, 3, (1, 1, 0, 1), .06, base=-2)
        m.panel("z", x, sg, 33, 36, 0, 3, (1, 0, 0, 1), .06, base=-2)
        for z, d in ((lo[2], -1), (hi[2], 1)):
            for a, b in D.segments(lo[0], hi[0], 4.0): m.panel("x", z, d, a, b, 0, 3, (0, 0, 0, 1), .05)
        w = dict(axis="z", at=(lo[0] + hi[0]) / 2, t=4.0, a0=lo[2], a1=hi[2], y0=0, y1=2.95, holes=[(z - 1.5, z + 1.5, 0, 3) for z in (-12, 22)], base=0); D.pilasters(m, w, 8, .12, 1.0, (-sg,), 4)
        m.weed((lo[0] if sg > 0 else hi[0], lo[2]), (lo[0] if sg > 0 else hi[0], hi[2]), (-sg, 0), 0, .55, 3.5)
    for x0, x1 in D.segments(lo[0], hi[0], 4.0):
        for z0, z1 in D.segments(lo[2], hi[2], 4.0): m.face([(x0, 3, z0), (x1, 3, z0), (x1, 3, z1), (x0, 3, z1)], (0, 1, 0), "floor")


def dock_floor(m):
    """Cast floor between the steps, two covered drains, silt where the water leaves it."""
    y = -1.985
    for x0, x1 in D.segments(-8.8, 8.8, 4.4):
        for z0, z1 in D.segments(-16.8, 36.9, 4.0): m.face([(x0, y, z0), (x1, y, z0), (x1, y, z1), (x0, y, z1)], (0, 1, 0), "floor")
    for x0, x1 in ((-12, -8.8), (8.8, 12)): m.face([(x0, y, 33), (x1, y, 33), (x1, y, 36.9), (x0, y, 36.9)], (0, 1, 0), "floor")
    for x in (-7.45, 7.45):
        grate(m, x, -15, 33, y)
    for z in (36.25, 36.7): bar(m, (-2, -2, z), (4, y + .02, z + .08), skip="b")
    for z in (26.2, -16.2): m.push(0, 0, z, 90); grate(m, 0, -7.1, 7.1, y + .011, .2); m.pop()      # across, into the two long ones
    for x in (-3.6, 0, 3.6):                                 # where more keel blocks stood: their beds in the floor, bolts cut off
        for z in ((28.6, 32.4) if x else (28.6,)):
            m.box((x - .72, y - .02, z - .92), (x + .72, y + .05, z + .92), .02, style="clean", skip="b")
            for a in (-.52, .52):
                for b in (-.7, .7): m.lathe((x + a, y + .05, z + b), "y", [(0, .06), (.018, .06), (.018, .025), (.07, .025), (.07, 0)], 8, "iron", True)
    for x in (-5.2, 5.2):                                    # the line she was centred by, a flat bar let into the floor
        for a, b in D.segments(-15.6, 25.8, 6.0): bar(m, (x - .05, y - .01, a + .02), (x + .05, y + .012, b - .02), skip="b")
    r = np.random.default_rng(31)
    for x, z, yaw, l in ((6.2, 24.6, 86, 2.6), (6.42, 24.9, 88, 2.3), (6.3, 24.7, 83, 2.2), (-5.9, -14.6, 95, 2.0), (-2.2, 25.2, 24, 1.5), (5.9, -9.6, 78, 1.7), (-6.1, 3.4, 100, 2.1)):      # shores that fell when she settled
        a = math.radians(yaw); e = np.array([math.cos(a), 0, -math.sin(a)]) * l / 2; c = np.array([x, y + (.17 if l != 2.2 else .36), z]); W.prop_ram(m, c - e, c + e, .085, int(l * 10))
    for x, z, yaw in ((-5.5, 21.2, 30), (4.9, 20.4, -50), (5.3, 6.1, 15), (-5.6, -5.2, 70), (-1.4, 27.0, 80)):
        m.push(x, y, z, yaw)
        with W.Clean(m, 3) as k: k.beam((-.24, .08, 0), (.24, .08, 0), .2, .16, "rubber", c=.03); k.box((-.1, .15, -.05), (.1, .19, .05), .01, "slate")
        m.pop()
    dock_service(m, y)


@D.look("dock_gate")
def dock_gate(m, lo, hi, q):
    """A leaf a metre thick: cast body, steel frames on both faces, a rubber seal on the edge that meets the other one."""
    lo, hi = np.array(lo, float), np.array(hi, float); a, b, c, d = lo[0], hi[0], lo[2] + .1, hi[2] - .1; e = q["edge"]
    m.box((a, -2, c), (b, 2.8, d), .05, base=-2, style="wall")
    m.box((a, 2.72, lo[2]), (b, 3.0, hi[2]), .05, "steel", skip="")
    m.face([(a + .1, 3.004, lo[2] + .15), (b - .1, 3.004, lo[2] + .15), (b - .1, 3.004, hi[2] - .15), (a + .1, 3.004, hi[2] - .15)], (0, 1, 0), "floor")
    tip = b if e > 0 else a
    m.box((min(tip, tip - e * .5), -2, lo[2]), (max(tip, tip - e * .5), 2.72, hi[2]), .06, "steel", skip="b"); m.box((min(tip - e * .02, tip + e * .05), -1.95, 36.35), (max(tip - e * .02, tip + e * .05), 2.7, 36.65), .02, "rubber", skip="")
    n = max(2, round((b - a) / 2))
    for z0, z1 in ((lo[2], c + .02), (d - .02, hi[2])):
        for i in range(n + 1): x = a + .1 + (b - a - .2) * i / n; m.box((x - .1, -2, z0), (x + .1, 2.72, z1), .02, "steel", skip="b")
        for y in (-1.75, .6): m.box((a, y, z0), (b, y + .2, z1), .02, "steel", skip="")
        for i in range(n):                                  # one brace in every field, above the crossbar
            x0, x1 = a + .1 + (b - a - .2) * i / n, a + .1 + (b - a - .2) * (i + 1) / n; u, v = (x0, x1) if i % 2 else (x1, x0); z = (z0 + z1) / 2
            m.tube([(u, .85, z), (v, 2.65, z)], .045, 4, "steel")
    m.weed((a, lo[2]), (b, lo[2]), (0, -1), -2, .5, 3); m.weed((a, hi[2]), (b, hi[2]), (0, 1), -2, .5, 3)
    w = (b - a) / n
    for at, f in ((lo[2] + .02, "N"), (hi[2] - .02, "S")):
        with W.On(m, at, f) as o:
            for i in ((1, 3) if n > 3 else (1, 2)): K.paddle(m, o.u(a + w * (i + .5)), -1.45, 0, 2.7, .36)
            for i in range(0, n, 2): u = o.u(a + w * (i + .5)); m.box((u - .11, -1.9, -.14), (u + .11, 2.4, .02), .03, "rubber", skip="s")      # fenders
        W.barnacles(m, (a, -1.95, at), (b, -.4, at), (0, 0, -1 if f == "N" else 1), 34, (.016, .04))


@D.look("gate_winch")
def gate_winch(m, lo, hi, q):
    """The sealed housing of the gate's drive, and the chain that runs to the leaf."""
    c = (lo + hi) / 2; sg = -1 if c[0] < 0 else 1
    m.box(lo, (hi[0], lo[1] + .3, hi[2]), .06); m.box((lo[0] + .1, lo[1] + .28, lo[2] + .1), (hi[0] - .1, hi[1], hi[2] - .1), .22, "steel")
    for k in (-.3, 0, .3): m.box((c[0] + k - .1, lo[1] + .5, lo[2] + .07), (c[0] + k + .1, hi[1] - .3, lo[2] + .12), .01, "seal", near=True)
    for i in range(12):
        x = c[0] - sg * (.75 + i * .16); o = .035
        m.box((x - .07, 3.0, 35.5 - (o if i % 2 else .015)), (x + .07, 3.0 + (.03 if i % 2 else .07), 35.5 + (o if i % 2 else .015)), .01, "steel", near=True)


@D.look("bollard")
def bollard(m, lo, hi, q):
    c = (lo + hi) / 2
    m.box(lo, (hi[0], lo[1] + .05, hi[2]), .02, "steel"); m.lathe((c[0], lo[1], c[2]), "y", [(.04, .22), (.12, .17), (.42, .15), (.5, .29), (.62, .29), (.7, .2), (.7, 0)], 14, "steel")
    for a in (.24, -.24):
        for b in (.24, -.24): m.lathe((c[0] + a, lo[1] + .05, c[2] + b), "y", [(0, .035), (.035, .035), (.035, 0)], 6, "steel", True)


@D.look("wall_parapet", "kerb")
def parapet(m, lo, hi, q):
    for a, b in D.segments(lo[2], hi[2], 4.0): m.box((lo[0], lo[1], a + .008), (hi[0], hi[1], b - .008), .07, skip="b", style="clean" if lo[1] > 1 else "block")
    if lo[1] < 1:                                            # weed outside, and at the foot of the trench inside
        sg = -1 if hi[0] < -25.5 else 1; x = lo[0] if sg < 0 else hi[0]; i = -27 if sg < 0 else -24
        m.weed((x, lo[2]), (x, hi[2]), (sg, 0), 0, .35, 2.5); m.weed((i, lo[2]), (i, hi[2]), (-sg, 0), -.8, .35, 2.5)


# --- The barge ---------------------------------------------------------------------------------------------------------
def barge(m, s):
    T = HULL_TOP
    sides = {w["at"]: w for w in s.hull if w["name"] == "barge_side"}
    K.hull(m, s)
    for at, w in sides.items():
        sg = 1 if at > 0 else -1; x = sg * 6
        skin(m, "z", x - sg * .4, -sg, -15.6, 23.6, 0, T, w["holes"], "steel")
        for u0, u1, h0, h1 in w["holes"]:                    # the thickness of the openings, with a rim
            for u, d in ((u0, 1), (u1, -1)): m.face([(x, h0, u), (x - sg * .4, h0, u), (x - sg * .4, h1, u), (x, h1, u)], (0, 0, d), "steel")
            for y, d in ((h0, 1), (h1, -1)): m.face([(x, y, u0), (x - sg * .4, y, u0), (x - sg * .4, y, u1), (x, y, u1)], (0, d, 0), "steel")
            m.frame("z", at, .4, u0, u1, h0, h1, h0, .2, .06)
        a, b = sorted((x - sg * .05, x - sg * .4)); m.face([(a, T, -15.2), (b, T, -15.2), (b, T, 22.4), (a, T, 22.4)], (0, 1, 0), "steel")
    skin(m, "x", -15.6, 1, -5.6, 5.6, 0, T, (), "steel"); skin(m, "x", 23.6, -1, -5.6, 5.6, 0, T, (), "steel")
    for z0, z1 in ((Z, Z + .5) for Z in np.arange(22.4, 24.9, .5)):                             # a strip of deck behind the bow
        w = lambda z: 5.94 if z < 22.3 else 6 - 1.7 * (1 - math.sqrt(max(0, 1 - min(1, (z - .75 - 21.6) / 1.75) ** 2))); m.face([(-w(z0), T, z0), (w(z0), T, z0), (w(z1), T, z1), (-w(z1), T, z1)], (0, 1, 0), "steel")
    # the hold: floor plates, frames, stringers, deck beams
    for x0, x1 in D.segments(-5.6, 5.6, 3.8):
        for z0, z1 in D.segments(-15.6, 23.6, 4.0): m.face([(x0, 0, z0), (x1, 0, z0), (x1, 0, z1), (x0, 0, z1)], (0, 1, 0), "steel")
    for z in np.arange(-14.5, 23.5, 1.0):
        if min(abs(z + 3), abs(z - 9)) < .4: continue
        whole = abs(z % 2 - .5) < .1
        for at, w in sides.items():
            sg = 1 if at > 0 else -1; x = sg * 5.6; y = 0.0
            for h0, h1 in sorted((h[2], h[3]) for h in w["holes"] if h[0] - .3 < z < h[1] + .3) + [(T, T)]:
                if h0 - .22 > y + .3 and h0 < T or h0 == T:
                    t = h0 - .22 if h0 < T else T; bar(m, (min(x, x - sg * .12), y, z - .02), (max(x, x - sg * .12), t, z + .02)); bar(m, (min(x - sg * .12, x - sg * .14), y, z - .07), (max(x - sg * .12, x - sg * .14), t, z + .07))
                y = h1 + .22
            if whole and (z < DECK_END or z > 10): m.prism([(x, T), (x - sg * 1.0, T), (x - sg * .12, 5.7), (x, 5.7)], "z", z - .025, z + .025, "steel")
        if whole and z < DECK_END - .2: bar(m, (-5.6, T - .3, z - .042), (5.6, T, z + .042)); bar(m, (-5.6, T - .32, z - .1), (5.6, T - .3, z + .1))
        elif whole and z > 6.4:                              # beyond the break the beams are bent or gone
            kind = round(z) % 6
            if z > 20 or kind == 4: bar(m, (-5.6, T - .3, z - .042), (5.6, T, z + .042)); bar(m, (-5.6, T - .32, z - .1), (5.6, T - .3, z + .1)); continue
            for sg in (-1, 1):
                L = m.rng.uniform(1.0, 4.2); d = L * m.rng.uniform(.1, .45); e = sg * 5.6; pts = [(e, T - .3), (e, T), (e - sg * L * .55, T - d * .2), (e - sg * L * .55, T - d * .2 - .3)]
                m.prism(pts, "z", z - .045, z + .045, "steel"); m.prism([pts[3], pts[2], (e - sg * L, T - d - .05), (e - sg * L * .96, T - d - .3)], "z", z - .045, z + .045, "steel")
    for sg, w in ((-1, sides[-5.8]), (1, sides[5.8])):
        for y in (3.9, 5.5):
            for a, b in ((-15.6, -9), (-9, -3.2), (-2.8, .5), (3.5, 8.8), (9.2, 16), (16, 23.6)): bar(m, (min(sg * 5.6, sg * 5.5), y, a), (max(sg * 5.6, sg * 5.5), y + .1, b))
        for a, b in ((-15.6, -9.8), (-6, -3.2), (-2.8, 8.8), (14, 23.6)) if sg < 0 else ((-15.6, -7.8), (-2.8, 8.8), (9.2, 14), (18, 23.6)): m.weed((sg * 5.58, a), (sg * 5.58, b), (-sg, 0), 0, .4, 2)
    for w in s.hull:                                          # bulkheads with their stiffeners
        if w["name"] != "barge_bulkhead": continue
        z = w["at"]
        for sd in (-1, 1): skin(m, "x", z + sd * .2, sd, -5.6, 5.6, 0, T, w["holes"], "steel")
        for u0, u1, h0, h1 in w["holes"]:
            for u, d in ((u0, 1), (u1, -1)): m.face([(u, h0, z - .2), (u, h0, z + .2), (u, h1, z + .2), (u, h1, z - .2)], (d, 0, 0), "steel")
            for y, d in ((h1, -1),) + (((h0, 1),) if h0 else ()): m.face([(u0, y, z - .2), (u1, y, z - .2), (u1, y, z + .2), (u0, y, z + .2)], (0, d, 0), "steel")
            m.frame("x", z, .4, u0, u1, h0, h1, h0, .16, .05)
        for x in np.arange(-5, 5.1, 1.0):
            if any(h[0] - .3 < x < h[1] + .3 for h in w["holes"]): continue
            for sd in (-1, 1): bar(m, (x - .03, 0, min(z + sd * .2, z + sd * .3)), (x + .03, T, max(z + sd * .2, z + sd * .3)))
        for y in (5.8,): bar(m, (-5.6, y, z - .33), (5.6, y + .08, z + .33))
    for z, sd in ((-15.6, 1), (23.6, -1)):
        for x in np.arange(-5, 5.1, 1.0): bar(m, (x - .03, 0, min(z, z + sd * .12)), (x + .03, T, max(z, z + sd * .12)))
        for y in (3.9, 5.5): bar(m, (-5.6, y, min(z, z + sd * .14)), (5.6, y + .1, max(z, z + sd * .14)))


@D.look("barge_deck")
def barge_deck(m, lo, hi, q):
    for x0, x1 in D.segments(lo[0], hi[0], 4.0):
        for z0, z1 in D.segments(lo[2], hi[2], 4.0): m.face([(x0, hi[1], z0), (x1, hi[1], z0), (x1, hi[1], z1), (x0, hi[1], z1)], (0, 1, 0), "steel"); m.face([(x0, lo[1], z0), (x1, lo[1], z0), (x1, lo[1], z1), (x0, lo[1], z1)], (0, -1, 0), "steel")
    if hi[2] == DECK_END: torn(m, lo[0] + .05, hi[0] - .05, lo[1], hi[1], hi[2], 1, 2.6); return
    if hi[2] != HATCH[2]: return
    y = hi[1]; x0, x1, z0, z1 = HATCH                        # drawn once: the coaming, one cover slid aside, fittings
    for a, b, c, d in ((x0 - .12, x1 + .12, z0 - .12, z0), (x0 - .12, x1 + .12, z1, z1 + .12), (x0 - .12, x0, z0, z1), (x1, x1 + .12, z0, z1)): bar(m, (a, lo[1] - .01, c), (b, y + .55, d))
    m.box((x1 + .3, y, z0 + .2), (x1 + 2.9, y + .16, z1 - .3), .04, "steel", skip="")
    for x in (-4.6, 4.6):
        for z in (-14, -1):
            for d in (-.4, .4): m.lathe((x, y, z + d), "y", [(0, .16), (.5, .16), (.5, .22), (.6, .22), (.6, 0)], 10, "steel")
    for x, z in ((-3.4, 2), (3.2, 3.4)): m.tube([(x, y, z), (x, y + 1.0, z), (x, y + 1.3, z + .25), (x, y + 1.2, z + .55)], .16, 8, "steel")
    m.heap(-2.4, -3.4, 2.4, 1.3, .1, y, "silt", 25)


@D.look("hold_step")
def hold_step(m, lo, hi, q):
    """A sealed steel box to climb on."""
    m.box(lo, hi, .07, "steel")
    for x in (lo[0] + .3, hi[0] - .36): m.box((x, lo[1], lo[2] - .02), (x + .06, hi[1] + .012, hi[2] + .02), .01, "steel")
    D.fringe(m, lo, hi, .3, 2)


@D.look("hold_crate")
def hold_crate(m, lo, hi, q):
    """A cage of thin sheet and angle steel: see-through at the joints, no cover from a rail gun."""
    c = (lo + hi) / 2; m.push(c[0], lo[1], c[2]); w, h = (hi[0] - lo[0]) / 2, hi[1] - lo[1]; t = .05
    for a in (-1, 1):
        for b in (-1, 1): bar(m, (a * w - (t if a > 0 else 0), 0, b * w - (t if b > 0 else 0)), (a * w + (t if a < 0 else 0), h, b * w + (t if b < 0 else 0)))
    for yaw in (0, 90, 180, 270):
        m.push(0, 0, 0, yaw)
        for y in (.04, 1.17, h - t): bar(m, (-w, y, -w), (w, y + t, -w + t))
        for y0, y1 in ((.16, 1.1), (1.3, h - .14)):
            for x0, x1 in ((-w + .08, -.05), (.05, w - .08)):
                if m.rng.uniform() < .82: bar(m, (x0, y0, -w + .015), (x1, y1, -w + .03))
        m.tube([(-w + .05, 1.2, -w + .01), (w - .05, h - .05, -w + .01)], .018, 4, "steel", True); m.pop()
    bar(m, (-w + .02, h - .03, -w + .02), (w - .5, h - .015, w - .02))
    for i in range(3): m.tube([(-.6 + i * .5, .22, -.8), (-.55 + i * .5, .22, .8)], .19, 8, "cable")
    m.pop(); D.fringe(m, lo, hi, .3, 1.5)


# --- Yard ---------------------------------------------------------------------------------------------------------------
@D.look("bridge_deck")
def bridge_deck(m, lo, hi, q):
    m.box(lo, hi, .06, style="clean", skip=""); m.face([(lo[0], hi[1] + .003, lo[2] + .25), (hi[0], hi[1] + .003, lo[2] + .25), (hi[0], hi[1] + .003, hi[2] - .25), (lo[0], hi[1] + .003, hi[2] - .25)], (0, 1, 0), "floor")


@D.look("bridge_foot")
def bridge_foot(m, lo, hi, q): m.box(lo, hi, .02, base=0, skip="bt")


@D.look("bridge_ramp")
def bridge_ramp(m, lo, hi, q):
    ax, a, b = q["ramp"]; x0, x1 = lo[0], hi[0]; c = .06; n = unit((a - b, x1 - x0, 0))
    m.prism([(x0, -.1), (x1, -.1), (x1, b - c), (x0, a - c)], "z", lo[2], hi[2], base=0, style="block")
    for z0, z1, d in ((lo[2], lo[2] + c, -1), (hi[2], hi[2] - c, 1)): m.face([(x0, a - c, z0), (x1, b - c, z0), (x1, b, z1), (x0, a, z1)], (n[0], 1, d), style="clean")
    m.face([(x0, a, lo[2] + c), (x1, b, lo[2] + c), (x1, b, hi[2] - c), (x0, a, hi[2] - c)], n, "floor")


@D.look("scrap_row")
def scrap_row(m, lo, hi, q):
    """A salvor's rack in four bays: big plates that lean on each other, long bars on arms, short ends in a crate of bars, plates laid flat."""
    ax = 0 if hi[0] - lo[0] > hi[2] - lo[2] else 2; c = (lo + hi) / 2; L, W, H = (hi[ax] - lo[ax]) / 2, (hi[2 - ax] - lo[2 - ax]) / 2, hi[1] - lo[1]; r = m.rng
    m.push(c[0], lo[1], c[2], 0 if ax == 0 else 90); X = np.linspace(-L + .07, L - .07, 5)
    for x in X:
        for z in (-W + .06, W - .06): m.box((x - .07, 0, z - .012), (x + .07, H, z + .012), 0, "steel"); [m.box((x + d - .012, 0, z - .06), (x + d + .012, H, z + .06), 0, "steel") for d in (-.07, .07)]; m.box((x - .16, 0, z - .14), (x + .16, .05, z + .14), .01, "steel")
        for y in (.09, H - .1): m.box((x - .05, y - .06, -W), (x + .05, y + .06, W), 0, "steel", skip="")
        m.tube([(x, .2, -W + .1), (x, H - .2, W - .1)], .022, 4, "steel", True)
    for z in (-W + .06, W - .06): m.box((-L, H - .10, z - .05), (L, H, z + .05), 0, "steel", skip="")
    def sheet(x0, x1, foot_, head, h, z, mat, holes=0):                        # one plate, cut out of a ship with a burner: foot at `foot_`, leaning to `head` (across)
        n = max(3, round((x1 - x0) / .5)); xs = np.linspace(x0, x1, n + 1); cut = h * r.uniform(.96, 1.0, n + 1); cut[0] *= r.uniform(.72, 1); cut[-1] *= r.uniform(.72, 1); P = lambda x, y, o=0.0: (x, .12 + y, z + foot_ + (head - foot_) * y / h + o); o_ = r.uniform(0, 12)
        for i in range(n):
            for sg in (-1, 1): q_ = [P(xs[i], 0, sg * .011), P(xs[i + 1], 0, sg * .011), P(xs[i + 1], cut[i + 1], sg * .011), P(xs[i], cut[i], sg * .011)]; nn = unit((0, -(head - foot_) / h * sg, sg)); m.raw(q_, [nn] * 4, [((o_ + p[0]) / (16 if mat == "hull" else 4), min(.98, (1.2 + p[1]) / (8 if mat == "hull" else 4))) for p in q_], (0, 1, 2, 0, 2, 3) if np.cross(np.subtract(q_[1], q_[0]), np.subtract(q_[2], q_[0])) @ nn > 0 else (0, 2, 1, 0, 3, 2), mat)
            m.face([P(xs[i], cut[i], -.011), P(xs[i + 1], cut[i + 1], -.011), P(xs[i + 1], cut[i + 1], .011), P(xs[i], cut[i], .011)], (0, 1, 0), "iron")
        for sg in (-1, 1): m.face([P(x0 if sg < 0 else x1, 0, -.011), P(x0 if sg < 0 else x1, 0, .011), P(x0 if sg < 0 else x1, cut[0 if sg < 0 else -1], .011), P(x0 if sg < 0 else x1, cut[0 if sg < 0 else -1], -.011)], (sg, 0, 0), "iron")
        for k in range(holes): u = x0 + (x1 - x0) * (k + 1) / (holes + 1); y = h * .62; [m.lathe(P(u, y), "z", [(sg * .016, 0), (sg * .016, .17)][::1], 14, "seal") or m.lathe(P(u, y), "z", [(sg * .012, .17), (sg * .035, .18), (sg * .035, .24), (sg * .012, .25)], 14, "steel") for sg in (-1, 1)]
    k = int(r.integers(0, 2)); bays = list(zip(X, X[1:]))
    for i, (a, b) in enumerate(bays):
        kind = (i + 2 * k) % 4
        if kind == 0:                                        # plates of a side, one against the other, three to the front and three to the back
            for sg in (-1, 1):
                for j in range(4): x0 = a - .25 + r.uniform(0, .5); sheet(x0, min(x0 + r.uniform(1.5, 2.3), L), sg * (.86 - .07 * j) * W, sg * (.30 - .07 * j) * W, r.uniform(1.7, 2.15) - .07 * j, 0, "hull" if j < 2 else "steel", 2 if j == 0 and sg < 0 else 0)
        elif kind == 1:                                      # bars, frames and pipes on arms
            for y in (.45, 1.05, 1.65):
                for x in (a + .02, b - .02): m.box((x - .04, y - .08, -W + .05), (x + .04, y, W - .05), 0, "steel", skip="")
                z = -W + .14
                while z < W - .15:
                    q_ = r.uniform(.03, .075); e0, e1 = a - r.uniform(.1, .9), b + r.uniform(.1, .9); e0, e1 = max(e0, -L), min(e1, L)
                    if r.uniform() < .55: m.tube([(e0, y + q_, z), ((e0 + e1) / 2, y + q_ - .012, z), (e1, y + q_, z + r.uniform(-.03, .03))], q_, 7, "steel")
                    else: m.box((e0, y, z - q_), (e1, y + .012, z + q_), 0, "steel", skip=""); m.box((e0, y, z - .008), (e1, y + q_ * 1.7, z + .008), 0, "steel", skip="b")
                    z += 2 * q_ + r.uniform(.02, .10)
        elif kind == 2:                                      # flat, one on another, up to the knee, with short ends on top
            for j in range(9): e = r.uniform(-.09, .09, 2); w = r.uniform(.84, .97) * W; m.box((a + .1 + e[0], .15 + .062 * j, -w), (b - .1 + e[1], .185 + .062 * j, w), 0, "steel" if j % 3 else "hull", skip="")
            for j in range(3): m.lathe((r.uniform(a + .45, b - .45), .76, r.uniform(-.5, .5) * W), "y", [(0, .22), (.05 + .03 * j, .22), (.05 + .03 * j, .14), (0, .14)], 14, "steel")
            for j in range(3): sheet(a + .1 + .06 * j, b - .1 - .1 * j, .84 * W - .05 * j, .94 * W - .05 * j, 1.9 - .22 * j, 0, "steel")
        else:                                                # rings of cable and odd pieces behind a grid
            for j in range(3): R_ = r.uniform(.34, .5); cx, cz = a + .5 + .5 * j, r.uniform(-.35, .35); [m.tube([(cx + (R_ - .02 * e) * math.cos(t), .16 + .075 * e, cz + (R_ - .02 * e) * math.sin(t)) for t in np.linspace(0, math.tau, 13)[:-1]], .036, 5, "cable", closed=True) for e in range(4 - j)]
            for y in np.arange(.3, 1.4, .28): [m.tube([(a, y, z), (b, y, z)], .014, 4, "iron") for z in (-W + .05, W - .05)]
            for j in range(3): sheet(a + .15 + .1 * j, b - .15 - .15 * j, -.05 - .06 * j, -.62 * W + .06 * j, 1.75 - .16 * j, 0, "steel" if j else "hull", 1 if not j else 0)
    m.pop(); D.fringe(m, lo, hi, .3, 1.2)


@D.look("bay_bench")
def bay_bench(m, lo, hi, q):
    """A work bench for machines: pale top, graphite drawers, a clamp ring, a shell half stripped."""
    c = (lo + hi) / 2; m.push(c[0], lo[1], c[2]); w, d, h = (hi[0] - lo[0]) / 2, (hi[2] - lo[2]) / 2, hi[1] - lo[1]; r = np.random.default_rng(8)
    with W.Clean(m, 8) as k:
        k.box((-w, h - .08, -d), (w, h, d), .02, "shell", ""); k.box((-w + .06, .06, -d + .22), (w - .06, .12, d - .06), .01, "mech", "")
        for x0, x1 in ((-w + .06, -w + 1.0), (w - 1.3, w - .06)): W.housing(k, (x0, 0, -d + .08), (x1, h - .08, d - .04), r, ("hatch", "vent"), "slate")
        k.box((-.02, 0, -d + .1), (.06, h - .08, d - .1), .01, "slate", "y-"); W.canister(k, -.55, .12, 0, .2, .62); W.canister(k, .32, .12, .1, .16, .5)
        k.turned((w - .7, h, .05), (0, 1, 0), [(0, .24, "slate"), (.05, .24, "edge2"), (.06, .22, "mech"), (.06, .12, "mech"), (.03, .12, "mech"), (.03, 0)], "mech", 18)
        for a in (0, 2.1, 4.2): k.box((w - .7 + .18 * math.cos(a) - .03, h + .05, .05 + .18 * math.sin(a) - .03), (w - .7 + .18 * math.cos(a) + .03, h + .13, .05 + .18 * math.sin(a) + .03), .008, "steel", "y-")
    m.pop(); D.fringe(m, lo, hi, .25, 1.5)


@D.look("pipe_run")
def pipe_run(m, lo, hi, q):
    """The dock's old pump line: a thick flanged pipe on cast saddles."""
    y, z, r = .56, (lo[2] + hi[2]) / 2, .42
    m.tube([(lo[0] + .1, y, z), ((lo[0] + hi[0]) / 2, y, z), (hi[0] - .1, y, z)], r, 16, "steel")
    for x in np.linspace(lo[0] + .06, hi[0] - .06, 4): m.lathe((x, y, z), "x", [(-.06, 0), (-.06, r + .07), (.06, r + .07), (.06, 0)], 18, "steel")
    for x in np.linspace(lo[0] + 1.6, hi[0] - 1.6, 4): m.box((x - .25, 0, lo[2]), (x + .25, .42, hi[2]), .08)
    D.fringe(m, lo, hi, .5, 3)


@D.look("lamp_post")
def lamp_post(m, lo, hi, q):
    c = (lo + hi) / 2; m.box(lo, (hi[0], lo[1] + .5, hi[2]), .04); m.lathe((c[0], 0, c[2]), "y", [(.5, .1), (2.6, .085), (2.6, .07), (5.3, .055), (5.3, 0)], 10, "steel")


@D.look("crane_post")
def crane_post(m, lo, hi, q):
    D.pier(m, lo, hi, q); c = (lo + hi) / 2; t = hi[1]
    for sg in (-1, 1): m.prism([(c[0] + sg * .5, t), (c[0] + sg * 1.7, t), (c[0] + sg * .5, t - 1.2)], "z", c[2] - .4, c[2] + .4)
    for sg in (-1, 1): D.conduit(m, [(c[0] + .3, .2, c[2] + sg * .66), (c[0] + .3, t - .1, c[2] + sg * .66)], .03, 1.6)


@D.look("crane_leg")
def crane_leg(m, lo, hi, q): m.box(lo, hi, .14, base=-2, style="clean", skip="b"); m.box((lo[0] - .1, lo[1], lo[2] - .1), (hi[0] + .1, lo[1] + .25, hi[2] + .1), .06, style="clean")


@D.look("crane_yoke")
def crane_yoke(m, lo, hi, q):
    m.box(lo, hi, .08, style="clean", skip="ns")
    for z, d in ((lo[2], 1), (hi[2], -1)): m.prism([(z, lo[1]), (z + d * 1.0, lo[1]), (z, lo[1] - 1.0)], "x", lo[0] + .08, hi[0] - .08, style="clean")


@D.look("crane_rail")
def crane_rail(m, lo, hi, q):
    """Cast beam in lengths, the steel runway below it, a trolley out over the dock and a smaller hoist in the yard."""
    zc = (lo[2] + hi[2]) / 2
    for a, b in D.segments(lo[0], hi[0], 6.0): m.box((a + .01, lo[1] + .02, lo[2]), (b - .01, hi[1], hi[2]), .12, style="clean", skip="")
    m.box((lo[0], lo[1] - .02, zc - .14), (hi[0] + .1, lo[1] + .03, zc + .14), .01, "steel", skip=""); bar(m, (lo[0], lo[1] - .36, zc - .025), (hi[0] + .1, lo[1] - .02, zc + .025)); bar(m, (lo[0], lo[1] - .4, zc - .15), (hi[0] + .1, lo[1] - .36, zc + .15))
    m.box((hi[0] - .02, lo[1] - .45, zc - .2), (hi[0] + .14, lo[1], zc + .2), .03, "steel", skip="")
    for x in np.arange(lo[0] + 2, hi[0], 3.0): bar(m, (x - .02, lo[1] - .36, zc - .13), (x + .02, lo[1] - .02, zc + .13))
    for sg in (-1, 1): D.conduit(m, [(lo[0], lo[1] + .5, zc + sg * .64), (hi[0] - .3, lo[1] + .5, zc + sg * .64)], .035, 3)
    for x, drop, k in ((-9.9, 2.0, 1.0), (-38.0, 2.4, .7)):
        y = lo[1] - .4
        for sg in (-1, 1):                                    # trolley cheeks and wheels on the lower flange
            m.box((x - .55 * k, y - .35 * k, zc + sg * .24 - .03), (x + .55 * k, y + .22, zc + sg * .24 + .03), .02, "steel", skip="")
            for e in (-.35, .35): m.lathe((x + e * k, y + .1, zc + sg * .15), "z", [(-.05, 0), (-.05, .09), (.05, .09), (.05, 0)], 10, "steel")
        m.box((x - .45 * k, y - .75 * k, zc - .34 * k), (x + .45 * k, y - .3 * k, zc + .34 * k), .1 * k, "steel", skip=""); m.lathe((x, y - .52 * k, zc + .34 * k), "z", [(0, .16 * k), (.3 * k, .16 * k), (.3 * k, 0)], 12, "steel")
        b = y - .75 * k - drop
        for e in (-.12, .12):
            for f in (-.06, .06): m.tube([(x + e * k, y - .7 * k, zc + f), (x + e * k, b + .3 * k, zc + f)], .012, 4, "steel")
        m.box((x - .26 * k, b - .1 * k, zc - .13 * k), (x + .26 * k, b + .42 * k, zc + .13 * k), .09 * k, "steel", skip=""); m.lathe((x, b + .18 * k, zc), "z", [(-.16 * k, 0), (-.16 * k, .1 * k), (.16 * k, .1 * k), (.16 * k, 0)], 10, "seal")
        r = .2 * k; m.tube([(x, b - .05 * k, zc), (x, b - .25 * k, zc)] + [(x + r * math.sin(t), b - .42 * k + r * math.cos(t) - .02, zc) for t in np.linspace(.3, 4.3, 9)], .055 * k, 8, "steel")


@D.look("bay_lintel")
def bay_lintel(m, lo, hi, q):
    D.portal(m, "z", (lo[0] + hi[0]) / 2, hi[0] - lo[0], lo[2], hi[2], hi[1], hi[1] - lo[1], 1.5)


@D.look("cabin_desk")
def cabin_desk(m, lo, hi, q):
    """A control desk: a pale body, a graphite slope with blind screens, one line of it still lit."""
    x0, x1, z0, z1, y = lo[0], hi[0], lo[2], hi[2], lo[1]
    with W.Clean(m, 6) as k:
        k.box((x0 + .05, y, z0 + .16), (x1 - .05, y + .1, z1 - .04), .01, "mech", "y-"); O = [(z0 + .12, y + .08), (z1, y + .08), (z1, y + 1.2), (z1 - .3, y + 1.2), (z0, y + .92), (z0, y + .8), (z0 + .12, y + .7)]; g = np.linspace(x0, x1, 4)
        for sd, n in ((x0, (-1, 0, 0)), (x1, (1, 0, 0))): k.poly([(sd, b, a) for a, b in (O[0], O[1], O[2], O[3], O[4], O[5], O[6])], "shell", n=n)
        for (a, b), (c, d) in zip(O, O[1:] + O[:1]):
            n = (0, (c - a), -(d - b)); n = np.array(n) * (1 if np.dot(n, (0, (b + d) / 2 - y - .6, (a + c) / 2 - (z0 + z1) / 2)) > 0 else -1); slope = abs(n[1]) > .1 and abs(n[2]) > .1 and b + d > 2 * y + 2
            for u, v in zip(g, g[1:]): k.poly([(u + .006, b, a), (v - .006, b, a), (v - .006, d, c), (u + .006, d, c)], "slate" if slope else "shell", n=n)
        sl = lambda x, f, h=0.0: (x, y + .92 + .28 * f + h, z0 + .7 * f)
        for i, (u, v) in enumerate(zip(g, g[1:])):
            k.poly([sl(u + .1, .34, .008), sl(v - .1, .34, .008), sl(v - .1, .9, .008), sl(u + .1, .9, .008)], "black", n=(0, 1, -.4))
            if i == 1: [k.poly([sl(u + .16, f, .011), sl(u + .16 + l, f, .011), sl(u + .16 + l, f + .018, .011), sl(u + .16, f + .018, .011)], "lamp", n=(0, 1, -.4)) for f, l in ((.45, .5), (.55, .28), (.65, .42), (.75, .2))]
            for j in range(6): p = sl(u + .16 + .12 * j, .16); k.box((p[0], p[1] - .01, p[2] - .03), (p[0] + .07, p[1] + .025, p[2] + .03), .006, "mech", "y-")
            k.hatch(((u + v) / 2, y + .6, z1), (0, 0, 1), (0, 1, 0), .56, .62, "slate", .012)


@D.look("lane_mark")
def lane_mark(m, lo, hi, q):
    """A tall cast mark: a pier with a wider foot, steel rings and a sloped cap."""
    c = (lo + hi) / 2; w = (hi[0] - lo[0]) / 2; h = hi[1]
    m.box(lo, (hi[0], 1.0, hi[2]), .18, base=0, style="wall")
    k = .3; r = w - .12; out = [(-r + k, -r), (r - k, -r), (r, -r + k), (r, r - k), (r - k, r), (-r + k, r), (-r, r - k), (-r, -r + k)]
    for i in range(8):
        a, b = out[i], out[(i + 1) % 8]; n = (a[0] + b[0], 0, a[1] + b[1]); P = lambda p, y, s=1.0: (c[0] + p[0] * s, y, c[2] + p[1] * s)
        for y0, y1 in ((.9, 3.98), (4.02, h - .5)): m.face([P(a, y0), P(b, y0), P(b, y1), P(a, y1)], n, base=0)
        m.face([P(a, 3.97, .97), P(b, 3.97, .97), P(b, 4.03, .97), P(a, 4.03, .97)], n, "seal")
        m.face([P(a, h - .5), P(b, h - .5), P(b, h - .4, 1.1), P(a, h - .4, 1.1)], (n[0], -3, n[2]), style="clean"); m.face([P(a, h - .4, 1.1), P(b, h - .4, 1.1), P(b, h - .15, 1.1), P(a, h - .15, 1.1)], n, style="clean"); m.face([P(a, h - .15, 1.1), P(b, h - .15, 1.1), P(b, h, .6), P(a, h, .6)], (n[0], 3, n[2]), style="clean")
        for y in (2.7, 5.4): m.face([P(a, y, 1.03), P(b, y, 1.03), P(b, y + .22, 1.03), P(a, y + .22, 1.03)], n, "steel"); m.face([P(a, y + .22), P(b, y + .22), P(b, y + .22, 1.03), P(a, y + .22, 1.03)], (0, 1, 0), "steel"); m.face([P(a, y), P(b, y), P(b, y, 1.03), P(a, y, 1.03)], (0, -1, 0), "steel")
    m.face([(c[0] + p[0] * .6, h, c[2] + p[1] * .6) for p in out], (0, 1, 0)); D.fringe(m, lo, hi, .55, 4)


@D.look("keel_stack")
def keel_stack(m, lo, hi, q):
    """Spare keel blocks stood in a row, two high where the cover is high, with steel packing between."""
    ax = 0 if hi[0] - lo[0] >= hi[2] - lo[2] else 2; h = hi[1] - lo[1]; rows = [(0, 1.2)] if h < 2 else [(0, 1.26), (1.34, 2.5)]
    for k, (y0, y1) in enumerate(rows):
        for a, b in D.segments(lo[ax], hi[ax], 1.0 if k == 0 else 1.34):
            p, r = lo.copy(), hi.copy(); p[ax], r[ax] = a + .012, b - .012; e = m.rng.uniform(0, .06, 2); p[2 - ax] += e[0]; r[2 - ax] -= e[1]; p[1], r[1] = lo[1] + y0, lo[1] + y1
            m.box(p, r, .07, base=lo[1], skip="b" if k == 0 else ""); n = np.eye(3)[ax]; c = (p + r) / 2
            m.tube([c + (0, (r[1] - p[1]) / 2 - .02, 0) - n * .1, c + (0, (r[1] - p[1]) / 2 + .015, 0), c + (0, (r[1] - p[1]) / 2 - .02, 0) + n * .1], .018, 5, "steel", True)
        if k: p, r = lo + .06, hi - .06; p[1], r[1] = lo[1] + 1.24, lo[1] + 1.36; m.box(p, r, .01, "steel", skip="bt")
    D.fringe(m, lo, hi)


@D.look("propeller")
def propeller(m, lo, hi, q):
    """A ship's screw laid on the lifting pad: hub and four broad blades close over the pad."""
    c = (lo + hi) / 2; y = lo[1]; m.lathe((c[0], y, c[2]), "y", [(0, .5), (.18, .5), (.2, .42), (.7, .34), (.82, .2), (.82, .12), (.6, .12)], 18, "steel")
    for k in range(4):
        t0 = k * math.tau / 4 + .4; g = []
        for i in range(6):
            f = i / 5; R = .36 + 1.35 * f; w = (.34, .62, .82, .86, .68, .22)[i]; tw = .5 - .42 * f; g.append([(R, y + .32 + e * w * .5 * math.sin(tw) + .03 * f, e * w * .5 * math.cos(tw)) for e in (-1, 0, 1)])
        rot = lambda p: (c[0] + p[0] * math.cos(t0) - p[2] * math.sin(t0), p[1], c[2] + p[0] * math.sin(t0) + p[2] * math.cos(t0))
        for a, b in zip(g, g[1:]):
            for e in (0, 1):
                for sg, off in ((1, .03), (-1, -.03)): m.face([rot((p[0], p[1] + off, p[2])) for p in (a[e], a[e + 1], b[e + 1], b[e])], (0, sg, 0), "steel")
        rim = [r[0] for r in g] + [g[-1][1]] + [r[2] for r in g[::-1]]
        for a, b in zip(rim, rim[1:]): m.face([rot((a[0], a[1] - .03, a[2])), rot((b[0], b[1] - .03, b[2])), rot((b[0], b[1] + .03, b[2])), rot((a[0], a[1] + .03, a[2]))], np.subtract(rot(((a[0] + b[0]) / 2, 0, (a[2] + b[2]) / 2)), rot((1.0, 0, 0))), "steel")


@D.look("anchor")
def anchor(m, lo, hi, q):
    """The barge's anchor, stood against the dock wall: head down, two flukes, a shank and its ring."""
    x0, x1 = lo[0], hi[0]; z = (lo[2] + hi[2]) / 2
    m.box((x0 + .5, 0, z - 1.1), (x1 - .4, .5, z + 1.1), .14, "steel", base=0)
    for sg in (-1, 1):
        a, b = z + sg * .42, z + sg * 1.08; m.prism([(a, .4), (b, .4), (b - sg * .04, 1.0), (a + sg * .12, 1.58)], "x", x0 + .62, x1 - .62, "steel")
        m.box((x0 + .08, 0, min(a, b)), (x1 - .02, .2, max(a, b)), .06, "steel")
    m.prism([(z - .16, .45), (z + .16, .45), (z + .1, 1.5), (z - .1, 1.5)], "x", x0 + .66, x1 - .66, "steel")
    m.tube([(x0 + .8 + .0, 1.42 + .13 * math.cos(t), z + .13 * math.sin(t)) for t in np.linspace(0, math.tau, 13)[:-1]], .03, 6, "steel", closed=True)
    D.fringe(m, lo, hi, .35, 3)


# --- What belongs to this place alone -----------------------------------------------------------------------------------
def stowage(m, s):
    """The hold as she grounded: battens along her frames, a drum of cable that broke loose and ran out toward the hole in her side, its
    lashings and wedges, rain and sand under the open hatch, a tackle that still hangs in it."""
    r = m.rng; H = {(-1 if w["at"] < 0 else 1): [(h[0], h[1]) for h in w["holes"] if h[2] < 1] for w in s.hull if w["name"] == "barge_side"}
    K.sparring(m, H, -15.4, -3.4); K.sparring(m, H, -2.6, 8.6); K.sparring(m, H, 9.4, 23.4)
    for k in range(3):                                       # the cable that ran off it, in loops, then away through the port side
        c = np.array([(.4, 19.4)]); t = np.linspace(0, math.tau * 1.9, 72); R = 1.25 + .16 * k + .06 * t; P = [(.4 + a * math.cos(q + k) * 1.12, .05 + .012 * k + .004 * math.sin(3 * q), 19.4 - a * math.sin(q + k) * .95) for a, q in zip(R, t)]; m.tube([p for p in P if p[0] < 3.55 and p[2] < 22.6], .042, 6, "cable") if k == 0 else None
    soft = lambda P, n=5: [tuple(.5 * (2 * np.array(b) + (np.array(c) - a) * u + (2 * np.array(a) - 5 * np.array(b) + 4 * np.array(c) - d) * u * u + (3 * np.array(b) - a - 3 * np.array(c) + d) * u ** 3)) for a, b, c, d in zip([P[0], *P], P, P[1:], [*P[2:], P[-1]]) for u in np.arange(n) / n] + [P[-1]]
    m.tube(soft([(-1.1, .05, 18.6), (-1.6, .05, 17.2), (-.6, .05, 15.9), (-1.9, .05, 14.6), (-3.4, .05, 14.0), (-4.2, .05, 12.6), (-5.4, .05, 12.0), (-6.4, .04, 11.8), (-8.4, .03, 11.4), (-9.6, .03, 11.2)]), .042, 6, "cable")
    m.tube(soft([(-1.3, .05, 19.8), (-2.3, .05, 18.2), (-1.4, .05, 16.4), (.2, .05, 15.7), (1.0, .05, 16.8), (.0, .05, 17.7), (-1.0, .05, 16.9), (-.7, .05, 15.4), (.7, .05, 13.2), (.2, .05, 11.4)]), .042, 6, "cable")
    for x, z, yaw, l in ((2.9, 18.2, 20, 1.0), (2.6, 21.0, 80, .8), (-.6, 21.4, -30, 1.3), (1.9, 16.2, 65, 1.9), (-2.6, 15.6, 10, 1.6), (-1.4, 7.4, 34, 2.2), (1.6, 5.8, -12, 1.4), (1.5, -7.4, 40, 1.8), (-3.2, -6.0, -70, 1.2)):      # dunnage and wedges
        m.push(x, 0, z, yaw)
        with W.Clean(m, 14) as k: k.box((-l / 2, 0, -.10), (l / 2, .06, .10), .012, "slate", "y-"); k.box((-l / 2 + .05, .055, -.04), (l / 2 - .05, .075, .04), .006, "rubber", "y-")
        m.pop()
    for x, z in ((3.45, 18.55), (3.45, 20.85), (3.45, 23.1), (-2.9, 16.6), (2.9, 14.0)):      # ring bolts in the floor, and chain that parted
        m.lathe((x, 0, z), "y", [(0, .13), (.03, .13), (.035, 0)], 12, "steel"); m.tube([(x + .08 * math.cos(t), .05, z + .08 * math.sin(t)) for t in np.linspace(0, math.tau, 11)[:-1]], .016, 5, "iron", closed=True)
        d = r.uniform(-.8, .8); n = 6; m.tube([(x - .12 * i, .03 + .015 * (i % 2), z + d * i / n + .05 * math.sin(i)) for i in range(n)], .022, 4, "iron", True)
    for z in (18.5, 20.7, 23.2): m.tube([(5.5, 2.55, z), (3.65, 2.42, z), (3.55, .05, z - .05)], .014, 5, "cable", True)      # what still lashes the other two
    K.chains_from(m, .55, 6.9, -9.0, 3.1); m.tube([(-2.2, 6.94, -9.0), (2.2, 6.94, -9.0)], .07, 8, "steel"); m.lathe((.55, 6.86, -9.0), "z", [(-.09, 0), (-.09, .16), (.09, .16), (.09, 0)], 12, "steel")
    for x, z, R, k in ((4.85, -8.0, .46, 5), (4.9, -3.9, .40, 4)): [m.tube([(x + (R - .03 * i) * math.cos(t), 3.05 + .07 * i, z + (R - .03 * i) * math.sin(t)) for t in np.linspace(0, math.tau, 17)[:-1]], .04, 5, "rubber" if k > 4 else "cable", closed=True) for i in range(k)]      # hawsers on the middle deck, a folded sail, boards
    K.blanket(m, (4.1, -11.6), (5.4, -9.6), 3.02, .16); m.push(3.4, 3.0, -6.6, 80)
    with W.Clean(m, 15) as k: [k.box((-1.3 + .1 * i, .05 * i, -.15 + .05 * i), (1.3 + .13 * i, .05 * i + .045, .15 + .05 * i), .01, ("shell", "slate", "shell")[i]) for i in range(3)]
    m.pop()
    m.heap(.1, -8.9, 2.1, 1.8, .26, 0, "sand", 20); [m.heap(x, z, a, b, .05, 0, "deep", q) for x, z, a, b, q in ((-2.0, 11.6, 1.7, 1.1, 20), (1.6, 22.6, 1.5, .85, 0), (2.4, 9.9, 1.3, 1.0, 0), (-.8, 6.9, 1.2, .9, 30), (-1.6, 16.6, 1.0, .9, 0))]
    with W.Clean(m, 22) as k:                                # pale liners bolted over the bulkheads, where somebody made rooms of her holds
        for z, sd, spans in ((-3.2, -1, ((-2.55, -.7, .35, 2.45), (-.6, 1.3, .35, 2.45), (1.45, 5.0, .35, 1.7), (-5.0, -3.1, 3.3, 5.5), (-3.0, -.2, 3.3, 5.5), (-.1, 2.6, 3.3, 5.5))), (-2.8, 1, ((-2.55, -.5, .35, 2.45), (-.4, 2.6, .35, 2.45), (-5.0, -1.6, 3.4, 5.5), (-1.5, 2.6, 3.4, 5.5))), (8.8, -1, ((-2.55, 0, .35, 2.45), (.1, 2.6, .35, 2.45), (-2.6, 2.6, 3.3, 5.4))), (9.2, 1, ((-2.6, 0, .35, 2.45), (.1, 2.7, .35, 2.45), (-2.7, 0, 3.0, 5.2), (.1, 5.0, 3.0, 5.2)))):
            for i, (a, b, y0, y1) in enumerate(spans):
                for u, v in D.segments(a, b, 1.4): e = .12; k.plate([(u + .01, y0, z + sd * .015), (v - .01, y0, z + sd * .015), (v - .01, y1 - e, z + sd * .015), (v - .01 - e, y1, z + sd * .015), (u + .01, y1, z + sd * .015)], (0, 0, sd), .05, .02, "shell" if (i * 5 + int(u * 3)) % 6 == 1 else "slate")
    with W.On(m, -2.8, "S") as o:                             # the forehold's far side is what you see from the middle deck: a rack of long gear on the bulkhead
        for y in (4.1, 5.0): [m.box((o.u(x) - .03, y - .05, -.15), (o.u(x) + .03, y, .0), 0, "steel", skip="s") for x in (-4.6, -2.8, -1.0)]
        for y, q in ((4.13, .05), (4.13, .035), (5.03, .045)): m.tube([(o.u(-5.0), y, -.08), (o.u(-.6), y + .01, -.08)], q, 7, "steel")


def tide_foot(m):
    """What lies along the foot of the lowest steps: a bank of silt combed into ripples, shells in knots, wrack that hangs in the corner."""
    r = np.random.default_rng(17); y0 = -1.985; wr = []
    for sg, z0, z1 in ((-1, -17.0, 32.6), (1, -17.0, 32.6)):
        x0 = sg * 8.8; ph = r.uniform(0, 6.28, 4); nz = round((z1 - z0) / .42); P, N, U, I = [], [], [], []; F = (0, .22, .45, .7, 1.0)
        def h(z, f):
            wide = 1.05 + .30 * math.sin(z * .37 + ph[0]) + .18 * math.sin(z * .93 + ph[1]); end = min(1, (z - z0) / 2.5, (z1 - z) / 2.5); end = max(end, 0) ** .6
            x = f * wide * (.25 + .75 * end); body = .17 * (1 - f) ** 1.6 * end; comb = .021 * math.sin(6.4 * z + 2.2 * f + .9 * math.sin(z * .8 + ph[2])) * (4 * f * (1 - f)) ** .6 * end; return x, body + comb + .004 - .02 * (f == 1)
        for i in range(nz + 1):
            z = z0 + (z1 - z0) * i / nz
            for f in F:
                x, y = h(z, f); e = .02; dz = (h(z + e, f)[1] - h(z - e, f)[1]) / (2 * e); a, b = h(z, min(f + .05, 1)), h(z, max(f - .05, 0)); dx = (a[1] - b[1]) / max(a[0] - b[0], 1e-3) if 0 < f < 1 else -.15
                X = x0 - sg * x; P.append((X, y0 + y, z)); N.append(unit((sg * dx, 1, -dz))); U.append((X / 3, -z / 3))
        k = len(F)
        for i in range(nz):
            for j in range(k - 1): q = i * k + j; I += [q, q + 1, q + k + 1, q, q + k + 1, q + k]
        P_ = np.array(P)
        if np.cross(P_[I[1]] - P_[I[0]], P_[I[2]] - P_[I[0]])[1] < 0: I = [v for q in range(0, len(I), 3) for v in (I[q], I[q + 2], I[q + 1])]
        for c in range(0, len(I), 6 * (k - 1) * 40): J = np.array(I[c:c + 6 * (k - 1) * 40]); lo = J.min(); hi = J.max() + 1; m.raw(P[lo:hi], N[lo:hi], U[lo:hi], list(J - lo), "silt")
        for a, b in D.segments(z0 + .3, z1 - .3, 6.0): m.weed((x0, a), (x0, b), (-sg, 0), y0, .34, 4)      # wrack hangs thick in the corner
        W.crusts_on(m, (x0, y0, z0 + .4), (x0, y0, z1 - .4), (-sg, 0, 0), 9, .1, .72, .34, 9, (.016, .040))
        for i, (at, top) in enumerate(((9.6, 0), (10.4, 1.0))): W.crusts_on(m, (sg * at, top - 1.0, -16), (sg * at, top - 1.0, 32.6), (-sg, 0, 0), 9 - 5 * i, .03, .5, .3, 10, (.016, .036))


def gate_sand(m):
    """What comes in through the leaf that stands open: a fan of sand over the sill, stones, wrack, broken timber."""
    at = K.fan(m, 1.0, 36.6, -1.985, 9.5, .34, 1.9); r = m.rng; st = []; wr = []
    for _ in range(46): a, f = -math.pi / 2 + r.normal(0, .5), r.uniform(.2, 1.05); x, y, z = at(a, min(f, .99)); st.append((x, max(y, -1.985), z, .05 + .24 * r.random() ** 3))
    for _ in range(150): a = -math.pi / 2 + r.uniform(-1.1, 1.1); f = .80 + .05 * math.sin(5 * a) + r.normal(0, .02); x, y, z = at(a, f); wr.append(((x, y + .03, z), (r.normal(0, .4), 1, r.normal(0, .4)), r.uniform(.3, 1)))
    W.cobbles(m, st); W.tress(m, wr, (.16, .46), (.04, .09), 2)
    for x, z, yaw, l, w in ((-1.6, 33.6, 28, 3.1, .13), (3.4, 31.0, -52, 2.2, .11), (.6, 30.2, 8, 1.3, .15), (4.8, 34.6, 74, 1.7, .12)): lean(m, x, -1.93, z, yaw, 0, r.uniform(1, 4)); [m.box((-l / 2, 0, -w), (l / 2, .13, w), .02, "rubber", skip="")]; m.pop()


def trench(m):
    """The ditch between its kerbs: cables on brackets along one wall, a drain pipe along the other, and what the ebb left lying."""
    r = m.rng
    with W.On(m, -24, "W") as o:
        for a, b in ((-39.6, -9.2),):
            us = sorted((o.u(a), o.u(b))); n = int((us[1] - us[0]) / 2.6)
            for i in range(n + 1): u = us[0] + (us[1] - us[0]) * i / n; m.box((u - .03, -.66, -.145), (u + .03, -.12, 0), 0, "steel", skip="s"); m.box((u - .07, -.70, -.02), (u + .07, -.08, .01), 0, "iron", skip="s", near=True)
            for k in range(5): q = r.uniform(.028, .045); m.tube([(u, -.18 - .105 * k + (r.uniform(-.03, .0) if i % 2 else 0), -.085 + r.uniform(-.01, .01)) for i, u in enumerate(np.linspace(*us, 2 * n + 1))], q, 5, "cable")
            m.tube([(us[0] - .1, -.60, -.09), (us[0] - .5, -.72, -.16), (us[0] - 1.3, -.76, -.5), (us[0] - 2.2, -.76, -.3)], .036, 6, "cable")
    with W.On(m, -27, "E") as o:
        for a, b in ((-44.6, -37.2), (-30.8, -21.2)):
            us = sorted((o.u(a), o.u(b))); m.tube([(us[0], -.60, -.07), (sum(us) / 2, -.60, -.07), (us[1], -.60, -.07)], .062, 8, "steel"); [m.lathe((u, -.60, -.07), "x", [(-.05, 0), (-.05, .08), (.05, .08), (.05, 0)], 10, "steel") for u in np.linspace(us[0] + .02, us[1] - .02, 5)]
            for u in np.linspace(us[0] + .8, us[1] - .8, 3): m.box((u - .1, -.72, -.14), (u + .1, -.48, .01), .02, "iron", skip="s")
    st = []; wr = []
    for z0 in (-41.5, -36.0, -31.5, -27.5, -22.0, -15.0, -11.0):
        x0 = r.choice((-26.2, -24.9)); st += [(x0 + r.normal(0, .35), -.80, z0 + r.normal(0, .9), .05 + .22 * r.random() ** 2.5) for _ in range(9)]
        a = r.uniform(0, 3); wr += [((np.clip(x0 + .5 * math.sin(a + 5 * k / 60) + r.normal(0, .08), -26.8, -24.2), -.76, z0 + 1.6 * (k / 60 - .5) + r.normal(0, .05)), (r.normal(0, .4), 1, r.normal(0, .4)), r.uniform(.3, 1)) for k in range(0, 60, 2)]
    W.cobbles(m, st); W.tress(m, wr, (.18, .5), (.045, .10), 2)
    for x, z, yaw, l in ((-25.0, -43.2, 80, 2.6), (-26.0, -29.0, 100, 1.9), (-25.4, -20.2, 62, 1.5)): lean(m, x, -.77, z, yaw, 0, 2); m.box((-l / 2, 0, -.11), (l / 2, .07, .11), .01, "steel", skip=""); m.pop()


def by_way(s, at, far=11):
    """Is it near one of the three ways? What lies further off gets no sand of its own: nobody comes close enough to miss it."""
    c = np.array([at[0], at[2]], float); out = 1e9
    for _, _, w in s.routes:
        for p, q in zip(w, w[1:]): a, b = np.array(p[:2], float), np.array(q[:2], float); out = min(out, np.linalg.norm(c - (a + (b - a) * np.clip((c - a) @ (b - a) / max((b - a) @ (b - a), 1e-9), 0, 1))))
    return out < far


def extras(s, m):
    inside = lambda q: q["at"][0] < -48 and -36 < q["at"][2] < 12 or abs(q["at"][0]) < 5.6 and -29 < q["at"][2] < 24
    settle(m, SimpleNamespace(props=[q for q in s.props if not inside(q) and by_way(s, q["at"])]), "sand"); shelters(m, s); pipe_piles(m, s); side_pieces(m, s)
    upturned(m, 46, 42, 6, 5); dock_floor(m); K.altar(m, STEPS); barge(m, s); K.runway(m); stowage(m, s); gate_sand(m); trench(m); tide_foot(m)
    for sg in (-1, 1): K.brink(m, sg * 12, -sg, -19.9, 35.9)
    K.moulds(m, -35.7, -62.8, -49.2); K.watch_wall(m)
    K.bending_slab(m, -58, -28); K.pump_wall(m, -63.8, -19.4, -4.6, (-17.7, -15.9)); K.rigging(m, -63.8, -3.2, 11.4, (8.4, 10.6)); K.loft(m, -62.6, -50.8, -.6, 7.6); K.fallen_deck(m, 8, 20, 6.7)
    PC.lying(m, [(-7.7, 26.6), (-7.2, 24.4), (-7.5, 22.0), (-6.7, 19.8), (-6.9, 17.6), (-6.2, 16.0), (-6.9, 15.1), (-7.5, 15.9)], y=-2.0)      # what held her stem, let go
    # repair bays: frames, pipes, a chain hoist, floor grates
    for a, b in zip(BAYS, BAYS[1:]):
        D.portal(m, "z", -56, .8, a + .3, b - .3, 8, .8, 1.5); zc = (a + b) / 2
        for k, y in enumerate((3.3, 3.45, 3.6)): D.conduit(m, [(-63.7 + .06, y, a + .4), (-63.7 + .06, y, b - .4)], .055 if not k else .04)
        D.junction(m, -63.7, 1.5, zc - 2.6, -90); D.junction(m, -50.5, 1.5, a + .3, 180, .7, .9); D.conduit(m, [(-50.5, 1.95, a + .36), (-50.5, 7.9, a + .36)], .03)
        bar(m, (-50.6, 7.55, a + .9), (-50.4, 7.9, b - .9)); bar(m, (-50.65, 7.5, a + .9), (-50.35, 7.55, b - .9))      # hoist beam
        z = zc + 3.5; m.box((-50.8, 6.95, z - .3), (-50.2, 7.5, z + .3), .1, "steel", skip="")
        for e in (-.05, .05): m.tube([(-50.5 + e, 7, z), (-50.5 + e, 4.3, z)], .016, 4, "steel")
        m.box((-50.62, 4.0, z - .09), (-50.38, 4.35, z + .09), .05, "steel", skip=""); m.tube([(-50.5, 4.02, z), (-50.5, 3.85, z), (-50.4, 3.72, z), (-50.5, 3.62, z), (-50.6, 3.7, z)], .03, 6, "steel")
        z0, z1 = a + 2.2, b - 2.2                              # a drain across the mouth of each bay
        grate(m, -49.15, z0, z1)
    for w in s.walls:
        if w["name"] in ("bay_wall", "bay_back"): D.pilasters(m, w, 8, start=4)
    for x, z in ((-64.3, -34), (-64.3, 10)): D.conduit(m, [(x - .08, 7.8, z), (x - .08, .25, z), (x - .08, .02, z)], .065, 3)
    # what lies on the lifting pads: cradles for hull pieces
    for x, z in ((-57, 5),):
        for d in (-1.5, 1.5): m.box((x + d - .12, 1.0, z - 1.4), (x + d + .12, 1.22, z + 1.4), .03, "steel")
    # pipes and boxes on the dock walls and the cabin
    for sg in (-1, 1):
        for a, b in ((-29.5, -13.7), (-10.3, 20.3), (23.7, 35.5)):
            for k, y in enumerate((2.62, 2.76)): D.conduit(m, [(sg * (16.12 + .06), y, a), (sg * (16.12 + .06), y, b)], .05 if not k else .035)
        for z in (-26, 2, 31): D.junction(m, sg * 16.0, 1.4, z, 90 if sg < 0 else -90, .6, .8)
        D.conduit(m, [(sg * 3.6, 5.6, -29.06), (sg * 4.4, 5.6, -29.06)], .03, .5)
    m.box((-3.4, 5.35, -21.95), (-.6, 5.75, -21.75), .04, "steel", skip="")                      # the shutter over the cabin's port, rolled up
    m.tube([(3.6, 6.3, -27.6), (3.6, 11.4, -27.6)], .06, 8, "steel"); m.tube([(3.6, 10.2, -28.5), (3.6, 10.2, -26.7)], .03, 6, "steel"); m.tube([(3.6, 11, -28.1), (3.6, 11, -27.1)], .025, 6, "steel")
    m.box((-3, 6.3, -27.6), (-1, 7.0, -26), .12, "steel")
    D.conduit(m, [(-4.74, 5.3, -28.4), (-4.74, 5.3, -22.6)], .035); D.junction(m, 4.8, 4.6, -26.2, 90, .8, 1.1); D.junction(m, 4.8, 4.6, -25, 90, .5, .8)
    # the lamps' arms
    for q in s.solids:
        if q["name"] != "lamp_post": continue
        x, z = (q["lo"][0] + q["hi"][0]) / 2, (q["lo"][2] + q["hi"][2]) / 2; l = min((l for l in s.lamps if l["mount"] == "none"), key=lambda l: abs(l["at"][0] - x) + abs(l["at"][2] - z))["at"]; d = 1 if l[0] > x else -1
        m.tube([(x, 5.2, z), (x + d * .5, 5.32, z), (l[0] - d * .3, 5.28, z)], .035, 6, "steel"); m.box((l[0] - .42, 5.18, z - .11), (l[0] + .42, 5.32, z + .11), .04, "steel", skip=""); m.box((l[0] - .34, 5.155, z - .07), (l[0] + .34, 5.19, z + .07), .01, "lamp", skip="t")
    # sand that the ebb leaves along the foot of the dock's steps
    g = np.random.default_rng(47)
    for sg in (-1, 1):
        z = -17.0
        while z < 32: l = g.uniform(1.6, 3.6); m.heap(sg * g.uniform(8.45, 8.7), z + l, g.uniform(.5, .95), l, g.uniform(.10, .22), -2, "drift", g.uniform(-3, 3)); z += l * g.uniform(1.7, 2.6)
    # tracks: the Gantry's two great ruts, the Bulwark's loop, the Drovers' ways
    for d in (-5.0, 5.0): rut(m, [(84, -49.5), (84.3, -30), (83.8, -8), (84.2, 12), (83.9, 32), (84, 49.5)], 1.5, d, lip=.1)
    for d in (-6.6, 3.4): rut(m, [(82, 20), (79, 8), (80.5, -6), (84, -17)], 1.3, d, lip=.07)
    for d in (-1.05, 1.05):
        rut(m, [(39.5, 7), (42.1, 1.5), (42.1, -6.5), (41.1, -10), (41.1, -24), (41.6, -30), (43.5, -37), (43.5, -46)], .5, d, lip=.03); rut(m, [(62, 8), (54, 10.5), (44, 9.4), (36, 5.5), (29.5, 9), (24, 11.6)], .5, d, lip=.03)
    for d in (-.6, .6):
        rut(m, [(-44, -30), (-44.4, -12), (-41, 0), (-42, 17), (-38, 32), (-40, 46)], .32, d, lip=.025); rut(m, [(1, 49.5), (1.2, 47.4)], .32, d, lip=.03); rut(m, [(53, 46), (53, 38), (57, 26), (55.5, 2), (56.5, -20), (53, -29), (53, -46)], .36, d, lip=.04)
    grate(m, 36.4, -40, .2); grate(m, 36.4, 9.2, 42); turntable(m, 40.6, 4.7, 4.0)
    for x, z, rx, rz, h, a in ((30, -10, 5, 3, .06, 20), (44, -24, 4, 6, .07, 0), (24, 20, 5, 3.4, .06, -15), (43, 28, 6, 3, .07, 10), (20.5, -10, 2, 6, .07, 0), (36, 37, 5, 2.4, .06, 0), (-38, 3, 4, 3, .05, 0), (-44, -20, 3, 5, .06, 0), (-22, 28, 3, 4, .06, 20)): m.heap(x, z, rx, rz, h, 0, "silt", a, 20)
    # hollows that hold water, silt drifts, rubble
    for x, z, rx, rz, a in ((-37, 10.5, 1.7, 1.0, 20), (-43, 30, 2.2, 1.2, 70), (-20, 1, 1.0, 2.4, 0), (-33, -26, 1.2, 2.2, 10), (24, -31, 2.6, 1.2, 15), (36, 2.5, 1.6, 1.0, 40), (29, 27, 1.6, 2.4, 0), (44, 34, 2.2, 1.2, 0), (56, -8, 1.8, 3.2, 10), (53, 34, 2.4, 1.3, 40), (73, -9, 2.4, 1.5, 30), (96, 8, 2.8, 1.8, 60), (70, 9, 1.7, 2.6, 0), (84, 16, 1.8, 3, 0), (12, -40, 2.6, 1.2, 0)): puddle(m, x, z, rx, rz, a)
    for x, z, rx, rz, a in ((-4.8, 27.4, 1.4, .9, 0), (1.2, 26.0, 1.6, .8, 10), (8.25, 6, .3, 2.6, 0), (6.4, 33, 1.6, .9, 0), (-8.25, -6, .3, 2.0, 0)): puddle(m, x, z, rx, rz, a, -1.985)
    for x, z, rx, rz, h, a, y in ((-17.2, -24, 1.0, 5, .2, 0, 0), (-17.2, 12, 1.1, 5, .18, 0, 0), (17.3, 2, 1.2, 6, .2, 0, 0), (17.2, 31, 1.1, 4, .18, 0, 0), (0, -31.2, 9, 1.2, .2, 0, 0), (-65.2, -12, 1.2, 14, .2, 0, 0), (-56, 13.4, 7, 1.3, .2, 0, 0), (-62.4, -34.6, 2, 1.2, .16, 0, 0),
                                (-62.6, 1, 1.2, 3, .14, 0, 0), (-58, -18.6, 4, 1.2, .12, 0, 0), (-49, -34, 2.2, 1.4, .14, 30, 0), (-34, 20, 7, 1.3, .16, 4, 0), (-46.2, 28, 1.0, 5, .14, 0, 0), (-28, 40, 9, 2.4, .2, 0, 0), (-60, 30, 4, 2.2, .18, 20, 0), (-34, -45, 5, 2, .2, 0, 0),
                                (30, 41.6, 8, 1.6, .2, 0, 0), (48.8, -30, 1.4, 5, .2, 0, 0), (50.5, 14, 1.4, 7, .2, 0, 0), (28, -41, 9, 1.6, .2, 0, 0), (66, 0, 2, 9, .2, 0, 0), (103, 6, 2, 8, .2, 0, 0), (70, -23, 6, 1.6, .2, 0, 0), (97, 23, 6, 1.6, .2, 0, 0), (60, -36, 6, 3, .2, 20, 0), (95, -33, 7, 2.4, .2, -10, 0), (74, 33, 5, 2.2, .2, 10, 0),
                                (-10.7, 34.7, 1.1, 1.1, .2, 0, -2), (9.4, 34.9, 2.4, 1.3, .22, 0, -2), (5.6, 39.6, 1.0, 2.0, .01, 0, 0), (0, -17.0, 6, 1.0, .16, 0, -2), (-3.4, 6, 1.6, 5, .1, 0, -2), (3.2, 17, 1.8, 4, .1, 0, -2), (8.0, 21, .8, 6, .12, 0, -2), (-8.1, 9, .7, 7, .12, 0, -2),
                                (-25.5, -30, 1.2, 3, .1, 0, -.8), (-25.5, -13, 1.2, 3, .1, 0, -.8), (-13.2, 26, .7, 3, .06, 0, 3), (13.2, -22, .8, 3, .06, 0, 3), (8.4, -28.6, 2.4, 1, .08, 0, 3), (-9, -21.4, 2.4, .9, .07, 0, 3)): (by_way(s, (x, 0, z), 13) or -40 < x < -20 and z > 10 or x > 60) and m.heap(x, z, rx, rz, h, y, "silt", a, 10, 2)
    for x, z, r, n, y in ((-30, 21, 3, 30, 0), (-46, 24, 2.5, 26, 0), (2, 12, 4, 40, 0), (0, 7.4, 3, 24, 0), (6, 34, 3, 26, -2), (-9.4, 30, 1.8, 14, -2), (-57, 5, 5, 24, 0), (-54, -9, 3, 18, 0), (18.4, 26, 2, 14, 0), (31, -28, 3, 16, 0), (46, 26, 3, 16, 0), (65, 5, 2.4, 14, 0), (99, 21, 3, 14, 0)): m.rubble(x, z, r, int(n * .10), y)
    for x, z, y in ((-57.4, -8.4, 0), (-32, 15.9, 0), (1.4, 10.2, 0), (-24.5, 20.3, 0)):       # sheets that lie about, walked over
        m.push(x, y + .012, z, m.rng.uniform(0, 90)); m.box((-.8, 0, -.5), (.8, .03, .5), .008, "steel", near=True); m.pop()
    W.by_the_way(m, [*s.routes, ("", "", [(-8, -16), (-8, 32)]), ("", "", [(8, -16), (8, 32)])], 4.0, .03, 2200)
    small, m.worn = [w for w in m.worn if max(np.subtract(w[2][1], w[2][0])) < 2.05], [w for w in m.worn if max(np.subtract(w[2][1], w[2][0])) >= 2.05]
    m.wear = 0                                               # what is small gets a plain chamfer: its worn edge would cost more than it shows
    for at, _, (lo, hi, c, base, style, gone, near) in small: m.stack.append(at); m.box(lo, hi, c if max(np.subtract(hi, lo)) > .9 and by_way(s, at[0] @ ((np.asarray(lo) + hi) / 2) + at[1], 7) else 0, "concrete", base, style, "".join(k for k, v in dict(w=(0, 0), e=(0, 1), b=(1, 0), t=(1, 1), n=(2, 0), s=(2, 1)).items() if v in gone), near); m.stack.pop()
    m.wear = 1.0

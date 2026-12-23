"""Settling Ponds: nine basins sunk between walkways, a forest of sluice gates, two bridges that once scraped the sludge, a
filter hall with half its roof along one side and a control hut with the hatch along the other. Ground -2 m."""
import math
import numpy as np
from place import Site
import dress as D
from causeway import W, E, N, S, big_roof, cast_tower, cowl, flange, bend, litter, loft, octagon, rail, road, stairs
from pieces import bars, drifts, links, ragged, shelter, stand, wall
from pumphouse import tank
import works as K

COL = dict(a=(-42, -20), b=(-14, 8), c=(14, 36)); ROW = {1: (-42, -18), 2: (-12, 12), 3: (18, 42)}
DEEP = dict(a1=1.2, b1=1.6, c1=2.0, a2=1.6, b2=2.0, c2=1.2, a3=2.0, b3=1.6, c3=1.6)


SILOS = ((-64.6, -27.4, 6.6), (-64.6, -22.7, 6.6), (-64.6, 27.6, 5.6))          # on the filter hall's roof: x, z, height
def baffle(s, x, z, along, n, h, floor): s.at("baffle", "concrete", x, z, n if along == "x" else .6, .6 if along == "x" else n, h, floor)


def sluice(s, x, z, axis):
    """A gate over a drain: two piers with a head across, the blade down between them. The blade runs along `axis`."""
    for sg in (-1, 1): s.at("sluice_pier", "concrete", x + (sg * 1.4 if axis == "x" else 0), z + (sg * 1.4 if axis == "z" else 0), .9 if axis == "x" else 1.3, .9 if axis == "z" else 1.3, 4.6)
    w, d = (3.9, 1.3) if axis == "x" else (1.3, 3.9); s.at("sluice_head", "concrete", x, z, w, d, 1.1, 4.6, axis=axis); s.at("sluice_blade", "hull", x, z, 1.9 if axis == "x" else .3, 1.9 if axis == "z" else .3, 2.6, axis=axis)


def kiosk(s, x, z):
    """Four piers and a slab where the walkways cross."""
    for a in (-1, 1):
        for b in (-1, 1): s.at("walkway_post", "concrete", x + a * 2.5, z + b * 2.5, .9, .9, 3.0)
    s.box("kiosk_roof", "roof", x - 3.3, x + 3.3, z - 3.3, z + 3.3, 3.0, 3.5)


def scraper(s, x0, x1, z, up=1):
    """A bridge on wheels across a basin, 3.6 m up, with steps at both ends."""
    s.box("walkway", "walk", x0 - 1.6, x1 + 1.6, z - 1.3, z + 1.3, 3.4, 3.6)
    for a, b in ((x0 - 1.6, x0), (x1, x1 + 1.6)): s.box("bogie", "hull", a, b, z - 2.4, z + 2.4, 0, 3.3)
    for sg in (-1, 1): rail(s, x0 - 1.6, x1 + 1.6, z + sg * 1.35 - .05, z + sg * 1.35 + .05, 3.6)
    for x, sg in ((x0 - .8, up), (x1 + .8, -up)): s.at("step", "concrete", x, z + sg * 3.4, 1.6, 2, 2.4); s.at("step", "concrete", x, z + sg * 5.2, 1.6, 1.6, 1.2)


def layout():
    s = Site("ponds", "Settling Ponds", -2, -70, 70, -50, 50, floor=-3.8)
    H = 8
    # --- The basins, the hopper in the middle one, the drains between them, the inlet at both ends ---
    s.cut(-5.4, -1.0, -2.2, 2.2, -3.2)
    for k, d in DEEP.items(): s.cut(*COL[k[0]], *ROW[int(k[1])], -d)
    s.cut(-4.8, -1.8, -50, -42, -1.6); s.cut(-4.8, -1.8, 42, 50, -1.6); s.ramp("ramp", -4.8, -1.8, -50, -42.6, 0, -1.6, "z", base=-2); s.ramp("ramp", -4.8, -1.8, 42.6, 50, -1.6, 0, "z", base=-2)
    for x0, x1, z0, z1 in ((-4.1, -2.5, -18, -12), (-4.1, -2.5, 12, 18), (-20, -14, 7, 8.6), (8, 14, -8.6, -7), (-31, -29.4, 12, 18), (24, 25.6, -18, -12), (24, 25.6, 12, 18), (-20, -14, 29, 30.6)): s.cut(x0, x1, z0, z1, -1.6, True)
    s.cut(-31, -29.4, -18, -12, -1.6, True)
    # a way in for wheels to every basin, and steps for feet in another corner
    for x0, x1, z0, z1, d, ax, up in ((-42, -38, -42, -36.8, 1.2, "z", 0), (4, 8, -42, -35.2, 1.6, "z", 0), (32, 36, -42, -33.6, 2.0, "z", 0), (-42, -38, 5.2, 12, 1.6, "z", 1), (-14, -10, -12, -3.6, 2.0, "z", 0), (30.8, 36, 8, 12, 1.2, "x", 1), (-42, -33.6, 38, 42, 2.0, "x", 0), (4, 8, 35.2, 42, 1.6, "z", 1), (14, 20.8, 38, 42, 1.6, "x", 0)):
        s.ramp("ramp", x0, x1, z0, z1, -d if up else 0, 0 if up else -d, ax, base=-d - .4)
    for x, z, d in ((-21, -19.2, 1.2), (-13, -19.2, 1.6), (15, -19.2, 2.0), (-21, -10.8, 1.6), (7, 10.8, 2.0), (15, -10.8, 1.2), (-21, 40.8, 2.0), (-13, 19.2, 1.6), (35, 19.2, 1.6), (-41, 19.2, 2.0)): s.at("step", "concrete", x, z, 2, 2.4, .8 if d < 1.9 else 1.0, -d)
    s.at("step", "concrete", -4.6, 1.2, 1.6, 2, .7, -3.2)
    s.surface(-70, 70, -50, 50, "silt"); s.surface(-47, 41, -50, 47, "floor"); s.surface(-70, -47, -34, 34, "floor"); s.surface(41, 57, -12, 20, "floor")
    # --- In the basins: baffles, pillars ---
    for x, z, a, n, h in ((-36.4, -28, "z", 8, 1.2), (-31, -33, "z", 14, 1.2), (-25.6, -27, "z", 10, 1.2)): baffle(s, x, z, a, n, h, -1.2)
    for x, z, a, n, h in ((-9, -31, "z", 10, 2.6), (-3.2, -29.6, "x", 4, 1.2), (1.4, -27, "z", 8, 2.6)): baffle(s, x, z, a, n, h, -1.6)
    # two of the nine were round tanks: a drive in the middle, an arm, a trough on pillars all the way round
    def clarifier(x, z, d, angles):
        K.drive(s, x, z, -d, 1.8); K.launder_ring(s, x, z, 8.6, .9, 1.5)
        for a in angles: s.at("basin_pillar", "concrete", x + 8.6 * math.cos(math.radians(a)), z + 8.6 * math.sin(math.radians(a)), 1.0, 1.0, .9 + d, -d)
    clarifier(25, -30, 2.0, (20, 80, 140, 200, 250, 308)); s.box("arm", "thin", 25, 16.4, -30.7, -29.3, 1.5, 3.0, draw=False)
    clarifier(-31, 0, 1.6, (10, 70, 130, 190, 250, 310)); s.box("arm", "thin", -31, -22.4, -.7, .7, 1.5, 3.0, draw=False)
    baffle(s, 24, -36, "x", 6, 1.2, -2.0)
    for x, z, a, n, h in ((-31, -5, "x", 10, 2.6), (-27, 5, "x", 8, 1.2), (-37, 2, "z", 4, 1.2)): baffle(s, x, z, a, n, h, -1.6)
    for x, z, a, n, h in ((-9.6, 6.6, "x", 4, 1.2), (3.6, -7, "x", 5, 1.2), (4.8, 5, "z", 4, 2.7), (-9.6, 1.4, "z", 3, 1.2)): baffle(s, x, z, a, n, h, -2.0)
    s.box("scraper_blade", "hull", -9.4, -6.2, -1.2, -.8, -2.0, -.8); s.box("scraper_blade", "hull", .2, 6.6, -1.2, -.8, -2.0, -.8)
    s.box("slab", "concrete", 14, 36, -1.4, 1.4, -.35, 0)
    for x in (20, 26, 31.6): s.at("basin_pillar", "concrete", x, 0, 1.4, 1.8, .85, -1.2)
    for x, z, a, n, h in ((20, -6, "x", 5, 1.2), (29, 5.6, "x", 5, 1.2)): baffle(s, x, z, a, n, h, -1.2)
    for x, z, a, n, h in ((-34, 27, "x", 9, 2.7), (-26, 34, "z", 7, 2.7), (-36, 33.4, "z", 3, 1.2)): baffle(s, x, z, a, n, h, -2.0)
    s.at("fallen_slab", "concrete", -30, 32.4, 5, 4, 1.0, -2.0)
    for x, z, a, n, h in ((-9, 28, "z", 8, 1.2), (-3.2, 31, "x", 5, 2.6), (2, 26.6, "z", 6, 1.2), (-8, 37.4, "x", 5, 1.2)): baffle(s, x, z, a, n, h, -1.6)
    for x, z in ((20, 24), (28, 24), (20, 34.4), (28, 36)): s.at("basin_pillar", "concrete", x, z, 1.1, 1.1, 2.6, -1.6)
    baffle(s, 31.6, 33, "z", 4, 1.2, -1.6)
    # --- On the walkways ---
    scraper(s, *COL["b"], -1); scraper(s, *COL["c"], 29.6)
    for x, z in ((-17, -15), (11, -15), (-17, 15), (11, 15)): kiosk(s, x, z)
    for x, z, a in ((-3.3, -12.7, "x"), (-3.3, 17.3, "x"), (-19.3, 7.8, "z"), (8.7, -7.8, "z"), (-30.2, -17.3, "x"), (-30.2, 12.7, "x"), (24.8, -12.7, "x"), (24.8, 17.3, "x"), (-14.7, 29.8, "z")): sluice(s, x, z, a)
    for x in (-6.1, -.5):
        for z in (-43, 43): s.at("sluice_pier", "concrete", x, z, 1.3, 1.3, 4.6)
    for z in (-43, 43): s.box("sluice_head", "concrete", -6.9, .3, z - .65, z + .65, 4.6, 5.7, axis="x")
    K.valve_pit(s, -18.9, 3.4, "z", 2.8, heads=2); K.wheel_row(s, -14.7, -6.4, "z", 3); K.valve_pit(s, 12.9, 3, "z", 2.6, heads=1); K.stoplogs(s, -15.4, 24.4, "z", 3.4, high=False); K.standpipes(s, 12.7, -4.6, "z", 2)
    stand(s, "hall_valve_block", -17, -29, 4); wall(s, "broken", 11.2, -28, "z", 2); stand(s, "prop_pump", 11.4, 26, 86); wall(s, "rib", -16.6, 38, "x", 2); stand(s, "prop_sinker_c", -24.8, -15.6, 84); stand(s, "prop_valve", 3.4, 16.3, 20); stand(s, "hall_duct_covers", 17.8, 14.4, 80); wall(s, "sunk", 30.6, -15.4, "z", 2); stand(s, "hall_drain_pump", -10.9, -16.0, 100); wall(s, "broken", -38, 15.4, "z", 2)
    # the dosing main: from the hoppers over the road and all the walkways into the filter hall
    for x in (-41.2, -24, -9.6, 3.4, 18, 33.2): K.trestle(s, x, -15, 4.2, "x", 2.5)
    K.trestle(s, 43.4, -15, 4.2, "x", 1.1)
    for z in (-23.6, -31.6): K.trestle(s, 43.4, z, 4.2, "z", 1.0, .6)
    # the bank side, and the side to the sea
    wall(s, "course", -30, -46.6); stand(s, "prop_pipe_straight", -16, -46, 6, sink=.1); stand(s, "prop_slab", 8.6, -46.4, 80); shelter(s, "torn", 20, -46.4, 5, 5); stand(s, "site_causeway_barrier", 32, -47, 4); shelter(s, "ribbed", -44, -46.6, 5, 5)
    stand(s, "prop_sinker_a", -28, 46, 12); wall(s, "sunk", -14, 46.4); stand(s, "prop_pipe_broken", 10, 45.4, 170); wall(s, "broken", 25, 46); shelter(s, "vault", -42.6, 46.6, 5, 5)
    # What high water carried in and low water left in the basins: a boat, a container, a buoy. And the arms of the scrapers, where they broke off
    stand(s, "prop_container_open", 27, -39.4, 6, -2.0, .12); stand(s, "prop_wreck_keel", -36.6, 21.4, 12, -2.0, .1); stand(s, "prop_channel_buoy", -35.4, -21.8, 30, -1.2, .1); stand(s, "prop_skiff", -9.6, -39.6, 160, -1.6, .1)
    stand(s, "site_ponds_scraper", -26, -8.8, 8, -1.6, .1); stand(s, "site_ponds_scraper", 30.6, -8, -22, -1.2, .08); stand(s, "prop_tyres", 5.4, -10, 30, -2.0); stand(s, "prop_barrel_b", 17.2, 20.6, 60, -1.6); stand(s, "prop_grille", 21.6, 19.2, 176, -1.6); stand(s, "prop_sluice_plate", -5.6, 22.6, 100, -1.6)
    for q in (("trace_waders", 3.0, 36.6, 200, -1.6), ("trace_ladder", -36.6, -39.6, 80, -1.2), ("trace_stakes", -1.8, 36, 86, -1.6), ("trace_stakes", -1.6, 24, 96, -1.6), ("prop_net_heap", 34, -21.4, 0, -2.0), ("prop_net_heap", -23.4, 24.6, 60, -2.0), ("trace_plate_arrow", -6.6, -47.2, 262), ("trace_plate_water", -.2, 46.8, 180), ("trace_plate_tally", -14.8, -12.6, 200), ("trace_meal", -18.6, -13.8, 100), ("prop_chain_pile", 11, -12.4, 0)): stand(s, *q, solid=False, drift=0)
    stand(s, "trace_tool_cart", 38.2, 32.6, 250, drift=0); stand(s, "trace_lamp_stand", 38.6, 28.0, 90, drift=0)
    # --- The filter hall: beds on both sides, the backwash gallery under the middle ---
    s.cut(-59.6, -57, -29, -23.8, -2.8); s.cut(-59.6, -55.4, -23.8, -9, -2.8, True); s.cut(-55.4, -42, -11, -9.4, -1.6, True); s.at("step", "concrete", -56.2, -10.2, 1.6, 1.6, .7, -2.8)
    stairs(s, -59.6, -57, -29, -24.8, 0, -2.8, "z"); rail(s, -59.7, -59.6, -29, -23.8); rail(s, -57, -56.9, -29, -23.8); rail(s, -59.6, -57, -23.8, -23.7)
    s.wall("hall_wall", -47, -47, -32, 32, H, [(-20, 4, 4), (4, 4, 4), (25, 2, 2.4)]); s.wall("hall_wall", -68, -68, -32, 32, H, [(9, 1.2, 2.2)])
    s.wall("hall_wall", -68, -47, -32, -32, H, [(-52, 2, 2.4)]); s.wall("hall_wall", -68, -47, 32, 32, H, [(-57.5, 2, 2.4)])
    s.wall("fire_wall", -67.7, -47.3, -6, -6, H, [(-55.4, 2, 2.4), (-66.6, 1.2, 2.2)], t=.6); s.wall("fire_wall", -67.7, -47.3, 16, 16, H, [(-62.6, 2, 2.4), (-48.6, 1.2, 2.2)], t=.6)
    [s.box("hall_roof", "roof", *a, H, H + .5) for a in ((-68.3, -46.7, -32.3, -20.8), (-68.3, -46.7, -17.4, -5.2), (-68.3, -59.2, -20.8, -17.4), (-55.6, -46.7, -20.8, -17.4))];  s.box("hall_roof", "roof", -68.3, -46.7, 15.2, 32.3, H, H + .5)
    for x0, x1, z0, z1 in ((-65.6, -60.6, -30, -23), (-65.6, -60.6, -20.6, -13.6), (-65.6, -60.6, -3.6, 4), (-65.6, -60.6, 19, 28.6), (-54, -49, -29.4, -23.6), (-54, -49, -16, -9), (-54, -49, -4, 1), (-54, -49, 7.4, 14), (-54, -49, 18.4, 22.6)): s.box("filter_bed", "concrete", x0, x1, z0, z1, 0, 1.2)
    K.roof_down(s, -58, 8, 5, 4, 1.0, seed=3); K.roof_down(s, -59.4, 7.4, 2, 3, 2.1, seed=5); K.roof_down(s, -66, 12.6, 3, 2, 1.2, seed=8)
    K.monitor(s, -59.6, -55.2, -31, -22, H + .5); K.monitor(s, -59.6, -55.2, -16.2, -7.4, H + .5); K.monitor(s, -59.6, -55.2, 17.6, 30.6, H + .5)
    [s.at("hopper_body", "hull", x, z, 3.2, 3.2, 5.0, H + .5, draw=False) for x, z, _ in SILOS]
    K.rakes(s, "z", -68.3, -1, (-28, -20, -12, -4, 4, 14, 22, 29), H - 1.2); K.rakes(s, "x", -32.3, -1, (-64, -58), H - 1.2); K.rakes(s, "x", 32.3, 1, (-65, -52), H - 1.2)
    for z in (-1, 5.2, 10.8): s.box("portal_beam", "roof", -67.7, -47.3, z - .4, z + .4, H - 1, H, leg=(.7, .7), foot=2.6)
    I = dict(drift=0, sink=0); stand(s, "hall_valve_block", -57.4, -12.4, 0, **I); K.spare_valve(s, -56.8, 23.4, "z"); stand(s, "hall_drain_pump", -52, 29.4, 180, **I); wall(s, "rib", -50, 14.9, "x", 2)
    stand(s, "trace_tool_cart", -48.4, 25.2, 80, **I); stand(s, "trace_ladder", -56.8, 9.8, 60, .1, solid=False, **I); stand(s, "trace_lamp_stand", -48.6, 6.6, 220, **I); stand(s, "hall_oilskins", -63.0, -31.2, 0, **I); stand(s, "prop_barrel_a", -47.9, -30.6, 0, **I)
    # --- The control hut and the hatch, the silos ---
    s.wall("hut_wall", 44, 56, -8, -8, 3.8, [(47.2, 1.2, 2.2)], t=.6); s.wall("hut_wall", 44, 56, 4, 4, 3.8, [(53, 2, 2.4)], t=.6); s.wall("hut_wall", 44, 44, -7.7, 3.7, 3.8, [(-1, 2, 2.4)], t=.6); s.wall("hut_wall", 56, 56, -7.7, 3.7, 3.8, t=.6); s.wall("hut_wall", 50.2, 50.2, -7.7, 3.7, 3.8, [(1.8, 1.2, 2.2)], t=.5)
    s.box("hut_roof", "roof", 42.4, 57.6, -9.6, 5.6, 3.8, 4.5); s.box("hut_head", "concrete", 46.6, 53.4, -5.4, 1.4, 4.5, 7.6)
    s.at("console", "concrete", 46.8, -4.4, 3, 1, 1.2)
    s.box("court_wall", "concrete", 44, 44.6, 8.6, 17.4, 0, 2.5); s.box("court_wall", "concrete", 47.4, 56, 17.4, 18, 0, 2.5); s.box("court_wall", "concrete", 55.4, 56, 11, 17.4, 0, 2.5)
    K.hopper(s, 61.5, -36, 5, 3.4, 7.4, 19.5); K.hopper(s, 48.6, -37, 4.6, 3.4, 6.4, 15.8); K.thickener(s, 62.5, 39, 4.6, 4.2)
    # east: the dosing tanks that fed the silos, one still up, one rolled off its place; the rest of the yard
    shelter(s, "vault", 48, -21, 6, 5); shelter(s, "torn", 53, 29, 5, 5); wall(s, "course", 63.4, -22); stand(s, "prop_junction_box", 41.8, -28, 88); stand(s, "site_ponds_tank", 53, -28.8, 20, sink=.0); stand(s, "site_ponds_tank", 55.8, -29.8, 130, sink=.08); stand(s, "prop_pipe_bend", 50.4, -30.6, 60); stand(s, "site_ponds_tank", 65.6, -28.4, 250, sink=.08)
    stand(s, "hall_duct_covers", 41.6, 13.4, 86); wall(s, "broken", 43, 24.6, "z"); stand(s, "prop_sinker_b", 50.4, 40); wall(s, "sunk", 37.8, 12, "z", 2); stand(s, "prop_bollard", 38, -9, 90); wall(s, "rib", 56, -16)
    stand(s, "prop_slab", 51.6, 21.6, 14); stand(s, "prop_sluice_plate", 66.4, -14.6, 100); stand(s, "prop_boiler", 47.6, 46.4, 6, sink=.2); stand(s, "prop_ship_engine", 60.8, -46, 14, sink=.1); stand(s, "prop_pump", 57.6, 41.8, 100)
    for q in (("hall_test_desk", 45.0, .6, -90), ("hall_oilskins", 49.2, 3.2, 0)): stand(s, *q, **I)
    K.gauges(s, 45.4, -7.4)
    for q in (("trace_meal", 48.6, -3.2, 90), ("trace_plate_tally", 57.2, 3.0, 270), ("trace_waders", 52.0, 3.0, 20), ("trace_plate_arrow", 43.0, 7.4, 200), ("trace_stakes", 59.4, 20.6, 10), ("prop_chain_pile", 52.4, 13.4, 0)): stand(s, *q, solid=False, drift=0)
    road(s, [(26, -49.6), (39.6, -40), (39.8, 20), (42.6, 49.6)], seed=9, across=1, w=4.0, keep=.8, clear=[(14, 36, -42, 42)])

    # --- Loot, machines, the hatch ---
    s.loot("loot_case", -2.4, -1.5, -3.2, yaw=S, tier=3, label="hopper"); s.loot("loot_case", -1.9, 1.4, -3.2, yaw=N, tier=3, label="hopper"); s.loot("loot_case", -58.8, -9.6, -2.8, yaw=N, tier=3, label="backwash gallery"); s.loot("loot_cabinet", -59.3, -15, -2.8, yaw=E, tier=3, label="backwash gallery")
    s.loot("loot_crate", 17, -40.8, -2.0, yaw=S, tier=2, label="washed in"); s.loot("loot_case", -35, 25.8, -2.0, yaw=N, tier=2, label="washed in"); s.loot("loot_case", 33, 24.4, -1.6, yaw=W, tier=2, label="any"); s.loot("loot_case", -24.6, 3.6, -1.6, yaw=N, tier=2, label="any")
    s.loot("loot_cabinet", 49.6, -5.6, yaw=W, tier=2, label="optics"); s.loot("loot_case", 55, -6.8, yaw=S, tier=2, label="medicine"); s.loot("loot_cabinet", 55.4, -2.6, yaw=W, tier=2, label="medicine"); s.loot("loot_case", 51.4, -7, yaw=S, label="tools")
    s.loot("loot_case", -66.8, -22, yaw=E, label="tools"); s.loot("loot_cabinet", -67.4, 21, yaw=E, label="tools"); s.loot("loot_case", -48.2, 30.8, yaw=N, label="any"); s.loot("loot_crate", -66.6, -1, yaw=E, label="filter parts")
    s.loot("loot_case", 48, -21, label="any"); s.loot("loot_case", 53, 29, yaw=N, label="any"); s.loot("loot_case", -2, -.4, 3.6, yaw=N, label="any"); s.loot("loot_case", 26, 30.4, 3.6, yaw=N, label="any")
    s.thing("hatch_key", 46, -4.3, 1.2); s.thing("bandage", -42.6, 46.6, count=2); s.thing("bodkin_round", 54, 1.8, count=24); s.thing("stim", -57, -20, -2.8); s.thing("fog_pot", -63, 24, 1.2); s.thing("limpet_charge", 1.6, 4.6, -2.0); s.thing("decoy_bell", 21, 29.6, 3.6); s.thing("medicine", 52.4, -3)
    s.post("ponds drover", "Drover", -7.4, -14.6, yaw=E, route=[(6, -14.6), (11, -10), (12.4, 11), (11, 15), (-1, 14.4), (-17, 14.6), (-17.4, 1), (-17, -10)])
    s.post("ponds basin picker", "Picker", 5.4, -31, -1.6, yaw=S, route=[(5, -22), (-3, -23), (-6, -33)])
    s.post("ponds hall picker", "Picker", -57.4, 27, yaw=N, route=[(-58, 18), (-62.6, 17.4), (-62.4, 13.6), (-56, 12.4), (-56, 3), (-49.6, 3.8), (-56, 12.4)])
    s.post("ponds west picker", "Picker", -44.4, 9, yaw=N, route=[(-44.4, 38), (-36, 15.2), (-23.4, 15)])
    s.post("ponds lark 1", "Lark", 0, -28, 11, yaw=S); s.post("ponds lark 2", "Lark", 25, 6, 12, yaw=W)
    s.post("ponds locker", "Locker", 63.6, 24, yaw=N, route=[(60, 26.4), (67, 26)])
    s.exit("Hatch", "Ponds hatch", 50, 12)
    # --- Rooms, lamps ---
    s.room("Filter hall, north", -67.7, -47.3, -31.7, -6.3, 0, 8); s.room("Filter hall, south", -67.7, -47.3, 16.3, 31.7, 0, 8); s.room("Backwash gallery", -59.6, -55.4, -23.8, -9, -2.8, -.3); s.room("Control room", 44.3, 49.9, -7.7, 3.7, 0, 3.8); s.room("Hut store", 50.5, 55.7, -7.7, 3.7, 0, 3.8)
    for x, z in ((-57.5, -26.6), (-57.5, -13), (-57.5, 24)): s.lamp(x, 6.9, z, 14, 18)
    s.lamp(-64.6, 6.9, -18, 8, 13); s.lamp(-51, 6.9, -20, 8, 13); s.lamp(47, 3.64, -2, 8, 10); s.lamp(53, 3.64, -2, 7, 9); s.lamp(-57.5, -.42, -19, 8, 9); s.lamp(-57.5, -.42, -11.4, 7, 8); s.lamp(48, 2.8, -21, 3, 7); s.lamp(53, 2.8, 29, 3, 7); s.lamp(-44, 2.8, -46.6, 3, 7)
    for x, z in ((-17, -15), (11, -15), (-17, 15), (11, 15)): s.lamp(x, 2.88, z, 4, 8)
    for x, y, z, w in ((-46.53, 4.6, -17.2, E), (-46.53, 4.6, 6.8, E), (-46.53, 3.1, 26.8, E), (-50.2, 3.1, -32.47, N), (-55.8, 3.1, 32.47, S), (43.6, 3, 1, W), (54.8, 3, 4.4, S), (44.8, 2.1, 13, E), (-53.4, 3.1, -5.6, S), (-3.3, 3.8, -42.2, S)): s.lamp(x, y, z, 3, 8, down=False, mount="wall", yaw=w)

    # --- For check.py ---
    s.routes = [("open", "Quick and open", [(26, -49), (39.6, -40), (39.8, 0), (40, 20), (42.6, 49)]),
                ("covered", "Covered and slow", [(-46, -49), (-52, -36), (-52, -31), (-55.8, -14), (-55.4, -6), (-56, 2), (-57, 12.4), (-62.6, 14), (-62.6, 17.4), (-58, 19), (-58, 26), (-57.5, 33), (-43, 46), (-36, 49)]),
                ("low", "Low water only", [(-3.3, -49, -.2), (-3.3, -40, -1.6), (-5.6, -24, -1.6), (-3.3, -17, -1.6), (-3.3, -10, -2), (-3, 0, -3.2), (-3.3, 11, -2), (-3.3, 15, -1.6), (-4.6, 21, -1.6), (-5, 40, -1.6), (-3.3, 49, -.2)])]
    s.zones = [("Filter hall", -67.4, -47.6, -31.4, 31.4), ("Middle", -20, 14, -18, 18), ("North basins", -42, 36, -42, -18), ("South basins", -42, 36, 18, 42), ("East strip", 36.5, 69, -45, 45), ("Hut", 44.4, 55.6, -7.6, 3.6)]
    s.upper = [("Backwash gallery", -59.4, -55.6, -28.8, -9.2, -1.3), ("Middle basin", -13.8, 7.8, -11.8, 11.8, -.5), ("Bridge", -14, 8, -2, 0, 5.1)]; s.lanes = [(57.2, 69.2, -9, 24)]
    s.shot("walk", (-17.2, 1.8, 31), (-15.6, 2.6, 4), 70, 9); s.shot("basins", (12.4, 1.8, 21.6), (-12, .6, -8), 68, 9); s.shot("basin", (-11.8, -.3, 9.6), (3, .4, -5), 74, 9); s.shot("filter hall", (-56.8, 1.7, 14.2), (-59, 3.4, -4), 74, 9)
    s.shot("gallery", (-56.4, -1.2, -11.4), (-58.4, -1.4, -26), 74, 9); s.shot("hut", (39.6, 1.8, 21), (51, 2.6, 2), 64, 9); s.shot("bridge", (-13, 5.3, -1), (10, 3.6, -1.6), 70, 9); s.shot("over", (52, 38, 62), (-4, 0, 0), 55, 9)
    return s


# --- Looks ---------------------------------------------------------------------------------------------------------------
D.LOOKS["court_wall"] = D.block


@D.look("baffle")
def baffle_look(m, lo, hi, q):
    """A thin cast wall that made the water go round: a foot, pieces of 3 m, a steel lip for it to run over."""
    ax = 0 if hi[0] - lo[0] > hi[2] - lo[2] else 2; cr = 2 - ax; p, r = lo.copy(), hi.copy(); r[1] = lo[1] + .26; m.box(p, r, .06)
    top = np.array(hi); k = 0
    for a, b in D.segments(lo[ax], hi[ax], 3.0):
        k += 1; u = (abs(lo[0] * 3 + lo[2] * 7) * .37 + k * .61) % 1         # one length in three has given way: broken down, or out of line
        if u < .22:
            m.push(lo[0] if ax == 2 else (a + b) / 2, lo[1], (a + b) / 2 if ax == 2 else lo[2], 90 if ax == 2 else 0); w = (b - a) / 2; t = hi[cr] - lo[cr]; H = hi[1] - lo[1]; z0, z1 = ((.08, t - .08)); n = 7; f = H - .3 * H * np.sin(np.linspace(.2, 2.9, n + 1)) * m.rng.uniform(.7, 1.2, n + 1); ragged(m, -w, w, z0, z1, .24, f); bars(m, 0, f.min(), t / 2, 6, .45, w * .7); m.pop(); continue
        if u < .4: top[1] = hi[1] - .06
        p, r = lo.copy(), hi.copy(); p[ax], r[ax] = a, b; p[1] += .24; p[cr] += .08; r[cr] -= .08; m.box(p, r, .05, base=lo[1])
    p, r = lo.copy(), hi.copy(); p[1], r[1] = hi[1] - .22, hi[1] - .1; p[ax] += .1; r[ax] -= .1; p[cr] += .05; r[cr] -= .05; m.box(p, r, .015, "steel", skip=""); D.fringe(m, lo, hi, .4, 2.5)


@D.look("basin_pillar")
def basin_pillar(m, lo, hi, q):
    k = .28; o = lambda d: octagon(lo, hi, k, d); y = lo[1]; f = min(.35, (hi[1] - y) * .3)
    loft(m, [(o(0), y), (o(0), y + f), (o(-.12), y + f + .12), (o(-.12), hi[1] - .34), (o(0), hi[1] - .22), (o(0), hi[1] - .04), (o(-.04), hi[1])], y, "block"); D.fringe(m, lo, hi, .4)


@D.look("sluice_pier")
def sluice_pier(m, lo, hi, q):
    m.box(lo, hi, .16, style="wall", skip="bt"); D.fringe(m, lo, hi, .5)


@D.look("sluice_head")
def sluice_head(m, lo, hi, q):
    """The head with its gearbox and the screw that lifts the blade."""
    ax = q["axis"]; i = 0 if ax == "x" else 2; c = (lo + hi) / 2; u0, u1 = lo[i] - .12, hi[i] + .12; a, b = lo[2 - i] - .12, hi[2 - i] + .12
    m.prism([(u0 + .3, lo[1]), (u1 - .3, lo[1]), (u1, lo[1] + .3), (u1, hi[1] - .2), (u1 - .2, hi[1]), (u0 + .2, hi[1]), (u0, hi[1] - .2), (u0, lo[1] + .3)], "z" if ax == "x" else "x", a, b, style="clean")
    m.box((c[0] - .42, hi[1] - .01, c[2] - .42), (c[0] + .42, hi[1] + .7, c[2] + .42), .16, "steel"); m.lathe((c[0], 0, c[2]), "y", [(hi[1] + .7, .16), (hi[1] + .8, .16), (hi[1] + .8, .055), (hi[1] + 2.3, .055), (hi[1] + 2.3, 0)], 10)
    m.push(*((c[0], hi[1] + .36, c[2])), 0 if ax == "x" else 90); m.lathe((0, 0, .42), "z", [(0, 0), (0, .2), (.3, .2), (.36, .14), (.36, 0)], 12); m.pop()
    m.lathe((c[0], 0, c[2]), "y", [(2.6, .055), (lo[1], .055)], 8) if hi[i] - lo[i] < 5 else None


@D.look("sluice_blade")
def sluice_blade(m, lo, hi, q):
    ax = q["axis"]; i = 0 if ax == "x" else 2; c = (lo + hi) / 2; p, r = lo.copy(), hi.copy(); p[2 - i], r[2 - i] = c[2 - i] - .06, c[2 - i] + .06; m.box(p, r, .02, "hull", base=-3)
    for y in (.25, .85, 1.45, 2.05, 2.5): p, r = lo.copy(), hi.copy(); p[1], r[1] = y - .08, y + .08; m.box(p, r, .03, "hull", base=-3, skip="")
    for u in (.18, .5, .82): p, r = lo.copy(), hi.copy(); w = lo[i] + (hi[i] - lo[i]) * u; p[i], r[i] = w - .05, w + .05; p[2 - i] += .04; r[2 - i] -= .04; m.box(p, r, .02, "hull", base=-3)


@D.look("kiosk_roof", "hut_roof")
def kiosk_roof(m, lo, hi, q): big_roof(m, lo, hi, .42)


@D.look("hut_head")
def hut_head(m, lo, hi, q):
    """The sealed drum on the hut: from here the ponds were watched, without a window."""
    cast_tower(m, lo, hi, 1.7, 3, base=0, head=(.4, 1.2, .35), style="clean"); c = (lo + hi) / 2
    for k in range(8):
        P = octagon(lo, hi, 1.7, .01); a, b = np.array(P[k]), np.array(P[(k + 1) % 8]); t = (b - a) / np.linalg.norm(b - a); mid = (a + b) / 2; f = np.array([t[1], -t[0]]); f = f if f @ (mid - (c[0], c[2])) > 0 else -f; w = np.linalg.norm(b - a) / 2 - .35
        m.face([((mid - t * w)[0], lo[1] + .85, (mid - t * w)[1]), ((mid + t * w)[0], lo[1] + .85, (mid + t * w)[1]), ((mid + t * w)[0], lo[1] + 1.1, (mid + t * w)[1]), ((mid - t * w)[0], lo[1] + 1.1, (mid - t * w)[1])], (f[0], 0, f[1]), "seal")
    m.tube([(c[0], hi[1] - .1, c[2]), (c[0], hi[1] + 4.6, c[2])], .07, 8, "steel"); m.lathe((c[0], hi[1] + 3.2, c[2]), "y", [(-.05, .06), (-.05, .5), (.05, .5), (.05, .06)], 12)


@D.look("bogie")
def bogie(m, lo, hi, q):
    """The end of a scraper bridge: a cast steel frame on four wheels, a rail under it."""
    c = (lo + hi) / 2; m.push(c[0], 0, c[2]); w, L, H = (hi[0] - lo[0]) / 2, (hi[2] - lo[2]) / 2, hi[1]
    m.prism([(-L, .3), (L, .3), (L, 1.1), (L - .9, 2.0), (1.35, H), (-1.35, H), (-L + .9, 2.0), (-L, 1.1)], "x", -w + .12, w - .12, "hull", base=-3)
    m.prism([(-L + .5, .55), (L - .5, .55), (L - .5, 1.05), (L - 1.2, 1.75), (-L + 1.2, 1.75), (-L + .5, 1.05)], "x", -w, w, "hull", base=-3)
    for z in (-L + .55, L - .55):
        m.lathe((0, .42, z), "x", [(-w, 0), (-w, .4), (-w + .1, .42), (w - .1, .42), (w, .4), (w, 0)], 16)
    m.box((-w + .3, -.01, -L), (w - .3, .3, L), .04, "seal"); m.box((-.5, 2.1, -.5), (.5, 2.9, .5), .06, "steel") ; m.box((-w - .02, 2.2, -.7), (w + .02, 2.9, .7), .08, "steel", skip="")
    m.pop(); D.fringe(m, lo, hi, .3, 2)


@D.look("scraper_blade")
def scraper_blade(m, lo, hi, q):
    z = (lo[2] + hi[2]) / 2; m.prism([(z - .2, lo[1]), (z + .2, lo[1]), (z + .06, lo[1] + .5), (z + .2, hi[1]), (z, hi[1]), (z - .12, lo[1] + .5)], "x", lo[0], hi[0], "hull", base=lo[1] - 3)
    for x in (lo[0] + .5, hi[0] - .5): m.tube([(x, hi[1] - .5, z), (x, 3.35, z)], .07, 8, "steel"); m.tube([(x, hi[1] - .1, z + .05), (x + .8, 3.35, z)], .04, 6, "steel")
    D.fringe(m, lo, hi, .3)


@D.look("filter_bed")
def filter_bed(m, lo, hi, q):
    """A filter bed: cast walls in bays, sand to the brim, steel gutters across it with toothed lips, a header along one side."""
    t = .36; g = m.rng; m.box(lo, (hi[0], lo[1] + .24, hi[2]), .06); p, r = lo + (.07, .2, .07), hi - (.07, .16, .07); m.box(p, r, .02, base=lo[1], skip="bt"); L = hi[2] - lo[2]; W = hi[0] - lo[0]
    for a, b in (((lo[0], lo[2]), (hi[0], lo[2] + t)), ((lo[0], hi[2] - t), (hi[0], hi[2])), ((lo[0], lo[2] + t), (lo[0] + t, hi[2] - t)), ((hi[0] - t, lo[2] + t), (hi[0], hi[2] - t))): m.box((a[0], hi[1] - .24, a[1]), (b[0], hi[1], b[1]), .05, style="clean", skip="")
    for z in np.linspace(lo[2] + .16, hi[2] - .16, max(2, round(L / 1.7)) + 1): m.box((lo[0], .2, z - .13), (hi[0], hi[1] - .2, z + .13), .04, base=0, skip="bt")
    for x in np.linspace(lo[0] + .16, hi[0] - .16, max(2, round(W / 1.7)) + 1): m.box((x - .13, .2, lo[2]), (x + .13, hi[1] - .2, hi[2]), .04, base=0, skip="bt")
    y = hi[1] - .17; x0, x1, z0, z1 = lo[0] + t, hi[0] - t, lo[2] + t, hi[2] - t; m.face([(x0, y, z0), (x1, y, z0), (x1, y, z1), (x0, y, z1)], (0, 1, 0), "sand"); n = max(2, round(L / 1.6)); lost = g.integers(n)
    for i in range(n):
        z = z0 + (z1 - z0) * (i + .5) / n
        if i == lost: m.push((x0 + x1) / 2, y - .02, z, 9); a, b = x0 - (x0 + x1) / 2 + .4, x1 - (x0 + x1) / 2 - .1; z = 0
        else: m.push(0, 0, 0); a, b = x0 + .3, x1
        yy = 0 if i == lost else y
        for sg in (-1, 1): m.box((a, yy - .05, z + sg * .17 - .012), (b, yy + .19, z + sg * .17 + .012), 0, "steel", skip=""); [m.box((u, yy + .19, z + sg * .17 - .012), (u + .3, yy + .23, z + sg * .17 + .012), 0, "steel", near=True) for u in np.arange(a + .05, b - .1, .6)]
        m.face([(a, yy + .05, z - .17), (b, yy + .05, z - .17), (b, yy + .05, z + .17), (a, yy + .05, z + .17)], (0, 1, 0), "seal"); m.pop()
    m.box((x0, y - .05, z0), (x0 + .3, y + .16, z1), .02, "steel"); m.face([(x0 + .04, y + .165, z0 + .05), (x0 + .26, y + .165, z0 + .05), (x0 + .26, y + .165, z1 - .05), (x0 + .04, y + .165, z1 - .05)], (0, 1, 0), "seal")
    for _ in range(3): m.heap(g.uniform(x0 + 1, x1 - .7), g.uniform(z0 + .7, z1 - .7), g.uniform(.5, .9), g.uniform(.4, .8), .1, y, "sand", g.uniform(0, 90), 12, 3)
    for _ in range(int(L * 1.6)): sd = g.choice([-1, 1]); K.hang(m, (hi[0] if sd > 0 else lo[0]) + sd * .012, hi[1] - .03, g.uniform(lo[2] + .2, hi[2] - .2), (sd, 0), g.uniform(.1, .35), g.uniform(.15, .6))
    D.fringe(m, lo, hi)

def extras(s, m):
    from pumphouse import console                             # its look is there
    H = 8; drifts(s, m); [K.roof_silo(s, m, x, z, H + .5, 1.75, h) for x, z, h in SILOS]
    # chains still hold the blade under the bridge; one hangs off the second bridge into the basin, with a hook on it
    links(m, [(-4.2, 3.4, -2.2), (-4.3, 1.2, -2.3), (-4.8, -1.75, -2.6), (-6.4, -1.86, -3.6), (-7.6, -1.86, -3.2)], .32, .034); links(m, [(22.6, 3.4, 28.2), (22.6, .4, 28.15), (22.7, -1.35, 28.1)], .32, .034); links(m, [(11.4, .3, -12.3), (12.6, .05, -11.6), (13.8, .06, -11.0), (14.3, -.5, -10.9), (14.5, -1.12, -10.6), (15.6, -1.12, -9.4)], .32, .034)
    for w in s.walls:
        if w["name"] == "hall_wall":
            out = (-1 if w["at"] in (-68, -32) else 1); K.crest(m, w, .2, .7, {-47: ((-9.4, -7.2), (12.4, 15.0), (21.2, 22.4)), -68: ((-3, .6), (7.6, 12)), -32: (), 32: ((-53, -50.6),)}[w["at"]])
            if w["at"] == -47: D.pilasters(m, w, 4.0, .14, 1.0, (out,), 2.0)
        if w["name"] == "hut_wall" and w["at"] != 50.2: D.pilasters(m, w, 4.0, .12, .8, (-1 if w["at"] in (44, -8) else 1,), 1.4)
    for z in (-28, -23, -17.4, -11.8, 20.4, 27): D.portal(m, "x", z, .8, -67.7, -47.3, H, .8, 1.5)
    works(s, m)
    for z, out in ((-5.2, 1), (15.2, -1)): D.broken_edge(m, -68.1, -46.9, H, H + .5, z, out, 1.6)
    # a kerb along the edge of every basin, a groove and the water's outlet
    for k, d in DEEP.items():
        (x0, x1), (z0, z1) = COL[k[0]], ROW[int(k[1])]
        for a, b, e, f in ((x0 - .45, x1 + .45, z0 - .45, z0 + .06), (x0 - .45, x1 + .45, z1 - .06, z1 + .45), (x0 - .45, x0 + .06, z0 + .06, z1 - .06), (x1 - .06, x1 + .45, z0 + .06, z1 - .06)):
            along = b - a > f - e
            for u, v in D.segments(a if along else e, b if along else f, 5.6): m.box((u, -.2, e) if along else (a, -.2, u), (v, .07, f) if along else (b, .07, v), .035, style="clean")
        # what settled: dark in the middle, silt along the walls
        cx, cz = (x0 + x1) / 2, (z0 + z1) / 2; r = np.random.default_rng(ord(k[0]) * 7 + int(k[1]))
        m.heap(cx + r.uniform(-1, 1), cz + r.uniform(-1, 1), 8.0, 8.6, .05, -d, "deep", r.uniform(0, 90), 26, 5)
        for _ in range(3): sd = r.integers(0, 4); p = r.uniform(-.7, .7); m.heap(*((cx + p * 9, z0 + .6) if sd == 0 else (cx + p * 9, z1 - .6) if sd == 1 else (x0 + .6, cz + p * 10) if sd == 2 else (x1 - .6, cz + p * 10)), *((3.4, 1.4) if sd < 2 else (1.4, 3.4)), .28, -d, "silt")
        for _ in range(3): m.rubble(cx + r.uniform(-9, 9), cz + r.uniform(-10, 10), 1.0, 5, -d)
        for x in (x0 + 5.5, x1 - 5.5):                         # overflow slots
            for z, sg in ((z0, 1), (z1, -1)): m.box((x - .6, -.62, min(z, z + sg * .03)), (x + .6, -.36, max(z, z + sg * .03)), .004, "seal", skip="")
    # pipes from the basins to the silos and along the hall
    m.tube(bend([(56.4, .9, -36.4), (53.2, .9, -36.6)], .1), .45, 14, "steel"); flange(m, (54.8, .9, -36.5), "x", .45)
    for y in (3.3, 3.45): D.conduit(m, [(-67.64, y, -31), (-67.64, y, -6.4)], .045); D.conduit(m, [(-67.64, y, -5.6), (-67.64, y, 15.6)], .045); D.conduit(m, [(-67.64, y, 16.4), (-67.64, y, 31)], .045)
    for z in (-26, -9, 12, 20): D.conduit(m, [(-46.6, 7.2, z), (-46.6, .25, z)], .08, 3)
    for x, y, z, yaw in ((-46.7, 1.5, -13, E), (-46.7, 1.5, 9.4, E), (-46.7, 1.5, 29, E), (-54.4, 1.5, -32.3, N), (-55, 1.5, 32.3, S), (-53.6, 1.5, -5.7, S), (-56.4, 1.5, 15.7, N), (43.7, 1.5, -4, W), (50.6, 1.5, 4.3, S), (49.95, 1.5, 0, W), (46.2, 1.5, 3.7, N), (53.6, 1.5, -7.7, S)): D.junction(m, x, y, z, yaw)
    cowl(m, -52, -26, H + .5, 1.2, 2.0); cowl(m, -52, -14, H + .5, 1.2, 2.0); cowl(m, -52, 24, H + .5, 1.2, 2.0)
    m.face([(-59.5, -2.785, -23.8), (-55.5, -2.785, -23.8), (-55.5, -2.785, -9.1), (-59.5, -2.785, -9.1)], (0, 1, 0), "deep")
    m.tube([(-55.7, -1.1, -23.7), (-55.7, -1.1, -11.4)], .22, 12, "steel")
    for z in (-20, -16.4, -12.8): m.box((-59.6, -.62, z - .25), (-55.4, -.29, z + .25), .06, style="clean", skip="twe"); flange(m, (-55.7, -1.1, z + 1.6), "z", .22, .1, 1.3, False)
    for x, z, rx, rz, h, a in ((-57, 9, 6, 5, .2, 0), (-48.6, -26, 1.2, 4, .18, 0), (-66.8, -11, 1, 3, .16, 0), (-44.8, -30, 1.8, 9, .2, 0), (-44.8, 22, 1.8, 8, .2, 0), (45, -14, 6, 3, .25, 0), (63, -10, 6, 8, .22, 0), (62, 12, 7, 8, .22, 0), (58, 32, 8, 5, .25, 0), (54, 46, 10, 3, .25, 0), (57, -46, 12, 3, .28, 0), (49, 20.6, 7, 1.6, .25, 0), (54.4, 15.6, 1.4, 2, .2, 0), (-60, -40, 9, 5, .3, 0), (-60, 41, 9, 6, .3, 0)): m.heap(x, z, rx, rz, h, 0, "silt", a)
    for x, z, rx, rz, a in ((63, 0, 6, 12, 0), (60, 46, 10, 4, 0), (-62, -46, 8, 4, 0), (-64, 46, 7, 4, 0), (66, -44, 5, 6, 0)): m.heap(x, z, rx, rz, .16, 0, "sand", a, 24, 5)
    m.rubble(-58, 6, 6, 44); m.rubble(-57, 12, 5, 16); m.rubble(-30, 32, 5, 24, -2.0)
    litter(s, m, 42, 69, -49, 49, 50); litter(s, m, -47, 41, -49, 49, 56); litter(s, m, -69, -47, -49, 49, 28)


def works(s, m):
    """What makes the ponds a waterworks: arms, bridges and pipes on the outside; beds, launders and backwash pipes in the hall."""
    H = 8; K.finish(s, m); K.launders(s, m)
    K.clarifier(m, 25, -30, 7.6, -2.0, 1.8, 180, 8.6); K.clarifier(m, -31, 0, 7.6, -1.6, 1.8, 0, 8.6)
    for (x0, x1), z in ((COL["b"], -1), (COL["c"], 29.6)):     # the scraper bridges hang in bows
        for sg in (-1, 1): K.bow(m, (x0 - 1.5, 3.62, z + sg * 1.46), (x1 + 1.5, 3.62, z + sg * 1.46), 3.7, 1.0, .13, 10)
        for u in (.3, .5, .7): x = x0 + (x1 - x0) * u; y = 3.62 + 1.0 + 2.7 * (1 - (2 * ((x - x0 + 1.5) / (x1 - x0 + 3)) - 1) ** 2) ** .8; K.bar(m, [(x, y, z - 1.46), (x, y, z + 1.46)], .12, .1)
        m.box(((x0 + x1) / 2 - 1.1, 2.75, z - .8), ((x0 + x1) / 2 + 1.1, 3.3, z + .8), .06, "hull", base=1, skip="")
    K.gauntry(m, [(-46.9, -15), (43.4, -15), (43.4, -37), (48.2, -37)], 5.0)
    for x, z in ((-17, -15), (11, -15), (-17, 15), (11, 15)):      # the crossings: valve floors, three spindles on each roof
        for k in (-1.7, 0, 1.7): K.headstock(m, x + k, 3.48, z + (1.6 if z > 0 else -1.75), 1.0 + .5 * m.rng.uniform(), .55, 0 if z < 0 else 180, .3, .9)
        m.box((x - 2.5, 2.62, z - 2.62), (x + 2.5, 2.98, z - 2.38), .03, "steel", skip="t"); m.box((x - 2.5, 2.62, z + 2.38), (x + 2.5, 2.98, z + 2.62), .03, "steel", skip="t")
        for a, b in ((-1, 1), (1, -1)): m.tube([(x + a * 2.5 - .15 * a, .02, z + b * 1.98), (x + a * 2.5 - .15 * a, 3.0, z + b * 1.98)], .06, 7, "steel")
    for a, b in (((-16.6, -11.4), (-16.6, 11.2)), ((-16.6, 19), (-16.6, 41)), ((-16.6, -41), (-16.6, -19)), ((10.6, -11.4), (10.6, 11.4)), ((10.6, 24), (10.6, 41)), ((-38, -13.2), (-21, -13.2)), ((-9, 13.4), (6, 13.4))): K.grating(m, a, b, .7)
    # the hall, outside: pipes on brackets, louvres, ladders, rain pipes
    w = {q["at"]: q for q in s.walls if q["name"] == "hall_wall"}
    K.panels(m, w[-47], (-28, -8.9, 12, 20, 29.8), 1, 4.4, 7.0, 2.6, ("louvre", "blind", "louvre", "blind", "louvre")); K.panels(m, w[-68], (-24, -16, -8, 0, 18, 25.6), -1, 3.4, 6.9, 4.4, ("louvre", "blind", "louvre", "blind", "louvre", "blind")); K.panels(m, w[-32], (-61, -52), -1, 3.4, 6.9, 3.6, "louvre"); K.panels(m, w[32], (-61.6, -57.5), 1, 3.6, 6.9, 2.4, "louvre")
    K.pipe_run(m, [(-46.3, 3.3, -31.4), (-46.3, 3.3, -23.4), (-46.3, 5.6, -23.4), (-46.3, 5.6, -17), (-46.3, 5.6, -15.4)], .2, (1, 0)); K.pipe_run(m, [(-46.3, 3.2, 18), (-46.3, 3.2, 23.2)], .2, (1, 0)); K.pipe_run(m, [(-46.3, 3.2, 27.2), (-46.3, 3.2, 31.8)], .2, (1, 0))
    for z, k in ((-32, 0), (-10.9, 1), (1.3, 0), (16, 1), (22.7, 0)): K.downpipe(m, -46.7, z + .02 + (.5 if z == -32 else 0), E, 6.9, broken=bool(k))
    for z in (-24, -8, 10, 26): K.downpipe(m, -68.3, z + .55, W, 6.9, broken=z == -8)
    K.ladder(m, -46.7, 3.1, 30.9, E, 5.2); K.ladder(m, -49, 3.1, -32.3, N, 5.2)
    # inside: the backwash main on both sides with a branch and a valve for every bed
    for z0, z1 in ((-31.6, -6.5), (16.5, 31.6)):
        for x, o in ((-67.2, 1), (-47.8, -1)):
            K.pipe_run(m, [(x, 4.9 if o < 0 else 2.9, z0), (x, 4.9 if o < 0 else 2.9, z1)], .3, (o, 0), 4.2)
    for x0, x1, z0, z1 in ((-65.6, -60.6, -30, -23), (-65.6, -60.6, -20.6, -13.6), (-65.6, -60.6, 19, 28.6)):
        z = (z0 + z1) / 2; m.tube(bend([(-67.2, 2.9, z), (-65.3, 2.9, z), (-65.3, .9, z)], .4, 4), .16, 12, "steel"); flange(m, (-65.3, 2.0, z), "y", .16, bolts=False); K.wheel(m, (-65.3, 2.35, z - .3), "z", .22); m.tube([(-65.3, 2.35, z), (-65.3, 2.35, z - .3)], .03, 5, "steel", True)
    fw = {q["at"]: q for q in s.walls if q["name"] == "fire_wall"}
    for at, sd, z in ((-6, 1, -5.7), (-6, -1, -6.3), (16, -1, 15.7), (16, 1, 16.3)):
        K.pipe_run(m, [(-67.6, 5.3, z + sd * .5), (-47.4, 5.3, z + sd * .5)], .32, (0, sd), 5.0); D.pilasters(m, fw[at], 5.0, .13, .9, (sd,), 3.0)
    K.louvre(m, -61, 6.6, -5.7, S, 2.6, 1.0); K.louvre(m, -52.4, 6.6, -5.7, S, 2.6, 1.0, .5); K.penstock(m, -59.4, .3, -5.7, S, 1.2, 1.2, 3.6)
    for (x, z) in ((48.6, -37), (61.5, -36)):
        r = 4.6 if x < 50 else 5.0
        K.louvre(m, x - r, 2.05, z, W, 1.6, .8); K.louvre(m, x, 2.05, z + r, S, 1.6, .8); K.pipe_run(m, [(x - 1.4, 2.75, z - r - .28), (x + 1.4, 2.75, z - r - .28)], .14, (0, -1), 1.4); K.penstock(m, x, .3, z - r, N, 1.1, 1.0, 2.2, head=False); D.junction(m, x + r, 1.5, z + .8, E, .7, .9)
    K.leak(m, -50.6, 7.95, 18.0, .0, .7, 1.4)
    for a in ((-59.2, -55.6, -20.8, 1), (-59.2, -55.6, -17.4, -1)): D.broken_edge(m, a[0], a[1], H, H + .5, a[2], a[3], .7)
    for a in ((-20.8, -17.4, -59.2, 1), (-20.8, -17.4, -55.6, -1)): D.broken_edge(m, a[0], a[1], H, H + .5, a[2], a[3], .6, axis="z")
    m.heap(-57.4, -19.2, 2.2, 1.7, .18, 0, "silt"); m.rubble(-57.4, -19.2, 1.9, 30, 0, (.12, .45)); K.hang(m, -57.4, 8.0, -20.1, (0, 1), .9, 1.7, False); K.hang(m, -56.2, 8.0, -18.0, (0, -1), .5, 1.2, False)
    # the hut: louvres, a ladder to its head, the walls of its court once carried a channel
    for x in (51.6,): K.louvre(m, x, 2.55, -8.3, N, 2.2, .8)
    K.louvre(m, 56.3, 2.5, -4.6, E, 2.6, .9); K.louvre(m, 56.3, 2.5, .6, E, 2.6, .9); K.louvre(m, 47.2, 2.6, 4.3, S, 1.8, .7); K.louvre(m, 43.7, 2.6, -5.6, W, 1.6, .7)
    K.goose(m, 55.4, 4.45, -7.2, 2.4, .28, 0, .5); K.goose(m, 54.2, 4.45, -7.2, 1.9, .28, 0, .5); K.ladder(m, 50, 4.6, 1.75, S, 2.4, False); K.stack(m, 44.6, 3.6, 4.45, .32, 3.6)
    for ax, at, a0, a1 in (("z", 44.3, 8.6, 17.4), ("x", 17.7, 47.4, 56), ("z", 55.7, 11, 17.4)): K.flume(m, ax, at, a0, a1, 2.5)
    K.pipe_run(m, [(47.6, 1.95, 18.12), (55.8, 1.95, 18.12)], .06, (0, 1), 1.8, 7, False); K.pipe_run(m, [(43.88, 1.95, 8.8), (43.88, 1.95, 17.2)], .06, (-1, 0), 1.8, 7, False)
    for q in ((48.6, 17.7, S), (51.7, 17.7, S), (54.6, 17.7, S)): K.flap(m, q[0], 1.45, 18.0, S, .34, m.rng.uniform(4, 16), .04)
    for z in (10.4, 13, 15.8): K.headstock(m, 44.3, 2.5, z, 1.1, .5, W, .26, .8)
    for x in (49.8, 53): K.headstock(m, x, 2.5, 17.7, 1.1, .5, S, .26, .8)
    # every sluice: a wheel you can read, a weed beard on the head
    K.lattice(m, (53.0, 15.0, -36.9), (56.8, 15.0, -36.4), 1.0, .08); K.lattice(m, (53.0, 15.0, -38.1), (56.8, 15.0, -37.6), 1.0, .08); m.box((52.6, 14.95, -38), (57.2, 15.02, -36.5), .01, "steel", skip="")

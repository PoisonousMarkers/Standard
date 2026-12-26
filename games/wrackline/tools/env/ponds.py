"""Settling Ponds: nine basins sunk between walkways, a forest of sluice gates, two bridges that once scraped the sludge, a
filter hall with half its roof along one side and a control hut with the hatch along the other. Ground -2 m."""
import math
import numpy as np
from place import Site
from inland_lights import hang_lights
import dress as D
from causeway import W, E, N, S, big_roof, cast_tower, cowl, flange, bend, litter, loft, octagon, rail, road, stairs
from pieces import bars, drifts, links, ragged, shelter, wall
from pumphouse import tank
import works as K
import shells as SH
import fittings as F
import halls_kit as H_

COL = dict(a=(-42, -20), b=(-14, 8), c=(14, 36)); ROW = {1: (-42, -18), 2: (-12, 12), 3: (18, 42)}
DEEP = dict(a1=1.2, b1=1.6, c1=2.0, a2=1.6, b2=2.0, c2=1.2, a3=2.0, b3=1.6, c3=1.6)


LAUNDERS = (("z", -14, 1, -3.0, 11.6, -.55), ("x", -12, 1, -9.4, 7.6, -.55), ("z", 8, -1, 19.4, 34.6, -.45), ("z", -14, 1, -41.4, -21, -.45), ("z", 36, -1, 21, 41.4, -.45), ("x", 12, -1, 14.6, 30.2, -.3), ("x", -42, 1, -37.4, -20.6, -.3))      # axis, wall, side, from, to, rim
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
    K.NEW[0] = True; s = Site("ponds", "Settling Ponds", -2, -70, 70, -50, 50, floor=-3.8)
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
    s.surface(-70, 70, -50, 50, "silt"); s.surface(-47, 41, -48.6, 47, "floor"); s.surface(-70, -47, -34, 34, "floor"); s.surface(41, 57, -12, 20, "floor")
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
    for ax, f, sd, a0, a1, y in LAUNDERS: K.launder(s, ax, f, sd, a0, a1, y)
    # --- On the walkways ---
    for x, z0, z1 in ((-19.85, 20.6, 25.4), (-19.85, 32.6, 38.2), (-14.15, 32.4, 36.4), (-19.85, -9.4, -4.2), (-14.15, 5.0, 11.0), (8.15, -5.0, 3.6), (13.85, 20.6, 27.4)): rail(s, x - .05, x + .05, z0, z1, .06)
    scraper(s, *COL["b"], -1); scraper(s, *COL["c"], 29.6)
    for x, z in ((-17, -15), (11, -15), (-17, 15), (11, 15)): kiosk(s, x, z)
    for x, z, a in ((-3.3, -12.7, "x"), (-3.3, 17.3, "x"), (-19.3, 7.8, "z"), (8.7, -7.8, "z"), (-30.2, -17.3, "x"), (-30.2, 12.7, "x"), (24.8, -12.7, "x"), (24.8, 17.3, "x"), (-14.7, 29.8, "z")): sluice(s, x, z, a)
    for x in (-6.1, -.5):
        for z in (-43, 43): s.at("sluice_pier", "concrete", x, z, 1.3, 1.3, 4.6)
    for z in (-43, 43): s.box("sluice_head", "concrete", -6.9, .3, z - .65, z + .65, 4.6, 5.7, axis="x")
    K.valve_pit(s, -18.9, 3.4, "z", 2.8, heads=2); K.wheel_row(s, -14.7, -6.4, "z", 3); K.valve_pit(s, 12.9, 3, "z", 2.6, heads=1); K.stoplogs(s, -15.4, 24.4, "z", 3.4, high=False); K.standpipes(s, 12.7, -4.6, "z", 2)
    SH.place(s, "hall_valve_block", -17, -29, 4); wall(s, "broken", 11.2, -28, "z", 2); SH.place(s, "prop_pump", 11.4, 26, 86); wall(s, "rib", -16.6, 38, "x", 2); SH.place(s, "prop_sinker_c", -24.8, -15.6, 84); SH.place(s, "prop_valve", 3.4, 16.3, 20); SH.place(s, "hall_duct_covers", 17.8, 14.4, 80); wall(s, "sunk", 30.6, -15.4, "z", 2); SH.place(s, "hall_drain_pump", -10.9, -16.0, 100); wall(s, "broken", -38, 15.4, "z", 2)
    # the dosing main: from the hoppers over the road and all the walkways into the filter hall
    for x in (-41.2, -24, -9.6, 3.4, 18, 33.2): K.trestle(s, x, -15, 4.2, "x", 2.5)
    K.trestle(s, 43.4, -15, 4.2, "x", 1.1)
    for z in (-23.6, -31.6): K.trestle(s, 43.4, z, 4.2, "z", 1.0, .6)
    # the bank side, and the side to the sea
    wall(s, "course", -30, -46.6); SH.place(s, "prop_pipe_straight", -16, -46, 6, sink=.1); SH.place(s, "prop_slab", 8.6, -46.4, 80); shelter(s, "torn", 20, -46.4, 5, 5); SH.place(s, "site_causeway_barrier", 32, -47.5, 4); shelter(s, "ribbed", -44, -46.6, 5, 5)
    SH.place(s, "prop_sinker_a", -28, 46, 12); wall(s, "sunk", -14, 46.4); SH.place(s, "prop_pipe_broken", 10, 45.4, 170); wall(s, "broken", 25, 46); shelter(s, "vault", -42.6, 46.6, 5, 5)
    # What high water carried in and low water left in the basins: a boat, a container, a buoy. And the arms of the scrapers, where they broke off
    SH.place(s, "relic_pod_open", 27, -39.4, 6, -2.0, .12); SH.place(s, "relic_hauler", -36.8, 21.8, 24, -2.0, .1); SH.place(s, "relic_sentry", -35.2, -21.8, 40, -1.2, .1); SH.place(s, "relic_pod_half", -10.2, -39.2, 160, -1.6, .1)
    SH.place(s, "site_ponds_scraper", -26, -8.8, 8, -1.6, .1); SH.place(s, "site_ponds_scraper", 30.6, -8, -22, -1.2, .08); SH.place(s, "prop_tyres", 5.4, -10, 30, -2.0); SH.place(s, "prop_barrel_b", 17.2, 20.6, 60, -1.6); SH.place(s, "prop_grille", 21.6, 19.2, 176, -1.6); SH.place(s, "prop_sluice_plate", -6.1, 22.6, 100, -1.6)
    for q in (("trace_waders", 3.0, 36.6, 200, -1.6), ("trace_ladder", -36.6, -39.6, 80, -1.2), ("trace_stakes", -1.8, 36, 86, -1.6), ("trace_stakes", -1.6, 24, 96, -1.6), ("prop_net_heap", 34, -21.4, 0, -2.0), ("prop_net_heap", -23.4, 24.6, 60, -2.0), ("trace_plate_arrow", -6.6, -47.2, 262), ("trace_plate_water", -.2, 46.8, 180), ("trace_plate_tally", -14.8, -12.6, 200), ("trace_meal", -18.6, -13.8, 100), ("prop_chain_pile", 11, -12.4, 0)): SH.place(s, *q, solid=False, drift=0)
    for q in (("prop_stones_a", 64.6, -19.4, 30), ("prop_stones_b", 60.2, 7.4, 110), ("prop_stones_a", 65.4, 19.6, 200), ("prop_stones_b", 57.4, 37.4, 60), ("prop_stones_b", 66.0, -36.2, 280), ("prop_stones_a", -57.6, 44.6, 150)): SH.place(s, *q, solid=False, drift=0)
    SH.place(s, "trace_tool_cart", 38.2, 32.6, 250, drift=0); SH.place(s, "trace_lamp_stand", 38.6, 28.0, 90, drift=0)
    # --- The filter hall: beds on both sides, the backwash gallery under the middle ---
    s.cut(-59.6, -57, -29, -23.8, -2.8); s.cut(-59.6, -55.4, -23.8, -9, -2.8, True); s.cut(-55.4, -42, -11, -9.4, -1.6, True); s.at("step", "concrete", -56.2, -10.2, 1.6, 1.6, .7, -2.8)
    stairs(s, -59.6, -57, -29, -24.8, 0, -2.8, "z"); rail(s, -59.7, -59.6, -29, -23.8); rail(s, -57, -56.9, -29, -23.8); rail(s, -59.6, -57, -23.8, -23.7)
    s.wall("hall_wall", -47, -47, -32, 32, H, [(-20, 4, 4), (4, 4, 4), (25, 2, 2.4)]); s.wall("hall_wall", -68, -68, -32, 32, H, [(9, 1.2, 2.2)])
    s.wall("hall_wall", -68, -47, -32, -32, H, [(-52, 2, 2.4)]); s.wall("hall_wall", -68, -47, 32, 32, H, [(-57.5, 2, 2.4)])
    s.wall("fire_wall", -67.7, -47.3, -6, -6, H, [(-55.4, 2, 2.4), (-66.6, 1.2, 2.2)], t=.6); s.wall("fire_wall", -67.7, -47.3, 16, 16, H, [(-62.6, 2, 2.4), (-48.6, 1.2, 2.2)], t=.6)
    [s.box("hall_roof", "roof", *a, H, H + .5) for a in ((-68.3, -46.7, -32.3, -20.8), (-68.3, -46.7, -17.4, -5.2), (-68.3, -59.2, -20.8, -17.4), (-55.6, -46.7, -20.8, -17.4))];  s.box("hall_roof", "roof", -68.3, -46.7, 15.2, 32.3, H, H + .5)
    for x0, x1, z0, z1 in ((-65.6, -60.6, -30, -23), (-65.6, -60.6, -20.6, -13.6), (-65.6, -60.6, -3.6, 4), (-65.6, -60.6, 19, 28.6), (-54, -49, -29.4, -23.6), (-54, -49, -16, -9), (-54, -49, -4, 1), (-54, -49, 7.4, 14), (-54, -49, 18.4, 22.6)): s.box("filter_bed", "concrete", x0, x1, z0, z1, 0, 1.2)
    s.at("ruin", "concrete", -58, 8, 5, 4, 1.0, draw=False); s.at("ruin", "concrete", -59.3, 7.3, 3.2, 2, 2.1, draw=False); K.roof_down(s, -66, 12.6, 3, 2, 1.2, seed=8)
    K.monitor(s, -59.6, -55.2, -31, -22, H + .5); K.monitor(s, -59.6, -55.2, -16.2, -7.4, H + .5); K.monitor(s, -59.6, -55.2, 17.6, 30.6, H + .5)
    [s.at("hopper_body", "hull", x, z, 3.2, 3.2, 5.0, H + .5, draw=False) for x, z, _ in SILOS]
    K.rakes(s, "z", -68.3, -1, (-28, -20, -12, -4, 4, 14, 22, 29), H - 1.2); K.rakes(s, "x", -32.3, -1, (-64, -58), H - 1.2); K.rakes(s, "x", 32.3, 1, (-65, -52), H - 1.2)
    for x0, x1, d in ((-67.7, -62.2, 1), (-52.6, -47.3, -1)): s.box("portal_stub", "roof", x0, x1, 4.8, 5.6, H - 1, H, side=d)        # the middle one broke when the hopper came through
    for z in (-1, 10.8): s.box("portal_beam", "roof", -67.7, -47.3, z - .4, z + .4, H - 1, H, leg=(.7, .7), foot=2.6)
    I = dict(drift=0, sink=0); SH.place(s, "hall_valve_block", -57.4, -12.4, 0, **I); K.spare_valve(s, -56.8, 23.4, "z"); SH.place(s, "hall_drain_pump", -52, 29.4, 180, **I); wall(s, "rib", -50, 14.9, "x", 2)
    SH.place(s, "trace_tool_cart", -48.4, 25.2, 80, **I); SH.place(s, "trace_ladder", -56.8, 9.8, 60, .1, solid=False, **I); SH.place(s, "trace_lamp_stand", -48.6, 6.6, 220, **I); SH.place(s, "hall_oilskins", -63.0, -31.2, 0, **I); SH.place(s, "prop_barrel_a", -47.9, -30.6, 0, **I)
    # --- The control hut and the hatch, the silos ---
    s.wall("hut_wall", 44, 56, -8, -8, 3.8, [(47.2, 1.2, 2.2)], t=.6); s.wall("hut_wall", 44, 56, 4, 4, 3.8, [(53, 2, 2.4)], t=.6); s.wall("hut_wall", 44, 44, -7.7, 3.7, 3.8, [(-1, 2, 2.4)], t=.6); s.wall("hut_wall", 56, 56, -7.7, 3.7, 3.8, t=.6); s.wall("hut_wall", 50.2, 50.2, -7.7, 3.7, 3.8, [(1.8, 1.2, 2.2)], t=.5)
    s.box("hut_roof", "roof", 42.4, 57.6, -9.6, 5.6, 3.8, 4.5); s.box("hut_head", "concrete", 46.6, 53.4, -5.4, 1.4, 4.5, 7.6)
    s.at("console", "concrete", 46.8, -4.4, 3, 1, 1.2)
    s.box("court_wall", "concrete", 44, 44.6, 8.6, 17.4, 0, 2.5); s.box("court_wall", "concrete", 47.4, 56, 17.4, 18, 0, 2.5); s.box("court_wall", "concrete", 55.4, 56, 11, 17.4, 0, 2.5)
    K.hopper(s, 61.5, -36, 5, 3.4, 7.4, 19.5); K.hopper(s, 48.6, -37, 4.6, 3.4, 6.4, 15.8); K.thickener(s, 62.5, 39, 4.6, 4.2)
    # east: the dosing tanks that fed the silos, one still up, one rolled off its place; the rest of the yard
    shelter(s, "vault", 48, -21, 6, 5); shelter(s, "torn", 53, 29, 5, 5); wall(s, "course", 63.4, -22); SH.place(s, "prop_junction_box", 41.8, -28, 88); SH.place(s, "site_ponds_tank", 53, -28.8, 20, sink=.0); SH.place(s, "site_ponds_tank", 55.8, -29.8, 130, sink=.08); SH.place(s, "prop_pipe_bend", 50.4, -30.6, 60); SH.place(s, "site_ponds_tank", 65.6, -28.4, 250, sink=.08)
    SH.place(s, "hall_duct_covers", 41.6, 13.4, 86); wall(s, "broken", 43, 24.6, "z"); SH.place(s, "prop_sinker_b", 50.4, 40); wall(s, "sunk", 37.8, 12, "z", 2); SH.place(s, "prop_bollard", 38, -9, 90); wall(s, "rib", 56, -16)
    SH.place(s, "prop_slab", 51.6, 21.6, 14); SH.place(s, "prop_sluice_plate", 66.4, -14.6, 100); SH.place(s, "relic_dish", 47.6, 46.0, 30, sink=.1); SH.place(s, "relic_pylon_down", 60.8, -46, 14, sink=.05); SH.place(s, "prop_pump", 57.6, 41.8, 100)
    for q in (("hall_test_desk", 45.0, .6, -90), ("hall_oilskins", 49.2, 3.2, 0)): SH.place(s, *q, **I)
    K.gauges(s, 45.4, -7.4)
    for q in (("hall_switch_cabinet_a", 49.52, -3.2, 90), ("hall_switch_cabinet_a", 49.52, -1.96, 90), ("town_stool", 46.6, -5.5, 20), ("prop_barrel_a", 55.2, 3.1, 40)): SH.place(s, *q, **I)
    s.box("lockers", "thin", 50.46, 50.92, -5.9, -3.8, 0, 1.9); SH.place(s, "town_kettle", 45.7, -4.5, 60, 1.2, solid=False, **I)
    s.box("tub", "hull", 59.3, 60.9, -15.6, -13.0, 0, 1.2)
    for q in (("trace_meal", 48.6, -3.2, 90), ("trace_plate_tally", 57.2, 3.0, 270), ("trace_waders", 52.0, 3.0, 20), ("trace_plate_arrow", 43.0, 7.4, 200), ("trace_stakes", 59.4, 20.6, 10), ("prop_chain_pile", 52.4, 13.4, 0)): SH.place(s, *q, solid=False, drift=0)
    road(s, [(26, -49.6), (39.6, -40), (39.8, 20), (42.6, 49.6)], seed=9, across=1, w=4.0, keep=.8, clear=[(14, 36, -42, 42)])

    # --- Loot, machines, the hatch ---
    s.loot("sealed_case", -2.2, -1.65, -3.2, yaw=174, tier=3, label="hopper", supply=True); s.loot("steel_drum", -1.85, 1.7, -3.2, yaw=10, tier=3, label="hopper", supply=True)
    s.loot("sealed_case", -58.8, -9.55, -2.8, yaw=5, tier=3, label="backwash gallery", supply=True); s.loot("switch_cabinet", -59.34, -15, -2.8, yaw=E, tier=3, label="backwash gallery")
    s.loot("wood_crate", 16.9, -40.9, -2, yaw=169, tier=2, label="washed in"); s.loot("steel_drum", -34.6, 26.3, -2, yaw=14, tier=2, label="washed in", supply=True)
    s.loot("sealed_case", 34.95, 24.4, -1.6, yaw=84, tier=2, label="any", supply=True); s.loot("cargo_box", -26.6, 3.3, -1.6, yaw=-4, tier=2, label="any", supply=True)
    s.loot("safe", 49.64, -5.6, yaw=W, tier=2, label="optics"); s.loot("medicine_box", 55, -7.59, yaw=S, tier=2, label="medicine", supply=True)
    s.loot("medicine_box", 55.59, -2.6, yaw=W, tier=2, label="medicine"); s.loot("tool_drawers", 51.4, -7.44, yaw=S, label="tools", supply=True)
    s.loot("stores_box", -67.35, -22, yaw=E, label="tools", supply=True); s.loot("tool_drawers", -67.44, 21, yaw=E, label="tools")
    s.loot("crew_locker", -48.2, 31.44, yaw=N, label="any", supply=True); s.loot("wood_crate", -67.2, -1, yaw=-86, label="filter parts")
    s.loot("steel_drum", 47.2, -19.75, yaw=20, label="any", supply=True); s.loot("wood_crate", 53.4, 30.2, yaw=-4, label="any", supply=True)
    s.loot("stores_box", -2, -.1, 3.6, yaw=N, label="any", supply=True); s.loot("steel_drum", 26.4, 30.5, 3.6, yaw=15, label="any", supply=True)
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
    s.shot("walk", (-18.3, 1.75, 27.2), (-15.7, 1.9, 4), 68, 9); s.shot("basins", (12.4, 1.8, 21.6), (-12, .6, -8), 68, 9); s.shot("basin", (-11.8, -.3, 9.6), (3, .4, -5), 74, 9); s.shot("filter hall", (-56.6, 1.75, 14.9), (-59.4, 2.9, -2), 72, 9)
    s.shot("gallery", (-58.5, -1.1, -9.9), (-57.0, -1.45, -26), 72, 9); s.shot("hut", (39.6, 1.8, 21), (51, 2.6, 2), 64, 9); s.shot("bridge", (-13, 5.3, -1), (10, 3.6, -1.6), 70, 9); s.shot("over", (52, 38, 62), (-4, 0, 0), 55, 9)
    return s


# --- Looks ---------------------------------------------------------------------------------------------------------------
D.LOOKS["court_wall"] = D.block


@D.look("baffle")
def baffle_look(m, lo, hi, q):
    """A thin cast wall that made the water go round: a foot, pieces of 3 m, a steel lip for it to run over."""
    ax = 0 if hi[0] - lo[0] > hi[2] - lo[2] else 2; cr = 2 - ax; p, r = lo.copy(), hi.copy(); r[1] = lo[1] + .26; m.box(p, r, .024)
    top = np.array(hi); k = 0
    for a, b in D.segments(lo[ax], hi[ax], 3.0):
        k += 1; u = (abs(lo[0] * 3 + lo[2] * 7) * .37 + k * .61) % 1         # one length in three has given way: broken down, or out of line
        if u < .22:
            m.push(lo[0] if ax == 2 else (a + b) / 2, lo[1], (a + b) / 2 if ax == 2 else lo[2], 90 if ax == 2 else 0); w = (b - a) / 2; t = hi[cr] - lo[cr]; H = hi[1] - lo[1]; z0, z1 = ((.08, t - .08)); n = 7; f = H - .3 * H * np.sin(np.linspace(.2, 2.9, n + 1)) * m.rng.uniform(.7, 1.2, n + 1); ragged(m, -w, w, z0, z1, .24, f); bars(m, 0, f.min(), t / 2, 6, .45, w * .7); m.pop(); continue
        if u < .4: top[1] = hi[1] - .06
        p, r = lo.copy(), hi.copy(); p[ax], r[ax] = a, b; p[1] += .24; p[cr] += .08; r[cr] -= .08; m.box(p, r, .024, base=lo[1])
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
    O = [(.3, -L), (1.1, -L), (2.0, -L + .9), (H, -1.35), (H, 1.35), (2.0, L - .9), (1.1, L), (.3, L)]; g = lambda x, e: [(x, 1.4 + (a - 1.4) * e, b * e) for a, b in O]; m.prism([(-L + .1, .3), (L - .1, .3), (L - .1, 1.05), (L - .98, 1.95), (1.28, H - .06), (-1.28, H - .06), (-L + .98, 1.95), (-L + .1, 1.05)], "x", -w + .06, w - .06, "steel", base=-3)
    with SH.on(m, 0, 0, 0, 0, 0) as k:
        for sg in (-1, 1):                                    # plates on both faces, five to a side, a hatch and louvres
            f = sg * (w - .06); n = (sg, 0, 0)
            for P, mat in (([(-L + .16, .4), (-.75, .4), (-.75, 1.9), (-L + 1.06, 1.9), (-L + .16, 1.0)], "shell"), ([(.75, .4), (L - .16, .4), (L - .16, 1.0), (L - 1.06, 1.9), (.75, 1.9)], "shell"), ([(-.72, .4), (.72, .4), (.72, 1.9), (-.72, 1.9)], "slate"), ([(-L + 1.1, 1.95), (-.02, 1.95), (-.02, H - .12), (-1.26, H - .12)], "shell"), ([(.02, 1.95), (L - 1.1, 1.95), (1.26, H - .12), (.02, H - .12)], "shell")): k.plate([(f, b, a) for a, b in P], n, .06, .02, mat, .018)
            k.vent((f + sg * .06, 1.1, L - 1.2), n, (0, 1, 0), 1.0, .5, 6, .03, "slate"); k.hatch((f + sg * .06, 1.15, 0), n, (0, 1, 0), .8, 1.0, "shell", .02)
        for sg in (-1, 1): k.plate([(-w + .08, .4, sg * (L - .1)), (w - .08, .4, sg * (L - .1)), (w - .08, 1.05, sg * (L - .1)), (-w + .08, 1.05, sg * (L - .1))], (0, 0, sg), .05, .015, "slate", .014); k.plate([(-w + .08, 1.1, sg * (L - .14)), (w - .08, 1.1, sg * (L - .14)), (w - .08, 1.92, sg * (L - .96)), (-w + .08, 1.92, sg * (L - .96))], (0, .7, sg), .05, .015, "shell")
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
    for z in np.linspace(lo[2] + .16, hi[2] - .16, max(2, round(L / 2.6)) + 1): [m.prism([(f, .2), (f + d * .08, .2), (f + d * .08, hi[1] - .26), (f, hi[1] - .2)], "z", z - .13, z + .13, base=0, style="wall") for f, d in ((lo[0] + .07, -1), (hi[0] - .07, 1))]
    for x in np.linspace(lo[0] + .16, hi[0] - .16, max(2, round(W / 2.6)) + 1): [m.prism([(f, .2), (f + d * .08, .2), (f + d * .08, hi[1] - .26), (f, hi[1] - .2)], "x", x - .13, x + .13, base=0, style="wall") for f, d in ((lo[2] + .07, -1), (hi[2] - .07, 1))]
    y = hi[1] - .17; x0, x1, z0, z1 = lo[0] + t, hi[0] - t, lo[2] + t, hi[2] - t; m.face([(x0, y, z0), (x1, y, z0), (x1, y, z1), (x0, y, z1)], (0, 1, 0), "sand"); n = max(2, round(L / 1.6)); lost = g.integers(n)
    for i in range(n):
        z = z0 + (z1 - z0) * (i + .5) / n
        if i == lost: m.push((x0 + x1) / 2, y - .02, z, 9); a, b = x0 - (x0 + x1) / 2 + .4, x1 - (x0 + x1) / 2 - .1; z = 0
        else: m.push(0, 0, 0); a, b = x0 + .3, x1
        yy = 0 if i == lost else y
        for sg in (-1, 1): m.box((a, yy - .05, z + sg * .17 - .012), (b, yy + .19, z + sg * .17 + .012), 0, "steel", skip=""); [m.box((u, yy + .19, z + sg * .17 - .012), (u + .5, yy + .23, z + sg * .17 + .012), 0, "steel", near=True) for u in np.arange(a + .05, b - .1, 1.1)]
        m.face([(a, yy + .05, z - .17), (b, yy + .05, z - .17), (b, yy + .05, z + .17), (a, yy + .05, z + .17)], (0, 1, 0), "seal"); m.pop()
    m.box((x0, y - .05, z0), (x0 + .3, y + .16, z1), .02, "steel"); m.face([(x0 + .04, y + .165, z0 + .05), (x0 + .26, y + .165, z0 + .05), (x0 + .26, y + .165, z1 - .05), (x0 + .04, y + .165, z1 - .05)], (0, 1, 0), "seal")
    for _ in range(3): m.heap(g.uniform(x0 + 1, x1 - .7), g.uniform(z0 + .7, z1 - .7), g.uniform(.5, .9), g.uniform(.4, .8), .1, y, "sand", g.uniform(0, 90), 12, 3)
    for _ in range(int(L * .7)): sd = g.choice([-1, 1]); K.hang(m, (hi[0] if sd > 0 else lo[0]) + sd * .012, hi[1] - .03, g.uniform(lo[2] + .2, hi[2] - .2), (sd, 0), g.uniform(.1, .35), g.uniform(.15, .6))
    D.fringe(m, lo, hi)

def modules(s, m):
    """Service panels on the hut, in its rooms and along the filter hall; what grows on the open ground round the ponds."""
    for i, (x, z, yaw, w, y0, y1, lit) in enumerate(((43.7, -4.6, W, 4.6, .35, 2.0, 1), (43.7, 2.1, W, 2.6, .35, 2.7, 1), (47.6, 4.3, S, 6.2, .35, 2.1, 1), (52.0, -8.3, N, 6.4, .35, 1.9, 0), (56.3, -2.0, E, 9.6, .35, 1.9, 1), (44.3, -5.2, E, 4.4, .35, 2.6, 0), (55.7, .9, W, 3.6, .35, 2.7, 1), (47.0, 3.7, N, 5.0, .35, 2.7, 0),
            (-47.3, -26.6, W, 6.4, .35, 2.7, 1), (-47.3, 20.4, W, 5.0, .35, 2.7, 1), (-46.7, 11.6, E, 5.4, .35, 2.7, 1), (-61.6, 31.7, N, 3.6, .35, 2.7, 0))): SH.clad_wall(m, x, z, yaw, w, y0, y1, i + 40, lit=lit, lift=.8 if -61.6 < x < -47.2 or (44.2 < x < 55.8 and -7.8 < z < 3.8) else 0)
    SH.pipe_rack(m, (-66.6, -31.7), (-48.4, -31.7), 1, 5.6, 3)
    SH.marsh(s, m, sand=((63, 0, 6, 12), (60, 46, 10, 4), (-62, -46, 8, 4), (-64, 46, 7, 4), (66, -44, 5, 6)), spots=((63, -8, 4, 7, 34, .55), (63.5, 10, 4, 8, 42, .6), (61, 22, 4, 5, 24, .5), (65, 33, 3, 6, 22, .5), (59, -17, 5, 3, 18, .45), (53, 24, 5, 3, 18, .45), (49, 42, 6, 5, 28, .5), (62, 47, 5, 3, 16, .5), (52, -43, 7, 4, 26, .5), (66, -42, 4, 6, 20, .5), (46, -12, 4, 3, 12, .4), (-60, -42, 7, 5, 30, .55), (-60, 42, 8, 5, 34, .55), (-52, 46, 4, 3, 12, .45)))


def extras(s, m):
    hang_lights(s, m)
    from pumphouse import console                             # its look is there
    H = 8; K.mud(m, lambda x, z: "deep" if x > -44 else "silt"); s.drifts = [q for i, q in enumerate(getattr(s, "drifts", [])) if i % 5 < 2]; drifts(s, m); [K.roof_silo(s, m, x, z, H + .5, 1.75, h) for x, z, h in SILOS]
    # chains still hold the blade under the bridge; one hangs off the second bridge into the basin, with a hook on it
    links(m, [(-4.2, 3.4, -2.2), (-4.3, 1.2, -2.3), (-4.8, -1.75, -2.6), (-6.4, -1.86, -3.6), (-7.6, -1.86, -3.2)], .44, .04); links(m, [(22.6, 3.4, 28.2), (22.6, .4, 28.15), (22.7, -1.35, 28.1)], .44, .04); links(m, [(12.4, .05, -11.6), (13.8, .06, -11.0), (14.3, -.5, -10.9), (14.5, -1.12, -10.6)], .44, .04)
    for w in s.walls:
        if w["name"] == "hall_wall":
            out = (-1 if w["at"] in (-68, -32) else 1); K.crest(m, w, .2, .7, {-47: ((-9.4, -7.2), (12.4, 15.0), (21.2, 22.4)), -68: ((-3, .6), (7.6, 12)), -32: (), 32: ((-53, -50.6),)}[w["at"]])
            if w["at"] == -47: D.pilasters(m, w, 4.0, .14, 1.0, (out,), 2.0)
        if w["name"] == "hut_wall" and w["at"] != 50.2: D.pilasters(m, w, 4.0, .12, .8, (-1 if w["at"] in (44, -8) else 1,), 1.4)
    for z in (-28, -23, -17.4, -11.8, 20.4, 27): D.portal(m, "x", z, .8, -67.7, -47.3, H, .8, 1.5)
    works(s, m); SH.machines(s, m); modules(s, m); collapse(m); hall_works(m); basins(m); walks(m)
    for z, out in ((-5.2, 1), (15.2, -1)): D.broken_edge(m, -68.1, -46.9, H, H + .5, z, out, 1.6)
    # a kerb along the edge of every basin, a groove and the water's outlet
    for k, d in DEEP.items():
        (x0, x1), (z0, z1) = COL[k[0]], ROW[int(k[1])]
        for a, b, e, f in ((x0 - .45, x1 + .45, z0 - .45, z0 + .06), (x0 - .45, x1 + .45, z1 - .06, z1 + .45), (x0 - .45, x0 + .06, z0 + .06, z1 - .06), (x1 - .06, x1 + .45, z0 + .06, z1 - .06)):
            along = b - a > f - e; far = (not along and (a < -40 or b > 35)) or (along and (e < -40 or f > 40))        # nobody walks close to the outer ones: a plain edge does
            for u, v in D.segments(a if along else e, b if along else f, 7.6): m.box((u, -.2, e) if along else (a, -.2, u), (v, .07, f) if along else (b, .07, v), .035 if not far else .024, style="clean")
        # what settled: dark in the middle, silt along the walls
        X, Z = ([x0, -5.4, -1.0, x1], [z0, -2.2, 2.2, z1]) if k == "b2" else ([x0, (x0 + x1) / 2, x1], [z0, (z0 + z1) / 2, z1])      # black, wet mud everywhere, but not over the hopper's pit
        for a, b in zip(X, X[1:]):
            for e, f in zip(Z, Z[1:]):
                if k == "b2" and a == -5.4 and e == -2.2: continue
                m.face([(a, .008 - d, e), (b, .008 - d, e), (b, .008 - d, f), (a, .008 - d, f)], (0, 1, 0), "deep")
        cx, cz = (x0 + x1) / 2, (z0 + z1) / 2; r = np.random.default_rng(ord(k[0]) * 7 + int(k[1]))
        for _ in range(2): sd = r.integers(0, 4); p = r.uniform(-.7, .7); m.heap(*((cx + p * 9, z0 + .6) if sd == 0 else (cx + p * 9, z1 - .6) if sd == 1 else (x0 + .6, cz + p * 10) if sd == 2 else (x1 - .6, cz + p * 10)), *((3.4, 1.4) if sd < 2 else (1.4, 3.4)), .28, -d, "silt")
        for _ in range(2): k == "b2" or m.heap(cx + r.uniform(-7, 7), cz + r.uniform(-8, 8), r.uniform(2.2, 4.4), r.uniform(1.4, 2.8), r.uniform(.05, .10), -d, "silt", r.uniform(0, 180), 14, 3)
        for _ in range(2): m.rubble(cx + r.uniform(-9, 9), cz + r.uniform(-10, 10), 1.0, 5, -d)
        for x in (x0 + 5.5, x1 - 5.5):                         # overflow slots
            for z, sg in ((z0, 1), (z1, -1)): m.box((x - .6, -.62, min(z, z + sg * .03)), (x + .6, -.36, max(z, z + sg * .03)), .004, "seal", skip="")
    # pipes from the basins to the silos and along the hall
    m.tube(bend([(56.4, .9, -36.4), (53.2, .9, -36.6)], .1), .45, 14, "steel"); flange(m, (54.8, .9, -36.5), "x", .45)
    for y in (3.3, 3.45): D.conduit(m, [(-67.64, y, -31), (-67.64, y, -6.4)], .045); D.conduit(m, [(-67.64, y, -5.6), (-67.64, y, 15.6)], .045); D.conduit(m, [(-67.64, y, 16.4), (-67.64, y, 31)], .045)
    for z in (-26, -9, 12, 20): D.conduit(m, [(-46.6, 7.2, z), (-46.6, .25, z)], .08, 3)
    for x, y, z, yaw in ((-46.7, 1.5, -13, E), (-46.7, 1.5, 9.4, E), (-46.7, 1.5, 29, E), (-54.4, 1.5, -32.3, N), (-55, 1.5, 32.3, S), (-53.6, 1.5, -5.7, S), (-56.4, 1.5, 15.7, N), (43.7, 1.5, -4, W), (50.6, 1.5, 4.3, S), (49.95, 1.5, 0, W), (46.2, 1.5, 3.7, N), (53.6, 1.5, -7.7, S)): D.junction(m, x, y, z, yaw)
    cowl(m, -52, -26, H + .5, 1.2, 2.0); cowl(m, -52, -14, H + .5, 1.2, 2.0); cowl(m, -52, 24, H + .5, 1.2, 2.0)
    m.face([(-59.5, -2.785, -23.8), (-55.5, -2.785, -23.8), (-55.5, -2.785, -9.1), (-59.5, -2.785, -9.1)], (0, 1, 0), "floor")
    m.tube([(-55.7, -1.1, -23.7), (-55.7, -1.1, -11.4)], .22, 12, "steel")
    for z in (-20, -16.4, -12.8): m.box((-59.6, -.62, z - .25), (-55.4, -.29, z + .25), .06, style="clean", skip="twe"); flange(m, (-55.7, -1.1, z + 1.6), "z", .22, .1, 1.3, False)
    for x, z, rx, rz, h, a in ((-62.6, 7, 2.6, 2.2, .16, 0), (-52, 5, 3, 1.6, .12, 20), (-48.6, -26, 1.2, 4, .18, 0), (-66.8, -11, 1, 3, .16, 0), (-44.8, -30, 1.8, 9, .2, 0), (-44.8, 22, 1.8, 8, .2, 0), (45, -14, 6, 3, .25, 0), (58, 32, 8, 5, .25, 0), (50, -46, 9, 3, .28, 0), (49, 20.6, 7, 1.6, .25, 0), (54.4, 15.6, 1.4, 2, .2, 0)): m.heap(x, z, rx, rz, h, 0, "silt", a, *((16, 2) if abs(x) > 44 and abs(x + 57) > 10 else ()))
    for x, z, rx, rz, a in ((63, 0, 6, 12, 0), (60, 46, 10, 4, 0), (-62, -46, 8, 4, 0), (-64, 46, 7, 4, 0), (66, -44, 5, 6, 0)): m.heap(x, z, rx, rz, .16, 0, "sand", a, 18, 2)
    m.rubble(-58, 6.4, 4.4, 40); m.rubble(-57, 11, 3, 10); m.rubble(-30, 32, 5, 24, -2.0)
    K.strew(s, m, 42, 69, -49, 49, 28); K.strew(s, m, -47, 41, -49, 49, 18); K.strew(s, m, -69, -47, -49, 49, 4); tramway(m); hut(m); m.later.append(lambda: (SH.prune(m), K.NEW.__setitem__(0, False)))


@D.look("portal_stub")
def portal_stub(m, lo, hi, q):
    """What is left of a beam: its leg, its haunch, a torn end with the bars bent down by what went past."""
    d = q["side"]; u0, u1 = (lo[0], hi[0]) if d > 0 else (hi[0], lo[0]); y0, y1 = lo[1], hi[1]; z0, z1 = lo[2], hi[2]; P = lambda x, y: (u0 + d * x, y); L = abs(u1 - u0); r = m.rng
    m.prism([P(0, 2.6), P(.7, 2.6), P(.7, y0 - 1.8), P(2.5, y0), P(L - .5, y0), P(L - .5, y1), P(0, y1)], "z", z0, z1, base=0, style="wall")
    e = [(L - .5 + r.uniform(.1, .7), y0 + (y1 - y0) * i / 4) for i in range(5)]
    for sg, z in ((-1, z0), (1, z1)):
        for (a, ya), (b, yb) in zip(e, e[1:]): k = r.uniform(.8, 1.1); m.face([(*P(L - .5, ya), z), (*P(a, ya), z), (*P(b, yb), z), (*P(L - .5, yb), z)], (0, 0, sg), style="clean")
    for (a, ya), (b, yb) in zip(e, e[1:]): m.face([(*P(a, ya), z0), (*P(b, yb), z0), (*P(b, yb), z1), (*P(a, ya), z1)], (d, 0, 0), style="clean")
    m.face([(*P(L - .5, y1), z0), (*P(e[-1][0], y1), z0), (*P(e[-1][0], y1), z1), (*P(L - .5, y1), z1)], (0, 1, 0)); m.face([(*P(L - .5, y0), z0), (*P(e[0][0], y0), z0), (*P(e[0][0], y0), z1), (*P(L - .5, y0), z1)], (0, -1, 0), style="clean")
    for y, k in ((y0 + .1, 4), (y1 - .1, 3)):
        for i in range(k): z = z0 + .1 + (z1 - z0 - .2) * i / (k - 1); x = u0 + d * (L - .2); l = r.uniform(.6, 1.5); m.tube([(x, y, z), (x + d * .4, y - .03, z), (x + d * (.4 + l * .45), y - l * .4, z + r.uniform(-.1, .1)), (x + d * (.4 + l * .5), y - l * r.uniform(.8, 1.2), z + r.uniform(-.15, .15))], .016, 4, "steel")


def collapse(m):
    """The third hopper stood on this bay. Its legs rusted, it went through the roof and took a beam and the slab with it; it lies where it stopped."""
    from pieces import spin
    r = m.rng; m.heap(-58, 8, 2.9, 2.5, .55, 0, "silt", 0, 18, 4)
    for x, y, z, yaw, p, q, w, d, t, sd in ((-57.2, .52, 8.9, 14, 4, -13, 3.2, 2.2, .34, 3), (-56.5, .42, 6.9, -28, -9, 11, 2.0, 1.7, .32, 7), (-60.0, .40, 9.5, 48, 13, 6, 1.7, 1.5, .32, 11), (-58.0, .86, 6.6, 70, -16, 5, 1.6, 1.2, .30, 13)): spin(m, x, y, z, yaw, p, q); K.slab_piece(m, w, d, t, sd, 2); m.pop()
    # the beam's middle, broken over the heap
    spin(m, -57.0, .98, 7.5, 34, 0, 17); m.box((-2.1, -.38, -.36), (1.9, .38, .36), .05, base=-2, style="clean", skip=""); [m.rebar(sg * 2.0, 0, 0, 5, ("z", .6), (sg, .15, 0), .5, .015) for sg in (-1, 1)]; m.pop()
    # the hopper on its side, squashed, its cone to the south, collar and legs under it
    spin(m, -59.2, 1.06, 7.3, -82, -7, 9); R_, o = m.stack[-1]; m.stack[-1] = (R_ @ np.diag((1.08, .92, 1.0)), o)
    m.lathe((0, 0, 0), "z", [(-1.75, 0), (-1.72, .34), (-1.42, .90), (-1.38, 1.03), (-1.22, 1.03), (-1.2, .98), (.62, .98), (.64, 1.06), (.84, 1.06), (.86, .98), (1.75, .42), (1.95, .40), (1.95, .30), (1.7, .28)], 22, "hull", base=-3.2)
    for v in (-.7, .05): m.lathe((0, 0, v), "z", [(-.05, .98), (-.05, 1.03), (.05, 1.03), (.05, .98)], 22, "steel")
    m.lathe((0, 0, 0), "z", [(-1.76, 0), (-1.76, .24), (-1.95, .24), (-1.95, .33), (-1.98, .33), (-1.98, 0)], 12, "steel"); m.pop()
    for a, b in (((-59.9, .3, 9.1), (-59.6, 1.95, 8.2)), ((-60.2, 1.9, 6.4), (-60.7, .1, 5.5)), ((-58.6, .8, 8.9), (-57.2, 1.3, 9.4)), ((-61.6, .06, 8.9), (-60.2, .12, 10.9))): K.bar(m, [a, b], .16, .14)
    # what still hangs: a piece of slab on its bars from the roof's edge, a length of gutter
    for x, y, z, yaw, p, w, d, sd in ((-63.9, 6.75, -4.75, 4, 74, 2.8, 2.0, 21), (-52.2, 6.9, -4.8, -5, 78, 2.0, 1.7, 23)):
        spin(m, x, y, z, yaw, p, 3); K.slab_piece(m, w, d, .3, sd, 2); m.pop(); g = -1 if z < 0 else 1; [m.tube([(x + u, 8.2, z + g * .5), (x + u * .98, 8.12, z + g * .12), (x + u * .96, y + d * .42, z)], .014, 4, "steel") for u in np.linspace(-w * .4, w * .4, 6)]


def trough(m, pts, w=.5, h=.36):
    """A steel launder on hangers: a U of plate with a rim, a rib under it every metre and a half."""
    a, b = (np.asarray(p, float) for p in pts); L = np.linalg.norm(b - a); d = (b - a) / L
    from pieces import spin
    c = (a + b) / 2; spin(m, *c, math.degrees(math.atan2(-d[2], d[0])), 0, math.degrees(math.asin(d[1]))); e = L / 2; t = .014; k = w / 2
    m.box((-e, -h, -k), (e, -h + t, k), 0, "steel", skip=""); [m.box((-e, -h, min(s_ * k, s_ * (k - t))), (e, 0, max(s_ * k, s_ * (k - t))), 0, "steel", skip="") or m.box((-e, -.03, min(s_ * k, s_ * (k + .06))), (e, .0, max(s_ * k, s_ * (k + .06))), 0, "steel", skip="") for s_ in (-1, 1)]
    m.face([(-e, -h + .05, -k + t), (e, -h + .05, -k + t), (e, -h + .05, k - t), (-e, -h + .05, k - t)], (0, 1, 0), "deep")
    for u in np.arange(-e + .4, e, 1.5): m.box((u - .025, -h - .05, -k - .05), (u + .025, -.03, k + .05), 0, "steel", skip="t")
    for _ in range(int(L * 1.3)): s_ = m.rng.choice((-1, 1)); K.hang(m, m.rng.uniform(-e, e), -.02, s_ * (k + .06), (0, s_), m.rng.uniform(.1, .4), m.rng.uniform(.2, .8))
    m.pop()


def hall_works(m):
    """The middle bay: troughs over the walks that fed the beds, a covered drain between them, wash-water pipes, tide marks on all four walls."""
    trough(m, ((-59.9, 3.35, -5.6), (-59.9, 3.3, 4.6))); trough(m, ((-59.9, 3.2, 4.7), (-59.3, 1.95, 8.2))); trough(m, ((-53.7, 3.35, -5.6), (-53.7, 3.25, 15.6)))
    for x, zs in ((-59.9, (-3.2, -1.0, 2.0)), (-53.7, (-3.2, -1.0, 10.8, 13.6))):
        for z in zs:
            top = 7.0 if z in (-1.0, 10.8) else 3.9
            if top > 5: [m.tube([(x + sg * .3, 3.0, z), (x + sg * .3, top, z)], .016, 5, "steel") for sg in (-1, 1)]
            m.box((x - .36, 2.93, z - .04), (x + .36, 2.99, z + .04), 0, "steel", skip="")
    for z, x, d in ((-.2, -60.1, -1), (-1.4, -53.5, 1), (10.6, -53.5, 1)):      # a spout with its slide over every bed
        m.box((min(x, x + d * 1.3), 2.98, z - .16), (max(x, x + d * 1.3), 3.0, z + .16), 0, "steel", skip=""); [m.box((min(x, x + d * 1.3), 2.98, z + sg * .16 - .008), (max(x, x + d * 1.3), 3.22, z + sg * .16 + .008), 0, "steel", skip="") for sg in (-1, 1)]; K.hang(m, x + d * 1.3, 3.0, z, (d, 0), .28, 1.2)
    K.grating(m, (-57.3, -5.5), (-57.3, 4.4), .8, .004); K.grating(m, (-57.3, 10.8), (-57.3, 15.5), .8, .004); K.grating(m, (-67.4, 5.4), (-61.0, 5.4), .5, .012)
    for a, b, o in (((-67.7, -5.6), (-67.7, 15.6), (1, 0)), ((-47.3, 6.2), (-47.3, 15.6), (-1, 0)), ((-65.8, -5.7), (-56.6, -5.7), (0, 1)), ((-54.2, -5.7), (-47.4, -5.7), (0, 1)), ((-61.4, 15.7), (-49.4, 15.7), (0, -1))): K.band(m, a, b, o, 2.62, .30, "weed", .2, .9, beard=1.1); K.band(m, a, b, o, 3.35, .12, "drift", .3, 1.2, False, 5)
    for z in (-3.6, 1.6, 12.8): K.leak(m, -67.69, 7.0, z, E, .7, 3.2)
    K.staff(m, -67.68, .3, 13.9, E, 3.6, .24)


@D.look("lockers")
def lockers_look(m, lo, hi, q):
    L = (hi[2] - lo[2]) / 2; D = hi[0] - lo[0]
    with SH.on(m, lo[0], lo[1], (lo[2] + hi[2]) / 2, E, 2) as k: SH.cabinet(k, (-L, 0, -D), (L, hi[1], 0), 3, True)


@D.look("tub")
def tub_look(m, lo, hi, q):
    """A tipping wagon for the sludge, left on its rails: a steel trough between two frames, four small wheels, mud in it."""
    c = (lo + hi) / 2; m.push(c[0], 0, c[2]); W, L, h = (hi[0] - lo[0]) / 2, (hi[2] - lo[2]) / 2, hi[1]; o = [(-.34, .42), (.34, .42), (W, .86), (W, h), (-W, h), (-W, .86)]
    for a, b in zip(o, o[1:] + o[:1]):
        if a[1] == b[1] == h: continue
        n = (b[1] - a[1], a[0] - b[0]); m.face([(*a, -L + .2), (*b, -L + .2), (*b, L - .2), (*a, L - .2)], (*n, 0), "hull", base=-3)
    for sg in (-1, 1): m.face([(*p, sg * (L - .2)) for p in o], (0, 0, sg), "hull", base=-3); m.prism([(-.5, .24), (.5, .24), (.12, .8), (-.12, .8)], "z", min(sg * (L - .19), sg * (L - .08)), max(sg * (L - .19), sg * (L - .08)), "steel"); m.box((-.12, .3, min(sg * (L - .2), sg * L)), (.12, .46, max(sg * (L - .2), sg * L)), .02, "steel", skip="")
    for sg in (-1, 1): m.box((min(sg * W, sg * (W - .05)), h - .07, -L + .16), (max(sg * W, sg * (W - .05)), h, L - .16), .01, "steel", skip=""); m.box((sg * .38 - .05, .2, -L + .1), (sg * .38 + .05, .32, L - .1), .01, "steel", skip="")
    for z in (-L, L): s_ = -1 if z < 0 else 1; m.box((-W, h - .07, min(z - s_ * .2, z - s_ * .15)), (W, h, max(z - s_ * .2, z - s_ * .15)), .01, "steel", skip="")
    for sx in (-.38, .38):
        for z in (-.62, .62): m.lathe((sx, .2, z), "x", [(-.05, 0), (-.05, .19), (.03, .19), (.03, .23), (.06, .23), (.06, 0)], 16, "steel")
    y = h - .22; m.face([(-W + .01, y, -L + .21), (W - .01, y, -L + .21), (W - .01, y, L - .21), (-W + .01, y, L - .21)], (0, 1, 0), "silt"); m.heap(.1, .1, W * .7, L * .6, .16, y, "silt", 90, 12, 3)
    for z in np.arange(-L + .4, L, .8): [m.box((min(sg * W, sg * (W + .025)), .88, z - .02), (max(sg * W, sg * (W + .025)), h - .06, z + .02), 0, "steel", skip="") for sg in (-1, 1)]
    m.pop(); D.fringe(m, lo, hi, .3, 3)


def tramway(m):
    """The narrow line that carried the sludge away, from the dosing yard past the hut to the thickener: two rails on sleepers, drowned in
    mud for long stretches, one rail sprung out of line. Nothing of it is higher than a hand."""
    from pumphouse import bend
    P = np.array(bend([(60.1, 0, -27), (60.1, 0, -8), (62.4, 0, 6), (62.0, 0, 21), (57.0, 0, 36.5)], 6.0, 8), float); d = np.r_[0, np.cumsum(np.linalg.norm(np.diff(P, axis=0), axis=1))]; at = lambda u: np.array([np.interp(u, d, P[:, k]) for k in range(3)]); g = np.random.default_rng(12); L = d[-1]
    t = lambda u: (lambda v: v / np.linalg.norm(v))(at(min(u + .2, L)) - at(max(u - .2, 0))); deep = lambda u: .085 * max(0, math.sin(u * .33 + 1.1)) + .045 * max(0, math.sin(u * .83))      # how far it lies under the mud
    for sg in (-1, 1):
        us = np.arange(0, L, 2.4)
        for a, b in zip(us, us[1:]):
            if deep((a + b) / 2) > .098: continue
            off = .16 if sg > 0 and 33 < a < 39 else 0; p, q = ((lambda c, v: c + np.array([-v[2], 0, v[0]]) * sg * (.38 + off * math.sin((u - 33) / 7.5 * math.pi) * (33 < u < 40.5)) + (0, .115 - deep(u), 0))(at(u), t(u)) for u in (a, b))
            K.bar(m, [p, q], .055, .03, side=(1, 0, 0)); K.bar(m, [p - (0, .05, 0), q - (0, .05, 0)], .022, .08, side=(1, 0, 0))
    for u in np.arange(.4, L, .82):
        if deep(u) > .075 or g.uniform() < .14: continue
        c, v = at(u), t(u); m.push(c[0], .045 - deep(u), c[2], math.degrees(math.atan2(-v[2], v[0])) + 90 + g.uniform(-5, 5)); m.box((-.72 * g.uniform(.8, 1), -.08, -.11), (.72, .035, .11), .015, "steel", skip="b"); m.pop()
    for u in np.arange(2, L, 4.6): c = at(u + g.uniform(-1, 1)); m.heap(c[0] + g.uniform(-1.1, 1.1), c[2], g.uniform(.7, 1.6), g.uniform(.5, 1.1), .10, 0, "silt", g.uniform(0, 180), 14, 3)
    for u in np.arange(5, L, 9.0): c = at(u); m.litter(c[0] + g.choice([-1.3, 1.3]), c[2], 1.6, 16, 0, "tide", 1.3, .35, g.uniform(60, 120))


def hut_ladder(m):
    # The ladder clears the projecting rim. Its lower feet need a longer reach to the shaft.
    K.ladder(m, 50, 4.6, 1.75, S, 2.4, False)
    for x in (49.78, 50.22):
        m.box((x - .065, 4.68, 1.39), (x + .065, 4.91, 1.43), .012, "steel", skip="n")
        m.box((x - .03, 4.76, 1.42), (x + .03, 4.82, 1.90), 0, "steel", skip="n")


def hut(m):
    """The control hut inside: trays and boxes on the walls, shelves, hooks, the clock."""
    with H_.On(m, 49.95, "W") as o: H_.tray(m, *sorted((o.u(-7.4), o.u(3.5))), 3.05, 5, .45); H_.bundle(m, o.u(-4.4), .2, 2.9, 4); [H_.bundle(m, o.u(z), 2.1, 2.95, 3, .03, .09) for z in (-3.2, -1.96)]
    H_.pipe(m, [(44.5, 3.45, -7.4), (44.5, 3.45, 3.4)], .11, 2.4)
    F.hooks(m, 50.45, 1.75, -1.4, E, 1.5, 8, 7)
    with H_.On(m, 55.7, "W") as o: H_.pipe(m, [(o.u(-7.4), 3.2, -.2), (o.u(3.4), 3.2, -.2)], .13, 2.2); H_.pipe(m, [(o.u(-5.2), .1, -.075), (o.u(-5.2), 3.1, -.075)], .06, 1.4); K.wheel(m, (o.u(-5.2), 1.2, -.12), "z", .11, .012); [H_.pipe(m, [(o.u(2.2 + .2 * i), .2, -.07), (o.u(2.2 + .2 * i), 3.1, -.07)], .035, 1.3) for i in range(3)]


def basins(m):
    """What makes them settling tanks: chains with boards that pushed the mud along, the lines they drew, a tide mark for every level at
    which the water stood, rings round the round ones."""
    for x0, x1, z0, z1, d in ((-13.7, -9.9, -41, -20.4, 1.6), (-30.3, -26.4, -41, -19, 1.2), (-25.2, -20.7, 19.4, 38, 2.0), (2.8, 7.4, 19, 34.4, 1.6), (14.8, 19.2, 19, 37, 1.6), (14.8, 19.4, 1.8, 11.4, 1.2), (-5.1, -1.3, 2.9, 11.4, 2.0), (-5.1, -1.3, -11.4, -2.9, 2.0)):
        K.flights(m, x0, x1, z0, z1, -d); 0
    for x, z, d in ((25, -30, 2.0), (-31, 0, 1.6)): K.rings(m, x, z, -d + .02, (2.2, 4.1, 4.9, 6.4, 9.6)); K.rings(m, x, z, -d + .015, (3.4, 5.7, 7.0), "silt", .5)
    for k, d in DEEP.items():
        (x0, x1), (z0, z1) = COL[k[0]], ROW[int(k[1])]
        for a, b, o in (((x0, z0), (x1, z0), (0, 1)), ((x0, z1), (x1, z1), (0, -1)), ((x0, z0), (x0, z1), (1, 0)), ((x1, z0), (x1, z1), (-1, 0))):
            K.band(m, a, b, o, -d * .55, .13, "drift", .35, 1.6, True, 3)


def walks(m):
    """Along the walks: the dosing line on its saddles, a lamp post or two, blades leant on a wall that once were weirs."""
    for x, z0, z1 in ((-19.3, 19.6, 41.2), (-14.6, -11.2, 3.8), (13.5, -11.4, 1.0)):
        F.pipe(m, [(x, .17, z0), (x, .17, z1)], .075, 3.1); F.pipe(m, [(x + .22, .13, z0), (x + .22, .13, z1)], .04, 2.3); [m.box((x - .13, 0, z - .07), (x + .34, .13, z + .07), .02, "cast", skip="b") for z in np.arange(z0 + 1.2, z1, 5.0)]
        for z in np.arange(z0 + 3.4, z1 - 1, 11.0): flange(m, (x, .17, z), "z", .075, .07, 1.7, False); m.tube([(x, .2, z + .25), (x, .36, z + .25)], .02, 5, "steel"); m.tube([(x + .09 * math.cos(a), .36, z + .25 + .09 * math.sin(a)) for a in np.arange(0, 6.2, 1.05)], .012, 3, "steel", True, closed=True)
    # the court by the hut: piers, three blind outlets and what ran out of them, a tide line; stop-planks leaning
    for z in (9.2, 11.4, 13.0, 14.6, 16.8): K.rib(m, "z", z, 44.0, -1, 0, 2.05, .34, .10, 0, .36)
    for z in (10.3, 15.7): K.flap(m, 44.0, 1.25, z, W, .36, m.rng.uniform(3, 14), .05); K.leak(m, 43.985, .95, z, W, .8, .22)
    K.band(m, (44.0, 8.6), (44.0, 17.4), (-1, 0), 1.7, .22, "weed", .2, .6, beard=.9); K.band(m, (47.4, 18.0), (56, 18.0), (0, 1), 1.75, .22, "weed", .2, .6, beard=.8); K.band(m, (47.4, 17.4), (56, 17.4), (0, -1), 1.75, .22, "weed", .2, .9)
    for x in (48.0, 50.2, 53.2, 55.6): K.rib(m, "x", x, 18.0, 1, 0, 2.05, .34, .10, 0, .36)
    # where the walks cross and before the hut: the drain with its grids, one lifted out and left; the hose they washed the walks with; spare weir boards
    for a, b in (((9.1, 21.6), (9.1, 12.6)), ((41.3, 21.4), (41.3, 7.4))): K.grating(m, a, b, .5, .012)
    m.push(10.2, .03, 17.3, 24, ); m.box((-.55, 0, -.25), (.55, .04, .25), .006, "steel"); [m.box((-.5, .035, z - .012), (.5, .05, z + .012), 0, "steel", near=True) for z in np.arange(-.2, .21, .08)]; m.pop()
    for x, z, k in ((10.9, 15.7, 1),):
        u = np.arange(0, 13.2, .44); R_ = .36 + .022 * u + .05 * np.sin(u * 1.37 + 1); P = np.c_[x + R_ * np.cos(u), .035 + .02 * (np.sin(u * .5) > .3) + .012 * np.sin(u * 1.1), z + k * R_ * np.sin(u)]; e = P[-1]
        v = np.linspace(0, 1, 17)[1:]; Q = np.c_[e[0] - 1.4 * v - .5 * np.sin(v * 5.2), np.full(16, .035), e[2] + k * 3.8 * v]; Q[:, 0] += .5 * np.sin(5.2) * v; m.tube([*P, *Q], .03, 6, "rubber", True); e = Q[-1] + (1.4, 0, -k * 3.8)
        m.lathe((e[0] - 1.4, .05, e[2] + k * 3.8), "z", [(-.09, .0), (-.09, .05), (.09, .05), (.09, 0)], 8, "steel", True)
    for i, (dx, dz, a) in enumerate(((0, 0, 0), (.05, .02, 1.5), (-.04, .03, -1), (.10, -.03, 6))): K.plank(m, 43.2 + dx, .035 + .055 * i, 13.0 + dz, 2.6 - .2 * (i == 3), .3, .05, 90 + a)
    for x, z, rx, rz in ((-55.75, -13, .55, 3.4), (-59.3, -16.6, .5, 3.0), (-55.8, -20.6, .5, 2.6)): m.heap(x, z, rx, rz, .1, -2.8, "silt", 0, 16, 3)
    # the gallery: a tray of cables, droppers with their cocks, wrack over the main, boards to walk on
    K.band(m, (-59.6, -23.6), (-59.6, -9.2), (1, 0), -1.15, .24, "weed", .15, .5, beard=.9); K.band(m, (-55.4, -23.6), (-55.4, -11.2), (-1, 0), -1.55, .2, "weed", .2, .5, beard=.9); K.band(m, (-59.6, -23.6), (-59.6, -9.2), (1, 0), -.72, .10, "drift", .3, .9); K.drape(m, (-55.7, -1.1, -23), (-55.7, -1.1, -12), .22, 9, (.25, .8))
    F.bundle(m, [[(-59.5, -.62 - .085 * k, -23.7), (-59.5, -.62 - .085 * k, -9.3)] for k in range(3)], .032, [((-59.52, -.72, z), (.07, .17, .02)) for z in np.arange(-23, -9.4, 1.7)])
    for z in (-21.6, -18.2, -14.6): m.tube([(-55.7, -1.1, z), (-55.7, -.35, z)], .07, 8, "steel"); K.wheel(m, (-55.95, -.78, z), "x", .13); m.tube([(-55.7, -.78, z), (-55.95, -.78, z)], .02, 5, "steel", True)
    for z0, z1, x, a in ((-23.4, -20.6, -57.3, 1.5), (-20.4, -17.4, -57.5, -2), (-16.9, -14.0, -57.25, 2.5), (-13.6, -11.0, -57.45, -1)):
        SH.deck(m, x, -2.8, (z0 + z1) / 2, 90 + a, z1 - z0)


def works(s, m):
    """What makes the ponds a waterworks: arms, bridges and pipes on the outside; beds, launders and backwash pipes in the hall."""
    H = 8; K.finish(s, m); K.launders(s, m)
    K.clarifier(m, 25, -30, 7.6, -2.0, 1.8, 180, 8.6); K.clarifier(m, -31, 0, 7.6, -1.6, 1.8, 0, 8.6)
    for (x0, x1), z in ((COL["b"], -1), (COL["c"], 29.6)):     # the scraper bridges hang in bows
        for sg in (-1, 1): K.bow(m, (x0 - 1.5, 3.62, z + sg * 1.46), (x1 + 1.5, 3.62, z + sg * 1.46), 3.7, 1.0, .13, 10)
        for u in (.3, .5, .7): x = x0 + (x1 - x0) * u; y = 3.62 + 1.0 + 2.7 * (1 - (2 * ((x - x0 + 1.5) / (x1 - x0 + 3)) - 1) ** 2) ** .8; K.bar(m, [(x, y, z - 1.46), (x, y, z + 1.46)], .12, .1)
        m.box(((x0 + x1) / 2 - 1.1, 2.75, z - .8), ((x0 + x1) / 2 + 1.1, 3.3, z + .8), .06, "steel", base=1, skip="")
    K.gauntry(m, [(-46.9, -15), (43.4, -15), (43.4, -37), (48.2, -37)], 5.0)
    for x, z in ((-17, -15), (11, -15), (-17, 15), (11, 15)):      # the crossings: valve floors, three spindles on each roof
        for k in (-1.7, 0, 1.7): K.headstock(m, x + k, 3.48, z + (1.6 if z > 0 else -1.75), 1.0 + .5 * m.rng.uniform(), .55, 0 if z < 0 else 180, .3, .9)
        m.box((x - 2.5, 2.62, z - 2.62), (x + 2.5, 2.98, z - 2.38), .03, "steel", skip="t"); m.box((x - 2.5, 2.62, z + 2.38), (x + 2.5, 2.98, z + 2.62), .03, "steel", skip="t")
        for a, b in ((-1, 1), (1, -1)): m.tube([(x + a * 2.5 - .15 * a, .02, z + b * 1.98), (x + a * 2.5 - .15 * a, 3.0, z + b * 1.98)], .06, 7, "steel")
    for a, b in (((-16.6, -11.4), (-16.6, 11.2)), ((-16.6, 19), (-16.6, 41)), ((10.6, -11.4), (10.6, 11.4)), ((10.6, 24), (10.6, 41)), ((-38, -13.2), (-21, -13.2))): K.grating(m, a, b, .7)
    # the hall, outside: pipes on brackets, louvres, ladders, rain pipes
    w = {q["at"]: q for q in s.walls if q["name"] == "hall_wall"}
    K.panels(m, w[-47], (-28, -8.9, 12, 20, 29.8), 1, 4.4, 7.0, 2.6, ("louvre", "blind", "louvre", "blind", "louvre")); K.panels(m, w[-68], (-24, -16, -8, 0, 18, 25.6), -1, 3.4, 6.9, 4.4, ("louvre", "blind", "blind", "blind", "louvre", "blind")); K.panels(m, w[-32], (-61, -52), -1, 3.4, 6.9, 3.6, "louvre"); K.panels(m, w[32], (-61.6, -57.5), 1, 3.6, 6.9, 2.4, "louvre")
    K.pipe_run(m, [(-46.3, 3.3, -31.4), (-46.3, 3.3, -23.4), (-46.3, 5.6, -23.4), (-46.3, 5.6, -17), (-46.3, 5.6, -15.4)], .2, (1, 0)); K.pipe_run(m, [(-46.3, 3.2, 18), (-46.3, 3.2, 23.2)], .2, (1, 0)); K.pipe_run(m, [(-46.3, 3.2, 27.2), (-46.3, 3.2, 31.8)], .2, (1, 0))
    for z, k in ((-32, 0), (-10.9, 1), (1.3, 0), (16, 1), (22.7, 0)): K.downpipe(m, -46.7, z + .02 + (.5 if z == -32 else 0), E, 6.9, broken=bool(k))
    for z in (-24, -8, 10, 26): K.downpipe(m, -68.3, z + .55, W, 6.9, broken=z == -8)
    K.ladder(m, -46.7, 3.1, 30.9, E, 5.2); K.ladder(m, -49, 3.1, -32.3, N, 5.2)
    # inside: the backwash main on both sides with a branch and a valve for every bed
    for z0, z1 in ((-31.6, -6.5), (-5.5, 15.5), (16.5, 31.6)):
        for x, o in ((-67.2, 1), (-47.8, -1)):
            K.pipe_run(m, [(x, 4.9 if o < 0 else 2.9, z0), (x, 4.9 if o < 0 else 2.9, z1)], .3, (o, 0), 4.2)
    for x0, x1, z0, z1 in ((-65.6, -60.6, -30, -23), (-65.6, -60.6, -20.6, -13.6), (-65.6, -60.6, -3.6, 4), (-65.6, -60.6, 19, 28.6)):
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
    K.goose(m, 55.4, 4.45, -7.2, 2.4, .28, 0, .5); K.goose(m, 54.2, 4.45, -7.2, 1.9, .28, 0, .5); hut_ladder(m); K.stack(m, 44.6, 3.6, 4.45, .32, 3.6)
    for ax, at, a0, a1 in (("z", 44.3, 8.6, 17.4), ("x", 17.7, 47.4, 56), ("z", 55.7, 11, 17.4)): K.flume(m, ax, at, a0, a1, 2.5)
    K.pipe_run(m, [(47.6, 1.95, 18.12), (55.8, 1.95, 18.12)], .06, (0, 1), 1.8, 7, False); K.pipe_run(m, [(43.88, 1.95, 8.8), (43.88, 1.95, 17.2)], .06, (-1, 0), 1.8, 7, False)
    for q in ((48.6, 17.7, S), (51.7, 17.7, S), (54.6, 17.7, S)): K.flap(m, q[0], 1.45, 18.0, S, .34, m.rng.uniform(4, 16), .04)
    for z in (10.4, 13, 15.8): K.headstock(m, 44.3, 2.5, z, 1.1, .5, W, .26, .8)
    for x in (49.8, 53): K.headstock(m, x, 2.5, 17.7, 1.1, .5, S, .26, .8)
    # every sluice: a wheel you can read, a weed beard on the head
    K.lattice(m, (53.0, 15.0, -36.9), (56.8, 15.0, -36.4), 1.0, .08); K.lattice(m, (53.0, 15.0, -38.1), (56.8, 15.0, -37.6), 1.0, .08); m.box((52.6, 14.95, -38), (57.2, 15.02, -36.5), .01, "steel", skip="")

"""Pumphouse Nine: a sealed hall round three pumps, their pipes going out overhead to the tanks, a surge tower beside it and
a flooded cellar below, which the outlet channel opens at low water. Ground 0 m, the zero of the tide."""
import math
import numpy as np
from place import Site
from inland_lights import hang_lights
import dress as D
from pieces import drifts, links, shelter, wall
import works as K
import shells as SH
import fittings as F
import halls_kit as H_
from causeway import W, E, N, S, bend, cast_tower, cowl, flange, hollow, litter, loft, octagon, rail, road, stairs, big_roof

PUMPS = (-7.6, 0.0, 7.6)                                    # z of the three pumps and their pipes
PX, HIGH, LOW, R = -6.5, 5.4, 1.3, 1.1                       # x of the pumps, the pipes' middle in the hall and outside, their radius


def tank(s, x, z, r, h, y=0):
    """An eight-sided tank: four boxes make its body exactly."""
    n = 2 * r * math.tan(math.pi / 8)
    s.at("tank", "concrete", x, z, 2 * r, n, h, y, r=r); s.at("tank_side", "concrete", x, z, n, 2 * r, h, y, draw=False)
    for a in (45, 135): s.turn("tank_side", "concrete", x, z, 2 * r, n, h, a, y, draw=False)


def layout():
    K.NEW[0] = True; s = Site("pumphouse", "Pumphouse Nine", 0, -45, 45, -40, 40, floor=-4.4)
    H = 10
    # --- The cellar, 3.6 m down, and the outlet channel that leads into it ---
    s.cut(9, 12, -9, -.6, -3.6)                             # the well of the stairs
    s.cut(-.2, 4.2, -3, 3, -3.6)                            # the open shaft in the middle of the hall
    s.cut(-12, 12, -9, 9, -3.6, True)
    s.cut(-8.4, -4.4, 9, 16, -3.6, True); s.cut(4, 8, 9, 16, -3.6, True)      # two outlets under the south wall
    s.cut(-9, 9, 16, 24, -3.6)                              # the pool
    s.cut(4, 9, 24, 40, -3.6)
    s.ramp("ramp", 4, 9, 24, 40, -3.6, 0, "z", base=-4)
    stairs(s, 9, 12, -6.4, -.6, -3.6, 0, "z")
    s.box("slab", "concrete", -9.4, 9.4, 18.4, 21.4, -.4, .03); s.box("slab", "concrete", 3.6, 9.4, 29, 32, -.4, .03)
    for x in (-6.4, 6): s.box("outlet_beam", "concrete", x - 2, x + 2, 12.4, 13.6, -.8, -.3)
    for x in (-9.4, -3.4, 6.6):
        for z in (-5.2, 5.2): s.box("cellar_pier", "concrete", x - .6, x + .6, z - .6, z + .6, -3.6, -.3)
    s.box("cellar_wall", "concrete", -4.6, -4.0, 1.5, 9, -3.6, -.3); s.box("cellar_wall", "concrete", -12, -7.8, 1.2, 1.8, -3.6, -.3)     # a store behind two walls, two ways in
    s.box("cellar_pump", "hull", 7.2, 10.8, 1.6, 4.4, -3.6, -1.2)
    for z in (-3.2, 3.1): rail(s, -.2, 4.2, z, z + .1)
    rail(s, 4.2, 4.3, -3.1, 3.1); rail(s, 12, 12.1, -9, -.6); rail(s, 8.9, 9, -9, -.6); rail(s, 9, 12, -9.1, -9)

    s.box("trash_rack", "thin", -8.4, -6.6, 15.66, 15.86, -3.6, -.3)

    # --- The hall ---
    s.surface(-45, 45, -40, 40, "silt"); s.surface(-19, 27, -16, 17, "floor"); s.surface(20, 32, -38.6, 38.6, "floor"); s.surface(-12, 14, 13, 27, "floor")
    s.wall("hall_wall", -17, 17, -13, -13, H, [(-8.4, 4, 4), (6, 1.2, 2.2)]); s.wall("hall_wall", -17, 17, 13, 13, H, [(-.2, 3, 2.6)])
    s.wall("hall_wall", -17, -17, -13, 13, H, [(-3.8, 2, 2.4), *[(z, 2.4, HIGH + 1.2, HIGH - 1.2) for z in PUMPS]]); s.wall("hall_wall", 17, 17, -13, 13, H, [(-9, 1.2, 2.2), (1.4, 2, 2.4), (8, 1.2, 5.8, 3.6)])
    s.box("hall_roof", "roof", -17.3, -.8, -13.3, 13.3, H, H + .6); s.box("hall_roof", "roof", 5.2, 17.3, -13.3, 13.3, H, H + .6)
    s.box("hall_roof", "roof", -.8, 5.2, -13.3, -4, H, H + .6); s.box("hall_roof", "roof", -.8, 5.2, 4, 13.3, H, H + .6)       # open over the shaft: the hatch the pumps came in by
    s.at("hatch_plate", "concrete", -28, 24.6, 6, 8, 1.0)
    for z in PUMPS:
        s.at("pump", "concrete", PX, z, 3.6, 3.6, 4.6, open=z > 5)
        s.box("riser", "hull", -11.6, -9.2, z - 1.2, z + 1.2, 0, HIGH - 1.2); s.box("pipe_over", "hull", -17.6, -9.2, z - 1.1, z + 1.1, HIGH - 1.1, HIGH + 1.1, draw=False)
    # galleries: north and east, the control room in the corner, and a way down on the south side
    s.box("walkway", "walk", -2, 16.7, -12.7, -10, 3.4, 3.6); s.box("walkway", "walk", 13.8, 16.7, -10, 4.6, 3.4, 3.6); s.box("walkway", "walk", -3.6, 6.4, 9.6, 12.7, 3.4, 3.6)
    rail(s, -2, 13.8, -10, -9.9, 3.6); rail(s, 13.7, 13.8, -10, 3, 3.6); rail(s, -3.6, 6.4, 9.5, 9.6, 3.6)
    for x in (-1.4, 6.4, 13.2): s.at("walkway_post", "concrete", x, -10.4, .8, .8, 3.3)
    s.at("step", "concrete", -3.0, -11.5, 2, 2, 2.4); s.at("step", "concrete", -4.7, -11.5, 1.4, 2, 1.2); s.at("step", "concrete", -4.6, 11.4, 2, 2, 2.4); s.at("step", "concrete", -6.3, 11.4, 1.4, 2, 1.2)
    s.box("control_floor", "roof", 6.4, 16.7, 4.6, 12.7, 3.1, 3.6)
    s.wall("control_wall", 6.4, 16.7, 4.9, 4.9, 3.0, [(15.2, 1.2, 2.2)], t=.4, y=3.6, foot=-6); s.wall("control_wall", 6.6, 6.6, 5.1, 12.7, 3.0, [(11, 1.2, 2.2)], t=.4, y=3.6, foot=-6)
    s.box("roof", "roof", 6.2, 16.7, 4.5, 12.7, 6.6, 7.0)
    s.wall("control_wall", 6.4, 16.7, 4.9, 4.9, 3.1, [(9.6, 1.2, 2.2)], t=.4); s.wall("control_wall", 6.6, 6.6, 5.1, 12.7, 3.1, [(11, 1.2, 2.2)], t=.4)       # the valve room under it
    s.box("valve_bank", "thin", 11, 14.6, 7.9, 8.9, 0, 2.4); s.box("console", "concrete", 9.2, 13.6, 8.4, 9.4, 3.6, 4.8)
    # what the last crew left: the fourth pump's wheel still hangs on its chain over the hatch, its housing waits by the wall
    I = dict(drift=0, sink=0); SH.place(s, "site_pump_impeller", 2.0, 6.0, 12, **I); SH.place(s, "site_pump_housing", 14.4, -3.2, 90, **I); SH.place(s, "hall_winch", .8, -7.6, 4, **I); SH.place(s, "hall_duct_covers", -13.8, 3.8, 8, **I)
    for q in (("hall_valve_block", 9.4, -11.4, 0), ("hall_oilskins", 9.8, -9.3, 180), ("trace_tool_cart", -1.6, 7.4, 200), ("trace_workbench", 8.4, 3.9, 0), ("prop_barrel_a", 16.0, -5.6, 0)): SH.place(s, *q, **I)
    for q in (("trace_ladder", -13.6, 6.9, 78), ("trace_lamp_stand", -4.2, 5.2, 150), ("trace_plate_water", 12.7, -.2, 180), ("trace_meal", 14.6, .5, 70)): SH.place(s, *q, solid=q[0].endswith("stand"), **I)
    # the control room and the valve room, as they were left; two cabinets of switches against the block's north side
    for q in (("hall_switch_cabinet_a", 10.1, 5.5, 180, 3.6), ("hall_switch_cabinet_b", 11.4, 5.5, 180, 3.6), ("hall_switch_cabinet_a", 12.2, 4.28, 0, 0), ("hall_switch_cabinet_a", 13.44, 4.28, 0, 0), ("prop_barrel_a", 7.4, 5.7, 20, 0), ("town_stool", 11.0, 10.3, 30, 3.6)): SH.place(s, *q, **I)
    for q in (("town_radio", 12.8, 9.2, 10, 4.8), ("town_kettle", 9.7, 9.2, 60, 4.8)): SH.place(s, *q, solid=False, **I)
    SH.place(s, "hall_test_desk", 13.75, 12.2, 0, 3.6, **I); K.gauges(s, 11.2, 12.4, "x", 3.6); SH.place(s, "trace_waders", -3.4, 2.4, 40, -3.6, solid=False, **I); SH.place(s, "prop_barrel_b", 3.2, 4.8, 80, -3.6, drift=0)

    # --- The surge tower: a shaft open to the sky ---
    for a in ((17.3, 25.3, -13, -13), (17.3, 25.3, -5, -5)): s.wall("tower_wall", *a, 20, [(21.3, 1.2, 2.2)] if a[2] == -13 else (), t=.8)
    s.wall("tower_wall", 24.9, 24.9, -12.6, -5.4, 20, [(-9, 1.2, 2.2)], t=.8); s.wall("tower_wall", 17.65, 17.65, -12.6, -5.4, 20, [(-9, 1.2, 2.2)], t=.7)
    s.box("tower_head", "concrete", 16.5, 26.1, -13.8, -12.2, 20, 23.6); s.box("tower_head", "concrete", 16.5, 26.1, -5.8, -4.2, 20, 23.6, draw=False); s.box("tower_head", "concrete", 16.5, 18.1, -12.2, -5.8, 20, 23.6, draw=False); s.box("tower_head", "concrete", 24.5, 26.1, -12.2, -5.8, 20, 23.6, draw=False)
    s.box("surge_pipe", "hull", 21.8, 24.2, -7.8, -5.4, 0, 13)

    # --- Outside: the three pipes, the middle one broken, and the tanks ---
    for z, runs in zip(PUMPS, (((-31, -18.2),), ((-23.8, -18.2), (-36, -29.6)), ((-36, -18.2),))):
        for a, b in runs: s.box("pipe", "hull", a, b, z - 1.2, z + 1.2, 0, 2.5, end=(a == -23.8, b == -29.6))
        s.box("pipe_down", "hull", -20.4, -18.0, z - 1.1, z + 1.1, 2.5, 6.6, draw=False)
    for a in ((-34.2, -31, -8.8, -6.4), (-34.4, -31.8, -13.4, -8.8), (-38.2, -36, -1.2, 8.8)): s.box("pipe_end", "hull", *a, 0, 2.5, draw=False)
    s.box("pipe_end", "hull", 36.8, 38, -17, -13.4, 0, 1.5, draw=False)
    s.at("step", "concrete", -26, 9.8, 2, 1.8, 1.2); s.at("step", "concrete", -26, 5.4, 2, 1.8, 1.2)       # over the south pipe
    tank(s, -38.5, 3.8, 3.4, 7); tank(s, -36, -18, 4.2, 8.5); tank(s, 37.4, -21, 4.2, 8.5); tank(s, 37.6, -10.4, 3.4, 7); tank(s, 37.4, 22, 4.0, 5.5)
    s.box("bund", "concrete", 31.6, 32.2, -26, -5.4, 0, 1.2); s.box("bund", "concrete", 32.2, 38, -5.9, -5.3, 0, 1.2)
    s.box("parapet", "concrete", -9.6, 3.4, 24.3, 24.9, 0, 1.2); s.box("parapet", "concrete", -10, -9.4, 16, 24.9, 0, 1.2); s.box("parapet", "concrete", 9.4, 10, 21.4, 28.6, 0, 1.2)
    shelter(s, "torn", -17, -24, 6, 5); shelter(s, "vault", 27, 11, 5, 5, "z"); shelter(s, "ribbed", -14, 32, 6, 5); shelter(s, "vault", 35, 33, 5, 5); s.canopy(9, -31, 5, 5); shelter(s, "torn", -1.6, 34.6, 5, 5)
    # north yard: parts of the pumps, laid out to be mended
    SH.place(s, "site_pump_housing", 3.2, -20.2, 8, sink=.1); SH.place(s, "hall_drain_pump", 5.8, -19.6, 160); SH.place(s, "site_pump_impeller", -6.6, -21.8, 0, sink=.22); SH.place(s, "prop_pipe_bend", 2.4, -36, 20); SH.place(s, "prop_pump", -26, -33, -12); wall(s, "course", -6, -33); wall(s, "broken", 16, -27, "z"); wall(s, "sunk", -41, -30, "z"); wall(s, "broken", -26.6, -15.4, "z", 2)
    # against the hall: raking piers, the transformer that fed the pumps, the pipe bridge from the tower to the tanks
    K.rakes(s, "x", -13.3, -1, (-15.8, -12.2, -4, .9), 8.4); K.rakes(s, "x", 13.3, 1, (-15.6, -11.2, 11.2, 15.6), 8.4); K.rakes(s, "z", -17.3, -1, (3.8, 11.6), 8.4); K.rakes(s, "z", 17.3, 1, (4.4, 11.6), 8.4)
    K.transformer(s, 11.4, -16.6); K.trestle(s, 30.7, -10.4, 5.2, "x", 1.05, .6); K.valve_pit(s, 14.6, -20.6, "x", 2.8)
    # the road in the east
    SH.place(s, "site_causeway_barrier", 25.6, -31.2, -8); SH.place(s, "prop_junction_box", 29.6, -17.6, 90); K.stoplogs(s, 24.2, -1.2, "x", 3.4); SH.place(s, "hall_valve_block", 21, 4.2, 90); wall(s, "sunk", 30.4, 1.6, "z"); SH.place(s, "prop_slab", 30.6, 21, 6); K.standpipes(s, 19, 24, "z", 3); wall(s, "broken", 16, 34); SH.place(s, "site_causeway_lorry", 31.6, 27.6, 100, sink=.12); SH.place(s, "prop_barrel_b", 29.4, 31.6, 30)
    SH.place(s, "prop_pipe_straight", 40.4, 5, 4, sink=.12); wall(s, "course", 41, 12, "z")
    # south and west: pipes that were never laid, and what the water left at the outlet
    SH.place(s, "prop_pipe_broken", 18.4, 17.2, 172); SH.place(s, "prop_pipe_broken", 24.0, 33, 84, sink=.16); K.standpipes(s, -22, 14.6, "x", 3); SH.place(s, "prop_valve", -16, 18, 30); wall(s, "course", -19, 24, "z"); wall(s, "sunk", -30, 35); SH.place(s, "prop_sinker_a", -39, 28, 70); wall(s, "broken", -39, 15); SH.place(s, "prop_pipe_bend", -41, -5, 100); SH.place(s, "prop_pipe_straight", -28.6, 28.6, -14, sink=.1); SH.place(s, "prop_pipe_straight", -29.6, 30.6, -9, sink=.42)
    SH.place(s, "prop_grille", 11.25, 24.2, 82); SH.place(s, "relic_pod_half", 20.6, 29.8, 64, sink=.12); SH.place(s, "prop_sluice_plate", -12, 21.6, 96); SH.place(s, "prop_anchor", 40.6, 27.8, 140); SH.place(s, "prop_cable_end", -36, -6.4, 160)
    # who was here since
    for q in (("trace_tool_cart", -23.4, -14.6, 20), ("trace_lamp_stand", -29.4, -2.4, 40), ("trace_meal", -15.2, 31.4, 15), ("trace_waders", -16.0, 32.8, 200), ("trace_plate_arrow", -20.6, -32.6, 262), ("trace_plate_water", 10.8, 26.8, 90), ("trace_plate_tally", -13.6, -22.0, 180), ("trace_stakes", -24.8, 25.4, 60), ("prop_chain_pile", 6.4, -22.0, 0), ("prop_net_heap", 17.2, 28.2, 30), ("old_shells", 22.2, 9.8, 0), ("trace_cairn", 33.2, -32.6, 0)): SH.place(s, *q, solid=q[0] in ("trace_tool_cart", "trace_lamp_stand", "trace_cairn"), drift=0)
    open_ = [(43.5, -40), (28.5, -25), (28.5, 14), (24, 24), (27, 40)]
    road(s, open_, seed=8, across=1, w=4.4, keep=.85, clear=[(24, 31, 7, 14)])

    # --- Loot, machines ---
    s.loot("sealed_case", -10.6, 8.4, -3.6, yaw=6, tier=3, label="sealed store", supply=True); s.loot("safe", -9.4, 2.11, -3.6, yaw=S, tier=3, label="sealed store", supply=True)
    s.loot("switch_cabinet", -11.74, 5, -3.6, yaw=E, tier=3, label="optics"); s.loot("stores_box", 11.1, 8.55, -3.6, yaw=-3, tier=3, label="pump parts", supply=True)
    s.loot("wood_crate", -11.3, -8.5, -3.6, yaw=175, tier=2, label="pump parts", supply=True); s.loot("cargo_box", 1.6, 8.3, -3.6, yaw=3, tier=2, label="valves")
    s.loot("steel_drum", 23.95, -11.5, yaw=97, tier=2, label="any", supply=True); s.loot("sealed_case", 15.9, 12.3, 3.6, tier=2, label="optics", supply=True)
    s.loot("chart_drawers", 8.6, 12.315, 3.6, yaw=N, tier=2, label="ledger"); s.loot("safe", 16.39, 6.7, 3.6, yaw=W, tier=2, label="optics")
    s.loot("stores_box", 15.8, 12.3, yaw=-3, label="valves, tools", supply=True); s.loot("tool_drawers", 8.6, 12.44, yaw=N, label="tools")
    s.loot("wall_box", 11.4, -12.57, 3.6, yaw=S, label="any", supply=True); s.loot("wood_crate", -15.7, 12.2, yaw=4, label="pump parts")
    s.loot("steel_drum", -18.4, -22.7, yaw=12, label="any", supply=True); s.loot("wood_crate", 35.9, 34.2, yaw=-7, label="any", supply=True)
    s.loot("cargo_box", 40.4, -15.6, yaw=86, label="any", supply=True)
    s.thing("bodkin_round", 13, 11.4, count=24); s.thing("fog_pot", 12, 7, 3.6); s.thing("stim", -6.6, 6.6, -3.6); s.thing("bandage", -14, 32, count=2); s.thing("limpet_charge", 10.4, 6.4, -3.6, 1); s.thing("scupper_round", 21, -8.6, count=12)
    s.post("pumphouse drover", "Drover", 28, -20, yaw=S, route=[(24.4, 1.4), (22, 19), (14, 19), (22, 21), (28.4, 17), (28.6, -4)])
    s.post("pumphouse hall picker", "Picker", 3, -5.2, yaw=W, route=[(-2.6, -4), (-2.4, 4.8), (6.6, 3.8), (7, -5.4)])
    s.post("pumphouse pipe picker", "Picker", -26.6, -3.8, yaw=E, route=[(-19.6, -3.8), (-26.6, -3.6), (-26.8, 3.4), (-20, 3.8)])
    s.post("pumphouse cellar picker", "Picker", 5, -7, -3.6, yaw=W, route=[(-7.6, -7.4), (-7, -1), (5, 0), (6, 12)])
    s.post("pumphouse lark", "Lark", -4, 27, 11, yaw=N)

    # --- Rooms, lamps ---
    s.room("Pump hall", -16.7, 16.7, -12.7, 12.7, 0, 10); s.room("Control room", 6.8, 16.7, 5.1, 12.7, 3.6, 6.6); s.room("Valve room", 6.8, 16.7, 5.1, 12.7, 0, 3.1); s.room("Cellar", -12, 12, -9, 9, -3.6, -.3); s.room("Outlet west", -8.4, -4.4, 9, 16, -3.6, -.3); s.room("Outlet east", 4, 8, 9, 16, -3.6, -.3); s.room("Surge tower", 18, 24.5, -12.6, -5.4, 0, 19, "dim")
    for x, z in ((-13.4, -4), (-13.4, 9.6), (8.6, -6.4), (9.4, 2)): s.lamp(x, 8.4, z, 17, 19)
    s.lamp(-2.6, 8.4, 0, 17, 17); s.lamp(-2.4, 8.4, -8.4, 17, 17); s.lamp(-2, 8.4, 8, 15, 17); s.lamp(11.6, 2.95, 7, 6, 9); s.lamp(11.6, 6.45, 6.9, 7, 10); s.lamp(9.4, 6.45, 10.8, 6, 9); s.lamp(14.6, 2.95, 10.4, 5, 8); s.lamp(-10.8, -.42, 4.6, 10, 10); s.lamp(-6.6, -.42, -3.4, 10, 11); s.lamp(4, -.42, -6.2, 10, 11); s.lamp(9, -.42, 7, 8, 9); s.lamp(6, -.42, 11, 5, 8)
    s.lamp(-17, 2.8, -24, 3, 7); s.lamp(35, 2.8, 33, 3, 7)
    for x, y, z, w in ((-11.1, 3.2, -13.47, N), (2.2, 3.2, 13.47, S), (17.47, 3.2, 3.2, E), (-17.47, 3.2, -2.2, W), (25.4, 3.1, -7.6, E), (6.6, 3.1, -13.47, N), (9.2, 3.0, -12.6, S), (22.6, 3.1, -12.53, S), (-1, -1, 16.06, S), (-16.64, 3, -9.9, E)): s.lamp(x, y, z, 3, 8, down=False, mount="wall", yaw=w)

    # --- For check.py ---
    s.routes = [("open", "Quick and open", [(43, -39), (28.5, -25), (28.5, -3), (24.4, 7), (24, 24), (27, 39)]),
                ("covered", "Covered and slow", [(-22, -39), (-17, -24), (-12, -16), (-8.4, -13), (-4.7, -11.5, 1.2), (-3, -11.5, 2.4), (2, -11.4, 3.6), (15.2, -11, 3.6), (15.2, 6, 3.6), (7.4, 11, 3.6), (0, 11, 3.6), (-6.3, 11.4, 1.2), (-.2, 13), (12, 17), (13, 39)]),
                ("low", "Low water only", [(6.5, 39, -.2), (6.5, 25, -3.4), (6, 17, -3.6), (6, 10, -3.6), (0, 6, -3.6), (-6, 2, -3.6), (-9.6, 5, -3.6), (-6, 2, -3.6), (4, -7.4, -3.6), (10.5, -7.6, -3.6), (10.5, 0), (15, 1.4), (22, 1.4)])]
    s.zones = [("Pump hall", -16.4, 16.4, -12.4, 12.4), ("Pipes", -36, -17.6, -13, 13), ("South yard", -20, 24, 25, 39), ("East road", 18, 31, -30, 30), ("North yard", -30, 20, -39, -14)]
    s.upper = [("Cellar", -11.8, 11.8, -8.8, 8.8, -2.1), ("Control room", 7, 16.5, 5.3, 12.5, 5.1), ("Pool", -8.8, 8.8, 16.2, 23.8, -2.1)]
    s.shot("front", (-29, 1.8, 20.4), (-13, 5.4, 2), 70, 9); s.shot("hall", (15.4, 1.7, .4), (-9, 3.8, .6), 74, 9); s.shot("pipes", (-28.4, 1.75, -13.2), (-17, 3.6, .6), 74, 9); s.shot("cellar", (4.4, -1.9, -7.9), (-6, -2.35, 3.8), 75, 9)
    s.shot("outlet", (7.6, -1.85, 23.7), (-2.6, -1.75, 12.6), 74, 9); s.shot("gallery", (-1.4, 5.3, -11.4), (4, 2.6, 6), 72, 9); s.shot("tower", (41, 1.8, -35), (20, 7, -8), 62, 9); s.shot("over", (-50, 32, 48), (0, 2, 0), 52, 9)
    return s


# --- Looks ---------------------------------------------------------------------------------------------------------------
def run(m, x0, x1, y, z, r=R, base=-3.2):
    """A straight pipe along x with rings and a seam of dirt below."""
    m.lathe((0, y, z), "x", [(x0, r), (x1, r)], 22, "steel")
    n = max(1, round((x1 - x0) / 4)); xs = np.linspace(x0, x1, n + 1)
    for x in xs[1:-1]: flange(m, (x, y, z), "x", r)
    if x1 - x0 > 3 and base < 0:                              # a clad sleeve on every second length: pale half shells with a seam
        with SH.on(m, (x0 + x1) / 2, 0, z, 0, 0) as k:
            for a, b in list(zip(xs, xs[1:]))[::2]: c = (a + b - x0 - x1) / 2; e = min(1.15, (b - a) / 2 - .35); g = lambda u, q: [(u, y + p[0], p[2]) for p in SH.gon(q, 0, 14)]; k.clad([g(c - e, r + .035), g(c, r + .035), g(c + e, r + .035)], "shell", .035, .012, .01, other={(0, 3): "slate", (1, 3): "slate", (0, 10): "slate", (1, 10): "slate"}, bolts=.013)


@D.look("pipe")
def pipe(m, lo, hi, q):
    """A pipe thicker than a man, on saddles. An end that broke off is open."""
    z = (lo[2] + hi[2]) / 2; a, b = lo[0], hi[0]
    for flag, x, sg in ((q["end"][0], a, 1), (q["end"][1], b, -1)):
        if flag:
            hollow(m, (x, LOW, z), "x", 0 if sg > 0 else -1.5, 1.5 if sg > 0 else 0, R, .09); m.lathe((x + sg * 1.5, LOW, z), "x", [(-.01, 0), (-.01, R - .05), (.01, R - .05), (.01, 0)], 20, "seal")
            m.heap(x - sg * .6, z, 2.0, 1.5, .26, 0, "silt"); m.weed((x + .02 * sg, z - .8), (x + .02 * sg, z + .8), (-sg, 0), .3, .35, 6)
    run(m, a + (1.5 if q["end"][0] else 0), b - (1.5 if q["end"][1] else 0), LOW, z)
    for x in np.linspace(a + .9, b - .9, max(2, round((b - a) / 3.2))):
        m.prism([(z - 1.2, 0), (z + 1.2, 0), (z + 1.2, .75), (z + .85, 1.05), (z - .85, 1.05), (z - 1.2, .75)], "x", x - .35, x + .35, style="block"); m.lathe((x, LOW, z), "x", [(-.09, R), (-.09, R + .04), (.09, R + .04), (.09, R)], 22, "steel")
    m.box((a + .1, 0, z - .55), (b - .1, .4, z + .55), .02, "hull", base=0, near=False); D.fringe(m, lo, hi, .4, 2.5)
    if not any(q["end"]): m.heap((a + b) / 2, z + 1.0, (b - a) * .4, .7, .3, 0, "silt")


@D.look("riser")
def riser(m, lo, hi, q):
    """From the pump's side up to the roof beams and out through the wall."""
    z = (lo[2] + hi[2]) / 2; x = (lo[0] + hi[0]) / 2
    m.tube(bend([(PX, 1.35, z), (x, 1.35, z), (x, HIGH, z), (-15, HIGH, z)], 1.15, 6), R * .94, 20, "steel"); run(m, -20.0 + 1.4, -14.9, HIGH, z, R)
    flange(m, (x, 3.2, z), "y", R * .95); flange(m, (PX - 1.9, 1.35, z), "x", R * .95); flange(m, (-14.9, HIGH, z), "x", R)
    m.box((lo[0] + .1, 0, z - 1.15), (hi[0] - .1, .36, z + 1.15), .1, base=-.0)
    for x1, sg in ((-17.36, -1), (-16.64, 1)): m.lathe((x1, HIGH, z), "x", [(-.1, R), (-.1, R + .16), (.1, R + .16), (.1, R)], 22, "steel")      # collars in the wall
    m.tube(bend([(-18.5, HIGH, z), (-19.2, HIGH, z), (-19.2, LOW, z), (-20.6, LOW, z)], .69, 6), R, 20, "steel"); flange(m, (-19.2, 3.4, z), "y", R)


@D.look("pump")
def pump(m, lo, hi, q):
    """A pump as big as a hut: foot, snail casing, bearing, motor under a sealed bell."""
    c = (lo + hi) / 2; x, z = c[0], c[2]; cast_tower(m, lo, np.array([hi[0], .62, hi[2]]), .7, seams=False, style="block"); SH.great_pump(m, x, z, z < 1, q.get("open"))
    for sg in (-1, 1): m.tube(bend([(x + 1.05, 3.2, z + sg * .5), (x + 1.6, 3.2, z + sg * .5), (x + 1.6, .1, z + sg * .5)], .2, 3), .05, 6, "cable")


@D.look("cellar_pump")
def cellar_pump(m, lo, hi, q):
    """Its foot-valve, drowned with the rest."""
    c = (lo + hi) / 2; y = lo[1]; m.box((lo[0], y, lo[2]), (hi[0], y + .3, hi[2]), .08)
    with SH.on(m, c[0], y, c[2], 0, 0) as k: g = lambda u, r: [(u, 1.3 + p[0], p[2]) for p in SH.gon(r, 0, 10)]; k.clad([g(-1.75, .7), g(-1.45, 1.1), g(-.5, 1.12), g(.5, 1.12), g(1.45, 1.1), g(1.75, .7)], "shell", .04, .016, .012, other={(2, i): "slate" for i in range(10)}, bolts=.014)
    for a in (-1.1, 1.1): m.box((c[0] + a - .2, y + .2, lo[2] + .1), (c[0] + a + .2, y + .8, hi[2] - .1), .05, base=y)
    D.fringe(m, lo, hi, .4)


@D.look("cellar_pier", "outlet_beam", "cellar_wall")
def cellar_pier(m, lo, hi, q):
    m.box(lo, hi, .16 if hi[0] - lo[0] < 1.3 and hi[1] - lo[1] > 2 and hi[2] - lo[2] < 1.3 else .06, style="block" if hi[1] < -.2 and lo[1] < -3 else "clean", base=lo[1], skip="bt" if lo[1] < -3 else "t")
    if lo[1] < -3: D.fringe(m, lo, hi, .4)


@D.look("tank")
def tank_look(m, lo, hi, q):
    """Eight cast sides, bands of steel, a stepped lid."""
    r = q["r"]; c = (lo + hi) / 2; a, b = np.array([c[0] - r, lo[1], c[2] - r]), np.array([c[0] + r, hi[1], c[2] + r]); k = r * .5858; o = lambda d: octagon(a, b, k, d); h = hi[1]
    rings = [(o(0), lo[1]), (o(0), h - .9), (o(.18), h - .72), (o(.18), h - .2), (o(0), h), (o(-r * .3), h + .25), (o(-r * .34), h + .7), (o(-r * .42), h + .8)]; loft(m, rings)
    for y in np.arange(lo[1] + 2.6, h - 1.0, 1.7): loft(m, [(o(0), y), (o(.05), y + .02), (o(.05), y + .22), (o(0), y + .24)], mat="steel", top=None)
    P = o(.004)
    for i in range(8):                                         # joints at the corners of the casting
        p, n = np.array(P[i]), np.array(P[(i + 1) % 8]); t = (n - p) / np.linalg.norm(n - p); mid = (p + n) / 2; f = np.array([t[1], -t[0]]); f = f if f @ (mid - (c[0], c[2])) > 0 else -f
        m.face([(mid[0] - t[0] * .014, lo[1], mid[1] - t[1] * .014), (mid[0] + t[0] * .014, lo[1], mid[1] + t[1] * .014), (mid[0] + t[0] * .014, h - .9, mid[1] + t[1] * .014), (mid[0] - t[0] * .014, h - .9, mid[1] - t[1] * .014)], (f[0], 0, f[1]), "seal")
        m.weed(tuple(p), tuple(n), tuple(f), lo[1], .5, 3)
    m.lathe((c[0], 0, c[2]), "y", [(h + .8, .5), (h + 1.15, .5), (h + 1.15, .62), (h + 1.27, .62), (h + 1.27, 0)], 16)


@D.look("tower_head")
def tower_head(m, lo, hi, q):
    """The rim of the surge tower: it steps out 45 degrees; the shaft goes through."""
    a, b = np.array([17.3, 0, -13.0]) - (0, 0, .4), np.array([25.3, 0, -5.0]) + (0, 0, .4); o = lambda d: octagon(a, b, .5, d); y = lo[1]
    loft(m, [(o(-.02), y), (o(.8), y + .82), (o(.8), y + 2.0), (o(.72), y + 2.06), (o(.8), y + 2.12), (o(.8), hi[1] - .35), (o(.45), hi[1])], top=None, style="clean")
    i = lambda d: octagon((18.0, 0, -12.6), (24.5, 0, -5.4), .5, d); I, O = i(0), o(.45)
    for k in range(8):
        j = (k + 1) % 8; m.face([(O[k][0], hi[1], O[k][1]), (O[j][0], hi[1], O[j][1]), (I[j][0], hi[1], I[j][1]), (I[k][0], hi[1], I[k][1])], (0, 1, 0), "floor")
        n = (21.25 - (I[k][0] + I[j][0]) / 2, 0, -9 - (I[k][1] + I[j][1]) / 2); m.face([(I[k][0], y - .01, I[k][1]), (I[j][0], y - .01, I[j][1]), (I[j][0], hi[1], I[j][1]), (I[k][0], hi[1], I[k][1])], n, style="clean")


@D.look("surge_pipe")
def surge_pipe(m, lo, hi, q):
    c = (lo + hi) / 2; m.box((lo[0], 0, lo[2]), (hi[0], .5, hi[2]), .1); m.lathe((c[0], 0, c[2]), "y", [(.5, 1.02), (hi[1] - .6, 1.02)], 20)
    for y in (.7, 3.3, 6.0): flange(m, (c[0], y, c[2]), "y", 1.02)
    hollow(m, (c[0], hi[1], c[2]), "y", -.6, 0, 1.14, .14); m.lathe((c[0], hi[1] - .55, c[2]), "y", [(-.01, 0), (-.01, 1.05), (.01, 1.05), (.01, 0)], 18, "seal"); D.fringe(m, lo, hi)


@D.look("hatch_plate")
def hatch_plate(m, lo, hi, q):
    """The lid of the roof, set down here when the last pump was lifted."""
    m.box(lo, hi - (0, .3, 0), .12); m.box(lo + (.4, .6, .4), hi - (.4, 0, .4), .22, style="clean")
    for x in (lo[0] + 1, hi[0] - 1):
        for z in (lo[2] + 1.2, hi[2] - 1.2): m.tube([(x - .22, hi[1] - .02, z), (x - .16, hi[1] + .13, z), (x + .16, hi[1] + .13, z), (x + .22, hi[1] - .02, z)], .035, 6, "steel")
    D.fringe(m, lo, hi); m.heap(lo[0], (lo[2] + hi[2]) / 2, 1.6, 4, .35, 0, "silt")


@D.look("control_floor")
def control_floor(m, lo, hi, q): D.roof(m, lo, hi, q)


@D.look("bund", "parapet")
def parapet(m, lo, hi, q): D.block(m, lo, hi, q)


@D.look("valve_bank")
def valve_bank(m, lo, hi, q):
    """Small pipes side by side, each with its wheel."""
    n = 5; z = (lo[2] + hi[2]) / 2; w = (hi[0] - lo[0]) / n; m.box((lo[0], 0, lo[2] + .1), (hi[0], .12, hi[2] - .1), .03, "steel")
    with SH.on(m, (lo[0] + hi[0]) / 2, 0, z, 0, 0) as k:
        L = (hi[0] - lo[0]) / 2
        for y in (.34, 2.12): k.drum((-L, y, 0), (L, y, 0), .2, "mech", .02, 14); [k.drum((u - .07, y, 0), (u + .07, y, 0), .27, "steel", .015, 14) for u in (-L + .1, 0, L - .1)]
        for i in range(n):
            x = -L + (i + .5) * w; k.drum((x, .3, 0), (x, 2.1, 0), .13, "mech", .01, 12); k.box((x - w * .4, .82, -.42), (x + w * .4, 1.62, .42), .07, "slate" if i == 3 else "shell"); k.vent((x, 1.02, -.42), (0, 0, -1), (0, 1, 0), w * .5, .2, 4, .02, "mech"); k.drum((x, 1.6, 0), (x, 1.72, 0), .2, "steel", .015, 12)
            if i in (0, 1, 4): SH.light(k, (x, 1.44, -.42), w * .4, .025); SH.light(k, (x, 1.44, .432), w * .4, .025)


@D.look("console")
def console(m, lo, hi, q):
    """A sealed desk: slanted top, blind plates."""
    c = (lo + hi) / 2; a, b = lo - c, hi - c
    with SH.on(m, c[0], lo[1], c[2], 0, 3) as k: SH.desk(k, (a[0], 0, a[2]), (b[0], hi[1] - lo[1], b[2]))


def works(s, m):
    """Pipes, stacks and the tower outside; the crane, the headers and the opened pump inside."""
    H = 10; K.finish(s, m)
    for z, h in zip(PUMPS, (9.4, 7.4, 5.6)): K.stack(m, PX, z, H + .6, 1.05, h, h > 9, 0)
    K.monitor_draw(m, (8.2, H + .6, -11), (12.4, H + 2.4, -1.4)); m.box((9.4, H + .55, 9.6), (13.6, H + 1.0, 12.2), .1, style="clean"); [K.goose(m, x, H + .9, 11, 1.9, .4, 180, .6) for x in (10.4, 12.4)]
    # the tower: ladder, a wet band, the overflow that runs down its corner, louvres under the head, the bridge to the tanks
    K.ladder(m, 19.0, 3.2, -13.4, N, 16.2); K.ladder(m, 25.3, 10.5, -11.4, E, 9)
    for x, z, yaw in ((21.3, -13.4, N), (25.3, -9, E), (21.3, -4.6, S)): K.louvre(m, x, 17.6, z, yaw, 3.2, 2.2)
    m.tube(bend([(23.9, 21.0, -14.0), (23.9, 21.0, -14.55), (23.9, 4.2, -14.55), (23.9, 3.3, -13.4)], .6, 5), .34, 14, "steel"); [K.flange(m, (23.9, y, -14.55), "y", .34, bolts=False) for y in (6, 9.5, 13, 16.5)]; [K.bar(m, [(23.9, y, -13.4), (23.9, y, -14.6)], .12, .1, side=(1, 0, 0)) for y in (5, 8.5, 12, 15.5)]
    o = octagon((17.3, 0, -13.4), (25.3, 0, -4.6), .5, .85); o2 = octagon((17.3, 0, -13.4), (25.3, 0, -4.6), .5, .4)
    for y in (24.2, 24.7): m.tube([(x, y, z) for x, z in o2], .035, 5, "steel", closed=True)
    for (x, z), (u, v) in zip(o2, o2[1:] + o2[:1]):
        n = max(1, round(math.hypot(u - x, v - z) / 1.8)); [m.tube([(x + (u - x) * i / n, 23.55, z + (v - z) * i / n), (x + (u - x) * i / n, 24.7, z + (v - z) * i / n)], .03, 5, "steel") for i in range(n)]
    m.tube([(22.6, 23.4, -12.2), (22.6, 29.4, -12.2)], .06, 7, "steel"); [m.tube([(22.6 + .9 - k * .2, 28.2 - k * .7, -12.2), (22.6 - .9 + k * .2, 28.2 - k * .7, -12.2)], .025, 4, "steel") for k in range(3)]
    K.gauntry(m, [(25.3, -10.4), (34.4, -10.4)], 5.95, .4); K.flange(m, (25.5, 5.95, -10.4), "x", .5); K.goose(m, 37.6, 8.0, -10.4, 1.8, .3, 90, .5)
    # the hall outside
    n, s_, w, e = [next(q for q in s.walls if q["name"] == "hall_wall" and q["axis"] == a and q["at"] == v) for a, v in (("x", -13), ("x", 13), ("z", -17), ("z", 17))]
    K.panels(m, n, (-14, -1.6, 6, 12.4), -1, 4.8, 8.6, 2.6, ("louvre", "blind", "louvre", "louvre")); K.panels(m, s_, (-13.4, -5.4, 4.6, 13.4), 1, 4.6, 8.4, 3.0, ("louvre", "blind", "blind", "louvre")); K.panels(m, w, (-11.4,), -1, 3.6, 8.2, 2.0, "louvre"); K.panels(m, e, (-1.6, 1.4), 1, 5.6, 8.6, 2.2, "louvre")
    K.pipe_run(m, [(-8.6, 3.35, 13.62), (-2.4, 3.35, 13.62)], .2, (0, 1), 2.6); K.pipe_run(m, [(2.2, 3.35, 13.62), (9.8, 3.35, 13.62), (9.8, 9.0, 13.62)], .2, (0, 1), 2.6); K.pipe_run(m, [(2.4, 3.2, -13.6), (9.0, 3.2, -13.6), (9.0, 8.8, -13.6)], .16, (0, -1), 2.4)
    for x, z, yaw, b in ((-16.9, -13.3, N, 0), (4, -13.3, N, 1), (16.7, -13.3, N, 0), (-8.8, 13.3, S, 0), (8.6, 13.3, S, 1), (-17.3, 2.4, W, 0), (17.3, -3.6, E, 1), (17.3, 6.6, E, 0)): K.downpipe(m, x, z, yaw, 9.0, broken=bool(b))
    K.ladder(m, -6.6, 3.2, 13.3, S, 7.2); K.pipe_run(m, [(-17.6, 8.8, -12), (-17.6, 8.8, 12)], .14, (-1, 0), 2.8, 9)
    # the transformer's three leads
    for i in range(3): x = 10.6 + .75 * i; m.lathe((x, 6.4, -13.3), "z", [(-.5, 0), (-.5, .05), (-.4, .11), (-.32, .06), (-.24, .11), (-.16, .06), (-.08, .12), (0, .12)], 9, "cast"); m.tube([(x, 3.1, -16.85), (x + .02, 4.4, -15.6), (x, 6.35, -13.8)], .02, 4, "cable")
    # the great pipes: a sluice on each with its wheel, manholes, a stile of steel over the middle one
    for z, x in zip(PUMPS, (-26.4, -22.4, -30.6)):
        m.lathe((x, LOW, z), "x", [(-.36, R), (-.36, R + .2), (-.22, R + .2), (-.2, R + .1), (.2, R + .1), (.22, R + .2), (.36, R + .2), (.36, R)], 24); m.box((x - .3, LOW + R, z - .8), (x + .3, LOW + R + .5, z + .8), .08, "steel"); K.headstock(m, x, LOW + R + .46, z, 1.5, .6, 180, .45, 1.2)
    for z, x in ((-7.6, -22.6), (7.6, -23.4), (0, -33.4)): m.lathe((x, LOW + R * .72, z + R * .69), "y", [(0, .34), (.28, .34), (.28, .42), (.36, .42), (.36, 0)], 14); [m.tube([(x + a, LOW + R * .72 + .34, z + R * .69 + b), (x + a, LOW + R * .72 + .42, z + R * .69 + b)], .025, 4, "steel", True) for a, b in K.ring(.38, 8)]
    # tanks: ladders, an outlet with its valve, a rail and a vent on the lid
    for x, z, r, h, yaw in ((-38.5, 3.8, 3.4, 7, E), (-36, -18, 4.2, 8.5, E), (37.4, -21, 4.2, 8.5, W), (37.6, -10.4, 3.4, 7, S), (37.4, 22, 4.0, 5.5, W)):
        a = math.radians(yaw); K.ladder(m, x - math.sin(a) * r + math.cos(a) * .7, 3.1, z - math.cos(a) * r - math.sin(a) * .7, yaw, h - 3.6, h > 6); K.downpipe(m, x - math.sin(a) * r - math.cos(a) * .9, z - math.cos(a) * r + math.sin(a) * .9, yaw, h - 1.3, r=.06, hopper=False)
        P = [(x + (r * .72) * math.cos(t), h + 1.35, z + (r * .72) * math.sin(t)) for t in np.arange(0, math.tau, math.tau / 14)]; m.tube(P, .03, 5, "steel", closed=True); [m.tube([(q[0], h + .3, q[2]), q], .025, 4, "steel") for q in P]
        K.goose(m, x + r * .35, h + .72, z, 1.3, .2, 90, .4)
        for k, yw in enumerate((N, S, W, E)):                      # on the other sides: the riser with its valve, a manhole, a sight glass, damp under the joints
            if yw == yaw: continue
            b = math.radians(yw); m.push(x, 0, z, yw); f = -r; j = (k + int(abs(x))) % 3
            if j == 0: K.pipe_run(m, [(.3, .1, f - .02), (.3, 2.62, f - .02), (.3, 2.7, f - .3), (.3, h - 1.7, f - .3), (.3, h - 1.6, f + .1)], .17, (0, -1), 9, 12, False); [K.flange(m, (.3, v, f - .3), "y", .17, .1, 1.35, False) for v in np.arange(3.2, h - 1.9, 1.7)]; [m.box((.3 - .3, v, f - .34), (.3 + .3, v + .08, f), 0, "steel", skip="s") for v in np.arange(3.6, h - 1.9, 1.7)]; K.wheel(m, (.3, 2.95, f - .62), "z", .26, .024, False); m.tube([(.3, 2.95, f - .62), (.3, 2.95, f - .3)], .04, 6, "steel")
            elif j == 1: m.lathe((0, 1.3, f), "z", [(-.13, 0), (-.13, .2), (-.09, .46), (-.12, .5), (-.12, .62), (0, .62)], 20, "steel"); [m.box((math.cos(t) * .55 - .03, 1.3 + math.sin(t) * .55 - .03, f - .15), (math.cos(t) * .55 + .03, 1.3 + math.sin(t) * .55 + .03, f - .1), 0, "steel", near=True, skip="s") for t in np.arange(0, math.tau, math.tau / 12)]; K.louvre(m, 0, h - 2.0, f - .014, N, 1.5, .9)
            else: m.box((-.34, 1.0, f - .05), (-.18, h - 1.3, f), .01, "seal", skip="s"); [m.box((-.4, v, f - .09), (-.12, v + .06, f), 0, "steel", skip="s") for v in np.arange(1.0, h - 1.2, .55)]; K.flap(m, .9, h - 1.6, f, N, .24, 6, .04)
            K.band(m, (-r * .41, f), (r * .41, f), (0, -1), 2.42, .5, "weed", .1, .6, beard=1.2, seed=k); K.band(m, (-r * .41, f), (r * .41, f), (0, -1), 3.3, .1, "drift", .3, .9, True, k)
            m.pop()
    # --- inside ---
    for sg in (-1, 1):                                         # the crane's track on its corbels
        z = sg * 12.25; m.box((-16.7, 6.62, z - .16), (16.7, 7.05, z + .16), .03, "steel", skip="we"); m.box((-16.7, 7.05, z - .04), (16.7, 7.13, z + .04), 0, "steel", skip="bwe"); [m.prism([(sg * 12.7, 5.7), (sg * 11.95, 6.35), (sg * 11.95, 6.62), (sg * 12.7, 6.62)], "x", x - .25, x + .25, style="clean") for x in np.arange(-15.4, 16, 3.4) if not (sg > 0 and x > 6)]
    K.crane_bridge(m, "z", PX + .1, -12.2, 12.2, 7.3, 1.5, 7.5, 5.95)
    for a, b in (((-4.4, -7.6), (-.6, -7.6)), ((-4.4, 7.6), (6.2, 7.6)), ((5.0, -6.6), (5.0, 4.4))): K.grating(m, a, b, .7)
    K.pipe_run(m, [(-1.8, 2.75, -12.4), (6.0, 2.75, -12.4)], .18, (0, 1), 2.6); K.pipe_run(m, [(16.4, 5.0, -8), (16.4, 5.0, 3.4)], .22, (-1, 0), 3); K.pipe_run(m, [(-15.6, 8.6, 12.4), (5.4, 8.6, 12.4)], .26, (0, -1), 3.6)
    q = dict(n, holes=[]); K.panels(m, q, (-13.4, -1.2, 9.6), 1, 4.7, 6.5, 2.2, "louvre")
    K.leak(m, 9.2, 9.95, -8.4, 0, .8, 1.8)
    for x in (12.6, 14.4): m.tube([(x, 2.4, 8.4), (x, 3.1, 8.4)], .13, 10, "steel")
    m.tube(bend([(8.0, 2.75, 5.3), (8.0, 2.75, 11.8), (16.2, 2.75, 11.8), (16.2, 2.75, 5.4)], .4, 4), .14, 10, "steel"); K.leak(m, 9.6, 3.08, 6.6, 0, .4, .9); [D.conduit(m, [(9.6 + .12 * i, 6.5, 12.6), (9.6 + .12 * i, 3.7, 12.6)], .025) for i in range(3)]
    m.box((7.0, 6.2, 8.2), (16.5, 6.26, 8.7), .01, "steel", skip=""); [m.tube([(6.9, 6.3, 8.28 + .09 * i), (16.6, 6.3, 8.28 + .09 * i)], .035, 5, "cable") for i in range(4)]
    K.tread_stair(m, 18.02, 24.48, -12.58, -5.42, 3.3, 18.6)
    # the pool: outlets with flaps in its walls, rungs that are gone below, weed over the rim
    for x, z, yaw, r in ((-9, 20.2, E, .5), (9, 19.0, W, .5), (9, 22.6, W, .34), (-6.5, 24, N, .42), (0, 24, N, .42), (4, 33.8, E, .4), (9, 26.6, W, .4)): K.flap(m, x, -2.35 if z < 25 else -1.5, z, yaw, r, 9, .04)
    K.pipe_run(m, [(9.0 - .2, -.75, 16.2), (9.0 - .2, -.75, 18.2)], .12, (-1, 0), 1.2, 9); K.pipe_run(m, [(4.2, -.7, 24.3), (4.2, -.7, 32)], .1, (1, 0), 1.9, 9)
    for _ in range(46):
        x, z, o = [(m.rng.uniform(-8.8, 3.8), 23.99, (0, -1)), (-8.99, m.rng.uniform(16.2, 23.8), (1, 0)), (8.99, m.rng.uniform(21.6, 31), (-1, 0)), (4.01, m.rng.uniform(24.2, 34), (1, 0))][m.rng.integers(4)]; K.hang(m, x, -.03, z, o, m.rng.uniform(.15, .5), m.rng.uniform(.3, 1.0), False)
    # the cellar: the suction header along the west wall, risers under every pump, the sump's gates, a tray of cables
    for z in PUMPS: m.tube(bend([(PX, -.3, z), (PX, -.8, z), (-11.3, -.8, z)], .42, 4), .4, 16, "steel"); K.flange(m, (PX - 1.2, -.8, z), "x", .4, bolts=False); m.lathe((-8.6, -.8, z), "x", [(-.24, .4), (-.24, .54), (-.12, .54), (-.1, .48), (.1, .48), (.12, .54), (.24, .54), (.24, .4)], 18)
    m.tube([(-11.4, -.82, -8.9), (-11.4, -.82, 8.9)], .46, 18, "steel"); [K.flange(m, (-11.4, -.82, z), "z", .46, bolts=False) for z in (-5.6, -2, 3.6)]
    for x in (-.6, 3.25): K.penstock(m, x, -3.3, 9, N, 1.1, 1.4, -1.0, .0 if x > 0 else .25, False); K.wheel(m, (x, -1.05, 8.72), "z", .3)
    for x in (-9.2, -1.4, 11): K.flap(m, x, -2.6, -9, S, .42, 10, .04)
    m.box((-11.9, -.72, 4.2), (11.9, -.69, 4.75), .0, "steel", skip=""); [m.tube([(-11.9, -.64 - .01 * (i % 2), 4.26 + .085 * i), (0, -.65, 4.26 + .085 * i), (11.9, -.64, 4.26 + .085 * i)], .036, 5, "cable") for i in range(6)]; [K.bar(m, [(x, -.3, z), (x, -.73, z)], .04, .02) for x in np.arange(-11, 12, 2.4) for z in (4.2, 4.75)]
    m.tube(bend([(9, -1.4, 3.6), (9, -.75, 3.6), (9, -.75, 8.9)], .3, 4), .3, 14, "steel"); K.flange(m, (9, -1.25, 3.6), "y", .3, bolts=False); K.leak(m, -3.0, -.33, -5.6, -3.58, .5, .9); K.leak(m, 7.4, -.33, -2.4, -3.58, .4, .7)
    for x in (-9.4, -3.4, 6.6):
        for z in (-5.2, 5.2): m.box((x - .63, -1.6, z - .63), (x + .63, -1.44, z + .63), .02, "steel", skip="tb", base=-6); [m.box((x + a * .6 - .06, -3.5, z + b * .6 - .06), (x + a * .6 + .06, -2.3, z + b * .6 + .06), .01, "steel", skip="b", base=-6) for a in (-1, 1) for b in (-1, 1)]


def flood(m):
    """How high it stood and what it left: the cellar fills with every tide until only a hand of air is left under the ceiling, and the
    pool before it runs empty through two mouths, one of them still behind its screen."""
    B = lambda a, b, o, y=-.95, seed=0, beard=.8: (K.band(m, a, b, o, y, .55, "weed", .15, .8, beard=beard, seed=seed), K.band(m, a, b, o, y + .22, .10, "drift", .25, 1.2, True, seed + 1), K.band(m, a, b, o, y - 1.45, .18, "shell", .35, .5, True, seed + 2), K.scour(m, a, b, o, (-3.3, -3.12, -2.8), 1, .03))
    # the cellar's walls and piers
    for k, (a, b, o) in enumerate((((-12, -9), (-12, 1.2), (1, 0)), ((-12, 1.8), (-12, 9), (1, 0)), ((-12, -9), (9, -9), (0, 1)), ((-12, 9), (-8.5, 9), (0, -1)), ((-3.9, 9), (3.9, 9), (0, -1)), ((8.1, 9), (12, 9), (0, -1)), ((12, -.6), (12, 9), (-1, 0)), ((-4.0, 1.5), (-4.0, 9), (1, 0)), ((-4.6, 1.5), (-4.6, 9), (-1, 0)), ((-12, 1.2), (-7.8, 1.2), (0, -1)))): B(a, b, o, seed=k)
    for x in (-9.4, -3.4, 6.6):
        for z in (-5.2, 5.2): K.collar(m, x, z, .605, -.95, .5, "weed", 1.6, int(x + z)); K.collar(m, x, z, .605, -2.45, .16, "shell", 0, 3); m.heap(x + .5, z - 1.3, 1.1, 1.9, .24, -3.6, "silt", m.rng.uniform(-14, 14), 14, 3)
    for z in (-7.4, -3.6, .2): K.rib(m, "z", z, -12, 1, -3.6, -1.25, .6, .14, -3.6, .4)
    for x in (-6.4, -1.2, 3.2): K.rib(m, "x", x, -9, 1, -3.6, -1.25, .6, .14, -3.6, .4)
    # wrack over every pipe, a trunk and planks that floated up to the ceiling and stayed on the pipes
    K.drape(m, (-11, -.95, -6.6), (7.4, -.95, -6.6), .26, 20, (.25, .9)); K.drape(m, (8, -.95, -6), (8, -.95, 8), .26, 10, (.2, .7)); K.drape(m, (-11.4, -.82, -8), (-11.4, -.82, 8), .46, 10, (.3, .8)); K.drape(m, (-11, -.68, 4.48), (11, -.68, 4.48), .28, 20, (.2, .75))
    K.log(m, -5.6, -.60, -8.3, 3.2, .09, -72, 0, 3, crook=.3); K.plank(m, -1.0, -.60, -6.9, 2.4, .2, .045, 68); K.plank(m, 1.6, -.58, 4.5, 2.6, .22, .045, 76); K.plank(m, -8.2, -.58, 4.5, 2.0, .2, .045, 104)
    K.staff(m, -2.2, -3.5, -8.97, S, 3.0, .24)
    # sand bars between the pools, a way of boards to the store and to the stairs, a trunk that came in by the mouth
    for x, z, rx, rz, h, a in ((-7.4, -7.9, 3.0, 1.2, .3, 4), (1.4, -8.2, 3.4, 1.0, .28, -3), (-8.6, -1.2, 2.2, 1.5, .2, 12), (-1.6, 7.6, 2.0, 1.1, .3, 0), (7.6, 8.2, 1.4, .8, .2, 0), (3.6, -5.4, 1.8, 1.1, .16, -8)): m.heap(x, z, rx, rz, h, -3.6, "silt", a, 18, 3)
    for x, z, yaw, L in ((5.3, 7.4, 88, 2.6), (4.2, 4.9, -41, 2.8), (1.5, 3.3, -20, 2.8), (-1.5, 2.3, -7, 2.8), (-4.5, .7, -36, 2.6), (2.6, -6.9, -5, 2.8), (5.6, -7.1, 3, 2.8), (8.5, -7.4, -4, 2.6)): K.duckboards(m, x, -3.59, z, yaw, L)
    K.log(m, -9.6, -3.42, -2.6, 4.4, .15, -28, -1, 4); K.log(m, 9.4, -3.45, 6.2, 2.4, .1, 60, 2, 3); K.jam(m, -10.4, -3.6, 1.12, 0, 2.6, 1.0, 4, 4)
    # the pool: its walls in bays, the same marks, the screen with what it caught, trunks on the sill of silt
    for k, (a, b, o) in enumerate((((-9, 16), (-9, 24), (1, 0)), ((-9, 24), (4, 24), (0, -1)), ((9, 16), (9, 24), (-1, 0)), ((-4.2, 16), (3.8, 16), (0, 1)))): B(a, b, o, -.85, 20 + k, 1.0)
    for z in (17.2, 21.8): K.rib(m, "z", z, -9, 1, -3.6, -.5, .6, .14, -3.6, .45); K.rib(m, "z", z - .6 if z < 20 else z - .6, 9, -1, -3.6, -.5, .6, .14, -3.6, .45)
    for x in (-3.4, -.2, 3.0): K.rib(m, "x", x, 16, 1, -3.6, -.6, .6, .14, -3.6, .45); K.rib(m, "x", x, 24, -1, -3.6, -.5, .6, .14, -3.6, .45)
    K.staff(m, 1.4, -3.5, 16.03, S, 3.1, .26); K.jam(m, -7.4, -3.6, 15.98, 180, 1.8, 1.5, 5, 5); K.jam(m, 3.3, -3.6, 16.2, 180, 1.0, .8, 3, 3)
    K.log(m, -4.0, -3.42, 19.6, 4.6, .16, -24, 0, 4); K.log(m, -7.8, -3.45, 22.9, 3.0, .11, 8, 1, 3); K.plank(m, 2.6, -3.53, 21.4, 2.4, .22, .05, 28); K.plank(m, -5.2, -3.53, 17.6, 1.8, .2, .05, -50)
    for x, z, rx, rz, h, a in ((-1, 16.9, 3.4, .8, .34, 0), (8.2, 21, .9, 2.8, .3, 0), (-3, 21.6, 3.6, 1.1, .22, -10), (-8.2, 19.4, .8, 2.6, .32, 0), (1.6, 19.2, 2.0, .9, .14, 14)): m.heap(x, z, rx, rz, h, -3.6, "silt", a, 16, 3)
    for x in (-8.4, -4.4, 4, 8): K.band(m, (x, 9.1), (x, 15.8), (1 if x in (-8.4, 4) else -1, 0), -.95, .5, "weed", .12, .7, beard=1.2, seed=int(x)); K.band(m, (x, 9.1), (x, 15.8), (1 if x in (-8.4, 4) else -1, 0), -2.5, .18, "shell", .3, .5, True, int(x))
    # the channel: ribs that follow the slope, and the same line, level, until the ground meets it
    y = lambda z: -3.6 + (z - 24) * .225
    for z in (26.2, 28.6, 33.0, 35.4): K.rib(m, "z", z, 4, 1, y(z) - .1, -.35, .6, .14, -3.6, .4); K.rib(m, "z", z, 9, -1, y(z) - .1, -.35, .6, .14, -3.6, .4)
    for x, d in ((4, 1), (9, -1)): K.band(m, (x, 24.1), (x, 35.4), (d, 0), -.85, .5, "weed", .15, .8, beard=1.1, seed=int(x)); K.band(m, (x, 24.1), (x, 36.6), (d, 0), -.6, .1, "drift", .3, 1.2, True, 5); K.band(m, (x, 24.1), (x, 29.4), (d, 0), -2.3, .16, "shell", .35, .5, True, 6)
    # above: the great pipes with their wrack, the line of the highest tides on the hall
    for a, b in ((-12.8, -9), (-6.2, -5.0), (-2.6, -1.3), (1.3, 6.2), (9.0, 12.8)): K.band(m, (-17.36, a), (-17.36, b), (-1, 0), 2.75, .5, "weed", .12, .8, beard=.9, seed=int(a)); K.band(m, (-17.36, a), (-17.36, b), (-1, 0), 3.05, .1, "drift", .3, 1.0, True, 2)


def rooms_(m):
    """What makes the block in the corner a place where people worked: shelves, hooks, the tide clock, trays of cable, pipes with their cocks."""
    with H_.On(m, 4.7, "N") as o: H_.tray(m, 6.8, 13.9, 2.82, 5, .5); H_.bundle(m, 7.6, .2, 2.7, 4); H_.box(m, 7.6, 1.45, .7, .9)
    for x in (12.2, 13.44): m.tube([(x, 2.05, 4.5), (x, 2.8, 4.5)], .05, 7, "cable")
    with H_.On(m, 6.4, "W") as o:                              # the long wall toward the hatch: boxes with their leads, a main with two wheels, the clock
        for z, w, h in ((6.0, .6, .8), (6.9, .8, 1.1), (7.9, .5, .7), (8.7, .6, .9)): H_.box(m, o.u(z), 1.45, w, h); H_.bundle(m, o.u(z), 1.5 + h / 2, 2.95, 3, .025, .08)
        H_.tray(m, *sorted((o.u(5.0), o.u(12.5))), 3.0, 4, .45)
        H_.pipe(m, [(o.u(5.1), .32, -.07), (o.u(9.6), .32, -.07)], .055, 1.6); H_.bundle(m, o.u(12.2), .1, 6.4, 3, .04)
    K.louvre(m, 6.4, 5.4, 6.1, W, 1.5, .8); K.leak(m, 6.36, 3.06, 9.6, 0, .1, .8)
    # upstairs
    F.hooks(m, 6.8, 5.35, 9.2, E, 1.3)
    for x in (9.4, 11.4, 12.0): D.conduit(m, [(x, 5.7, 5.2), (x, 6.5, 5.2)], .04)
    for z in (7.3, 11.4): D.conduit(m, [(6.86, 6.46, z), (16.6, 6.46, z)], .035)
    # the valve room: a rack of thin pipes with their cocks on the east wall, shelves, a blind duct
    with H_.On(m, 16.7, "W") as o:
        for i in range(6): H_.pipe(m, [(o.u(7.0 + .42 * i), .15, -.07), (o.u(7.0 + .42 * i), 2.7, -.07)], .045, 1.2); m.lathe((o.u(7.0 + .42 * i), 1.1 + .22 * (i % 2), -.07), "z", [(-.05, 0), (-.05, .07), (.02, .07)], 8, "steel"); K.wheel(m, (o.u(7.0 + .42 * i), 1.1 + .22 * (i % 2), -.12), "z", .085, .010)
    K.louvre(m, 13.4, 2.45, 12.7, N, 1.6, .6)


def modules(s, m):
    """Service panels on the long walls, inside and out, racks of pipes under the roof."""
    for i, (x, z, yaw, w, y0, y1, lit) in enumerate(((-13.6, -12.7, S, 4.4, .35, 2.7, 1), (1.0, -12.7, S, 4.6, .35, 2.4, 0), (9.6, -12.7, S, 4.8, .35, 2.4, 1), (-11.2, 12.7, N, 5.4, .35, 2.7, 1), (-16.7, 1.6, E, 4.0, .35, 2.7, 0), (-16.7, 6.6, E, 4.0, .35, 2.7, 1), (16.7, -5.0, W, 4.4, .35, 2.7, 1),
            (10.4, 4.7, N, 5.4, 4.1, 6.2, 1), (9.6, 5.1, S, 3.6, 4.0, 5.9, 0), (6.8, 8.2, E, 3.6, 4.0, 5.9, 1), (6.8, 8.0, E, 3.8, .4, 2.3, 0), (-2.0, -13.3, N, 3.2, .4, 2.7, 0), (-6.6, 13.3, S, 4.6, .4, 2.7, 0), (6.4, 13.3, S, 5.4, .4, 2.7, 1), (17.3, 8.6, E, 3.4, .4, 2.7, 0), (-1.2, -12.7, S, 5.0, 4.1, 5.9, 0), (13.6, -12.7, S, 3.6, 4.1, 5.9, 1), (16.7, -4.6, W, 5.2, 4.0, 5.9, 0))): SH.clad_wall(m, x, z, yaw, w, y0, y1, i, lit=lit, lift=3 if y0 > 3 else .8 if abs(x) < 16.8 and abs(z) < 12.8 else 0)
    SH.pipe_rack(m, (-16.4, -12.7), (16.4, -12.7), 1, 8.7, 4); SH.pipe_rack(m, (16.7, -12.2), (16.7, 4.2), 1, 8.0, 3)
    SH.marsh(s, m, sand=((-28, -36, 12, 4), (10, -37, 14, 3), (-40, 34, 6, 6), (40, 38, 7, 3)), spots=((-34, -30, 7, 6, 34, .55), (-20, -31, 5, 4, 20, .45), (-2, -33, 6, 4, 26, .5), (10, -30, 5, 4, 22, .5), (36, -34, 6, 4, 24, .55), (-40, -10, 3, 6, 18, .5), (-36, 22, 6, 8, 38, .6), (-24, 34, 6, 4, 24, .5), (-6, 36, 6, 3, 18, .45), (18, 35, 5, 4, 22, .5), (37, 14, 6, 4, 26, .55), (39, 34, 5, 5, 24, .6), (-22, 20, 5, 4, 18, .45), (40, -2, 4, 6, 20, .5), (-28, -12, 3, 2, 8, .4)))


def gallery_bearings(m, solids):
    """Seat the north gallery's deck and edge girder on the concrete posts."""
    for post in solids:
        if post["name"] != "walkway_post":
            continue
        x, _, z = np.add(post["lo"], post["hi"]) / 2
        y = post["hi"][1]
        m.box((x - .41, y - .04, z - .41), (x + .41, y + .05, z + .41), .018, "steel", skip="")
        m.box((x - .31, y + .04, z - .31), (x + .31, 3.53, z + .31), .018, "steel", skip="")


def extras(s, m):
    hang_lights(s, m)
    gallery_bearings(m, s.solids)
    H = 10; K.mud(m, lambda x, z: "drift" if abs(x) < 12.5 and abs(z) < 9.4 else "silt"); drifts(s, m); flood(m); rooms_(m)
    # the crane beam over the hatch, a trolley on it, the chain down to the wheel of the fourth pump
    m.box((1.75, 9.0, -4.2), (2.25, 9.5, 9.4), .04, "steel", skip=""); m.box((1.5, 8.55, 5.4), (2.5, 9.15, 6.6), .08, "steel", skip=""); links(m, [(2.0, 8.6, 6.0), (2.02, 5, 6.02), (2.0, 2.3, 6.0)], .34, .035)
    for sx, sz in ((-1, -1), (1, -1), (1, 1), (-1, 1)): m.tube([(2, 2.35, 6), (2 + sx * .55, 1.18, 6 + sz * .55)], .022, 5, "steel")
    m.tube(bend([(1.4, .8, -7.6), (2.0, 4, -5), (2.0, 8.9, -3.6)], .5, 4), .03, 6, "cable")
    for x in (-13.6, -1.6, 5.8, 13.4): D.portal(m, "z", x, .9, -12.7, 12.7, H, 1.0, 1.8)
    for z in (-4.4, 4.4): D.portal(m, "x", z, .7, -1.15, 5.35, H, .8, .5)
    for w in s.walls:
        if w["name"] == "hall_wall":
            out = 1 if w["at"] > 0 else -1; K.crest(m, w, .22, .9, {("x", -13): ((-1.8, .6),), ("x", 13): ((6.4, 9.6),), ("z", -17): ((8.8, 11.0),)}.get((w["axis"], w["at"]), ()))
        if w["name"] == "tower_wall": D.pilasters(m, w, 3.6, .13, .9, (1 if w["at"] in (-5, 24.9) else -1,), 2.2)
    # the roof: a kerb round the open hatch, three cowls
    for a in ((-1.2, -4.4, 5.6, -4.0), (-1.2, 4.0, 5.6, 4.4), (-1.2, -4.0, -.8, 4.0), (5.2, -4.0, 5.6, 4.0)): m.box((a[0], H + .55, a[1]), (a[2], H + 1.0, a[3]), .08, style="clean", skip="b")
    works(s, m); SH.machines(s, m); modules(s, m)
    cowl(m, 11.6, 6, H + .6, 1.0, 1.8)
    m.rebar(5, H + .3, 0, 6, ("z", 5), (-1, -.2, 0), .5)
    # beams under the hall floor, and stains of the pumps' suction pipes through the cellar
    for x in (-9.4, -3.4, 6.6): m.box((x - .4, -.75, -9), (x + .4, -.29, 9), .08, style="clean", skip="tns")
    m.tube(bend([(-12, -.95, -6.6), (8, -.95, -6.6), (8, -.95, 8.9)], .5, 4), .26, 12, "steel"); m.tube([(-12, -.8, -7.15), (8.6, -.8, -7.15)], .09, 8, "steel")
    # the cellar's floor never dries
    for x0, x1, z0, z1 in ((-12, 9, -9, 9), (9, 12, -.6, 9), (9, 12, -9, -6.4), (-8.4, -4.4, 9, 16), (4, 8, 9, 16), (-9, 9, 16, 24)):
        for a, b in D.segments(x0, x1, 4):
            for c, d in D.segments(z0, z1, 4): m.face([(a, -3.59, c), (b, -3.59, c), (b, -3.59, d), (a, -3.59, d)], (0, 1, 0), "floor")
    # outlets: a heavy frame round each mouth, flaps folded up over them, and the water's marks
    for x in (-6.4, 6):
        m.frame("x", 16, .02, x - 2, x + 2, -3.6, -.34, -3.6, w=.24, out=.12, base=-3.6)
        m.box((x - 2.3, -.3, 15.9), (x + 2.3, .35, 16.35), .1, style="clean")
    # pipes and boxes on the walls
    for y in (3.0, 3.14, 3.28): D.conduit(m, [(-16.64, y, -12.6), (-16.64, y, 12.6)], .04)
    for z in (-11.6, 11.8): D.conduit(m, [(-17.4, 9.0, z), (-17.4, .25, z)], .08, 3)
    for x in (-13.6, 11.6): D.conduit(m, [(x, 9.0, -13.42), (x, .25, -13.42)], .08, 3)
    for x in (-13, 13.4): D.conduit(m, [(x, 9.0, 13.42), (x, .25, 13.42)], .08, 3)
    for x, y, z, yaw in ((-16.7, 1.5, -11, E), (-16.7, 1.5, 11.2, E), (16.7, 1.5, -1.6, W), (4, 1.5, -12.7, S), (8.2, 1.5, -13.3, N), (3, 1.5, 13.3, S), (-17.3, 1.5, -5.6, W), (17.3, 1.5, 4.4, E), (9.8, 5.2, 12.7, N), (12, 5.2, 12.7, N), (14, 1.5, 4.7, N), (25.3, 1.5, -11, E), (6.4, 1.5, 7, W)): D.junction(m, x, y, z, yaw)
    # where the pipes end: into the tanks
    m.tube(bend([(-31, LOW, PUMPS[0]), (-33, LOW, PUMPS[0]), (-33, LOW, -12), (-35, LOW, -14.6)], 1.0, 4), R, 18, "steel"); m.tube(bend([(-36, LOW, 7.6), (-37.6, LOW, 7.6), (-38, LOW, 6.4)], .8, 4), R, 18, "steel"); m.tube(bend([(-35.9, LOW, 0), (-37.3, LOW, 0), (-38.0, LOW, 1.6)], .9, 5), R * .985, 22, "steel"); m.lathe((-35.95, LOW, 0), "x", [(-.14, R), (-.14, R + .1), (.14, R + .1), (.14, R)], 22, "steel")
    m.tube(bend([(37.4, .9, -16.9), (37.4, .9, -13.7)], .2), .5, 14, "steel"); flange(m, (37.4, .9, -15.3), "z", .5)
    # silt and loose things
    for x, z, rx, rz, h, a in ((-14.8, -9, 1.6, 3, .18, 0), (12, -11.6, 4, 1, .14, 0), (-15, 8, 1.4, 3, .16, 0), (1.8, 8.2, 3, .9, .1, 0), (-22, -12, 7, 1.6, .25, 0), (-28, 3.8, 6, 1.6, .22, 0), (-26, -4, 5, 1.3, .2, 0), (20.6, -15.6, 5, 1.6, .25, 0), (-4, -15.6, 6, 1.6, .22, 0), (28, -10, 2, 8, .16, 0), (-14, 15.6, 5, 1.6, .22, 0), (14.6, 15.4, 4, 1.4, .2, 0), (37, 14.6, 5, 3, .25, 0), (-38, -10, 4, 3, .25, 0), (0, -28, 9, 4, .22, 5), (1, 35, 4, 2, .2, 0)): m.heap(x, z, rx, rz, h, 0, "silt", a)
    for x, z, rx, rz, h in ((-2, 22.6, 5, 1.6, .25), (-7.6, 19, 1.5, 2.6, .2), (0, 16.6, 3, .8, .2), (-10.8, -6, 1.4, 3, .2), (0, -8, 6, .9, .16), (10.4, 6.6, 1.6, 2, .2), (-6, 14, 1.8, 2, .12)): m.heap(x, z, rx, rz, h, -3.6, "silt")
    m.rubble(-26.7, 0, 2.2, 26); m.rubble(2, 0, 2.4, 30, -3.6); m.rubble(-30, 28, 4, 24); K.strew(s, m, -44, 44, -39, -14, 40); K.strew(s, m, -44, 44, 14, 39, 40); K.strew(s, m, -44, -18, -14, 14, 16);
    for x, z, rx, rz, a in ((-28, -36, 12, 4, 0), (10, -37, 14, 3, 0), (-40, 34, 6, 6, 0), (40, 38, 7, 3, 0)): m.heap(x, z, rx, rz, .18, .006, "sand", a, 24, 5)
    m.later.append(lambda: (SH.prune(m), K.NEW.__setitem__(0, False)))

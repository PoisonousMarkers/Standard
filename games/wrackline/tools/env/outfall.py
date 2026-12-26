"""Outfall: five culvert mouths side by side in one headwall, their gates hanging at five heights under a row of hoist frames,
the middle one fallen. In front a stilling basin with energy blocks. Ground -8 m, the lowest and the last before the Barrage.

Nothing playable may go below -9 m, the lowest water: so basin, sunk tunnels and channel are 0.9 m down and no more.
"""
import math
import numpy as np
from place import Site
from kit import unit
import dress as D
import fittings as F
from marigold import bar, patch, rivets
from pieces import bars, drifts, links, ragged, shelter, spin, stand, wall
import works as K

MOUTHS = (-28, -14, 0, 14, 28); WIDE, CROWN, CUT = 5.5, 8.0, 2.2     # half width, height, and the cut corners of a tunnel
FACE, END, REAR, TOP = 8.0, 36.0, 44.5, 12.5                 # the headwall's face, the tunnels' end, the back of the block, its top
LOW = -.9
PLATE_LIFT = .012  # cast surface above the collision ramp
GATES = {-28: 6.6, -14: 9.4, 14: 7.9, 28: 3.0}               # how high each gate hangs; the middle one is gone
PIERS = (-35, -21, -7, 7, 21, 35)


def layout():
    s = Site("outfall", "Outfall", -8, -80, 80, -47.5, 47.5, floor=-2.6); s.plain = []
    W, E, N, S = 90, -90, 0, 180
    # --- What is sunk ---
    s.cut(-43, 43, -27, 2, LOW)                              # the stilling basin
    s.ramp("slip", -43, 43, -4, 2, LOW, 0, "z", base=-1.4); s.ramp("slip", -43, 43, -27, -21, 0, LOW, "z", base=-1.4)
    for x in (0, 28):                                        # two tunnels go down
        s.cut(x - WIDE, x + WIDE, 10, END, LOW); s.ramp("slip", x - WIDE, x + WIDE, 10, 17, 0, LOW, "z", base=-1.4)
    s.cut(-3, 3, END, 37.2, LOW); s.cut(-14.5, 14.5, 37.2, 43.6, LOW)     # the valve chamber behind them
    s.ramp("slip", -14.5, -9, 37.2, 43.6, 0, LOW, "x", base=-1.4); s.ramp("slip", 9, 14.5, 37.2, 43.6, LOW, 0, "x", base=-1.4)
    for x0, x1, z, a, b in ((-8.5, -5.5, 21, 0, LOW), (5.5, 8.5, 30, LOW, 0), (19.5, 22.5, 21, 0, LOW)): s.cut(x0, x1, z - 2.25, z + 2.25, LOW); s.ramp("slip", x0, x1, z - 2.25, z + 2.25, a, b, "x", base=-1.4)
    s.cut(48, 52, -45, 30, LOW); s.cut(33.5, 48, 26, 30, LOW); s.cut(43, 48, -19, -15, LOW)     # the drain: from the creek, a branch to the basin, on into the last tunnel
    s.ramp("slip", 48, 52, -45, -39, 0, LOW, "z", base=-1.4)
    s.surface(-80, 80, -47.5, 47.5, "silt"); s.surface(-44.4, 44.4, -28, 8, "floor"); s.surface(-36.5, 36.5, 8, 45, "floor"); s.surface(-62, -36.5, 8, 31, "floor"); s.surface(36.5, 47, 8, 26, "floor")

    # --- The block with the tunnels ---
    def pier(x, holes): s.wall("tunnel_wall", x, x, FACE, END, CROWN + 1, holes, t=3, y=-1, foot=-.6); s.plain.append(s.walls.pop())
    pier(-35, [(25.75, 3.5, 4.0, 1)]); pier(-21, [(30, 4.5, 5.0, 1)]); pier(-7, [(21, 4.5, 5.0)]); pier(7, [(30, 4.5, 5.0)]); pier(21, [(21, 4.5, 5.0)]); pier(35, [(28, 4, 1.5)])
    s.wall("tunnel_end", -36.5, 36.5, 36.6, 36.6, 6, [(-16.5, 2.0, 3.4, 1), (0, 5.0, 5.0), (16.5, 2.0, 3.4, 1)], t=1.2, y=-1, foot=-.6); s.plain.append(s.walls.pop())
    s.box("mass", "concrete", -36.5, 36.5, FACE, REAR, CROWN, TOP, draw=False); s.box("mass", "concrete", -36.5, 36.5, END, REAR, 5, CROWN, draw=False); s.box("mass", "concrete", -36.5, 36.5, 43.6, REAR, -1, 5, draw=False)
    for sg in (-1, 1): s.box("mass", "concrete", sg * 19, sg * 36.5, 37.2, 43.6, -1, 5, draw=False)
    for x in (-28, 28): y = 0 if x < 0 else LOW; s.box("turbine", "hull", x - 3.4, x + 3.4, 35.1, END, y, y + 7.2)
    for x in PIERS: s.box("head_pier", "concrete", x - 1.2, x + 1.2, 4, FACE, 0, TOP + 1)
    for x, y in GATES.items(): s.box("gate", "hull", x - 5.7, x + 5.7, 5.4, 6.3, y, y + 5.2)
    s.box("walkway", "walk", -36.2, 36.2, 2.4, 4, 9.0, 9.2); s.box("walk_rail", "thin", -36.2, 36.2, 2.4, 2.5, 9.2, 10.2)
    # hoist frames on top: a crown with its middle fallen out
    for x in PIERS: s.box("hoist_leg", "concrete", x - .9, x + .9, 4.6, 7.4, TOP + 1, 19.4 if x != 7 else 16.6)
    for a, b in ((-35, -21), (-21, -7), (7, 21), (21, 35)): s.box("hoist_beam", "roof", a + .9, b - .9, 4.8, 7.2, 17.6, 19.4); s.box("hoist", "hull", (a + b) / 2 - 3.6, (a + b) / 2 + 3.6, 4.7, 7.3, 19.4, 22.6)
    s.box("fallen_beam", "concrete", 2.6, 4.8, -15.5, -5.5, LOW, LOW + 2.5); s.box("fallen_leg", "concrete", 3.4, 7.0, -18.2, -16.6, LOW, LOW + 1.2); s.box("fallen_leg", "concrete", -1.2, 1.4, -3.2, -1.8, LOW, .7)

    # --- Wings: a wall on beyond the block, and the training walls down both sides of the basin ---
    for sg in (-1, 1):
        s.wall("wing_wall", sg * 36.5, sg * 44.4, 8.7, 8.7, 10, [(sg * 40.6, 3, 3)], t=1.4)
        s.wall("training_wall", sg * 43.7, sg * 43.7, 2, 8, 11, [(5, 4, 5, 1)], t=1.4, y=-1, foot=0); s.plain.append(s.walls.pop())
        gap = [(-17, 4, 3.5)] if sg > 0 else []
        s.wall("training_wall", sg * 43.7, sg * 43.7, -21, 2, 3.5, gap, t=1.4, y=-1, foot=LOW); s.plain.append(s.walls.pop())
        s.ramp("training_top", *sorted((sg * 43, sg * 44.4)), -13.5, 2, 2.5, 10, "z", base=2.5)

    # --- The basin: blocks in two rows, a sill with three gaps, two shelters ---
    def gone(x, z):                                              # three of them gave way themselves: one end stands, the other is waist high
        g = 1 if x > 0 else -1; s.box("block_stump", "concrete", min(x - g * 1.3, x + g * .2), max(x - g * 1.3, x + g * .2), z - 1.1, z + 1.1, LOW, LOW + 2.5, side=g); s.box("block_stump", "concrete", min(x + g * .2, x + g * 1.3), max(x + g * .2, x + g * 1.3), z - 1.1, z + 1.1, LOW, LOW + 1.6, draw=False)
    for x in (-35, 19, 37): s.box("energy_block", "concrete", x - 1.3, x + 1.3, -8.2, -6, LOW, LOW + 2.5)
    gone(-17, -7.1); gone(-4, -13.3); gone(32.5, -13.3)
    for x in (-26, -8, 10, 28): s.box("energy_block", "concrete", x - 1.3, x + 1.3, -8.0, -6.2, LOW, LOW + 1.2)
    for x in (-30.5,): s.box("energy_block", "concrete", x - 1.3, x + 1.3, -14.4, -12.2, LOW, LOW + 2.5)
    for x in (-22, 23.5, 40): s.box("energy_block", "concrete", x - 1.3, x + 1.3, -14.2, -12.4, LOW, LOW + 1.2)
    for a, b in ((-43, -36.5), (-31, -3), (3, 31), (36.5, 43)): s.box("weir", "concrete", a, b, -20.8, -19.8, LOW, LOW + 1.2)
    shelter(s, "vault", -14, -16, 5.4, 6.4, "z", LOW); shelter(s, "torn", 14, -16, 5.4, 6.4, "z", LOW)

    # --- The bank side of the basin, where the road comes in ---
    shelter(s, "vault", -13, -38.5, 6, 5); stand(s, "site_outfall_head", -24.4, -30.6, 20); shelter(s, "torn", -33, -37, 6, 5); stand(s, "prop_slab", -3, -41, 6); wall(s, "course", 9, -39, "z"); stand(s, "prop_pipe_straight", 14.4, -32.8, 8, sink=.1); shelter(s, "ribbed", 20, -39, 5, 6, "z"); wall(s, "broken", -44, -33, "z"); stand(s, "prop_valve", -20, -42.4, 70)
    s.box("runner", "hull", 31.0, 33.4, -37.2, -34.8, 0, 2.5); wall(s, "sunk", 42, -36); stand(s, "prop_sinker_a", 37, -30.4, 80)
    # --- West: pads and roofs on the way to the valve house ---
    shelter(s, "vault", -60, -33, 5, 6, "z"); wall(s, "rib", -70, -26); s.at("valve_pit", "concrete", -52, -24, 4, 3.2, 1.2, heads=3); stand(s, "prop_pipe_bend", -62.4, -20.4, 30); shelter(s, "torn", -55, -9, 6, 5); wall(s, "broken", -68, -10, "z"); stand(s, "prop_junction_box", -48.6, 1, 90); wall(s, "course", -60, 3); stand(s, "prop_pump", -72, 4, 10); s.at("valve_pit", "concrete", -73, 20, 4, 3.2, 1.2, heads=3); wall(s, "sunk", -70, 34, "z"); stand(s, "prop_slab", -56, 37.4, 8); K.stoplogs(s, -45, 37, "x", 4)
    # the store of the outer yard: a crane over the pipes that were never laid, flap valves leaning in a row, one that fell
    crane(s, -49, -37, 13, 7); stand(s, "site_outfall_flap", -76.2, -19.4, 84); stand(s, "site_outfall_flap", -76.4, -15.6, 90); stand(s, "site_outfall_flap", -75.6, -11.6, 74, sink=.35); stand(s, "prop_sluice_plate", -75.4, -30.6, 8); stand(s, "prop_sluice_plate", -75.0, -28.4, 2, sink=.2); stand(s, "prop_grille", -64.4, -41.6, 172); stand(s, "site_outfall_head", -52.4, -16.4, 0); stand(s, "prop_pipe_broken", -74.6, 11.4, 80); stand(s, "prop_boiler", -76, 41, 70, sink=.2); 0
    s.wall("valve_wall", -62, -46, 10, 10, 4.5, [(-57.5, 2.0, 2.4)], t=.6); s.wall("valve_wall", -62, -46, 31, 31, 4.5, [(-50, 2.0, 2.4)], t=.6); s.wall("valve_wall", -62, -62, 10, 31, 4.5, [(26, 1.2, 2.2)], t=.6)
    s.wall("valve_wall", -46, -46, 10, 31, 4.5, [(14, 2.0, 2.4), (25.75, 2.4, 3.0)], t=.6); s.wall("valve_inner", -61.7, -46.3, 20, 20, 4.5, [(-59, 2.0, 2.4), (-49, 2.0, 2.4)], t=.5); [s.box("roof", "roof", *a, 4.5, 5.0) for a in ((-62.4, -45.6, 9.6, 22.4), (-62.4, -45.6, 24.8, 31.4), (-62.4, -54.4, 22.4, 24.8), (-52.0, -45.6, 22.4, 24.8))]
    for z in (24, 27.5): s.box("passage_wall", "concrete", -45.7, -36.5, z - .25, z + .25, 0, 3.2, draw=False); s.walls.append(dict(name="passage_wall", kind="concrete", axis="x", at=z, t=.5, a0=-45.7, a1=-36.5, y0=0, y1=3.2, holes=[], base=0))
    s.box("roof", "roof", -45.7, -36.5, 23.6, 27.9, 3.2, 3.6)
    for x, z in ((-55.5, 15), (-51, 16.8), (-56, 24.8)): s.box("valve", "hull", x - 1.2, x + 1.2, z - .8, z + .8, 0, 2.0)
    s.at("switch_row", "thin", -52.6, 28.6, 3.0, .8, 2.1)
    J = dict(drift=0, sink=0); stand(s, "hall_test_desk", -53.4, 19.2, 0, **J); stand(s, "hall_oilskins", -60.4, 30.2, 0, **J); K.gauges(s, -54.7, 10.62); K.wheel_row(s, -50.9, 10.95, "x", 4, face=1); K.wheel_row(s, -54.4, 20.62, "x", 5, face=1); stand(s, "trace_meal", -52.4, 25.6, 30, solid=False, **J); stand(s, "prop_barrel_a", -46.9, 30.2, 0, **J)
    s.box("spare_leaf", "hull", -76.5, -65.5, -39.5, -34.5, 0, .36); s.box("pipe_ring", "concrete", -51.2, -49.0, -38.5, -36.0, 0, 2.5); s.box("pipe_ring", "concrete", -48.6, -46.4, -38.3, -35.8, 0, 2.5); s.box("pipe_ring", "concrete", -72.4, -70.2, 11.0, 13.5, 0, 2.5)
    s.box("pipe_ring", "concrete", 56.0, 58.2, -40.2, -37.7, 0, 2.5); s.box("pipe_ring", "concrete", 73.0, 75.2, 14.6, 17.1, 0, 2.5);
    # --- East: the drain and its covered part, 1.4 m clear inside ---
    for x in (47.5, 52.5):
        s.box("drain_kerb", "concrete", x - .5, x + .5, -8, 7, 0, 1.0)
        if x > 50: s.box("drain_kerb", "concrete", 52, 53, 11, 31, 0, 1.0)
        else: s.box("drain_kerb", "concrete", 47, 48, 11, 26, 0, 1.0)
    for z0, z1 in ((-8, 7), (11, 30)): s.box("drain_lid", "roof", 48, 52, z0, z1, .5, 1.0)
    s.box("drain_kerb", "concrete", 36.5, 47, 25, 26, 0, 1.0); s.box("drain_kerb", "concrete", 36.5, 52, 30, 31, 0, 1.0); s.box("drain_lid", "roof", 36.5, 48, 26, 30, .5, 1.0)
    s.box("step", "concrete", 48, 49.2, 7.6, 10.4, LOW, -.1); s.box("step", "concrete", 50.8, 52, -22, -19.6, LOW, -.1); s.box("slab", "concrete", 48, 52, -29, -24.8, -.3, 0)
    shelter(s, "ribbed", 62, -32, 5, 6, "z"); wall(s, "broken", 70, -20); stand(s, "prop_sinker_c", 58, -22, 80); s.at("valve_pit", "concrete", 66, -8, 4, 3.2, 1.2, heads=3); wall(s, "rib", 57, -4, "z"); shelter(s, "vault", 70, 6, 6, 5); stand(s, "hall_valve_block", 58, 8, 6); wall(s, "course", 62, 18); stand(s, "site_outfall_head", 71.4, 21, 40); shelter(s, "torn", 63, 34, 5, 6, "z"); wall(s, "sunk", 47, 38); stand(s, "hall_drain_pump", 41.4, 15, 0); K.stoplogs(s, 39.6, 20.0, "z", 3.0); stand(s, "prop_pipe_broken", 74, 38, 30); stand(s, "prop_boiler", 74.6, -38, 12, sink=.16)
    # the screens that kept weed and wood out of the tunnels: taken down and stood along the eastern yard. They are what you see of it from afar
    for z, n, h in ((-27, 5.6, 5.8), (-11, 6.4, 6.6), (30, 5.6, 5.8)): s.at("screen_foot", "concrete", 76.2, z, 1.4, n, 1.2); s.at("screen", "thin", 76.2, z, .5, n, h - 1.2, 1.2)
    stand(s, "prop_grille", 72.4, -14.6, 60); stand(s, "prop_wave_breaker", 60.6, 41.8, 50); stand(s, "old_gantry_wheel", 72.6, -2.4, 30)
    stand(s, "prop_anchor", -2.0, -28.3, 24); stand(s, "prop_sinker_b", 8.2, -28.1, 70)      # at the head of the ramp, before the mouths
    # in the basin: what came down the tunnels and what the tide brought up to the sill
    stand(s, "site_outfall_flap", 38.6, -11.6, 96, LOW); stand(s, "prop_channel_buoy", -36.8, -17.8, 200, LOW); stand(s, "prop_skiff", 25.6, -17.6, 62, LOW, .16); stand(s, "prop_tyres", 6.4, -11.4, 40, LOW); stand(s, "prop_barrel_b", -19.4, -17.0, 20, LOW); stand(s, "prop_grille", -40.6, -7.8, 84, LOW)
    # traces
    I = dict(drift=0)
    for q in (("trace_meal", -32.2, -36.2, 20), ("trace_waders", -34.4, -38.0, 200), ("trace_plate_arrow", -63.4, -40.2, 262), ("trace_plate_tally", -56.8, -10.9, 180), ("trace_plate_water", 46.6, -38.6, 90), ("trace_stakes", 53.4, -33.4, 88), ("prop_net_heap", 4.6, -23.0, 0, -.4), ("prop_chain_pile", -46.0, -33.0, 0), ("trace_ladder", -41.6, 22.6, 88), ("old_shells", 54.6, -17.8, 30), ): stand(s, *q, solid=False, **I)
    for q in (("trace_tool_cart", -53.8, -31.6, 30), ("trace_lamp_stand", -44.4, -39.6, 200), ("trace_cairn", 57.6, -42.4, 0), ("trace_tool_cart", 65.6, 38.9, 100)): stand(s, *q, **I)
    # the shafts at both ends of the block, piers against its sides, frames with stop logs over the drain
    K.stair_tower(s, -39.1, 38.6, 4.6, 5, 17.5); K.stair_tower(s, 39.1, 38.6, 4.6, 5, 17.5)
    K.rakes(s, "z", -36.5, -1, (11.4, 19.9, 30.2, 34.2), 9.6); K.rakes(s, "z", 36.5, 1, (12.2, 17.2, 22.4, 34.0), 9.6)
    K.trestle(s, 50, -12.6, 3.6, "z", 2.75, .6); K.trestle(s, 50, -32.2, 3.6, "z", 2.75, .6); K.standpipes(s, 45.9, 2.2, "x", 2)
    s.box("trash_rack", "thin", 48, 49.4, 19.6, 19.9, LOW, .5); s.box("trash_rack", "thin", 40.6, 40.9, 28.8, 30, LOW, .5)      # what is left of two screens in the covered drain; the rest was carried off
    # --- In the tunnels ---
    Q = dict(drift=.16, sink=.02); wall(s, "broken", -30.5, 14, "x", 2); stand(s, "prop_pump", -25.6, 21, 4, **Q); K.stoplogs(s, -30.6, 31.6, "x", 2.4); stand(s, "hall_duct_covers", -15.5, 13, 6, **Q); wall(s, "course", -11.2, 26.6, "x", 2); stand(s, "prop_valve", -17.6, 22.6, 90, **Q); s.at("spool", "hull", 16.4, 14.5, 2.5, 1.5, 2.5); stand(s, "prop_junction_box", 11, 22, 184, **Q); K.standpipes(s, 17.4, 25, "z", 2); stand(s, "hall_valve_block", 12.6, 32.6, 90, **Q)
    K.stoplogs(s, -2.6, 19.6, "x", 2.4, LOW); stand(s, "prop_pipe_bend", 3.3, 26, 20, LOW, **Q); wall(s, "broken", 30.2, 20.2, "z", 2, True, LOW); stand(s, "prop_slab", 25.0, 27.6, 4, LOW, **Q); K.spare_valve(s, -25, 26.4, "x")
    J = dict(drift=0, sink=0)
    for q in (("trace_lamp_stand", -9.2, 25.0, 40), ("trace_workbench", 17.6, 17.8, 88), ("trace_tool_cart", -17.8, 19.0, 80)): stand(s, *q, **J)
    for q in (("trace_waders", 24.0, 31.4, 0, LOW), ("trace_ladder", -31.6, 19.4, 84, 0), ("trace_plate_tally", -9.4, 38.2, 0, LOW + .1), ("trace_meal", 15.4, 42.6, 10, 0)): stand(s, *q, solid=False, **J)
    for x in (-6.2, 6.2): s.box("pump", "hull", x - 1.5, x + 1.5, 39.4, 41.8, LOW, LOW + 2.5)
    s.box("fallen_slab", "concrete", -3.9, .4, 31.4, 33.8, LOW, LOW + 1.2)

    # --- Loot, machines ---
    s.loot("switch_cabinet", -1.2, 43.34, LOW, yaw=N, tier=3, label="turbine control", supply=True); s.loot("wall_box", 1.6, 43.47, LOW, yaw=N, tier=3, label="turbine control")
    s.loot("switch_cabinet", 3.8, 35.74, LOW, yaw=N, tier=3, label="gate motor", supply=True); s.loot("steel_drum", 32.95, 33.4, LOW, yaw=80, tier=3, label="sump", supply=True)
    s.loot("wood_crate", 51.3, 28.7, LOW, yaw=100, tier=3, label="washed into the drain", supply=True); s.loot("sealed_case", -31.1, 34.5, yaw=-5, tier=2, label="turbine spares", supply=True)
    s.loot("stores_box", -11.6, 35.65, yaw=N, tier=2, label="turbine spares"); s.loot("cargo_box", 11.2, 35.3, yaw=N, tier=2, label="turbine spares", supply=True)
    s.loot("wall_box", 8.63, 26.8, yaw=E, tier=2, label="gate motor"); s.loot("switch_cabinet", -61.44, 17.6, yaw=E, tier=2, label="valve controls")
    s.loot("wall_box", -61.57, 22.4, yaw=E, tier=2, label="valve controls"); s.loot("chart_drawers", -46.685, 21.6, yaw=W, tier=2, label="valve controls", supply=True)
    s.loot("sealed_case", 70.6, 7.2, yaw=7, tier=2, label="any", supply=True); s.loot("wood_crate", -61.75, -32.2, yaw=-84, label="any", supply=True)
    s.loot("sealed_case", 15.9, -16.4, LOW, yaw=94, tier=2, label="any", supply=True); s.loot("steel_drum", 43, 9.85, yaw=172, label="any", supply=True)
    s.thing("pulse_emitter", 12.6, 42.4, -.31); s.thing("workshop_drawing", -53, 11.2); s.thing("capacitor_bank", 26, 34, LOW); s.thing("bodkin_round", -14, -15, LOW, 24); s.thing("stim", -48, 29); s.thing("limpet_charge", 50, 9.4, LOW, 2); s.thing("bandage", -33, -37, count=2); s.thing("longshore_round", 17.8, 34.6, count=8); s.thing("gun_coil", -12, 12)
    s.post("outfall bulwark 1", "Bulwark", 0, 2.1, yaw=N, route=[(-28, 2.1), (-21.5, LOW, -10.2), (-1.5, LOW, -10.2)])
    s.post("outfall bulwark 2", "Bulwark", -22, -36.5, yaw=S, route=[(-6, -31), (22, -29.5), (4, -31)])
    s.post("outfall locker 1", "Locker", -14, 32, yaw=N, route=[(-10.6, 31.5), (-17.4, 30)]); s.post("outfall locker 2", "Locker", 57, 30, yaw=N, route=[(57, 24), (68, 27)])
    s.post("outfall drover 1", "Drover", 14, 18, yaw=S, route=[(14, 28.5), (2, LOW, 30), (-2.4, LOW, 23), (-12, 20.4), (-14, 6.8), (14, 6.8)])
    s.post("outfall drover 2", "Drover", -66, -3, yaw=E, route=[(-52, -3), (-47.5, 6.4), (-66, 7), (-66, -17), (-57, -17)])
    s.post("outfall drover 3", "Drover", 56, -14, yaw=W, route=[(63, -14), (63, 1.5), (56, 1.5)])
    s.post("outfall picker 1", "Picker", -58, 13, yaw=E, route=[(-53, 13), (-49, 18.6), (-49, 23), (-59, 23), (-59, 18)]); s.post("outfall picker 2", "Picker", 28, 23.5, LOW, S, route=[(24.4, LOW, 31), (24.6, LOW, 23.5)])
    s.post("outfall lark 1", "Lark", -12, -10, 11, S); s.post("outfall lark 2", "Lark", 18, -22, 12, W); s.post("outfall lark 3", "Lark", 60, -2, 10, E)

    # --- Rooms, lamps ---
    for i, x in enumerate(MOUTHS): s.room(f"Tunnel {i + 1}", x - WIDE, x + WIDE, FACE, END, LOW if x in (0, 28) else -.31, CROWN)      # (a little below the floor: it is wet in there, not the dry floor of a room)
    for x, z in ((-21, 30), (-7, 21), (7, 30), (21, 21)): s.room("Cross passage", x - 1.5, x + 1.5, z - 2.25, z + 2.25, LOW, 4)
    s.room("Valve chamber", -19, 19, 37.2, 43.6, LOW, 5); s.room("Valve house", -61.7, -46.3, 10.3, 30.7, 0, 4.5); s.room("Passage", -45.7, -33.5, 24.25, 27.25, 0, 3.2); s.room("Drain", 48, 52, -8, 30, LOW, .5); s.room("Drain, west leg", 33.5, 48, 26, 30, LOW, .5)
    # the order matters: the game draws from it which of the tubes under a roof are old and dim (SiteView::hang), so the wall lamps stand where a dead one would fall
    for x in MOUTHS:
        for z in (12.8, 24, 33): s.lamp(x, 7.4, z, 24, 20)
    walls = [(-20.45, 3.95, 3.4, N), (-6.45, 3.95, 3.4, N), (7.55, 3.95, 3.4, N), (21.55, 3.95, 3.4, N), (-38.4, 7.95, 3.4, N), (38.4, 7.95, 3.4, N), (-55.6, 9.67, 3.1, N), (-45.67, 16.2, 3.1, E)]
    tubes = [(-12.4, 4.7, 40.4, 20, 14), (0, 4.7, 40.4, 20, 14), (-6.2, 4.7, 38.7, 20, 14), (6.2, 4.7, 38.7, 20, 14), None, (12.4, 4.7, 40.4, 20, 14), None, None, (-58, 4.3, 12.8, 18, 14), None, (-48.6, 4.3, 14.0, 18, 14), (-49, 4.3, 24.2, 18, 14), None, (-58.6, 4.3, 27.2, 18, 14),
             (-14, 2.02, -16, 3, 7), (14, 2.02, -16, 3, 7), (-41, 3.0, 25.75, 4, 8), *[(x, .47, z, 5, 8) for x, z in ((50, 0), (50, 17), (43, 28))]]
    for q in [None, *tubes, None, None]:
        if q: s.lamp(*q)
        else: x, z, y, w = walls.pop(0); s.lamp(x, y, z, 4, 10, down=False, mount="wall", yaw=w)

    # --- For check.py ---
    s.routes = [("open", "Quick and open", [(-6, -44), (0, -29), (0, -20.3, LOW), (-1.6, -10, LOW), (-4.4, 0, -.2), (-3.4, 9), (0, 18, LOW), (2.4, 30, LOW), (0, 36.6, LOW), (0, 38.6, LOW)]),
                ("covered", "Covered and slow", [(-62, -44), (-60, -33), (-56, -20), (-55, -9), (-57.5, 5), (-57.5, 12), (-59, 20), (-58, 28), (-47.5, 25.75), (-40, 25.75), (-31, 25.75), (-28, 29), (-21, 30), (-14, 31), (-16.5, 36.6), (-16.5, 40.4), (-10, 38.4, -.7), (0, 38.6, LOW)]),
                ("low", "Low water only", [(50, -44), (50, -30, LOW), (50, -14, LOW), (50, 0, LOW), (50, 9, LOW), (50, 20, LOW), (49, 28, LOW), (40, 28, LOW), (31, 28, LOW), (26, 23, LOW), (21, 21, -.5), (14, 28), (7, 30, -.4), (0, 36.6, LOW)])]
    s.lanes = [(-19.2, -8.8, 28, 35)]
    s.zones = [("Basin", -42.8, 42.8, -27, 7.8), ("Tunnels", -33.4, 33.4, 8.2, 35), ("Bank side", -46, 46, -44, -22), ("West", -78, -45, -40, 40), ("East", 45, 78, -40, 40), ("Valve chamber", -18.8, 18.8, 37.4, 43.4), ("Valve house", -61.6, -46.4, 10.4, 30.6)]
    s.shot("mouths", (2.5, 1.8, -33), (-4, 6.6, 8), 72, 5); s.shot("basin", (37, .9, -17), (-14, 3.4, 5), 66, 5); s.shot("tunnel", (-3.6, 1.6, 12.5), (1.4, 2.2, 36), 70, 5); s.shot("out", (15.2, 1.7, 33.5), (13.4, 2.4, 0), 66, 5)
    s.shot("chamber", (-13.4, 1.7, 39.6), (4, 1.6, 41.0), 72, 5); s.shot("valve house", (-59.8, 1.7, 15.4), (-48.6, 1.5, 11.8), 74, 5); s.shot("drain", (50.8, .9, -20), (46, 1.2, 4), 66, 5); s.shot("drain inside", (50.9, .15, 11.6), (49.4, -.3, 28), 72, 5); s.shot("cross", (-30.2, 1.75, 23.6), (-17, 1.9, 32.6), 70, 5)
    s.shot("west", (-77.5, 2.4, -44), (-46, 3.6, 2), 62, 5); s.shot("over", (64, 34, -58), (0, 2, 4), 52, 5); s.shot("gates", (-24, 1.6, -1), (6, 8.5, 6), 70, 5)
    s.shot("ramp debris", (-1.4, .55, 12.4), (-3.9, -.42, 14.8), 74, 5)
    s.shot("basin lip", (4.2, .9, 3.1), (0, -.15, 1), 74, 5)
    return s


# --- Looks -------------------------------------------------------------------------------------------------------------
@D.look("slip")
def slip(m, lo, hi, q):
    """A sloping floor of cast plates."""
    ax, a, b = q["ramp"]; i = 0 if ax == "x" else 2; j = 2 - i; h = lambda t: a + (b - a) * (t - lo[i]) / (hi[i] - lo[i]) + PLATE_LIFT
    for u0, u1 in D.segments(lo[i], hi[i], 3):
        for v0, v1 in D.segments(lo[j], hi[j], 4):
            P = lambda u, v: (u, h(u), v) if i == 0 else (v, h(u), u); m.face([P(u0, v0), P(u1, v0), P(u1, v1), P(u0, v1)], (0, 1, 0), "floor")
@D.look("drain_kerb")
def drain_kerb(m, lo, hi, q):
    ax = 0 if hi[0] - lo[0] > hi[2] - lo[2] else 2
    for a, b in D.segments(lo[ax], hi[ax], 4): p, r = lo.copy(), hi.copy(); p[ax], r[ax] = a + .01, b - .01; m.box(p, r, .024)
    D.fringe(m, lo, hi, .35, 2)
@D.look("drain_lid")
def drain_lid(m, lo, hi, q):
    ax = 0 if hi[0] - lo[0] > hi[2] - lo[2] else 2
    for k, (a, b) in enumerate(D.segments(lo[ax], hi[ax], 2)): p, r = lo.copy(), hi.copy(); p[ax], r[ax] = a + .015, b - .015; r[1] -= .03 * (k % 3 == 1); m.box(p, r, .05, style="clean", skip="")


@D.look("head_pier")
def buttress(m, lo, hi, q):
    """A pier between two gates: cut nose, slots for the gates lined with steel, a steel shoe."""
    c = (lo[0] + hi[0]) / 2; k = .34; o = [(lo[0], hi[2]), (lo[0], lo[2] + k), (lo[0] + k, lo[2]), (hi[0] - k, lo[2]), (hi[0], lo[2] + k), (hi[0], hi[2])]; y = lo[1]
    for t in (4, 8, hi[1]):
        for a, b in zip(o, o[1:]):
            n = (a[1] - b[1], 0, b[0] - a[0]); n = n if (np.array(((a[0] + b[0]) / 2 - c, (a[1] + b[1]) / 2 - 6)) @ (n[0], n[2])) > 0 else (-n[0], 0, -n[2])
            m.face([(a[0], y + .02, a[1]), (b[0], y + .02, b[1]), (b[0], t - .02, b[1]), (a[0], t - .02, a[1])], n)
        m.face([(c + (x - c) * .97, t - .02, z + .03) for x, z in o], (0, 1, 0), style="clean"); y = t
    m.face([(x, hi[1] - .02, z) for x, z in o], (0, 1, 0), "floor")
    for sg in (-1, 1):
        x = c + sg * 1.2
        for z in (5.2, 6.5): m.box((min(x, x + sg * .1), 0, z - .1), (max(x, x + sg * .1), hi[1], z + .1), .02, "steel", base=0)
        m.box((min(x, x + sg * .015), 0, 5.3), (max(x, x + sg * .015), hi[1], 6.4), .0, "seal")
    m.box((lo[0] + k + .1, .5, lo[2] - .06), (hi[0] - k - .1, 2.9, lo[2] + .02), .03, "steel", skip="s"); rivets(m, [(x, y, lo[2] - .06) for x in (lo[0] + k + .22, hi[0] - k - .22) for y in np.arange(.7, 2.85, .4)], (0, 0, -1), .03)
    m.weed((lo[0], lo[2] - .01), (hi[0], lo[2] - .01), (0, -1), 0, .6, 4); [m.weed((c + sg * 1.21, lo[2]), (c + sg * 1.21, hi[2]), (sg, 0), 0, .5, 3) for sg in (-1, 1)]


@D.look("gate")
def gate(m, lo, hi, q):
    """A sluice gate: a skin plate behind, girders in front, end posts with wheels, a rubber lip."""
    x0, x1, z0, z1, y0, y1 = lo[0], hi[0], lo[2], hi[2], lo[1], hi[1]
    m.box((x0, y0 + .05, z1 - .18), (x1, y1, z1), .02, "hull", base=y0 - 1.2, style="clean", skip=""); m.box((x0 + .1, y0 - .06, z1 - .16), (x1 - .1, y0 + .07, z1 - .04), .02, "rubber", skip="t")
    for y in np.linspace(y0 + .12, y1 - .16, 6): m.box((x0, y - .06, z0 + .02), (x1, y + .06, z1 - .16), .015, "steel", skip="s"); m.box((x0, y - .16, z0), (x1, y + .16, z0 + .05), .012, "steel", skip="")
    for x in np.linspace(x0 + .12, x1 - .12, 8): m.box((x - .035, y0 + .06, z0 + .16), (x + .035, y1 - .04, z1 - .17), .0, "steel", skip="s")
    for x in (x0 + .06, x1 - .06): m.box((x - .12, y0, z0 - .04), (x + .12, y1, z1), .03, "steel", skip="")
    for x in (x0 + 2.6, x1 - 2.6):
        m.box((x - .3, y1 - .05, z0 + .2), (x + .3, y1 + .5, z1 - .2), .08, "steel"); top = 17.6
        for d in (-.12, .12): m.tube([(x + d, y1 + .3, (z0 + z1) / 2), (x + d, top, (z0 + z1) / 2)], .035, 6, "cable")
    for _ in range(7): K.hang(m, m.rng.uniform(x0 + .5, x1 - .5), y0 + .02, z0 + .08, (0, -1), m.rng.uniform(.1, .3), m.rng.uniform(.15, .5))        # wrack on the lip


@D.look("hoist_leg")
def hoist_leg(m, lo, hi, q):
    m.box(lo, hi, .3, style="clean", skip="b")
    if hi[1] < 17: m.rebar((lo[0] + hi[0]) / 2 - .6, hi[1], (lo[2] + hi[2]) / 2 - .9, 5, ("x", 1.2), (0, 1, .1), 1.2, .02); m.rebar((lo[0] + hi[0]) / 2, hi[1], lo[2] + .5, 5, ("z", 1.8), (.1, 1, 0), 1.0, .02)
@D.look("hoist_beam")
def hoist_beam(m, lo, hi, q): D.portal(m, "x", (lo[2] + hi[2]) / 2, hi[2] - lo[2], lo[0] - .02, hi[0] + .02, hi[1], hi[1] - lo[1], 1.7); m.face([(lo[0], hi[1], lo[2]), (hi[0], hi[1], lo[2]), (hi[0], hi[1], hi[2]), (lo[0], hi[1], hi[2])], (0, 1, 0), "floor")
@D.look("hoist")
def hoist(m, lo, hi, q):
    """The winding gear, in a cut-cornered steel case with the drums showing below."""
    m.prism([(lo[2], lo[1]), (hi[2], lo[1]), (hi[2], hi[1] - .7), (hi[2] - .7, hi[1]), (lo[2] + .7, hi[1]), (lo[2], hi[1] - .7)], "x", lo[0] + .5, hi[0] - .5, mat="steel")
    c = (lo + hi) / 2; m.box((c[0] - .7, hi[1] - .05, c[2] - .5), (c[0] + .7, hi[1] + .5, c[2] + .5), .1, "steel"); m.lathe((c[0] + 2.1, hi[1] - .05, c[2]), "y", [(0, .3), (.7, .3), (.7, .42), (.85, .42), (.95, 0)], 12); m.tube([(c[0] - 2.6, hi[1], c[2]), (c[0] - 2.6, hi[1] + 2.6, c[2])], .04, 5, "steel")
    for sx in (-1, 1): m.box((c[0] + sx * 1.75 - .02, lo[1] + .5, lo[2] - .05), (c[0] + sx * 1.75 + .02, hi[1] - .9, lo[2]), 0, "seal", skip="s")
    for x in np.linspace(lo[0] + .7, hi[0] - .7, 5): m.prism([(lo[2] - .06, lo[1]), (hi[2] + .06, lo[1]), (hi[2] + .06, hi[1] - .72), (hi[2] - .72, hi[1] + .06), (lo[2] + .72, hi[1] + .06), (lo[2] - .06, hi[1] - .72)], "x", x - .07, x + .07, mat="steel")
    for sg, x in ((-1, lo[0]), (1, hi[0])): m.lathe((x + sg * .0, lo[1] + .95, (lo[2] + hi[2]) / 2), "x", [(-.5, 0), (-.5, .55), (-.4, .55), (-.35, .45), (.35, .45), (.4, .55), (.5, .55), (.5, 0)], 14, "steel")


@D.look("block_stump")
def block_stump(m, lo, hi, q):
    """One that gave way: a ragged slope of concrete with its bars standing out, the plate torn off half way, rubble where it fell."""
    sg = q["side"]; x = (lo[0] if sg > 0 else hi[0]) + sg * 1.3; m.push(x, lo[1], (lo[2] + hi[2]) / 2); w, d, H = 1.3, 1.1, hi[1] - lo[1]; n = 8; k = np.linspace(0, 1, n + 1); f = np.where(k < .5, H - .05 * m.rng.uniform(0, 1, n + 1), np.where(k < .66, H * .82, 1.62 + .12 * m.rng.uniform(-1, 1, n + 1))); f = f if sg > 0 else f[::-1]
    m.box((-w, 0, -d), (w, .3, d), .12); ragged(m, -w, w, -d + .06, d - .06, .28, f); bars(m, sg * w * .55, 1.55, 0, 9, .8); bars(m, sg * w * .12, H * .8, .1, 6, .55)
    a, b = sorted((-sg * w * .85, sg * w * .1)); m.box((a, .35, d - .1), (b, H - .35, d - .02), .02, "steel", skip="n"); m.pop(); D.fringe(m, lo, hi, .5, 2.4); m.rubble(x + sg * 2.0, lo[2] + 1.2, 1.2, 8, lo[1], (.1, .35)); m.heap(x, lo[2] - .5, 1.6, .9, .24, lo[1], "silt")


@D.look("energy_block")
def energy_block(m, lo, hi, q):
    """A block that broke the water: steep face to the mouths with a steel plate, the back stepped down, its top worn round by the stream."""
    H = hi[1] - lo[1]; g = m.rng; z0, z1, y = lo[2], hi[2], lo[1]; w = z1 - z0; n = 5; us = np.linspace(lo[0], hi[0], n + 1); ch = lambda: g.uniform(.0, .10)
    if H > 2: o = [(z0, y), (z1, y), (z1, y + H - .14), (z1 - .14, y + H), (z0 + w * .45, y + H), (z0 + w * .36, y + H - .1), (z0 + w * .30, y + H * .62), (z0 + w * .06, y + H * .58), (z0, y + H * .54)]
    else: o = [(z0, y), (z1, y), (z1, y + H - .1), (z1 - .1, y + H), (z0 + w * .35, y + H), (z0 + w * .05, y + H * .66), (z0, y + H * .6)]
    # two convex halves: the high part and the step behind it
    if H > 2: m.prism([o[0], (o[6][0], y), o[6], o[7], o[8]], "x", lo[0] + .03, hi[0] - .03, base=y, style="block"); m.prism([(o[6][0], y), *o[1:7]], "x", lo[0], hi[0], base=y, style="block")
    else: m.prism(o, "x", lo[0], hi[0], base=y, style="block")
    for sx, x in ((-1, lo[0]), (1, hi[0])): m.box((min(x, x - sx * .5), y, z0 - .06), (max(x, x - sx * .5), y + .28, z1 + .06), .1)
    for _ in range(2): u = g.uniform(lo[0] + .2, hi[0] - .2); K.hang(m, u, y + H - .12, z1 + .015, (0, 1), g.uniform(.15, .4), g.uniform(.3, .9), False)
    if H > 2: [m.box((u - .16, y, z0 + w * .3 - .1), (u + .16, y + H * .92, z0 + w * .3 + .5), .06, style="block", skip="b") for u in np.linspace(lo[0] + .45, hi[0] - .45, 3)]
    if H > 2: [m.box((min(x, x + sx * .06), y + .3, z0 + w * .52), (max(x, x + sx * .06), y + H - .35, z0 + w * .82), .05, style="clean", skip="e" if sx < 0 else "w") for sx, x in ((-1, lo[0]), (1, hi[0]))]
    if H > 2: bars(m, (lo[0] + hi[0]) / 2 + g.uniform(-.6, .6), y + H - .05, z1 - .25, 5, .5, .4)
    H = hi[1] - lo[1]; x0, x1 = lo[0] + .25, hi[0] - .25
    m.box((x0, lo[1] + .35, hi[2] - .02), (x1, hi[1] - .3, hi[2] + .05), .03, "steel", skip="n"); rivets(m, [(x, y, hi[2] + .05) for x in (x0 + .12, x1 - .12) for y in np.arange(lo[1] + .5, hi[1] - .35, .35)], (0, 0, 1), .035)
    m.box((lo[0] + .5, hi[1] - .01, (lo[2] + hi[2]) / 2 - .05), (hi[0] - .5, hi[1] + .012, (lo[2] + hi[2]) / 2 + .05), .01, "steel", near=True)
    D.fringe(m, lo, hi, .5, 2.4); m.heap((lo[0] + hi[0]) / 2 + .3, lo[2] - .5, 1.5, .9, .2, lo[1], "silt")


@D.look("weir")
def weir(m, lo, hi, q):
    """The end sill: rounded crest, a drip groove, a joint every 4 m."""
    H = hi[1]; o = [(lo[2], lo[1]), (hi[2], lo[1]), (hi[2], H - .18), (hi[2] - .18, H), (lo[2] + .3, H), (lo[2], H - .3)]
    for a, b in D.segments(lo[0], hi[0], 4): m.prism(o, "x", a + .012, b - .012, base=lo[1], style="block")
    m.weed((lo[0], hi[2] + .01), (hi[0], hi[2] + .01), (0, 1), lo[1], .55, 2.4); m.weed((lo[0], lo[2] - .01), (hi[0], lo[2] - .01), (0, -1), lo[1], .45, 2); m.weed((lo[0], lo[2] + .1), (hi[0], lo[2] + .1), (0, -1), H - .18, .25, 1.6)


@D.look("fallen_beam", "fallen_leg")
def fallen_beam(m, lo, hi, q):
    """A piece of the middle hoist frame, with the bars it tore out."""
    ax = 0 if hi[0] - lo[0] > hi[2] - lo[2] else 2; m.box(lo, hi, .2, base=lo[1]); y = (lo[1] + hi[1]) / 2; c = [(a + b) / 2 for a, b in zip(lo, hi)]
    for e, d in ((lo[ax], -1), (hi[ax], 1)):
        o = [0, .15, 0]; o[ax] = d; p = [c[0], y, c[2]]; p[ax] = e; w = min(hi[2 - ax] - lo[2 - ax], 2) * .7; p[2 - ax] -= w / 2
        for h in (-.3, .05, .4): m.rebar(p[0], y + h * (hi[1] - lo[1]) * .8, p[2], 4, ("x" if ax == 2 else "z", w), o, .8, .018)
        r = list(c); r[ax] = e + d * .7; m.rubble(r[0], r[2], 1.5, 12, lo[1], (.1, .4))
    D.fringe(m, lo, hi, .4, 2.5); m.heap(c[0] - (hi[0] - lo[0]) * .5 - .3, c[2] + 1, 1.0, 2.4 if ax == 2 else 1, .2, lo[1], "silt")


@D.look("turbine")
def turbine(m, lo, hi, q):
    """The sealed end of a tunnel: a round steel cover in a square frame, spokes and bolts."""
    c = (lo[0] + hi[0]) / 2; y = (lo[1] + hi[1]) / 2; z = hi[2]; R = 3.3
    m.box((lo[0], lo[1], z - .3), (hi[0], hi[1], z), .1, "steel", base=lo[1]); m.lathe((c, y, z), "z", [(-.3, R), (-.62, R), (-.7, R - .1), (-.7, R - .5), (-.45, R - .6), (-.45, 1.1), (-.7, .95), (-.85, .7), (-.88, 0)], 36, "steel")
    for k in range(12):
        a = k * math.tau / 12 + .13; u, v = math.cos(a), math.sin(a); bar(m, [(c + u * .95, y + v * .95, z - .52), (c + u * 2.75, y + v * 2.75, z - .52)], .16, .16, side=(-v, u, 0))
    rivets(m, [(c + math.cos(a) * (R - .3), y + math.sin(a) * (R - .3), z - .7) for a in np.arange(0, math.tau, math.tau / 36)], (0, 0, -1), .06); D.fringe(m, (lo[0], lo[1], z - .7), (hi[0], hi[1], z), .5, 3)


@D.look("runner")
def runner(m, lo, hi, q):
    """A turbine runner, taken out and never put back: hub, six blades, lying in the silt."""
    c = np.array([(lo[0] + hi[0]) / 2, 0, (lo[2] + hi[2]) / 2]); m.lathe(c, "y", [(0, 1.35), (.5, 1.4), (1.3, 1.25), (1.9, .95), (2.3, .55), (2.5, .3), (2.5, 0)], 24, "steel"); m.heap(c[0], c[2], 3.6, 3.4, .22, 0, "silt")
    for k in range(6):
        a = k * math.tau / 6 + .3; ca, sa = math.cos(a), math.sin(a); P = np.array([[c + np.array([ca * r - sa * w * (.4 + .28 * r), .16 + (w + 1) * .02 + .08 * (1 - (r - 1.2) / 2), sa * r + ca * w * (.4 + .28 * r)]) for w in np.linspace(-1, 1, 5)] for r in np.linspace(1.2, 3.3, 7)])
        patch(m, P, "steel"); e = [*P[:, 0], *P[-1, 1:], *P[::-1, -1][1:]]
        for p, r in zip(e, e[1:]): m.face([p, r, r - (0, .1, 0), p - (0, .1, 0)], (p + r) / 2 - c - np.array([ca, 0, sa]) * 2.2, "steel")
    rivets(m, [c + (math.cos(t) * 1.38, .5, math.sin(t) * 1.38) for t in np.arange(0, math.tau, .35)], (0, 1, 0), .05); D.fringe(m, lo, hi, .4, 3)


@D.look("pump")
def pump(m, lo, hi, q):
    """A pump casing like a snail, on its bed."""
    c = [(a + b) / 2 for a, b in zip(lo, hi)]; y = lo[1]; m.box((lo[0], y, lo[2]), (hi[0], y + .4, hi[2]), .06); C = (c[0], y + 1.4, c[2])
    m.lathe(C, "z", [(-1.0, 0), (-1.0, .45), (-.8, .5), (-.6, .8), (-.5, 1.02), (.5, 1.02), (.6, .8), (.9, .75), (.9, .55), (1.15, .5), (1.15, 0)], 24, "steel"); m.lathe(C, "z", [(-1.02, .3), (-1.02, .62), (-.9, .62)], 18, "steel")
    m.tube([(c[0] + .62, y + 1.4, c[2]), (c[0] + .62, y + 3.2, c[2]), (c[0] + .62, 5.0, c[2])], .36, 14, "steel"); m.lathe((c[0] + .62, y + 2.6, c[2]), "y", [(-.08, .3), (-.08, .5), (.08, .5), (.08, .3)], 16, "steel")
    for sg in (-1, 1): m.prism([(c[0] - 1.1, y + .38), (c[0] + 1.1, y + .38), (c[0] + .6, y + 1.2), (c[0] - .6, y + 1.2)], "z", c[2] + sg * .42 - .06, c[2] + sg * .42 + .06, mat="steel")
    rivets(m, [(C[0] + math.cos(t) * .9, C[1] + math.sin(t) * .9, C[2] - .56) for t in np.arange(0, math.tau, .4)], (0, 0, -1), .04); D.fringe(m, lo, hi, .3, 2.5)


@D.look("pipe_ring")
def pipe_ring(m, lo, hi, q):
    """A length of culvert pipe that was never laid, closed with its shipping plate, silted in."""
    c = [(a + b) / 2 for a, b in zip(lo, hi)]; r = 1.25; h = (hi[0] - lo[0]) / 2
    m.lathe((c[0], r, c[2]), "x", [(-h + .06, r * .78), (-h, r * .8), (-h, r - .05), (-h + .05, r), (h - .3, r), (h - .3, r - .08), (h, r - .08), (h, r * .8), (h - .06, r * .78)], 22, "cast")
    for sg in (-1, 1):
        x = c[0] + sg * (h - .1); m.lathe((x, r, c[2]), "x", [(-.02, 0), (-.02, r * .79), (.02, r * .79), (.02, 0)], 24, "steel"); rivets(m, [(x + sg * .02, r + math.cos(a) * r * .7, c[2] + math.sin(a) * r * .7) for a in np.arange(0, math.tau, math.tau / 14)], (sg, 0, 0), .035)
        m.box((c[0] - h + .1, 0, c[2] + sg * .8 - .16), (c[0] + h - .1, .3, c[2] + sg * .8 + .16), .06, base=0)
    m.heap(c[0], lo[2] - .1, h + .5, .9, .3, 0, "silt"); D.fringe(m, (lo[0] + .1, 0, lo[2] + .6), (hi[0] - .1, 0, hi[2] - .6), .45, 3)


@D.look("spare_leaf")
def spare_leaf(m, lo, hi, q):
    """A spare gate, lying on its skin in the silt."""
    x0, x1, z0, z1 = lo[0], hi[0], lo[2], hi[2]; m.box((x0, -.1, z0), (x1, .06, z1), .02, "steel")
    for z in np.linspace(z0 + .16, z1 - .16, 6): m.box((x0, .04, z - .05), (x1, .30, z + .05), .01, "steel"); m.box((x0, .30, z - .16), (x1, .36, z + .16), .01, "steel", skip="")
    for x in (x0 + .08, x1 - .08): m.box((x - .1, 0, z0 - .02), (x + .1, .375, z1 + .02), .02, "steel")
    for x in np.linspace(x0, x1, 9)[1:-1]: m.box((x - .03, .04, z0 + .1), (x + .03, .29, z1 - .1), 0, "steel")
    m.heap(x0 + 3, (z0 + z1) / 2 + .6, 3.6, 2.2, .3, 0, "silt", 12); m.heap(x1 - 1, z0 + .4, 2.4, 1.4, .33, 0, "silt", -10)


@D.look("valve")
def valve(m, lo, hi, q):
    """A sluice valve in its pipe, with a wheel on top, sealed in a concrete saddle."""
    c = [(a + b) / 2 for a, b in zip(lo, hi)]; m.box((lo[0], lo[1], lo[2]), (hi[0], .55, hi[2]), .08)
    m.lathe((c[0], .95, c[2]), "x", [(-1.2, 0), (-1.2, .62), (-1.05, .62), (-1.05, .46), (-.45, .46), (-.45, .6), (-.35, .62), (.35, .62), (.45, .6), (.45, .46), (1.05, .46), (1.05, .62), (1.2, .62), (1.2, 0)], 18, "steel")
    m.lathe((c[0], 1.4, c[2]), "y", [(0, .4), (.2, .36), (.24, .16), (.42, .1), (.44, 0)], 12, "steel"); m.tube([(c[0] + math.cos(a) * .42, 1.86, c[2] + math.sin(a) * .42) for a in np.arange(0, math.tau - .01, math.tau / 18)], .035, 6, "steel", closed=True)
    for a in (0, 1.05, 2.1): m.tube([(c[0] + math.cos(a) * .42, 1.86, c[2] + math.sin(a) * .42), (c[0] - math.cos(a) * .42, 1.86, c[2] - math.sin(a) * .42)], .022, 5, "steel")
    for x in (-1.12, 1.12): rivets(m, [(c[0] + x - .08 * np.sign(x), .95 + math.sin(t) * .54, c[2] + math.cos(t) * .54) for t in np.arange(0, math.tau, .52)], (-np.sign(x), 0, 0), .035)


@D.look("switch_row")
def switch_row(m, lo, hi, q):
    """Four switch cabinets back to back with nothing: doors in front, screwed plates with slots behind, their cables up to the roof."""
    n = 4; w = (hi[0] - lo[0]) / n; m.box((lo[0], 0, lo[2]), (hi[0], .12, hi[2]), .03, base=0)
    for i in range(n):
        a = lo[0] + i * w; m.box((a + .01, .1, lo[2] + .03), (a + w - .01, hi[1], hi[2] - .03), .04, "hull" if i != 2 else "steel", base=-4)
        for y0, y1 in ((.25, 1.15), (1.25, 1.95)): m.box((a + .08, y0, lo[2] + .01), (a + w - .08, y1, lo[2] + .05), .012, "steel", skip="")
        m.box((a + w - .18, .9, lo[2] - .02), (a + w - .14, 1.05, lo[2] + .04), .008, "seal", near=True)
        m.box((a + .07, .24, hi[2] - .05), (a + w - .07, 1.92, hi[2]), .012, "steel", skip="")
        for k in range(5):
            for y in (.42, 1.44): m.box((a + .16, y + k * .07, hi[2] - .01), (a + w - .16, y + .032 + k * .07, hi[2] + .006), 0, "seal", skip="", near=True)
        for u in (.26, .38, .50)[: 2 + i % 2]: m.tube([(a + u, hi[1] - .02, (lo[2] + hi[2]) / 2), (a + u, 4.5, (lo[2] + hi[2]) / 2 + .05 * (i % 2))], .032, 6, "cable")
    m.box((lo[0] - .1, 3.3, (lo[2] + hi[2]) / 2 - .16), (hi[0] + .1, 3.38, (lo[2] + hi[2]) / 2 + .16), .01, "steel", skip="")


@D.look("training_top")
def training_top(m, lo, hi, q):
    """The sloping crest of a training wall with its thicker rim."""
    _, a, b = q["ramp"]; z0, z1 = lo[2], hi[2]; h = lambda z: a + (b - a) * (z - z0) / (z1 - z0)
    for p, r in D.segments(z0, z1, 4): m.prism([(p + .012, a), (r - .012, a), (r - .012, h(r)), (p + .012, h(p))], "x", lo[0], hi[0], base=-.9)
    k = .32; m.prism([(z0 - .1, a - .02), (z1, h(z1) - k), (z1, h(z1) + .02), (z0 - .3, a + .02)], "x", lo[0] - .1, hi[0] + .1, style="clean")


# --- What belongs to this place alone -----------------------------------------------------------------------------------
def cast_wall(m, keep, *a, **k):
    """A wall of which only the panels are built that somebody can see. keep: (side, middle of the panel along the wall) -> bool."""
    full = m.panel; m.panel = lambda axis, at, side, u0, u1, *b, **q: full(axis, at, side, u0, u1, *b, **q) if keep(side, (u0 + u1) / 2) else None
    try: m.wall(*a, **k)
    finally: del m.panel


def tunnels(m):
    """The faces of the block: mouths with cut corners, vaults with ribs, the crest."""
    for c in MOUTHS:
        a, b, k = c - WIDE, c + WIDE, CROWN - CUT; L, R = c - 7 if c > -28 else -36.5, c + 7 if c < 28 else 36.5; base = 0; low = c in (0, 28)
        kw = dict(base=base); z = FACE
        for u0, u1 in ((L, a), (b, R)): m.face([(u0, 0, z), (u1, 0, z), (u1, k, z), (u0, k, z)], (0, 0, -1), **kw)
        m.face([(L, k, z), (a, k, z), (a + CUT, CROWN, z), (a + CUT, TOP - .02, z), (L, TOP - .02, z)], (0, 0, -1), **kw); m.face([(R, k, z), (b, k, z), (b - CUT, CROWN, z), (b - CUT, TOP - .02, z), (R, TOP - .02, z)], (0, 0, -1), **kw)
        m.face([(a + CUT, CROWN, z), (b - CUT, CROWN, z), (b - CUT, TOP - .02, z), (a + CUT, TOP - .02, z)], (0, 0, -1), **kw)
        e = .3                                               # a raised rim round the mouth, out of reach above, thin below
        for p, q in (((a, 2.6), (a, k)), ((a, k), (a + CUT, CROWN)), ((a + CUT, CROWN), (b - CUT, CROWN)), ((b - CUT, CROWN), (b, k)), ((b, k), (b, 2.6))):
            d = unit((q[0] - p[0], q[1] - p[1], 0)); n = np.array([-d[1], d[0], 0]); n = n if n @ (c - p[0], 3 - p[1], 0) < 0 else -n; P = lambda v, o, t: (v[0] + n[0] * o, v[1] + n[1] * o, z - t)
            m.face([P(p, 0, .12), P(q, 0, .12), P(q, .45, .12), P(p, .45, .12)], (0, 0, -1), "steel"); m.face([P(p, .45, .12), P(q, .45, .12), P(q, .45, 0), P(p, .45, 0)], n, "steel"); m.face([P(p, 0, .12), P(q, 0, .12), P(q, 0, 0), P(p, 0, 0)], -n, "steel")
        for z0, z1 in D.segments(FACE, END, 4):              # corners and crown in 4 m casts
            g = .02
            for x, d in ((a, 1), (b, -1)): m.face([(x, k, z0 + g), (x, k, z1 - g), (x + d * CUT, CROWN, z1 - g), (x + d * CUT, CROWN, z0 + g)], (d, -1, 0), "cast")
            K.ceiling_plug(m, a + CUT - .1, b - CUT + .1, z0 - g, z1 + g, CROWN + .05); [m.face([(x - d * .04, k + .03, z0 - g), (x - d * .04, k + .03, z1 + g), (x + d * (CUT + .02), CROWN + .05, z1 + g), (x + d * (CUT + .02), CROWN + .05, z0 - g)], (d, -1, 0), "seal") for x, d in ((a, 1), (b, -1))]
            m.face([(a + CUT, CROWN, z0 + g), (b - CUT, CROWN, z0 + g), (b - CUT, CROWN, z1 - g), (a + CUT, CROWN, z1 - g)], (0, -1, 0), "cast"); m.box((a, CROWN - .01, z0 - g), (b, CROWN + .1, z0 + g), 0, "seal", skip="t")
        for z0 in np.arange(FACE + 3.2, END - 1, 5.6): D.portal(m, "x", z0, .8, a, b, CROWN, .5, CUT + .55, base=0)
        for x, d in ((a, 1), (b, -1)):                       # pipes along the walls, above reach
            for i, y in enumerate((4.7, 4.95)): D.conduit(m, [(x + d * .09, y, FACE + .4), (x + d * .09, y, END - .2)], .06 - .02 * i, 4)
        y = LOW if low else 0
        m.face([(a, 4.9, END - .01), (b, 4.9, END - .01), (b, k, END - .01), (b - CUT, CROWN, END - .01), (a + CUT, CROWN, END - .01), (a, k, END - .01)], (0, 0, -1), base=0)      # the end wall goes up to the crown
        if low: D.soft_floor(m, a, b, 17, END, y + .02, "floor", ("-z",))
        for x, d in ((a, 1), (b, -1)): c == 28 and d < 0 or m.heap(x + d * .3, 32, 1.3, 3.4, .28, y, "silt", 0, 14, 2); m.heap(x + d * .3, 13 if not low else 24, 1.1, 4, .2, y, "silt", 0, 14, 2)
        m.rubble(c + 1, 26, 4, 10, y)
    # the rest of the block: sides, back, top with its rim
    hole = lambda z0, z1, y1: [(z0, z1, 0, y1)]
    for sg, h in ((-1, [(24, 27.5, 0, 3.0)]), (1, [(26, 30, 0, .5)])): w = dict(axis="z", at=sg * 36.35, t=.3, a0=FACE, a1=REAR, y0=0, y1=TOP, holes=h, base=0); cast_wall(m, lambda side, u: side == sg, "z", w["at"], .3, FACE, REAR, 0, TOP, h, base=0, ends=False, top=False, haunch=0); D.pilasters(m, w, 8, .3, 1.4, (sg,), 5)
    w = dict(axis="x", at=REAR - .15, t=.3, a0=-36.5, a1=36.5, y0=0, y1=TOP, holes=[], base=0); cast_wall(m, lambda side, u: side > 0, "x", w["at"], .3, -36.5, 36.5, 0, TOP, base=0, ends=False, top=False); D.pilasters(m, w, 7, .3, 1.6, (1,), 1.5)
    for x0, x1 in D.segments(-36.5, 36.5, 7.3):
        for z0, z1 in D.segments(FACE, REAR, 7.3): m.face([(x0, TOP, z0), (x1, TOP, z0), (x1, TOP, z1), (x0, TOP, z1)], (0, 1, 0), "floor")
        m.box((x0 + .01, TOP - .7, FACE - .35), (x1 - .01, TOP + .5, FACE + .3), .14, style="clean", skip=""); m.box((x0 + .01, TOP - .5, REAR - .3), (x1 - .01, TOP + .4, REAR + .44), .14, style="clean", skip="")
    for sg in (-1, 1):
        for z0, z1 in D.segments(FACE + .3, REAR - .3, 6): m.box((sg * 36.5 - .3 - .14 * (sg < 0), TOP - .5, z0 + .01), (sg * 36.5 + .3 + .14 * (sg > 0), TOP + .4, z1 - .01), .14, style="clean", skip="")


def chamber(m):
    """The low room behind the tunnels."""
    m.face([(-9, LOW + .02, 37.2), (9, LOW + .02, 37.2), (9, LOW + .02, 43.6), (-9, LOW + .02, 43.6)], (0, 1, 0), "floor"); m.face([(-3, LOW + .02, END), (3, LOW + .02, END), (3, LOW + .02, 37.2), (-3, LOW + .02, 37.2)], (0, 1, 0), "floor")
    cast_wall(m, lambda side, u: side < 0, "x", 43.75, .3, -19, 19, -1, 5, base=-.6, ends=False, top=False)
    for sg in (-1, 1): cast_wall(m, lambda side, u: side == -sg, "z", sg * 19.15, .3, 37.2, 43.6, -1, 5, base=-.6, ends=False, top=False)
    K.ceiling_plug(m, -19.4, 19.4, 36.4, 44.0, 5.06)
    for x0, x1 in D.segments(-19, 19, 3.8): m.face([(x0 + .02, 5, 37.2), (x1 - .02, 5, 37.2), (x1 - .02, 5, 43.6), (x0 + .02, 5, 43.6)], (0, -1, 0), "cast")
    for x in (-15.2, -9.6, -3.2, 3.2, 9.6, 15.2): D.portal(m, "z", x, .6, 37.2, 43.6, 5, .5, .9, base=-.6)
    for x in np.arange(-18, 18.1, 6) + .5: m.box((x - .1, 0 if abs(x) > 14 else LOW, 43.45), (x + .1, 4.2, 43.62), .03, "steel", skip="s")
    # the bypass main: as thick as a barrel, a butterfly valve on each side with its gear, a clamp over an old crack
    m.tube([(-18.95, 3.45, 42.95), (18.95, 3.45, 42.95)], .46, 20, "steel"); m.tube([(-18.9, 4.3, 43.35), (18.9, 4.3, 43.35)], .13, 10, "steel")
    for x in (-16.8, -13, -9.9, -3.6, .2, 3.6, 9.9, 13, 16.8): K.flange(m, (x, 3.45, 42.95), "x", .46, bolts=abs(x) < 12); K.bar(m, [(x + .7, 2.95, 43.6), (x + .7, 2.95, 42.5)], .12, .1); K.bar(m, [(x + .7, 2.3, 43.6), (x + .7, 2.92, 42.6)], .1, .06)
    for x in (-11.4, 11.4):
        m.lathe((x, 3.45, 42.95), "x", [(-.5, .46), (-.5, .66), (-.38, .66), (-.3, .56), (.3, .56), (.38, .66), (.5, .66), (.5, .46)], 24, "hull", base=1); m.lathe((x, 0, 42.95), "y", [(2.62, 0), (2.62, .16), (2.95, .16)], 12); m.box((x - .22, 3.2, 41.95), (x + .22, 3.7, 42.42), .05, "steel", skip=""); m.tube([(x, 3.45, 41.95), (x, 3.45, 41.72)], .04, 6, "steel"); K.wheel(m, (x, 3.45, 41.72), "z", .42, .03, False, 20)
    m.lathe((-1.4, 3.45, 42.95), "x", [(-.3, .47), (-.3, .52), (.3, .52), (.3, .47)], 20, "hull", base=1); K.leak(m, -1.4, 3.0, 42.8, LOW + .02, .3, 1.1); K.leak(m, 7.6, 4.98, 38.4, LOW + .02, .6, 1.3)
    for x in (-6.2, 6.2):                                     # a gate valve on each riser, and the beam that lifted the motors
        m.lathe((x + .62, 0, 40.6), "y", [(2.95, .36), (2.95, .52), (3.08, .52), (3.1, .42), (3.5, .42), (3.52, .52), (3.65, .52), (3.65, .36)], 18); K.wheel(m, (x + .62, 3.3, 39.78), "z", .3, .026, False); m.tube([(x + .62, 3.3, 40.4), (x + .62, 3.3, 39.78)], .045, 6, "steel")
    for y, r in ((3.1, .07), (3.36, .05), (3.56, .05)): D.conduit(m, [(-18.8, y, 37.2 + r + .06), (-4.0, y, 37.2 + r + .06)], r); D.conduit(m, [(4.0, y, 37.2 + r + .06), (18.8, y, 37.2 + r + .06)], r)
    for x in (-13.6, -7.6, 7.6, 13.6): D.junction(m, x, 1.5, 37.2, 180, .6, .85); D.conduit(m, [(x, 1.95, 37.25), (x, 3.0, 37.25)], .03); flap(m, x + 1.7, .55, 37.2, 180, .28, 5, .04)
    m.box((-14, 4.36, 40.5), (14, 4.6, 40.7), .02, "steel", skip=""); m.box((-2.6, 4.0, 40.35), (-1.9, 4.38, 40.85), .04, "steel", skip=""); links(m, [(-2.25, 4.02, 40.6), (-2.25, 2.6, 40.6), (-2.24, 1.75, 40.6)], .2, .02)
    for x in (-15.2, -9.6, -3.2, 3.2, 9.6, 15.2):
        y = LOW if abs(x) < 10 else 0; K.rib(m, "x", x, 43.6, -1, y, 4.1, .6, .14, -.6, 0)
        if abs(x) > 3.4: K.rib(m, "x", x, 37.2, 1, y, 4.1, .6, .14, -.6, 0)
    for a, b in ((-18.9, -15.6), (-14.8, -10.0), (-9.2, -3.6)):
        for u, v in ((a, b), (-b, -a)): K.band(m, (u, 37.2), (v, 37.2), (0, 1), 2.35, .5, "weed", .2, .6, beard=.8, seed=2); K.scour(m, (u, 37.2), (v, 37.2), (0, 1), (.2, .45, .7), 1, .03)
    K.grating(m, (-8.8, 38.05), (8.8, 38.05), .55, LOW + .03, .12); K.drape(m, (-18, 3.45, 42.95), (-8, 3.45, 42.95), .46, 4, (.3, 1.0)); K.drape(m, (4, 3.45, 42.95), (17, 3.45, 42.95), .46, 4, (.3, .9)); K.staff(m, -8.4, LOW + .1, 37.22, 180, 3.6, .22)
    K.jam(m, -6.2, LOW, 39.38, 0, 2.2, .8, 3, 3); K.log(m, -12.4, -.42, 42.9, 3.4, .12, 6, -9, 3); F.leak(m, -12.4, 4.6, 37.22, 180, 2.6, .8); F.leak(m, 5.4, 4.6, 37.22, 180, 2.4, .7)
    m.heap(-8.6, 43, 2.2, .9, .24, LOW, "silt"); m.heap(8.6, 37.7, 2.4, .8, .22, LOW, "silt")
    # the broken cover of the middle tunnel: a ring you walk through, half its spokes gone
    y = 1.75; R = 2.95
    m.lathe((0, y, END), "z", [(-.14, R - .28), (-.14, R + .5), (-.05, R + .56), (0, R + .56)], 40, "steel"); rivets(m, [(math.cos(a) * (R + .1), y + math.sin(a) * (R + .1), END - .14) for a in np.arange(0, math.tau, math.tau / 32) if y + math.sin(a) * R > LOW], (0, 0, -1), .06)
    for a, l in ((.6, 1.2), (1.1, .7), (1.7, 1.5), (2.5, .9)): u, v = math.cos(a), math.sin(a); bar(m, [(u * R, y + v * R, END + .1), (u * (R - l * .6), y + v * (R - l * .6), END + .05), (u * (R - l), y + v * (R - l) - .1, END - .25)], .16, .1, side=(-v, u, 0))


def crane(s, x, z, w, d):
    """The yard's travelling crane: four legs you can stand behind, its bridge above, a flap valve still on the hook."""
    for sx in (-1, 1):
        for sz in (-1, 1): s.at("crane_leg", "concrete", x + sx * w / 2, z + sz * d / 2, .9, .9, 6.9)
        s.box("crane_side", "hull", x + sx * w / 2 - .4, x + sx * w / 2 + .4, z - d / 2 - .9, z + d / 2 + .9, 6.9, 7.7)
    s.box("crane_bridge", "hull", x - w / 2 - 1.2, x + w / 2 + 1.2, z - .55, z + .55, 7.7, 8.9, at=(x, z))


@D.look("crane_leg")
def crane_leg(m, lo, hi, q):
    c = (lo + hi) / 2; m.box(lo, (hi[0], .7, hi[2]), .1, base=0)
    for sx in (-.3, .3): m.box((c[0] + sx - .09, .6, c[2] - .32), (c[0] + sx + .09, hi[1], c[2] + .32), .02, "steel")
    for k in range(5):
        y = .9 + k * 1.2; m.tube([(c[0] - .3, y, c[2]), (c[0] + .3, y + 1.1, c[2])], .035, 5, "steel"); m.box((c[0] - .3, y - .05, c[2] - .2), (c[0] + .3, y + .05, c[2] + .2), .01, "steel", skip="")
    D.fringe(m, lo, hi)
@D.look("crane_side")
def crane_side(m, lo, hi, q):
    m.box(lo, hi, .03, "steel", skip=""); c = (lo + hi) / 2
    for sg in (-1, 1): z = c[2] + sg * 3.5; m.prism([(z, 6.95), (z - sg * 1.7, 6.95), (z, 5.0)], "x", c[0] - .08, c[0] + .08, "steel")
@D.look("crane_bridge")
def crane_bridge(m, lo, hi, q):
    """Two girders of flats and angles, a crab with its drum, the hook low enough to read against the sky."""
    x, z = q["at"]
    for sg in (-1, 1):
        for y0, y1 in ((lo[1], lo[1] + .14), (hi[1] - .14, hi[1])): m.box((lo[0], y0, z + sg * .48 - .1), (hi[0], y1, z + sg * .48 + .1), .01, "steel", skip="")
        n = 11; w = (hi[0] - lo[0]) / n
        for i in range(n): a = lo[0] + i * w; m.tube([(a, lo[1] + .1, z + sg * .48), (a + w / 2, hi[1] - .1, z + sg * .48), (a + w, lo[1] + .1, z + sg * .48)], .045, 4, "steel")
    k = x + 2.2; m.box((k - .8, hi[1] - .05, z - .62), (k + .8, hi[1] + .75, z + .62), .12, "steel", skip=""); m.lathe((k, lo[1] + .45, z), "x", [(-.6, 0), (-.6, .36), (-.5, .36), (-.48, .26), (.48, .26), (.5, .36), (.6, .36), (.6, 0)], 12, "steel")
    links(m, [(k, lo[1] + .2, z), (k + .03, 5.2, z + .02), (k, 4.5, z)], .4, .04); m.lathe((k, 3.75, z), "z", [(-.09, 0), (-.09, 1.02), (.09, 1.02), (.09, 0)], 24, "steel"); m.lathe((k, 3.75, z - .1), "z", [(-.05, .0), (-.05, .28), (0, .28)], 12, "steel")      # a round cover, on its chain, over every head
    for a in range(3): t = a * math.pi / 3; m.box((k - .9, 3.71, z - .15), (k + .9, 3.79, z - .09), .01, "steel", skip="") if a == 0 else m.tube([(k - .9 * math.cos(t), 3.75 - .9 * math.sin(t), z - .12), (k + .9 * math.cos(t), 3.75 + .9 * math.sin(t), z - .12)], .04, 4, "steel")
@D.look("screen_foot")
def screen_foot(m, lo, hi, q):
    m.prism([(lo[0], 0), (hi[0], 0), (hi[0], .5), (hi[0] - .4, 1.2), (lo[0] + .4, 1.2), (lo[0], .5)], "z", lo[2], hi[2], style="block"); D.fringe(m, lo, hi)
@D.look("screen")
def screen(m, lo, hi, q):
    """A trash screen three men high: posts, rails, bars with weed still in them, some bars bent out."""
    c = (lo[0] + hi[0]) / 2; g = m.rng; n = round((hi[2] - lo[2]) / .3)
    for z in (lo[2] + .12, (lo[2] + hi[2]) / 2, hi[2] - .12): m.box((c - .16, lo[1] - .5, z - .1), (c + .16, hi[1], z + .1), .02, "steel", skip="")
    for y in (lo[1] + .2, (lo[1] + hi[1]) / 2, hi[1] - .15): m.box((c - .1, y - .1, lo[2]), (c + .1, y + .1, hi[2]), .015, "steel", skip="")
    for i in range(1, n):
        z = lo[2] + (hi[2] - lo[2]) * i / n; b = g.uniform(-.3, .3) if g.uniform() < .2 else 0; top = hi[1] - (g.uniform(.6, 2.2) if g.uniform() < .12 else .15); m.tube([(c - .12, lo[1], z), (c - .12 + b, (lo[1] + top) / 2 + .6, z + b * .4), (c - .12, top, z)], .032, 4, "steel")
    for _ in range(4): K.hang(m, c - .17, g.uniform(lo[1] + 1.2, hi[1] - .4), g.uniform(lo[2] + .3, hi[2] - .5), (-1, 0), g.uniform(.3, .8), g.uniform(.4, 1.1))


def works(s, m):
    """What makes it a dam's outlet and not a row of boxes: penstocks, flaps, pipes, ladders, vents, the gear on the crest."""
    W, E, N, S = 90, -90, 0, 180; K.finish(s, m)
    # the crest: a swan-necked vent over every tunnel, a rail, the shaft that turns the hoists together
    for x in MOUTHS: K.goose(m, x + 1.6, TOP, 22, 4.2, .8, 0, 1.0)
    for x in (-14, 14): m.box((x - 3.2, TOP - .02, 31), (x + 3.2, TOP + 3.2, 36), .3, style="clean"); [K.louvre(m, x + u, TOP + 1.7, 31, N, 2.4, 1.5) for u in (-1.6, 1.6)]
    for x0, x1 in ((-36.2, -8.2), (8.2, 36.2)):
        for y in (TOP + 1.0, TOP + 1.5): m.tube([(x0, y, FACE + .1), (x1, y, FACE + .1)], .03, 5, "steel")
        for x in np.arange(x0, x1 + .1, 2.0): m.tube([(x, TOP + .45, FACE + .1), (x, TOP + 1.5, FACE + .1)], .03, 5, "steel")
    for a, b in ((-35, -21), (-21, -7), (7, 21), (21, 35)):
        m.tube([(a + 1.4, 20.35, 6), (b - 1.4, 20.35, 6)], .09, 8, "steel"); c = (a + b) / 2; [K.louvre(m, c + u, 20.7, 4.64, N, 2.3, 1.2) for u in (-1.35, 1.35)]
        for sx in (-1, 1): x = c + sg_(c, sx); m.box((x - .5, 16.3, 5.2), (x + .5, 17.62, 6.6), .06, "steel", skip="t"); m.lathe((x, 16.6, 5.85), "x", [(-.32, 0), (-.32, .5), (-.24, .5), (-.22, .4), (.22, .4), (.24, .5), (.32, .5), (.32, 0)], 16)
    for x in (-35, -21, 21, 35): K.ladder(m, x, TOP + 1.3, 4.6, N, 4.6); K.ladder(m, x - .55, 3.1, 4.0, N, 5.4, False)
    for x in (-7, 7): K.downpipe(m, x - .7, 4.0, N, 8.4, .3, .08, broken=x > 0)
    K.pipe_run(m, [(-36.2, 11.2, FACE - .34), (36.2, 11.2, FACE - .34)], .24, (0, -1), 3.5); K.pipe_run(m, [(-36.2, 10.55, FACE - .2), (36.2, 10.55, FACE - .2)], .1, (0, -1), 3.5, 8, False)
    # the training walls: penstocks and flaps that drained the yards behind them
    for sg, yaw_in, yaw_out in ((-1, E, W), (1, W, E)):
        i, o = sg * 43.0, sg * 44.4
        for z in (-12.4, -7.4): K.penstock(m, o, .25, z, yaw_out, 1.5, 1.3, 3.9 if z < -10 else 6.3, .0 if z < -10 else .3, True)
        for z in (-15 if sg < 0 else -20, -1.4): flap(m, i, .75, z, yaw_in, .5, 9, .05)
        K.pipe_run(m, [(o + sg * .24, 2.95, -20.6), (o + sg * .24, 2.95, -.2), (o + sg * .24, 7.2, -.2), (o + sg * .24, 7.2, 1.8)], .17, (sg, 0), 2.6); K.ladder(m, o, 3.1, .9, yaw_out, 5.6, True)
        for z in (-4.6, 5.4) if sg < 0 else (-4.6,): K.downpipe(m, o, z, yaw_out, 6.4 if z < 0 else 9.6, broken=z > 0)
        for z in (-18.6, -10.0): m.box((min(i, i - sg * .1), .9, z - .5), (max(i, i - sg * .1), 1.0, z + .5), .02, "steel", skip="")
    # the wings: louvres of the cable rooms, a big outlet over each door
    for sg in (-1, 1): K.louvre(m, sg * 40.6, 7.6, 8.0, N, 3.2, 1.8); K.pipe_run(m, [(sg * 44.2, 4.4, 7.7), (sg * 36.8, 4.4, 7.7)], .18, (0, -1), 2.4); K.ladder(m, sg * 41.45, 3.2, 36.1, N, 11); K.louvre(m, sg * 39.1, 14.6, 36.1, N, 1.8, 1.6)
    side = [dict(axis="z", at=sg * 36.35, t=.3, a0=FACE, a1=REAR, y0=0, y1=TOP, holes=[], base=0) for sg in (-1, 1)]
    for q, sg in zip(side, (-1, 1)): K.panels(m, q, (15.6, 26, 32.2), sg, 6.6, 11.2, 3.2, ("louvre", "blind", "louvre")); K.downpipe(m, sg * 36.5, 23.2 if sg < 0 else 24.6, W if sg < 0 else E, 11.6, 3.0 if sg < 0 else 1.2)
    # over the drain: two frames that let down a screen; the screens are up. Outlets of the yard in the drain's walls
    for z in (-12.6, -32.2):
        for sx in (-1.7, 1.7): m.box((50 + sx - .06, 2.75, z - .12), (50 + sx + .06, 3.62, z + .12), .01, "steel", skip="")
        for y in (2.62, 3.4): m.box((48.2, y - .05, z - .06), (51.8, y + .05, z + .06), .01, "steel", skip="")
        for x in np.linspace(48.35, 51.65, 17): m.tube([(x, 2.6, z), (x, 3.55, z)], .022, 4, "steel")
        for x in (48.9, 51.1): K.headstock(m, x, 3.98, z, 1.4, .5, 0, .28, .9)
        for _ in range(5): K.hang(m, m.rng.uniform(48.3, 51.6), 2.66, z - .07, (0, -1), m.rng.uniform(.1, .3), m.rng.uniform(.2, .7), False)
    for x, z, yaw in ((48, -24.0, E), (52, -16.4, W), (48, -9.4, E), (52, -37.0, W)): flap(m, x, -.42, z, yaw, .27, 14, .04)
    # the valve house: what stands on its roof and hangs on its walls, a piece of the roof on the floor under the hole
    K.goose(m, -60.4, 5.0, 13, 2.4, .32, W, .55); K.goose(m, -60.4, 5.0, 14.6, 2.4, .32, W, .55); K.stack(m, -47.4, 29.4, 5.0, .38, 5.4, True); [K.headstock(m, x, 5.0, 15.0 + .8 * (i % 2), 1.5, .7, 0, .34) for i, x in enumerate((-55.5, -53.7, -51.9, -50.1))]
    m.box((-56.6, 4.98, 14.4), (-49.0, 5.16, 16.6), .05, style="clean"); m.lathe((-56.2, 6.0, 28.2), "x", [(-1.9, 0), (-1.9, .6), (-1.6, .95), (1.6, .95), (1.9, .6), (1.9, 0)], 20, "hull", base=2); [m.box((-56.2 + u - .15, 4.98, 27.4), (-56.2 + u + .15, 5.5, 29.0), .04, style="clean") for u in (-1.1, 1.1)]
    for x, z, yaw, w in ((-51.4, 9.7, N, 2.4), (-62.3, 17.2, W, 2.2), (-54.6, 31.3, S, 3.0)): K.louvre(m, x, 3.3, z, yaw, w, 1.0)
    for x, z, yaw, b in ((-61.6, 9.7, N, 0), (-62.3, 21.6, W, 1), (-46.6, 31.3, S, 0)): K.downpipe(m, x, z, yaw, 4.0, broken=bool(b))
    K.ladder(m, -59.6, 3.1, 31.3, S, 1.9, False); K.pipe_run(m, [(-61.4, 3.1, 30.35), (-51.6, 3.1, 30.35)], .16, (0, -1), 2.4); K.pipe_run(m, [(-61.35, 2.85, 10.6), (-61.35, 2.85, 19.6)], .2, (1, 0), 2.6)
    for a in ((-54.4, -52.0, 22.4, 1), (-54.4, -52.0, 24.8, -1)): D.broken_edge(m, a[0], a[1], 4.5, 5.0, a[2], a[3], .5)
    for a in ((22.4, 24.8, -54.4, 1), (22.4, 24.8, -52.0, -1)): D.broken_edge(m, a[0], a[1], 4.5, 5.0, a[2], a[3], .4, axis="z")
    m.heap(-53.2, 23.6, 1.7, 1.3, .16, 0, "silt"); m.rubble(-53.2, 23.6, 1.5, 30, 0, (.1, .4)); K.hang(m, -53.5, 4.5, 22.7, (0, 1), .4, 1.3); K.hang(m, -52.5, 4.5, 24.5, (0, -1), .3, .9)
    # the tunnels: a fat drain pipe on the right wall of each, high up, and the places where it leaks
    for c in MOUTHS:
        if c in (-14, 14): m.tube([(c + WIDE - .42, 5.35, FACE + 1), (c + WIDE - .42, 5.35, END)], .3, 16, "steel"); [(K.flange(m, (c + WIDE - .42, 5.35, z), "z", .3, bolts=False), K.bar(m, [(c + WIDE, 5.0, z + .5), (c + WIDE - .8, 5.0, z + .5)], .1, .08)) for z in np.arange(11, END, 4.6)]
        for sd in (-1, 1):
            for z in (15.5, 26.5): pass
    K.leak(m, -16.8, 7.9, 24.5, 0, .6, 2.2); K.leak(m, 2.6, 7.9, 14.4, LOW * .6, .7, 2.6); K.leak(m, 27, 7.9, 20, LOW, .6, 2.0)


def sg_(c, sx): return sx * (5.7 - 2.6)                      # where a gate's ropes go up


def spans(a, b, holes):
    """What is left of a..b between holes (from, to)."""
    out = []; u = a
    for h0, h1 in sorted(holes):
        if h0 > u: out.append((u, h0))
        u = max(u, h1)
    return out + ([(u, b)] if b > u else [])


HOLES = {-35: (24, 27.5), -21: (27.75, 32.25), -7: (18.75, 23.25), 7: (27.75, 32.25), 21: (18.75, 23.25), 35: (25.8, 30.2)}      # the ways through the piers
def current(m):
    """The traces of the stream: piers under every vault rib, lines that sand cut into the walls, how high it stood, wood and wrack where
    something stopped it, bars of silt drawn out behind."""
    r = m.rng
    for c in MOUTHS:
        y = LOW if c in (0, 28) else 0
        for at, d in ((c - WIDE, 1), (c + WIDE, -1)):
            h = HOLES[c - 7 if d > 0 else c + 7]
            for z in np.arange(FACE + 3.2, END - 1, 5.6):
                if h[0] - .5 < z < h[1] + .5: continue
                K.rib(m, "z", z, at, d, y, 4.55, .8, .14, 0, 0)
            for a, b in spans(FACE + .3, END - .1, [(h[0] - .5, h[1] + .5)]):
                if b - a < 1: continue
                K.band(m, (at, a), (at, b), (d, 0), 3.5, .10, "drift", .3, 1.4, True, 3)
                K.scour(m, (at, a), (at, b), (d, 0), (.35, .52, .78, 1.02, 1.7), 2, .035)
    # the covered drain: short piers under every other lid, a flap that still weeps, roots through the joints of the lids, a cable that hangs
    for z in (13.2, 17.0, 23.4, 27.2): K.rib(m, "z", z, 48, 1, LOW, .85, .5, .13, LOW, 0); K.rib(m, "z", z, 52, -1, LOW, .85, .5, .13, LOW, 0)      # their heads are inside the lids
    for x, d in ((48, 1), (52, -1)): K.band(m, (x, 11.2), (x, 29.8), (d, 0), .16, .34, "weed", .1, .9, beard=.9, seed=x); K.scour(m, (x, 11.2), (x, 29.8), (d, 0), (-.72, -.62), 2, .03)
    flap(m, 48, -.28, 15.2, -90, .3, 16, .06); bed(m, 48.7, 15.4, .9, 1.3, .16, LOW, "silt", 0, 14, 3); flap(m, 52, -.28, 20.6, 90, .24, 9, .05); bed(m, 51.5, 25.0, .8, 3.2, .2, LOW, "silt", 0, 14, 3); 0
    for z in (13, 15, 17, 19, 21, 23, 25, 27, 29): m.box((48, .47, z - .05), (52, .5, z + .05), 0, "seal", skip="t"); [K.hang(m, r.uniform(48.3, 51.7), .5, z, (0, 1), .2, r.uniform(.08, .4), True) for _ in range(1)]
    D.conduit(m, [(51.93, .3, 11.4), (51.93, .3, 18.2), (51.8, .1, 19.4), (51.5, -.5, 20.2)], .03)
    # against the stop logs, the pump, the heads of the piers: what floated
    K.jam(m, -2.6, LOW, 19.3, 0, 2.3, 1.5, 5, 5); K.jam(m, -30.6, 0, 31.3, 0, 2.2, 1.3, 4, 3); K.jam(m, 48.7, LOW, 19.58, 0, 1.3, 1.1, 4, 5); K.jam(m, 40.92, LOW, 29.4, -90, 1.1, 1.0, 3, 4)
    for x, y, z, yaw, L in ((-23.4, .12, 3.2, 14, 4.2), (-19.2, .10, 2.2, -34, 2.6), (9.2, .12, 2.9, 170, 3.6), (-5.1, .1, 13.6, 78, 3.4), (3.4, LOW + .14, 33.0, 100, 2.6), (50.9, LOW + .1, 23.6, 84, 2.8), (12.6, .1, 24.2, 96, 3.0)):
        if abs(x) < WIDE and 10 < z < 17:
            tunnel_wood(m, x, z)
            K.log(m, 0, y, 0, L, r.uniform(.09, .15), yaw, r.uniform(-1, 2), 3)
            m.pop()
        else: K.log(m, x, y, z, L, r.uniform(.09, .15), yaw, r.uniform(-1, 2), 3)
    tunnel_wood(m, -3.4, 15.8)
    K.plank(m, 0, .025, 0, 1.8, .22, .05, 60)
    m.pop()
    for x, y, z, yaw, L in ((-24.6, .025, 1.9, 40, 2.2), (51.2, LOW + .025, 15.2, 78, 2.0), (-26.0, .025, 27.9, 20, 1.6), (15.9, .025, 21.0, 70, 1.9), (-14.6, .025, 40.0, 12, 1.7)): K.plank(m, x, y, z, L, .22, .05, yaw)
    # the piers outside: the line of high water, a staff, a bearded crust; they are what you walk past to get in
    for x in PIERS:
        for a, b, o in (((x - .86, 4.0), (x + .86, 4.0), (0, -1)), ((x - 1.2, 4.4), (x - 1.2, 5.0), (-1, 0)), ((x + 1.2, 4.4), (x + 1.2, 5.0), (1, 0))): K.band(m, a, b, o, 3.3, .4, "weed", .05, .6, beard=.8); K.band(m, a, b, o, 4.4, .12, "drift", .2, .5, True, 4)
    for x in (-21, 7): K.staff(m, x + .62, .3, 3.93, 0, 6.2, .26)
    for L_, R_ in ((-33.6, -22.4), (-19.6, -8.4), (8.4, 19.6), (22.4, 33.6)): K.band(m, (L_, 4.05), (R_, 4.05), (0, -1), 0.02, .02, "deep", .9, 4) if 0 else None
    for sg in (-1, 1):
        for z0, z1 in ((-20.4, -13), (-12.6, 1.6)) if sg < 0 else ((-14.6, 1.6),): K.band(m, (sg * 43.0, z0), (sg * 43.0, z1), (-sg, 0), 1.7, .34, "weed", .2, .9, beard=.8); K.band(m, (sg * 43.0, z0), (sg * 43.0, z1), (-sg, 0), 2.35, .1, "drift", .3, 1.2, True, 2)


def bed(m, *a, **k):
    """A heap of the same silt that the floor of a trench is made of: no pale rim."""
    g = m.ground_at; m.ground_at = None
    try: m.heap(*a, **k)
    finally: m.ground_at = g


def ramp_rubble(m):
    """The scatter crosses the basin lip onto the flat apron."""
    def surface(x, z): return m.ground_at(x, z)[0] + (PLATE_LIFT if z <= 2 else 0)
    m.rubble(0, 1, 3.4, 10, surface, (.08, .35))


def tunnel_wood(m, x, z):
    """Rest driftwood on the pitched plates leading into the middle tunnel."""
    y = m.ground_at(x, z)[0]
    pitch = math.degrees(math.atan(y - m.ground_at(x, z + 1)[0]))
    spin(m, x, y + PLATE_LIFT, z, pitch=pitch)


def cast_floors(m):
    """The sunk floors that this file draws itself are cast too: what lies on them must know it."""
    old = m.ground_at
    def at(x, z):
        if abs(x) < 43 and -27 <= z <= 2: return LOW * min(1, (z + 27) / 6, (2 - z) / 6), "floor"
        if min(abs(x), abs(x - 28)) < WIDE and 10 < z < END: return LOW * min(1, (z - 10) / 7), "floor"
        if abs(x) < 9 and 37.2 < z < 43.6 or abs(x) < 3 and END < z < 37.3: return LOW, "floor"
        return old(x, z)
    m.ground_at = at


def fewer(m, same=(("rubber", "seal"),), big=("cast", "silt", "sand", "hull", "timber", "floor", "road", "cable", "seal")):
    """Every material and every split into near and far costs the game a draw call in each piece of ground. Last of all: what looks the
    same becomes the same, and small amounts that are drawn from near only join the large part next to them."""
    m.grow(); same = dict(same)
    def join(a, b):
        n = m.counts[b]; P, N, U, I = m.parts.pop(a); m.counts[b] += m.counts.pop(a); q = m.parts[b]; q[0].extend(P), q[1].extend(N), q[2].extend(U), q[3].extend(i + n for i in I)
    for k in list(m.parts):
        if k[2] in same: join(k, (k[0], k[1], same[k[2]], k[3]))
    for mat in big:
        near = [k for k in m.parts if k[2] == mat and k[3]]
        if near and sum(sum(len(i) for i in m.parts[k][3]) for k in near) < 3 * 6000: [join(k, (k[0], k[1], mat, False)) for k in near]


def flap(m, *a, **k):
    """works.flap, turned a little coarser: there are fifteen of them here."""
    full = m.lathe; m.lathe = lambda at, axis, profile, sides=20, mat="steel", *b, **q: full(at, axis, profile, min(sides, 16), mat, *b, **q)
    try: K.flap(m, *a, **k)
    finally: del m.lathe


def skirts(m):
    """Silt in the corners of the covered drain, where wall and floor meet."""
    def run(a, b, out):
        a, b, out = (np.array(v, float) for v in (a, b, out)); L = np.linalg.norm(b - a); n = max(2, int(L / .6)); w, h = .10 + .13 * m.rng.uniform(0, 1, n + 1), .05 + .07 * m.rng.uniform(0, 1, n + 1); P = lambda i, k, y: (lambda q: (q[0], LOW + y, q[1]))(a + (b - a) * i / n + out * k)
        for i in range(n): m.face([P(i, -.01, h[i]), P(i + 1, -.01, h[i + 1]), P(i + 1, w[i + 1], -.005), P(i, w[i], -.005)], (out[0] * .5, 1, out[1] * .5), "silt")
    run((48, -8), (48, 26), (1, 0)); run((52, -8), (52, 30), (-1, 0)); run((33.5, 26), (48, 26), (0, 1)); run((33.5, 30), (52, 30), (0, -1))


def passage(m):
    """The way from the valve house into the block: cast in rings, a main and its cables overhead, a covered channel underfoot. And the
    dead end behind it: a louvre and an outlet in the wall."""
    E, W, S = -90, 90, 180
    for x in (-44.2, -41.4, -38.6):
        D.portal(m, "z", x, .5, 24.25, 27.25, 3.2, .25, .5, base=0)
        for z, d in ((24.25, 1), (27.25, -1)): K.rib(m, "x", x, z, d, 0, 2.7, .5, .13, 0, 0)
    m.tube([(-45.8, 2.72, 24.52), (-36.4, 2.72, 24.52)], .17, 12, "steel"); [K.flange(m, (x, 2.72, 24.52), "x", .17, .1, bolts=False) for x in (-42.8, -40.0, -37.2)]
    for k in range(3): D.conduit(m, [(-45.6, 2.5 + k * .13, 27.17), (-36.4, 2.5 + k * .13, 27.17)], .04 - .006 * k, 2.8)
    K.grating(m, (-45.4, 25.75), (-37.0, 25.75), .5, .01, .08); D.junction(m, -40.0, 1.5, 27.25, 0, .5, .75)
    K.louvre(m, -42.6, 2.1, 27.75, S, 2.2, 1.1); flap(m, -39.2, .7, 27.75, S, .42, 10, .06); [K.rib(m, "x", x, 27.75, 1, 0, 3.5, .6, .14, -.8, 0) for x in (-44.6, -40.6, -37.4)]


@D.look("spool")
def spool(m, lo, hi, q):
    """A piece of main that was never put in: flanges at both ends, a blind plate on one of them, two saddles under it."""
    c = (lo + hi) / 2; r = 1.2; y = lo[1] + r + .04; h = (hi[2] - lo[2]) / 2
    m.lathe((c[0], y, c[2]), "z", [(-h, .86), (-h, r), (-h + .14, r), (-h + .14, 1.0), (h - .14, 1.0), (h - .14, r), (h, r), (h, .86)], 26, "steel"); m.lathe((c[0], y, c[2]), "z", [(-h + .02, .87), (h - .3, .87)][::-1], 20, "seal")
    m.lathe((c[0], y, c[2]), "z", [(h - .1, 0), (h - .1, .9), (h + .05, 1.14), (h + .05, 0)], 24, "hull", base=2); m.lathe((c[0], y, c[2]), "z", [(-h + .5, .9), (-h + .5, 0)], 18, "seal")
    rivets(m, [(c[0] + math.cos(a) * 1.1, y + math.sin(a) * 1.1, z) for z in (hi[2] - .0,) for a in np.arange(0, math.tau, math.tau / 20)], (0, 0, 1), .04); rivets(m, [(c[0] + math.cos(a) * 1.04, y + math.sin(a) * 1.04, lo[2]) for a in np.arange(0, math.tau, math.tau / 20)], (0, 0, -1), .035)
    for z in (-h + .32, h - .32): m.prism([(c[0] - 1.2, lo[1]), (c[0] + 1.2, lo[1]), (c[0] + 1.12, lo[1] + .72), (c[0] + .5, lo[1] + .3), (c[0] - .5, lo[1] + .3), (c[0] - 1.12, lo[1] + .72)][:2] + [(c[0] + 1.12, lo[1] + .34), (c[0] - 1.12, lo[1] + .34)], "z", c[2] + z - .12, c[2] + z + .12, "timber")
    for sg in (-1, 1): m.prism([(c[0] + sg * 1.2, lo[1] + .02), (c[0] + sg * .62, lo[1] + .02), (c[0] + sg * 1.1, lo[1] + .72)], "z", c[2] - h + .2, c[2] + h - .2, "timber")


def extras(s, m):
    cast_floors(m); passage(m); skirts(m)
    current(m); tunnels(m); chamber(m); works(s, m); drifts(s, m)
    links(m, [(-35.2, LOW + .05, -17.4), (-33.4, LOW + .06, -16.2), (-31.6, LOW + .07, -14.6), (-30.8, LOW + .3, -14.5)], .4, .045); links(m, [(32.2, .1, -33.6), (30, .06, -31.6), (26, .06, -31.0), (23.4, .05, -33.2)], .4, .045)
    walls = []
    for w in s.plain:                                        # one with a gap all the way up is two walls
        g = [h for h in w["holes"] if h[3] >= w["y1"] - .01]
        walls += [dict(w, a1=g[0][0], holes=[]), dict(w, a0=g[0][1], holes=[])] if g else [w]
    for w in walls:
        k = dict(bay=4.0, rows=(5.0, 9.0), base=w["base"], haunch=.7 if w["name"] != "training_wall" else .5)
        if w["name"] == "tunnel_wall": k.update(ends=False, top=False)
        if w["name"] == "tunnel_end": k.update(ends=False, top=False, haunch=.6)
        if w["name"] == "training_wall": k.update(rows=(3.5, 8.0), top=True, frame="steel" if w["y1"] > 5 else None)
        w = dict(w, holes=[(a, b, y - .03 if abs(y) < .01 else y, c) for a, b, y, c in w["holes"]])
        if w["name"] == "training_wall" and w["a1"] == 8: w["a1"] = 8.25
        if abs(w["at"]) == 35: w.update(at=math.copysign(34.9, w["at"]), t=2.8)       # its outer face is the block's own
        keep = lambda side, u: True
        if w["name"] == "tunnel_end": keep = lambda side, u: abs(u) < 19.3 if side > 0 else min(abs(u - c) for c in MOUTHS) < WIDE + .1
        if abs(w["at"]) == 34.9: keep = lambda side, u, sg=math.copysign(1, w["at"]): side == -sg
        cast_wall(m, keep, w["axis"], w["at"], w["t"], w["a0"], w["a1"], w["y0"], w["y1"], w["holes"], **k)
        for sd in (-1, 1):
            c = w["at"] + sd * (w["t"] / 2 + .01); stops = [w["a0"], *[e for h in w["holes"] for e in h[:2]], w["a1"]]; y = LOW if w["name"] == "training_wall" and sd * w["at"] < 0 and w["a1"] < 3 else 0
            if w["name"] == "tunnel_wall" and (w["at"] + sd * 7) in (0, 28): y = LOW
            for a, b in zip(stops[::2], stops[1::2]): m.weed(*(((a, c), (b, c)) if w["axis"] == "x" else ((c, a), (c, b))), (0, sd) if w["axis"] == "x" else (sd, 0), y, .55, 2)
    for w in s.walls:
        if w["name"] in ("wing_wall", "valve_wall"): D.coping(m, w, .12, .4)
        if w["name"] == "valve_wall": D.pilasters(m, w, 5.2, .12, .9, (-1 if w["at"] < 0 and w["at"] in (-62,) or w["at"] == 10 else 1,), 2.8)
    # the basin's floor over the silt, pools and drifts on it
    for x0, x1 in D.segments(-43, 43, 4):
        for z0, z1 in ((-21, -16.75), (-16.75, -12.5), (-12.5, -8.25), (-8.25, -4)): D.soft_floor(m, x0, x1, z0, z1, LOW + .02, "floor", ("+z",) if z1 == -4 else ())
    for x, z, rx, rz, h, a in ((-41.6, -10, 1.4, 6, .3, 0), (41.7, -6, 1.3, 5, .28, 0), (-20, -19.4, 8, .9, .26, 0), (18, -19.4, 9, .9, .28, 0), (-14, -12.8, 3, 1.4, .2, 0), (12, -4.6, 5, 1.2, .15, 0), (1.6, -11, 1.1, 4, .26, 0)): m.heap(x, z, rx, rz, h, LOW, "silt", a, 16, 3)
    m.rubble(2, -9, 4.4, 34, LOW, (.08, .35))
    ramp_rubble(m)
    # wet and dry ground outside
    for x, z, rx, rz, h, a in ((-8, -29.6, 13, 2.4, .28, 0), (26, -28.8, 14, 2, .26, 2), (-34, -28.6, 11, 1.8, .24, -2), (3, -28.4, 5, 1.2, .16, 0), (70, -42, 7, 2.6, .3, 0), (-60, 7.4, 5, 1.4, .22, 0), (-64, 20, 1.6, 7, .28, 0), (-41, 18, 1.8, 5, .2, 0), (45.4, 20, 1.2, 5, .22, 0), (55.4, 20, 1.8, 7, .28, 0), (55, -12, 2, 6, .28, 0), (74, 28, 4, 6, .3, 0), (-74, -14, 4, 7, .3, 0), (-54, 42, 8, 2, .28, 0), (56, 42, 8, 2, .28, 0), (-54, -40.5, 6, 2, .28, 10), (38, 40, 1.8, 4, .26, 0), (-38.4, 38, 1.6, 5, .28, 0)): m.heap(x, z, rx, rz, h, 0, "silt", a, 16, 2 if abs(x) > 36 else 3)
    bed(m, 50, -20, 1.8, 6, .14, LOW, "silt"); bed(m, 49, 22, 1.0, 5, .1, LOW, "silt")
    # two fat pipes from the valve house into the block, over the alley, and what hangs on the walls
    for z in (13.4, 16.6): m.tube([(-46.2, 3.75, z), (-36.4, 3.75, z)], .55, 18, "steel"); [m.lathe((x, 3.75, z), "x", [(-.1, .5), (-.1, .72), (.1, .72), (.1, .5)], 18, "steel") for x in (-45.6, -41.2, -36.8)]
    for x in (-55.5, -51): z = 15 if x < -52 else 16.8; m.tube([(x + 1.2, .95, z), (x + 1.7, .95, z), (x + 2.0, 1.3, z), (x + 2.0, 4.5, z)], .3, 12, "steel")
    m.tube([(-25.2, .12, 27.4), (-24.2, .1, 31), (-26.4, .1, 33.4), (-30, .1, 33.2), (-32.2, .1, 29), (-31.6, .1, 24), (-32, .1, 17)], .1, 8, "cable")
    for z in (10.42, 30.58): D.conduit(m, [(-61.6, 3.6, z), (-46.4, 3.6, z)], .05); D.conduit(m, [(-61.6, 3.78, z), (-46.4, 3.78, z)], .035)
    for x, y, z, yaw in ((-54, 1.5, 10.3, 180), (-46.3, 1.5, 12, 90), (-61.7, 1.5, 14, -90), (-39, 1.5, 7.98, 0), (38.7, 1.5, 7.98, 0), (-33.5, 1.5, 20, -90), (19.5, 1.5, 28, 90), (-19.5, 1.5, 24, -90), (8.5, 1.5, 18, -90), (12, 1.6, 43.6, 0), (-12, 1.6, 43.6, 0)): D.junction(m, x, y, z, yaw, .6, .9)
    for sg in (-1, 1):
        for x in (37.4, 42.6): D.conduit(m, [(sg * x, 9.4, 7.9), (sg * x, .2, 7.9), (sg * x, .06, 7.7)], .085, 3)
        for k, y in enumerate((1.9, 2.1)): D.conduit(m, [(sg * 42.93, y, -20.6), (sg * 42.93, y, -16.4 if sg > 0 else 2.8)], .05 - .015 * k, 3)
    # wall by wall: the slots that weep, dark streak plates at the drains
    for x in PIERS[1:-1]: m.box((x - .4, 7.0, 3.93), (x + .4, 7.5, 4.02), .02, "seal", skip="s")
    for sg in (-1, 1):
        for z in (-3.5, -9.5): m.box((sg * 43 - .03, .35, z - .4), (sg * 43 + .03, .75, z + .4), .01, "seal", skip="")
    D.broken_edge(m, 5.1, 7.9, 16.0, 16.6, 4.6, -1, .5)
    fewer(m)

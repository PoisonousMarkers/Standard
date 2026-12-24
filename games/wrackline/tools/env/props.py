"""Ready-made models (assets/models/env/*.glb) as pieces of a place: put(site, "prop_valve", x, z, yaw).

Their boxes (`col_...` in the file) become the site's solids, turned with them; the game leaves those meshes out. y = 0 of a
model is the surface of the silt. `SOLID` are those that stop the rail gun; the others hide you, no more.
"""
from functools import lru_cache
import json, math, struct
import numpy as np
from place import GAME

SOLID = """prop_sinker_a prop_sinker_b prop_sinker_c prop_pipe_straight prop_pipe_broken prop_pipe_bend prop_valve prop_pump prop_junction_box
prop_slab prop_wave_breaker prop_bollard prop_concrete_a prop_concrete_b prop_concrete_c prop_concrete_d prop_concrete_e prop_concrete_f prop_roof_fall prop_stone_a prop_stone_b prop_stone_c prop_stone_d prop_stone_e prop_stones_a prop_stones_b prop_boiler prop_ship_engine hall_winch hall_tensioner hall_drain_pump hall_valve_block hall_cable_coil
hall_duct_covers site_causeway_barrier site_marigold_anchor site_pump_impeller site_pump_housing site_outfall_head landmark_shore_drum""".split()


@lru_cache(None)
def boxes(name):
    """[(centre, size, yaw)] of the collision boxes, in the model's own place. A tilted one is taken by its upright outline."""
    b = (GAME / f"assets/models/env/{name}.glb").read_bytes(); n = struct.unpack("<I", b[12:16])[0]; j = json.loads(b[20:20 + n]); out = []
    for node in j["nodes"]:
        if not node.get("name", "").startswith("col_") or "mesh" not in node: continue
        a = j["accessors"][j["meshes"][node["mesh"]]["primitives"][0]["attributes"]["POSITION"]]; lo, hi = np.array(a["min"]), np.array(a["max"])
        p = np.array([[x, y, z] for x in (lo[0], hi[0]) for y in (lo[1], hi[1]) for z in (lo[2], hi[2])]) * node.get("scale", (1, 1, 1))
        x, y, z, w = node.get("rotation", (0, 0, 0, 1))
        r = np.array([[1 - 2 * (y * y + z * z), 2 * (x * y - z * w), 2 * (x * z + y * w)], [2 * (x * y + z * w), 1 - 2 * (x * x + z * z), 2 * (y * z - x * w)], [2 * (x * z - y * w), 2 * (y * z + x * w), 1 - 2 * (x * x + y * y)]])
        t = np.array(node.get("translation", (0, 0, 0)), float)
        if abs(x) + abs(z) < 1e-4: out.append((r @ ((p.min(0) + p.max(0)) / 2) + t, p.max(0) - p.min(0), math.degrees(2 * math.atan2(y, w)))); continue
        p = p @ r.T + t
        out.append(((p.min(0) + p.max(0)) / 2, p.max(0) - p.min(0), 0.0))
    return out


def put(s, name, x, z, yaw=0.0, y=0.0, solid=True):
    """Stands `name` at (x, z) with the silt at y, turned `yaw` degrees counterclockwise from above (its front looks to -Z at 0)."""
    s.props.append(dict(model=f"models/env/{name}.glb", at=[round(float(v), 3) for v in (x, y, z)], yaw=round(float(yaw), 2)))
    if not solid: return
    a = math.radians(yaw); c, n = math.cos(a), math.sin(a)
    for (cx, cy, cz), (w, h, d), own in boxes(name):
        if cy + h / 2 <= .15: continue
        px, pz = x + c * cx + n * cz, z - n * cx + c * cz; foot = y + cy - h / 2; kind = "concrete" if name in SOLID else "thin"; turn = yaw + own
        if abs(turn / 90 - round(turn / 90)) < 1e-3:
            if round(turn / 90) % 2: w, d = d, w
            s.at("prop", kind, px, pz, w, d, h, foot, draw=False)
        else: s.turn("prop", kind, px, pz, w, d, h, turn, foot, draw=False)

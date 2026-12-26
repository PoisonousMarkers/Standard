"""Walks and looks through a place: python check.py <site>. Route times, where each machine fits, sight lines, cover.
(NumPy and SciPy. Boxes turned by an angle are left out.)"""
import importlib, sys, math, numpy as np
from pathlib import Path
sys.path.insert(0, str(Path(__file__).resolve().parent))
from scipy.ndimage import distance_transform_edt as edt
from scipy.sparse import coo_matrix
from scipy.sparse.csgraph import dijkstra, connected_components
C, V = .25, .1
def tide(t):
    # the curve drawn in the design document: smoothstep down over 4 minutes, up over 12
    ease = lambda x: x * x * (3 - 2 * x)
    if t < 4: return 2 - 11 * ease(t / 4)
    return -9 if t < 13 else -9 + 16 * ease((t - 13) / 12)
def reach(y):
    a, b = 13, 25
    for _ in range(50): m = (a + b) / 2; a, b = (m, b) if tide(m) < y else (a, m)
    return a
mmss = lambda t: f"{int(t)}:{int(t * 60) % 60:02d}"
class Grid:
    def __init__(g, s):
        g.s = s; g.nx = round((s.x1 - s.x0) / C); g.nz = round((s.z1 - s.z0) / C); g.y0 = s.floor - .2; g.ny = round((12 - g.y0) / V)
        g.S = np.zeros((g.ny, g.nx, g.nz), bool); g.thin = np.zeros_like(g.S)
        xc = s.x0 + (np.arange(g.nx) + .5) * C; zc = s.z0 + (np.arange(g.nz) + .5) * C
        for q in s.all():
            (x0, y0, z0), (x1, y1, z1) = q["lo"], q["hi"]
            ix = np.where((xc > x0) & (xc < x1))[0]; iz = np.where((zc > z0) & (zc < z1))[0]
            if len(ix) == 0:  ix = np.array([int((x0 + x1) / 2 / C - s.x0 / C)])
            if len(iz) == 0:  iz = np.array([int((z0 + z1) / 2 / C - s.z0 / C)])
            ix = ix[(ix >= 0) & (ix < g.nx)]; iz = iz[(iz >= 0) & (iz < g.nz)]
            if not len(ix) or not len(iz): continue  # a trench apron outside this grid
            a, b = round((y0 - g.y0) / V), round((y1 - g.y0) / V)
            if "ramp" in q:
                ax, ya, yb = q["ramp"]
                for i in ix:
                    for j in iz:
                        f = (xc[i] - x0) / (x1 - x0) if ax == "x" else (zc[j] - z0) / (z1 - z0)
                        g.S[max(a, 0):round((ya + (yb - ya) * f - g.y0) / V), i, j] = True
            else:
                g.S[max(a, 0):max(b, a + 1), ix[0]:ix[-1] + 1, iz[0]:iz[-1] + 1] = True
                if q["kind"] == "thin": g.thin[max(a, 0):max(b, a + 1), ix[0]:ix[-1] + 1, iz[0]:iz[-1] + 1] = True
    def graph(g, radius, height, step, climb=0, drop=0, crouch=None, speed=4.4):
        S = g.S; top = np.zeros_like(S); top[1:] = S[:-1] & ~S[1:]
        dil = np.stack([edt(~l) * C < radius if l.any() else l for l in S])
        cum = np.concatenate([np.zeros((1, g.nx, g.nz), np.int16), np.cumsum(dil, 0, dtype=np.int16)])
        k, i, j = np.where(top)
        def free(h): return cum[np.minimum(k + round(h / V), g.ny), i, j] - cum[np.minimum(k + round(step / V) + 1, g.ny), i, j] == 0
        full = free(height); ok = full | (free(crouch) if crouch else False)
        k, i, j, full = k[ok], i[ok], j[ok], full[ok]; n = len(k); idx = -np.ones(S.shape, np.int32); idx[k, i, j] = np.arange(n)
        rows, cols, w = [], [], []; st = round(step / V)
        reachc = max(2, math.ceil((radius + C) / C))
        def link(di, dj, dk, cost):
            a, b, c = i + di, j + dj, k + dk
            m = (a >= 0) & (a < g.nx) & (b >= 0) & (b < g.nz) & (c >= 0) & (c < g.ny); src = np.where(m)[0]; t = idx[c[m], a[m], b[m]]; q = t >= 0
            rows.append(src[q]); cols.append(t[q]); d = math.hypot(di, dj) * C
            sp = np.where(full[src[q]] & full[t[q]], speed, 2.0); w.append(d / sp + cost)
        for di, dj in ((1, 0), (0, 1), (-1, 0), (0, -1), (1, 1), (1, -1), (-1, 1), (-1, -1)):
            for dk in range(-st, st + 1): link(di, dj, dk, 0)
        if climb or drop:
            for di, dj in ((1, 0), (0, 1), (-1, 0), (0, -1)):
                for r in range(1, reachc + 1):
                    for dk in range(st + 1, round(climb / V) + 1): link(di * r, dj * r, dk, .45 if dk * V <= 1.21 else .95)
                    for dk in range(-round(drop / V), -st): link(di * r, dj * r, dk, .2)
        M = coo_matrix((np.concatenate(w), (np.concatenate(rows), np.concatenate(cols))), shape=(n, n)).tocsr()
        return dict(M=M, k=k, i=i, j=j, full=full, y=g.y0 + k * V)
    def node(g, G, x, z, y=0):
        d = np.hypot(g.s.x0 + (G["i"] + .5) * C - x, g.s.z0 + (G["j"] + .5) * C - z) + 3 * np.abs(G["y"] - y); n = int(d.argmin()); return n, float(d[n])
    def pos(g, G, n): return (round(g.s.x0 + (G["i"][n] + .5) * C, 2), round(float(G["y"][n]), 2), round(g.s.z0 + (G["j"][n] + .5) * C, 2))
def path(g, G, pts):
    nodes = [g.node(G, p[0], p[1], p[2] if len(p) > 2 else 0) for p in pts]; full = []; T = 0; bad = []
    for (a, da), (b, db), p in zip(nodes, nodes[1:], pts[1:]):
        d, pr = dijkstra(G["M"], indices=a, return_predecessors=True)
        if not np.isfinite(d[b]): bad.append(p); continue
        T += d[b]; seg = [b]
        while seg[-1] != a: seg.append(pr[seg[-1]])
        full += seg[::-1]
    return T, full, bad, [p for p, (n, d) in zip(pts, nodes) if d > 1.2]
def ray(g, layer, x, z, ang, zone):
    i, j = (x - g.s.x0) / C, (z - g.s.z0) / C; di, dj = math.cos(ang), math.sin(ang); r = np.arange(1, 600) * .8
    a, b = (i + di * r).astype(int), (j + dj * r).astype(int); X, Z = x + di * r * C, z + dj * r * C; m = (X > zone[0]) & (X < zone[1]) & (Z > zone[2]) & (Z < zone[3]); n = m.argmin() if not m.all() else len(m)
    h = layer[a[:n], b[:n]]; return (h.argmax() if h.any() else n) * .8 * C
def marks(s):
    """Machines, loot and hatches alike: what, x, y, z."""
    for p in s.posts: yield dict(what=p["kind"], x=p["at"][0], y=p["at"][1], z=p["at"][2])
    for l in s.loots: yield dict(what="loot", label=l["label"], x=l["at"][0], y=l["at"][1], z=l["at"][2])
    for e in s.exits: yield dict(what="exit", label=e["name"], x=e["board"][0], y=e["board"][1], z=e["board"][2])
def run(key):
    s = importlib.import_module(key.replace("-", "_")).layout(); s.marks = list(marks(s)); g = Grid(s); out = dict(site=s.name, routes=[], robots={}, zones={})
    P = g.graph(.3, 1.8, .4, 2.2, 4, 1.2)
    paths = {}
    for kind, name, pts in s.routes:
        T, nodes, bad, off = path(g, P, pts); xyz = [g.pos(P, n) for n in nodes]; paths[kind] = xyz
        L = sum(math.dist(a, b) for a, b in zip(xyz, xyz[1:])); low = min(p[1] for p in xyz)
        lo = s.datum + low
        out["routes"].append(dict(kind=kind, name=name, seconds=round(T), metres=round(L), lowest=low, wade_from=mmss(reach(lo + .3)), swim_from=mmss(reach(lo + 1.2)), broken=bad, off=off))
    start = g.node(P, s.routes[0][2][0][0], s.routes[0][2][0][1])[0]; dist = dijkstra(P["M"], indices=start); back = dijkstra(P["M"].T, indices=start)
    out["loot"] = []
    for m in s.marks:
        if m["what"] in ("loot", "exit"):
            d = np.hypot(s.x0 + (P["i"] + .5) * C - m["x"], s.z0 + (P["j"] + .5) * C - m["z"]) + 3 * np.abs(P["y"] - m["y"]); near = d < 1.6
            out["loot"].append((m.get("label", m["what"]), None if not near.any() else round(float(dist[near].min()), 1), None if not near.any() else round(float(back[near].min()), 1)))
    # places a player can get into and not out of
    trap = np.isfinite(dist) & ~np.isfinite(back); out["traps"] = [g.pos(P, n) for n in np.where(trap)[0][:4]] + [int(trap.sum())]
    for name, (r, h, st) in dict(Picker=(.6, .7, .2), Drover=(.8, 1.7, .4), Locker=(.9, 1.0, .3), Bulwark=(1.5, 2.6, .5), Bulwark_turning=(2.6, 2.6, .5)).items():
        R = g.graph(r, h, st); nc, lab = connected_components(R["M"], directed=True, connection="strong"); main = np.bincount(lab).argmax(); got = {}
        for m in s.marks:
            if m["what"] == name.split("_")[0]: n, d = g.node(R, m["x"], m["z"], m["y"]); got[f"{m['x']},{m['z']}"] = dict(d=round(d, 2), joined=bool(lab[n] == main))
        high = float(R["y"][lab == main].max()); area = {}
        for zn, x0, x1, z0, z1 in s.zones:
            q = (lab == main) & (s.x0 + R["i"] * C > x0) & (s.x0 + R["i"] * C < x1) & (s.z0 + R["j"] * C > z0) & (s.z0 + R["j"] * C < z1); area[zn] = round(q.sum() * C * C)
        out["robots"][name] = dict(spawns=got, highest=round(high, 1), area=area)
    out["locker_lanes"] = []
    for x0, x1, z0, z1 in getattr(s, "lanes", []):
        b = g.S[round((.7 - g.y0) / V):round((1.1 - g.y0) / V)].any(0)[int((x0 - s.x0) / C):int((x1 - s.x0) / C), int((z0 - s.z0) / C):int((z1 - s.z0) / C)]
        out["locker_lanes"].append(dict(wide=x1 - x0, long=z1 - z0, blocked=[(round(x0 + a * C, 1), round(z0 + q * C, 1)) for a, q in list(zip(*np.where(b)))[:3]]))
    out["case_spots"] = sum("supply" in l for l in s.loots)
    # sight lines at 1.5 m and distance to cover
    L = g.S[round((1.5 - g.y0) / V)]; solid = g.S & ~g.thin; low = solid[round((.9 - g.y0) / V)]; dcov = edt(~low) * C
    over = np.zeros_like(low); k0 = round((2.6 - g.y0) / V); over = g.S[k0:].any(0); dover = edt(~over) * C
    rng = np.random.default_rng(1)
    for zn, x0, x1, z0, z1, *eye in s.zones + getattr(s, "upper", []):
        L = g.S[round(((eye or [1.5])[0] - g.y0) / V)]; best = 0; ds = []; at = None
        ptsx, ptsz = rng.uniform(x0, x1, 700), rng.uniform(z0, z1, 700)
        for x, z in zip(ptsx, ptsz):
            i, j = int((x - s.x0) / C), int((z - s.z0) / C)
            if L[i, j]: continue
            for a in np.linspace(0, math.tau, 48, endpoint=False):
                d = float(ray(g, L, x, z, a, (x0, x1, z0, z1)))
                ex, ez = x + math.cos(a) * d, z + math.sin(a) * d
                ds.append(d)
                if d > best: best, at = d, tuple(round(float(v), 1) for v in (x, z, ex, ez))
        ii = slice(int((x0 - s.x0) / C), int((x1 - s.x0) / C)); jj = slice(int((z0 - s.z0) / C), int((z1 - s.z0) / C)); fl = ~g.S[round((.9 - g.y0) / V)][ii, jj]
        dc = np.where(fl, dcov[ii, jj], 0); dv = np.where(fl, dover[ii, jj], 0); w = np.unravel_index(dc.argmax(), dc.shape); w2 = np.unravel_index(dv.argmax(), dv.shape)
        out["zones"][zn] = dict(longest=round(best), at=at, typical=round(float(np.median(ds)), 1), far_from_cover=(round(float(dc.max()), 1), round(x0 + w[0] * C), round(z0 + w[1] * C)), far_from_roof=(round(float(dv.max()), 1), round(x0 + w2[0] * C), round(z0 + w2[1] * C)))
    return out, paths
if __name__ == "__main__":
    o, p = run(sys.argv[1])
    for k, v in o.items():
        if isinstance(v, dict): print(k); [print("   ", a, b) for a, b in v.items()]
        elif isinstance(v, list): print(k); [print("   ", a) for a in v]
        else: print(k, v)

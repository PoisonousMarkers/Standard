"""The Long Flats, 900 x 900 m. +X east, +Z toward the Barrage, heights from Pumphouse Nine's ground (the tide's zero)."""
import math, numpy as np
from scipy.sparse import coo_matrix
from scipy.sparse.csgraph import dijkstra
SITES = dict(Causeway=(450, 75, 5), Marigold=(690, 215, 3), Pumphouse=(215, 290, 0), Ponds=(520, 385, -2), CableHalls=(280, 520, -4), Keelyard=(660, 590, -6), Outfall=(430, 775, -8))
NAMES = dict(Causeway="Causeway", Marigold="Marigold lightship", Pumphouse="Pumphouse Nine", Ponds="Settling Ponds", CableHalls="Cable Halls", Keelyard="Keelyard", Outfall="Outfall")
FOOT = dict(Causeway=(60, 30), Marigold=(45, 40), Pumphouse=(45, 40), Ponds=(70, 50), CableHalls=(64, 52), Keelyard=(92, 54), Outfall=(80, 45))
CENTRE = dict(Keelyard=(18, 0))
SKIPS = [(350, 200), (600, 310), (420, 610)]; BELLS = [(590, 650), (200, 560), (140, 330)]
CREEKS = [[(330, 262), (395, 330), (430, 420), (408, 520), (470, 610), (520, 690), (470, 745)], [(130, 385), (165, 480), (185, 590), (290, 640), (390, 690), (470, 745)], [(800, 320), (835, 450), (800, 560), (790, 670), (640, 700), (520, 690)]]
ROADS = [[(450, 75), (400, 150), (290, 235), (235, 262)], [(235, 312), (270, 400), (345, 468), (352, 560), (400, 690), (430, 735)], [(450, 75), (520, 200), (545, 330)], [(560, 430), (600, 500), (600, 530)], [(480, 92), (620, 165), (668, 190)]]
SHIPS = [(120, 170, 20, 70, 11), (760, 400, -35, 90, 16), (330, 740, 60, 60, 13), (560, 545, 15, 45, 9), (120, 680, -20, 75, 14)]     # x, z, turn, length, beam
N = 361; STEP = 900 / (N - 1)
X, Z = np.meshgrid(np.linspace(0, 900, N), np.linspace(0, 900, N), indexing="ij")
def dseg(pts):
    D = np.full(X.shape, 1e9)
    for (ax, az), (bx, bz) in zip(pts, pts[1:]):
        t = np.clip(((X - ax) * (bx - ax) + (Z - az) * (bz - az)) / ((bx - ax) ** 2 + (bz - az) ** 2), 0, 1); D = np.minimum(D, np.hypot(X - ax - t * (bx - ax), Z - az - t * (bz - az)))
    return D
def ground():
    h = np.interp(Z + 14 * np.sin(X / 95) + 9 * np.sin(X / 41 + 1), [0, 30, 75, 150, 215, 310, 385, 464, 520, 590, 656, 775, 880], [9, 7.6, 5, 3, 1.9, 0, -1.8, -3.4, -4.3, -5.6, -6.8, -7.8, -8.4])
    h = h + .22 * np.sin(X / 23 + Z / 61) * np.sin(Z / 19 - X / 77)
    c = np.zeros_like(h); 
    for p in CREEKS: c = np.maximum(c, np.clip(1.35 - dseg(p) / 8, 0, 1))
    c = c * c * (3 - 2 * c)
    for p in ROADS: 
        w = np.clip(1.6 - dseg(p) / 5, 0, 1); h = h + .6 * w
    h = np.maximum(h - 1.7 * c, -9 + .1 * (c < .1))
    for n, (x, z, y) in SITES.items():
        a, b = FOOT[n]; ox, oz = CENTRE.get(n, (0, 0)); d = np.maximum(np.abs(X - x - ox) - a, np.abs(Z - z - oz) - b); w = np.clip(1 - d / 28, 0, 1); w = w * w * (3 - 2 * w); h = h * (1 - w) + y * w
    return h
def walk(h, loaded=1.0):
    n = N * N; idx = np.arange(n).reshape(N, N); r, c, w = [], [], []
    for di, dj in ((1, 0), (0, 1), (1, 1), (1, -1), (2, 1), (1, 2), (2, -1), (1, -2)):
        a = idx[max(0, -di):N - max(0, di), max(0, -dj):N - max(0, dj)]; b = idx[max(0, di):, max(0, dj):N + min(0, dj)] if dj >= 0 else idx[di:, :dj]
        if dj < 0: a = idx[:N - di, -dj:]
        L = math.hypot(di, dj) * STEP; up = np.abs(h.ravel()[a] - h.ravel()[b]); t = np.hypot(L, up) / (4.4 * loaded)
        for p, q in ((a, b), (b, a)): r.append(p.ravel()); c.append(q.ravel()); w.append(t.ravel())
    return coo_matrix((np.concatenate(w), (np.concatenate(r), np.concatenate(c))), shape=(n, n)).tocsr()
def tide(t):
    # the curve drawn in the design document: smoothstep down over 4 minutes, up over 12
    ease = lambda x: x * x * (3 - 2 * x)
    if t < 4: return 2 - 11 * ease(t / 4)
    return -9 if t < 13 else -9 + 16 * ease((t - 13) / 12)
def cover(h):
    """Blocks beside the roads, one every 20 m, turn about low and high."""
    out = []; k = 0
    for p in ROADS:
        left = 14
        for (ax, az), (bx, bz) in zip(p, p[1:]):
            L = math.hypot(bx - ax, bz - az); d = left
            while d < L:
                k += 1; sg = 1 if k % 2 else -1; x, z = ax + (bx - ax) * d / L - sg * (bz - az) / L * 6, az + (bz - az) * d / L + sg * (bx - ax) / L * 6
                if not any(abs(x - q[0] - CENTRE.get(n, (0, 0))[0]) < FOOT[n][0] and abs(z - q[1]) < FOOT[n][1] for n, q in SITES.items()):
                    out.append((x, z, float(h[round(x / STEP), round(z / STEP)]), k % 4 < 2, math.degrees(math.atan2(bz - az, bx - ax)) + 90))
                d += 20
            left = d - L
    return out
def last_call(h, M, loaded):
    """Latest minute you can start walking from each point and still reach the Causeway, never deeper than 0.7 m."""
    import heapq
    ts = np.linspace(13, 25, 2401); lv = np.array([tide(t) for t in ts]); fl = np.interp(h.ravel() + .7, lv, ts, right=25); L = np.zeros(h.size); s = round(450 / STEP) * N + round(75 / STEP); L[s] = fl[s]; Q = [(-L[s], s)]
    ip, ix, da = M.indptr, M.indices, M.data / 60 / loaded
    while Q:
        l, a = heapq.heappop(Q); l = -l
        if l < L[a]: continue
        for e in range(ip[a], ip[a + 1]):
            b = ix[e]; v = min(l - da[e], fl[b])
            if v > L[b] + 1e-6: L[b] = v; heapq.heappush(Q, (-v, b))
    return L
if __name__ == "__main__":
    h = ground(); print("height", h.min().round(2), h.max().round(2))
    for n, (x, z, y) in SITES.items(): print(n, h[round(x / STEP), round(z / STEP)].round(2))
    M = walk(h); node = lambda x, z: round(x / STEP) * N + round(z / STEP)
    keys = list(SITES); D = dijkstra(M, indices=[node(*SITES[k][:2]) for k in keys])
    for i, k in enumerate(keys): print(k.ljust(12), [round(D[i][node(*SITES[q][:2])]) for q in keys], "exits skip", [round(D[i][node(*q)]) for q in SKIPS], "bell", [round(D[i][node(*q)]) for q in BELLS])
    for t in (0, 2, 3, 13, 15, 16.4, 17.5, 18.5, 19.6, 21, 22.4, 24): print(t, round(tide(t), 1), "dry", f"{(h > tide(t)).mean():.0%}")
    mm = lambda t: f"{int(t)}:{int(t * 60) % 60:02d}"
    for name, sp in (("light", 1.0), ("30 kg", .88), ("45 kg crouch-free walk", 2.4 / 4.4)):
        L = last_call(h, M, sp); print("last call home,", name, {k: mm(L[node(*SITES[k][:2])]) for k in keys})
    print("cover blocks", len(cover(h)))
    for t in ():     # who is cut off: dry-ish ground (wade to 0.7 m) still joined to the Causeway
        ok = (h > tide(t) - .7).ravel(); m = M.tocoo(); q = ok[m.row] & ok[m.col]; G = coo_matrix((m.data[q], (m.row[q], m.col[q])), shape=M.shape).tocsr(); d = dijkstra(G, indices=node(450, 75))
        print("wading home at", t, {k: (round(d[node(*SITES[k][:2])]) if np.isfinite(d[node(*SITES[k][:2])]) else "cut off") for k in keys})

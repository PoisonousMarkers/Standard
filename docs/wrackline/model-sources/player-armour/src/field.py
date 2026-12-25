"""Distance field of a gun in its own coordinates: how far a point is from the metal, and whether it is inside it."""
import os

import numpy as np
from numba import njit
from scipy import ndimage


@njit(cache=True)
def _band(D, tri, o, r, band):
    nx, ny, nz = D.shape
    b = int(band / r) + 1
    for t in range(len(tri)):
        a, e0, e1 = tri[t, 0], tri[t, 1] - tri[t, 0], tri[t, 2] - tri[t, 0]
        lo = np.empty(3, np.int64)
        hi = np.empty(3, np.int64)
        for k in range(3):
            m0, m1 = min(tri[t, 0, k], tri[t, 1, k], tri[t, 2, k]), max(tri[t, 0, k], tri[t, 1, k], tri[t, 2, k])
            lo[k] = max(0, int((m0 - o[k]) / r) - b)
            hi[k] = min(D.shape[k] - 1, int((m1 - o[k]) / r) + b + 1)
        A, B, C = e0 @ e0, e0 @ e1, e1 @ e1
        det = A * C - B * B
        for i in range(lo[0], hi[0] + 1):
            for j in range(lo[1], hi[1] + 1):
                for k in range(lo[2], hi[2] + 1):
                    p0, p1, p2 = o[0] + i * r - a[0], o[1] + j * r - a[1], o[2] + k * r - a[2]
                    d0 = e0[0] * p0 + e0[1] * p1 + e0[2] * p2
                    d1 = e1[0] * p0 + e1[1] * p1 + e1[2] * p2
                    s = -1.0
                    u = 0.0
                    if det > 1e-18:
                        s = (C * d0 - B * d1) / det
                        u = (A * d1 - B * d0) / det
                    if det <= 1e-18 or s < 0 or u < 0 or s + u > 1:
                        best = 1e9
                        bs = bu = 0.0
                        q = min(1.0, max(0.0, d0 / A)) if A > 0 else 0.0
                        x = (e0[0] * q - p0) ** 2 + (e0[1] * q - p1) ** 2 + (e0[2] * q - p2) ** 2
                        if x < best:
                            best, bs, bu = x, q, 0.0
                        q = min(1.0, max(0.0, d1 / C)) if C > 0 else 0.0
                        x = (e1[0] * q - p0) ** 2 + (e1[1] * q - p1) ** 2 + (e1[2] * q - p2) ** 2
                        if x < best:
                            best, bs, bu = x, 0.0, q
                        g0, g1, g2 = e1[0] - e0[0], e1[1] - e0[1], e1[2] - e0[2]
                        gg = g0 * g0 + g1 * g1 + g2 * g2
                        q = min(1.0, max(0.0, ((p0 - e0[0]) * g0 + (p1 - e0[1]) * g1 + (p2 - e0[2]) * g2) / gg)) if gg > 0 else 0.0
                        x = (e0[0] + g0 * q - p0) ** 2 + (e0[1] + g1 * q - p1) ** 2 + (e0[2] + g2 * q - p2) ** 2
                        if x < best:
                            best, bs, bu = x, 1 - q, q
                        s, u = bs, bu
                    d = np.sqrt((e0[0] * s + e1[0] * u - p0) ** 2 + (e0[1] * s + e1[1] * u - p1) ** 2 + (e0[2] * s + e1[2] * u - p2) ** 2)
                    if d < D[i, j, k]:
                        D[i, j, k] = d


@njit(cache=True)
def _inside(I, tri, o, r):
    """Parity along x for one closed piece; I counts crossings to the right."""
    nx, ny, nz = I.shape
    for t in range(len(tri)):
        y0, y1, y2 = tri[t, 0, 1], tri[t, 1, 1], tri[t, 2, 1]
        z0, z1, z2 = tri[t, 0, 2], tri[t, 1, 2], tri[t, 2, 2]
        det = (y1 - y0) * (z2 - z0) - (y2 - y0) * (z1 - z0)
        if abs(det) < 1e-16:
            continue
        j0, j1 = max(0, int((min(y0, y1, y2) - o[1]) / r)), min(ny - 1, int((max(y0, y1, y2) - o[1]) / r) + 1)
        k0, k1 = max(0, int((min(z0, z1, z2) - o[2]) / r)), min(nz - 1, int((max(z0, z1, z2) - o[2]) / r) + 1)
        for j in range(j0, j1 + 1):
            y = o[1] + j * r + 1.234e-6 - y0
            for k in range(k0, k1 + 1):
                z = o[2] + k * r + 2.345e-6 - z0
                s = (y * (z2 - z0) - (y2 - y0) * z) / det
                u = ((y1 - y0) * z - y * (z1 - z0)) / det
                if s < 0 or u < 0 or s + u > 1:
                    continue
                x = tri[t, 0, 0] + s * (tri[t, 1, 0] - tri[t, 0, 0]) + u * (tri[t, 2, 0] - tri[t, 0, 0])
                m = min(nx, max(0, int(np.ceil((x - o[0]) / r))))
                for i in range(m):
                    I[i, j, k] ^= 1


@njit(cache=True)
def _sample(D, p, o, r, far):
    n = len(p)
    out = np.empty(n)
    for q in range(n):
        x, y, z = (p[q, 0] - o[0]) / r, (p[q, 1] - o[1]) / r, (p[q, 2] - o[2]) / r
        i, j, k = int(np.floor(x)), int(np.floor(y)), int(np.floor(z))
        if i < 0 or j < 0 or k < 0 or i >= D.shape[0] - 1 or j >= D.shape[1] - 1 or k >= D.shape[2] - 1:
            out[q] = far
            continue
        a, b, c = x - i, y - j, z - k
        v = 0.0
        for di in (0, 1):
            for dj in (0, 1):
                for dk in (0, 1):
                    v += D[i + di, j + dj, k + dk] * (a if di else 1 - a) * (b if dj else 1 - b) * (c if dk else 1 - c)
        out[q] = v
    return out


class Field:
    """signed(points): metres from the surface, negative inside. Points are in world space once `M` is set."""

    def __init__(self, objs, res=.0015, pad=.06, band=.006, cache=None, world=False):
        self.M = np.eye(4)
        if cache and os.path.exists(cache):
            z = np.load(cache)
            self.D, self.o, self.r = z["D"], z["o"], float(z["r"])
            return
        pieces = []
        for ob in objs:
            me = ob.data
            me.calc_loop_triangles()
            v = np.empty(len(me.vertices) * 3)
            me.vertices.foreach_get("co", v)
            if world:
                W = np.array(ob.matrix_world)
                v = (v.reshape(-1, 3) @ W[:3, :3].T + W[:3, 3]).ravel()
            t = np.empty(len(me.loop_triangles) * 3, int)
            me.loop_triangles.foreach_get("vertices", t)
            t = t.reshape(-1, 3)
            e = np.sort(np.concatenate([t[:, [0, 1]], t[:, [1, 2]], t[:, [2, 0]]]), 1)
            _, c = np.unique(e, axis=0, return_counts=True)
            if len(t):
                pieces.append((v.reshape(-1, 3)[t], bool((c == 2).all())))
        al = np.concatenate([p.reshape(-1, 3) for p, _ in pieces])
        lo, hi = al.min(0) - pad, al.max(0) + pad
        n = np.ceil((hi - lo) / res).astype(int) + 1
        D = np.full(n, 1e3, np.float32)
        ins = np.zeros(n, bool)
        for p, closed in pieces:
            _band(D, p, lo, res, band)
            if closed:
                a = np.maximum(((p.reshape(-1, 3).min(0) - lo) / res).astype(int) - 1, 0)
                b = np.minimum(((p.reshape(-1, 3).max(0) - lo) / res).astype(int) + 3, n)
                I = np.zeros(b - a, np.uint8)
                _inside(I, p, lo + a * res, res)
                ins[a[0]:b[0], a[1]:b[1], a[2]:b[2]] |= I.astype(bool)
        near = D < band
        e = ndimage.distance_transform_edt(~near).astype(np.float32) * res + band
        D = np.where(near, D, e)
        self.D, self.o, self.r = np.where(ins, -D, D).astype(np.float32), lo, res
        if cache:
            np.savez(cache, D=self.D, o=self.o, r=self.r)

    def signed(self, p):
        p = np.atleast_2d(np.asarray(p, float))
        q = (p - self.M[:3, 3]) @ self.M[:3, :3]
        return _sample(self.D, q, self.o, self.r, .06)

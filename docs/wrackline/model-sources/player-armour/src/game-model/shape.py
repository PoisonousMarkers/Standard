"""Different builds from the same drawings: a smooth change of the rest pose that carries the body and every piece of armour with it."""
import copy

import numpy as np
from mathutils import Matrix

from armour import S
from wearer import bump01

ARM = ("upperarm", "lowerarm", "wrist", "metacarpal", "finger", "pad", "elb")


class Shape:
    """head: scale of head and helmet; legs: stretch between ankle and hip; chest, depth: width and depth of the trunk;
    hips: metres each leg moves out; limb: thickness of arms and legs; size: everything."""

    def __init__(self, head=.92, legs=1.05, chest=1.0, depth=1.0, hips=0.0, size=1.0, shoulder=0.0, limb=1.0, thigh=None, arms=(1.0, 1.0)):
        self.k = dict(head=head, legs=legs, chest=chest, depth=depth, hips=hips, size=size, shoulder=shoulder, limb=limb, arms=arms)
        thigh = legs if thigh is None else thigh       # legs is then the stretch of the shin alone
        z = np.linspace(-.1, 2.3, 2401)
        self.sh = 1 + (head - 1) * bump01(z, 1.46, 1.545)
        rate = (1 + (legs + (thigh - legs) * bump01(z, .50, .56) - 1) * bump01(z, .13, .20) * (1 - bump01(z, .90, .97))) * self.sh
        zz = np.concatenate([[0], np.cumsum((rate[1:] + rate[:-1]) / 2 * np.diff(z))])
        self.z, self.zz = z, zz - np.interp(0, z, zz)

    def trunk(self, q):
        k = self.k
        q = np.asarray(q, float)
        x, y, z = q[..., 0], q[..., 1], q[..., 2]
        s = np.interp(z, self.z, self.sh)
        t = bump01(z, .98, 1.16) * (1 - bump01(z, 1.45, 1.53))
        sg = np.sign(x)
        x1 = x * s * (1 + (k["chest"] - 1) * t) + sg * k["shoulder"] * bump01(z, 1.22, 1.40) * (1 - bump01(z, 1.45, 1.54)) * bump01(abs(x), .03, .17)
        x1 = x1 + sg * k["hips"] * bump01(abs(x), .0, .09) * (1 - bump01(z, 1.0, 1.20))
        cy = -.030
        y1 = cy + (y - cy) * s * (1 + (k["depth"] - 1) * t)
        return np.stack([x1, y1, np.interp(z, self.z, self.zz)], -1) * k["size"]

    def arm(self, q, side):
        a, e, w = self.sho[side], self.elb[side], self.wri[side]
        q = np.asarray(q, float)
        r = q
        if self.k["arms"] != (1.0, 1.0):               # longer along each bone; the cap over the shoulder and the hand keep their size
            for o, end, k, lo in ((a, e, self.k["arms"][0], .22), (e, w, self.k["arms"][1], .02)):
                L = np.linalg.norm(end - o)
                u = (end - o) / L
                t = np.linspace(-.5, 1.5, 801)
                g = bump01(t, lo, lo + .15) * (1 - bump01(t, .88, 1.0))
                c = np.concatenate([[0], np.cumsum((g[1:] + g[:-1]) / 2)])
                r = r + (np.interp((q - o) @ u / L, t, c / c[-1]) * (k - 1) * L)[..., None] * u
        return (r - a) * self.k["size"] + self.trunk(a)

    def apply(self, F):
        """Change body, joints and all pieces built so far."""
        h = F.h
        h.orig = copy.copy(h)
        self.sho = {1: h.J["upperarm01.L"].copy(), -1: h.J["upperarm01.R"].copy()}
        self.elb = {1: h.J["lowerarm01.L"].copy(), -1: h.J["lowerarm01.R"].copy()}
        self.wri = {1: h.J["wrist.L"].copy(), -1: h.J["wrist.R"].copy()}
        cols = [i for i, n in enumerate(h.order) if n.startswith(ARM)]
        w = h.W[:, cols].sum(1)[:, None]
        L = h.v[:, :1] > 0
        v = self.trunk(h.v) * (1 - w) + np.where(L, self.arm(h.v, 1), self.arm(h.v, -1)) * w

        def pt(n, p):
            return self.arm(p, 1 if n.endswith(".L") else -1) if n.startswith(ARM) else self.trunk(p)
        J, T = {n: pt(n, p) for n, p in h.J.items()}, {n: pt(n, p) for n, p in h.T.items()}
        h.v, h.J, h.T = v, J, T
        if hasattr(h, "vn"):
            del h.vn
        done = set()
        for n, b in F.bone.items():
            if b is None or isinstance(b, Matrix) or n not in S.parts:
                continue
            for o in S.parts[n]["objs"]:
                if o.data.name in done:
                    continue
                done.add(o.data.name)
                c = np.empty(len(o.data.vertices) * 3)
                o.data.vertices.foreach_get("co", c)
                o.data.vertices.foreach_set("co", pt(b, c.reshape(-1, 3)).ravel())
                o.data.update()

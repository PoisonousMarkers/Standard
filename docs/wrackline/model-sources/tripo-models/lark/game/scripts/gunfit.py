"""Dense gun: from the rough fit to its true place. Barrel axes at X +-0.090, Z 0.245, muzzle ring at Y -0.585."""
from parts import *
def place_gun(o):
    c = coords(o).astype(np.float64)
    tip = c[:, 1] < c[:, 1].min() + .03
    for s in (1, -1):
        k = tip & (c[:, 0] * s > 0); print("muzzle", s, "x", (c[k, 0].min() + c[k, 0].max()) / 2, "z", (c[k, 2].min() + c[k, 2].max()) / 2, "size", np.ptp(c[k], axis=0))
    k = tip & (c[:, 0] > 0); cx = (c[k, 0].min() + c[k, 0].max()) / 2; cz = (c[k, 2].min() + c[k, 2].max()) / 2
    k2 = tip & (c[:, 0] < 0); cx2 = -(c[k2, 0].min() + c[k2, 0].max()) / 2
    sx, sz, sy = 1.27 / 1.695, 1.30 / .988, .415 / np.ptp(c[:, 1])
    a = np.abs(c[:, 0]); cc = np.where(c[:, 0] > 0, cx, cx2); inner = cc - .0390          # inner side of the pods in the rough fit
    new = np.where(a > inner, (a - cc) * sx + .090, a * ((inner - cc) * sx + .090) / inner)
    c[:, 0] = np.sign(c[:, 0]) * new
    c[:, 2] = (c[:, 2] - cz) * sz + .245
    c[:, 1] = (c[:, 1] - c[:, 1].min()) * sy - .585
    o.data.vertices.foreach_set("co", c.astype(np.float32).ravel()); o.data.update()
    return o
if __name__ == "__main__":
    bpy.ops.wm.open_mainfile(filepath="/root/work/lark/lark_fit.blend")
    g = place_gun(D.objects["guns"]); c = coords(g); print(c.min(0), c.max(0))
    for y in np.arange(-.584, -.168, .008):
        k = (np.abs(c[:, 1] - y) < .0012) & (c[:, 0] > .0600)
        if k.sum() < 8: continue
        q = c[k]; x, z = q[:, 0] - .09, q[:, 2] - .245
        ds = [round(float((x * math.cos(t) + z * math.sin(t)).max()) * 1000, 1) for t in np.radians([0, 45, 90, 135, 180, 225, 270, 315])]
        k2 = (np.abs(c[:, 1] - y) < .0012) & (np.abs(c[:, 0]) < .03)
        print(round(y, 3), ds, "min r", round(float(np.hypot(x, z).min()) * 1000, 1), "bridge", (c[k2, 2].min().round(4), c[k2, 2].max().round(4)) if k2.any() else "")
    for n in ("skid",):
        c = coords(D.objects[n])
        for z in np.arange(.036, .252, .012):
            k = np.abs(c[:, 2] - z) < .0015
            for lo, hi in ((-1, 0), (0, 1)):
                q = c[k & (c[:, 1] > lo) & (c[:, 1] < hi)]
                if len(q): print("skid", round(z, 3), q.min(0)[:2].round(4), q.max(0)[:2].round(4))
        for y in np.arange(-.19, .22, .02):
            k = (np.abs(c[:, 1] - y) < .0015) & (c[:, 2] < .066)
            if k.any(): print("runner", round(y, 3), c[k].min(0)[[0, 2]].round(4), c[k].max(0)[[0, 2]].round(4))

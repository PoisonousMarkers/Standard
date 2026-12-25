"""Unwrap with a density for each material: insides get fewer pixels than the skin."""
from parts import *
INNER = {"worn_inner": .5, "worn_rib": .55, "worn_edge": .6, "worn_rubber": .5, "worn_copper": .5, "worn_steel": .55}
FINAL = False
def unwrap2(obs, size, gap, weight, opts=None, density=None, quiet=False):
    import xatlas
    at = xatlas.Atlas(); G = []
    for o in obs:
        me = o.data
        vi = np.empty(len(me.loops), np.int32); me.loops.foreach_get("vertex_index", vi); F = vi.reshape(-1, 3)
        no = np.empty(len(me.vertices) * 3, np.float32); me.vertices.foreach_get("normal", no); no = no.reshape(-1, 3)
        mi = np.empty(len(me.polygons), np.int32); me.polygons.foreach_get("material_index", mi)
        inner = o.name in ("low_duct", "low_core", "low_tail")
        cls = np.array([INNER.get(m.name, 1.0) if (m and inner) else 1.0 for m in me.materials] or [1.0])[mi]
        for w in sorted(set(cls)):
            fi = np.where(cls == w)[0]; use, ix = np.unique(F[fi], return_inverse=True)
            k = weight.get(o.name, 1.0) * w
            at.add_mesh(coords(o)[use] * k, ix.reshape(-1, 3).astype(np.uint32), no[use]); G.append((o, fi, k))
    co, po = xatlas.ChartOptions(), xatlas.PackOptions()
    for a, b in (opts or {}).items(): setattr(co, a, b)
    po.resolution, po.padding, po.bilinear, po.bruteForce, po.create_image = size, gap, True, size > 2000 and FINAL, False
    po.rotate_charts = True
    area = sum(k * k * sum(o.data.polygons[int(i)].area for i in fi) for o, fi, k in G)
    dens = size * (.78 / area) ** .5
    while True:
        po.texels_per_unit = dens; at.generate(co, po)
        if at.atlas_count == 1 and max(at.width, at.height) <= size: break
        dens *= .95
    a = 0
    for o in obs:
        while o.data.uv_layers: o.data.uv_layers.remove(o.data.uv_layers[0])
        o.data.uv_layers.new(name="uv")
    for i, (o, fi, k) in enumerate(G):
        vm, idx, uv = at[i]; uv = uv * [at.width / size, at.height / size]
        l = o.data.uv_layers[0].uv; u = uv[idx].astype(np.float32)
        A = np.empty(len(o.data.loops) * 2, np.float32); l.foreach_get("vector", A); A = A.reshape(-1, 3, 2); A[fi] = u; l.foreach_set("vector", A.ravel())
        e, f = u[:, 1] - u[:, 0], u[:, 2] - u[:, 0]; a += np.abs(e[:, 0] * f[:, 1] - e[:, 1] * f[:, 0]).sum() / 2
    say(f"sheet used {a:.0%}, {dens / 1000:.2f} pixels to the millimetre, {at.chart_count} patches")
    return dens
W = dict(low_duct=1.0, low_core=1.0, low_tail=.95, low_gun=1.1, low_blade=1.0, low_hub=.8, low_motor=.75, low_spoke=.75, low_skid=.75, low_camera=1.2, low_wing=.9)
if __name__ == "__main__":
    bpy.ops.wm.open_mainfile(filepath="/root/work/lark/lark_low.blend")
    lo = [D.objects["low_" + p] for p in ["duct", "core", "tail", "gun", "blade", "hub", "motor", "spoke", "skid", "camera"]]
    for o in lo[:3]:
        A = {}
        for p in o.data.polygons: m = o.data.materials[p.material_index]; A[m.name if m else None] = A.get(m.name if m else None, 0) + p.area
        print(o.name, {k: round(v, 4) for k, v in A.items()})
    for op in (dict(max_cost=6, normal_seam_weight=1, max_iterations=1), dict(max_cost=16, normal_seam_weight=.5, normal_deviation_weight=1.0, max_iterations=1), dict(max_cost=30, normal_seam_weight=0, normal_deviation_weight=.6, straightness_weight=3, max_iterations=1)):
        print(op); unwrap2(lo, 2048, 6, W, op)

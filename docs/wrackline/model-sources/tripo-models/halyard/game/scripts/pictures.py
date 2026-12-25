def placed(o, name, at, s):
    """A copy of a small part at its place, on the left (s = 1) or mirrored on the right (s = -1), same patch of the picture."""
    x, y, z, a, b = at
    m = Matrix.Translation((x, y, z)) @ (Matrix(((1,a,b),(-a,1,0),(-b,0,1))).to_quaternion().to_matrix().to_4x4() if a or b else Matrix.Identity(4))
    c = dup(o, name); c.data.transform(m)
    if s < 0: c.data.transform(Matrix.Diagonal((-1,1,1,1))); c.data.flip_normals()
    return c
def assemble(src, suffix):
    out = {k: dup(src[k], k + suffix) for k in ("body","sight","magazine","barrel")}
    add = {k: [] for k in ("body","sight","magazine","bolt")}; add["body"].append(dup(src["inside"], "in" + suffix))
    for k, (fn, owner, at, dens) in PARTS.items():
        for i, p in enumerate(at):
            for s in (1,-1): add[owner].append(placed(src["p_"+k], f"{k}{i}{s}{suffix}", p, s))
    for k, l in add.items(): out[k] = join(([out[k]] if k in out else []) + l, k + suffix)
    return out
def tris(): return sum(stat(lo[k])["tris"] for k in ("body","sight","magazine","barrel","inside")) + sum(stat(lo["p_"+k])["tris"]*2*len(v[2]) for k, v in PARTS.items())
say("triangles", tris())
K = 1.3518; G = Matrix(((-K,0,0,0),(0,-K,0,-.0565),(0,0,K,-.0318),(0,0,0,1)))
if len(sys.argv) > 3 and sys.argv[3] == "look":
    for src, sfx in ((lo, "_L"), (hi, "_H")):
        o = assemble(src, sfx); say(sfx, {k: stat(v)["tris"] for k, v in o.items()})
        for v in o.values(): v.matrix_world = G
        only(*o.values()); bpy.ops.export_scene.gltf(filepath=f"/root/work/halyard/look{sfx}.glb", use_selection=True)
        for v in list(o.values()): D.objects.remove(v)
    os._exit(0)

def faint(o):
    """Picture density of each triangle: little for what nobody sees or what is one dark colour."""
    me = o.data; mats = [m.name if m else "" for m in me.materials]; n = len(me.polygons); mi = np.empty(n, np.int32); me.polygons.foreach_get("material_index", mi)
    c, no = np.empty(n*3, np.float32), np.empty(n*3, np.float32); me.polygons.foreach_get("center", c); me.polygons.foreach_get("normal", no); c, no = c.reshape(-1,3), no.reshape(-1,3); w = np.ones(n)
    w[np.isin(mi, [i for i, m in enumerate(mats) if m in ("flat_inner","flat_dark")])] = .4
    if o.name.startswith("p_"): lo_ = coords(o)[:,0].min(); w[(no[:,0] < -.9) & (c[:,0] < lo_ + .0012)] = .15; w[(c[:,0] < lo_ + .0030) & (np.abs(no[:,0]) < .5)] *= .6
    if o.name.startswith("magazine"): w[c[:,2] > -.0136] = .3
    if o.name.startswith("barrel"): w[c[:,1] > -.3150] = .3
    if o.name.startswith("body"): w[(c[:,1] < -.12) & (np.abs(c[:,0]) < .0125) & (c[:,2] > .045) & (c[:,2] < .08) & (c[:,1] > -.29)] = .2
    return w
def sheet(obs, size, gap, dens):
    import xatlas
    at = xatlas.Atlas(); sets = []; area = 0
    for o in obs:
        me = o.data; vi = np.empty(len(me.loops), np.int32); me.loops.foreach_get("vertex_index", vi); vi = vi.reshape(-1,3); co = coords(o); no = np.empty(len(co)*3, np.float32); me.vertices.foreach_get("normal", no); no = no.reshape(-1,3); w = np.round(faint(o), 3); ar = np.array([p.area for p in me.polygons])
        for v in np.unique(w):
            f = np.flatnonzero(w == v); used_, ix = np.unique(vi[f], return_inverse=True); k = dens[o.name] * v; at.add_mesh(co[used_] * k, ix.reshape(-1,3).astype(np.uint32), no[used_]); sets.append((o, f)); area += ar[f].sum() * k * k
    c, p = xatlas.ChartOptions(), xatlas.PackOptions(); c.max_cost, c.normal_deviation_weight, c.normal_seam_weight, c.roundness_weight, c.straightness_weight, c.max_iterations = 8, 1.5, 1, .01, 3, 3
    p.padding, p.bilinear, p.bruteForce, p.create_image, p.resolution = gap, True, SIZE > 1024, False, 0
    d = size * (.62 / area) ** .5
    while True:
        p.texels_per_unit = d; at.generate(c, p); m = max(at.width, at.height)
        if at.atlas_count == 1 and m <= size: break
        d *= min(.992, (size / m) ** .9)
    uvs = {}
    for i, (o, f) in enumerate(sets):
        _, ix, u = at[i]; uvs.setdefault(o.name, np.zeros((len(o.data.polygons), 3, 2), np.float32))[f] = (u * [at.width, at.height] / size)[ix]
    for o in obs:
        while o.data.uv_layers: o.data.uv_layers.remove(o.data.uv_layers[0])
        o.data.uv_layers.new(name="uv").uv.foreach_set("vector", uvs[o.name].ravel())
    say(f"sheet: {area*d*d/size/size:.0%} filled, {d/1000/1.3518:.2f} pixels to the millimetre of the game's gun, {at.chart_count} patches")

# ------------------------------------------------------------------------------------------------ one sheet
names = list(lo); dens = {lo[k].name: 1.0 for k in names}
dens[lo["sight"].name] = 1.12; dens[lo["inside"].name] = .6; dens[lo["barrel"].name] = 1.05
for k, v in PARTS.items(): dens[lo["p_"+k].name] = v[3]
sheet([lo[k] for k in names], SIZE, 3 if SIZE < 2048 else 6, dens)

# ------------------------------------------------------------------------------------------------ what the dense mesh knows, brought to the sheet
def bakes(pairs, size, reach=.0022, apart=2.0, edge=.0007, ns=16):
    """-> normal, colour, kind (Tripo's surface?, rough, metal), place (where the point sits), was (where it sat in Tripo's mesh)."""
    sc = C.scene; sc.render.engine = "CYCLES"; sc.cycles.device = "CPU"; sc.render.bake.margin = 0; sc.cycles.use_denoising = False
    for i, (l, h) in enumerate(pairs): l.location.x = h.location.x = i * apart
    im = D.images.new("t", size, size, float_buffer=True, is_data=True)
    tm = D.materials.new("bake_target"); tm.use_nodes = True; nd = tm.node_tree.nodes.new("ShaderNodeTexImage"); nd.image = im; tm.node_tree.nodes.active = nd
    old = {}
    for l, _ in pairs:
        old[l] = [m for m in l.data.materials], np.array([p.material_index for p in l.data.polygons], np.int32); l.data.materials.clear(); l.data.materials.append(tm)
    mats = {m for _, h in pairs for m in h.data.materials if m}; tools = {}
    for m in mats:
        nt = m.node_tree; out = next(n for n in nt.nodes if n.type == "OUTPUT_MATERIAL"); b = next(n for n in nt.nodes if n.type == "BSDF_PRINCIPLED"); N, L = nt.nodes.new, nt.links.new
        em, bv, at, pos, one = N("ShaderNodeEmission"), N("ShaderNodeBevel"), N("ShaderNodeAttribute"), N("ShaderNodeNewGeometry"), N("ShaderNodeVectorMath")
        bv.samples, bv.inputs[0].default_value = 6, edge; at.attribute_name = "was"; one.operation = "ADD"; one.inputs[1].default_value = (1,1,1)
        kd = N("ShaderNodeCombineColor"); col = N("ShaderNodeCombineColor"); T_ = "col" in m
        c = b.inputs["Base Color"].default_value
        for i in range(3): col.inputs[i].default_value = c[i]
        for i, v in enumerate((float(T_), b.inputs["Roughness"].default_value if not T_ else 0, b.inputs["Metallic"].default_value if not T_ else 0)): kd.inputs[i].default_value = v
        for l_ in list(b.inputs["Normal"].links): nt.links.remove(l_)
        L(bv.outputs[0], b.inputs["Normal"]); tools[m] = nt, out, b, em, at, pos, one, kd, col
    def one_(what, n, vec=False):
        for m, (nt, out, b, em, at, pos, one, kd, col) in tools.items():
            if what == "normal": nt.links.new(b.outputs[0], out.inputs[0]); continue
            if what in ("was", "place"): nt.links.new((at.outputs[1] if what == "was" else pos.outputs[0]), one.inputs[0]); s = one.outputs[0]
            else: s = {"kind": kd.outputs[0], "colour": col.outputs[0]}[what]
            nt.links.new(s, em.inputs[0]); nt.links.new(em.outputs[0], out.inputs[0])
        sc.cycles.samples = n; first = True
        for l, h in pairs:
            only(h, l); C.view_layer.objects.active = l
            for o in D.objects:
                if o.type == "MESH": o.hide_render = o not in (l, h)
            bpy.ops.object.bake(type="NORMAL" if what == "normal" else "EMIT", use_clear=first, use_selected_to_active=True, cage_extrusion=reach, max_ray_distance=reach * 2.6); first = False
        a = np.empty(size * size * 4, np.float32); im.pixels.foreach_get(a); say("baked", what); return a.reshape(size, size, 4)[::-1, :, :3].copy()
    r = {k: one_(k, n) for k, n in (("normal", ns),)}
    for l, h in pairs: l.location.x = h.location.x = 0
    for l, (ms, ix) in old.items():
        l.data.materials.clear(); [l.data.materials.append(m) for m in ms]; l.data.polygons.foreach_set("material_index", ix)
    for o in D.objects: o.hide_render = False
    return r
LMN = []
def cover(obs, size):
    """Which triangle covers each texel (a little beyond its border too), and where that texel sits in space."""
    lm = np.full((size,size), -1); LMN.clear(); who, place, nor = np.full((size,size), -1), np.zeros((size,size,3), np.float32), np.zeros((size,size,3), np.float32); dist = np.full((size,size), 9e9)
    for i, o in enumerate(obs):
        me = o.data; n = len(me.polygons); u = np.empty(n*6, np.float32); me.uv_layers[0].uv.foreach_get("vector", u); u = u.reshape(-1,3,2) * size - .5; vi = np.empty(n*3, np.int32); me.loops.foreach_get("vertex_index", vi); co = coords(o)[vi].reshape(-1,3,3); cn = np.empty(n*9, np.float32); me.corner_normals.foreach_get("vector", cn); cn = cn.reshape(-1,3,3)
        mi_ = np.empty(n, np.int32); me.polygons.foreach_get('material_index', mi_); base_ = len(LMN); LMN.extend(m.name if m else '' for m in me.materials)
        for t in range(n):
            a, b, c = u[t]; x0, y0 = np.maximum(np.floor(u[t].min(0) - 1), 0).astype(int); x1, y1 = np.minimum(np.ceil(u[t].max(0) + 1), size - 1).astype(int); X, Y = np.meshgrid(np.arange(x0, x1+1), np.arange(y0, y1+1)); den = (b[0]-a[0])*(c[1]-a[1]) - (c[0]-a[0])*(b[1]-a[1])
            if abs(den) < 1e-9: continue
            w1 = ((X-a[0])*(c[1]-a[1]) - (c[0]-a[0])*(Y-a[1])) / den; w2 = ((b[0]-a[0])*(Y-a[1]) - (X-a[0])*(b[1]-a[1])) / den; w0 = 1 - w1 - w2
            W_ = np.stack([w0,w1,w2], -1); Wc = np.maximum(W_, 0); Wc /= Wc.sum(-1, keepdims=True); q = Wc @ u[t]; d = np.hypot(q[...,0]-X, q[...,1]-Y); k = (d < 1.0) & (d < dist[y0:y1+1, x0:x1+1])
            if k.any(): s_ = np.s_[y0:y1+1, x0:x1+1]; who[s_][k] = i; lm[s_][k] = base_ + mi_[t]; dist[s_][k] = d[k]; place[s_][k] = (Wc @ co[t])[k]; nor[s_][k] = (Wc @ cn[t])[k]
    cover.lm = lm[::-1].copy(); return who[::-1].copy(), place[::-1].copy(), nor[::-1].copy()
def facts(who, place, nor, pairs):
    """Colour, kind and Tripo's old place for every texel: from the dense face nearest to it that looks the same way."""
    n = who.shape[0]; colour, kind, was = (np.zeros((n*n,3), np.float32) for _ in range(3)); who, place, nor = who.ravel(), place.reshape(-1,3).astype(float), nor.reshape(-1,3).astype(float)
    for i, (l, h) in enumerate(pairs):
        me = h.data; vi = np.empty(len(me.loops), np.int32); me.loops.foreach_get("vertex_index", vi); vi = vi.reshape(-1,3); co = coords(h).astype(float); fn = np.empty(len(vi)*3, np.float32); me.polygons.foreach_get("normal", fn); fn = fn.reshape(-1,3); mi = np.empty(len(vi), np.int32); me.polygons.foreach_get("material_index", mi)
        tree = BVHTree.FromPolygons([Vector(v) for v in co], vi.tolist()); wa = np.zeros((len(co),3), np.float32)
        if "was" in me.attributes: me.attributes["was"].data.foreach_get("vector", (b_ := np.empty(len(co)*3, np.float32))); wa = b_.reshape(-1,3)
        mc, mk = [], []
        for m in me.materials:
            b = next(x for x in m.node_tree.nodes if x.type == "BSDF_PRINCIPLED"); mc.append(b.inputs["Base Color"].default_value[:3] if "col" not in m else (0,0,0)); mk.append((1,0,0) if "col" in m or m.name.startswith("flat_skin") else (0, b.inputs["Roughness"].default_value, b.inputs["Metallic"].default_value))
        ix = np.flatnonzero(who == i); f = np.empty(len(ix), int); pos = np.empty((len(ix),3))
        for j, t in enumerate(ix):
            n_ = nor[t] / (np.linalg.norm(nor[t]) + 1e-9); p_ = place[t]; r = tree.ray_cast(Vector(p_ + n_ * .0011), Vector(-n_), .0042)        # as the bake looks at it, so engraved floors keep their colour
            if r[0] is None or fn[r[2]] @ n_ < .2: r = tree.find_nearest(Vector(p_))
            if fn[r[2]] @ n_ < .35:
                q = [r2 for r2 in tree.find_nearest_range(p_, max(.0016, r[3]*1.5)) if fn[r2[2]] @ n_ > .5]
                if q: r = min(q, key=lambda e: e[3])
            f[j] = r[2]; pos[j] = r[0]
        colour[ix] = np.array(mc)[mi[f]]; kind[ix] = np.array(mk)[mi[f]]; A = co[vi[f]]; v0, v1, v2 = A[:,1]-A[:,0], A[:,2]-A[:,0], pos-A[:,0]; d00, d01, d11, d20, d21 = ((a*b).sum(1) for a, b in ((v0,v0),(v0,v1),(v1,v1),(v2,v0),(v2,v1))); den = d00*d11-d01*d01+1e-20; b1, b2 = (d11*d20-d01*d21)/den, (d00*d21-d01*d20)/den
        was[ix] = wa[vi[f,0]]*(1-b1-b2)[:,None] + wa[vi[f,1]]*b1[:,None] + wa[vi[f,2]]*b2[:,None]
    say("facts looked up"); return [a.reshape(n,n,3) for a in (colour, kind, was)]
PAIRS = [(lo[k], hi[k]) for k in names]
B = bakes(PAIRS, SIZE); B["pair"], B["place"], lown = cover([l for l, _ in PAIRS], SIZE); say("covered", (B["pair"] >= 0).mean()); B["colour"], B["kind"], B["was"] = facts(B["pair"], B["place"], lown, PAIRS)
B["lm"] = cover.lm; B["lmn"] = np.array(LMN); B["lmc"] = np.array([D.materials[n].node_tree.nodes["Principled BSDF"].inputs["Base Color"].default_value[:3] if n in D.materials and "Principled BSDF" in D.materials[n].node_tree.nodes else (-1,-1,-1) for n in LMN], np.float32)
B["nor"] = lown; np.savez("/root/work/halyard/bakes.npz", names=names, **B)
# ------------------------------------------------------------------------------------------------ light version complete; shadow in the corners measured on it
full = assemble(lo, "_g")
def corners(size, dist=.045, n=AOS):
    sc = C.scene; sc.cycles.samples = n; sc.world = sc.world or D.worlds.new("w"); sc.world.light_settings.distance = dist; sc.render.bake.margin = 0
    im = D.images.new("ao", size, size, float_buffer=True, is_data=True); tm = D.materials["bake_target"]; next(x for x in tm.node_tree.nodes if x.type == "TEX_IMAGE").image = im
    for o in full.values(): o.data.materials.clear(); o.data.materials.append(tm)
    # a body without its barrel, sight and magazine would be too bright there, but those can be swapped: only the pieces themselves shade each other half
    first = True; acc = 0
    for others in (True, False):
        im.pixels.foreach_set(np.ones(size*size*4, np.float32)); first = True
        for k, o in full.items():
            for u in D.objects:
                if u.type == "MESH": u.hide_render = u not in full.values() or (u is not o and not others)
            only(o); bpy.ops.object.bake(type="AO", use_clear=first, use_selected_to_active=False); first = False
        a = np.empty(size * size * 4, np.float32); im.pixels.foreach_get(a); acc = acc + a.reshape(size, size, 4)[::-1,:,0] / 2
    for o in D.objects: o.hide_render = False
    say("baked corners"); return acc.copy()
B["ao"] = corners(SIZE // 2)
B["nor"] = lown; np.savez("/root/work/halyard/bakes.npz", names=names, **B)
for k, o in full.items(): print("  ", k, stat(o))
bpy.ops.wm.save_as_mainfile(filepath="/root/work/halyard/built.blend")

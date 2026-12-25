"""Materials for the dense meshes: the reference's own paints (real.py), laid on Tripo's shapes where Tripo's picture says shell or dark.
Every material carries nodes called in m["col"], m["orm"] the way gk.bake wants them (RGBA mix nodes)."""
import sys
sys.path[:0] = ["/root/work/rob", "/root/work/src"]
import bpy, numpy as np
import kit
import style_c                      # registers the paints
from real import LIB
D = bpy.data
SC = .9
LIB.setdefault("inner", {**LIB["graphite"], "col": "#232527", "rough": .62, "wear": .25})
LIB.setdefault("tyre", {**LIB["rubber"], "col": "#1B1A19", "rough": .80, "dust": .75, "rv": .14})
LIB.setdefault("spoke", {**LIB["polymer"], "col": "#1A1B1C", "dust": .5})
WEIGHTS = dict(rubber=("w1", 0), coil=("w1", 1), glass=("w1", 2), steel=("w2", 0), cablejacket=("w2", 1), gunmetal=("w2", 2), tyre=("w3", 0), spoke=("w3", 1), anodized=("w3", 2))
# w4: r = paint shell whatever Tripo says, g = paint dark whatever Tripo says, b = mud; w5: r = drop Tripo's normal picture


class G:
    def __init__(s, nt):
        s.nt, s.N, s.L = nt, nt.nodes.new, nt.links.new

    def math(s, op, a, b=None, clamp=True):
        n = s.N("ShaderNodeMath"); n.operation, n.use_clamp = op, clamp
        for i, v in enumerate((a, b)):
            if v is None: continue
            if isinstance(v, (int, float)): n.inputs[i].default_value = v
            else: s.L(v, n.inputs[i])
        return n.outputs[0]

    def mix(s, f, a, c, fl=False):
        n = s.N("ShaderNodeMix"); n.data_type = "FLOAT" if fl else "RGBA"
        for k, v in zip((0, 2, 3) if fl else (0, 6, 7), (f, a, c)):
            if isinstance(v, (int, float, tuple)): n.inputs[k].default_value = v
            else: s.L(v, n.inputs[k])
        return n.outputs[0] if fl else n.outputs[2]

    def step(s, v, lo, hi):
        n = s.N("ShaderNodeMapRange"); n.interpolation_type = "SMOOTHSTEP"
        s.L(v, n.inputs[0]); n.inputs[1].default_value, n.inputs[2].default_value = lo, hi
        return n.outputs[0]

    def attr(s, name, ch):
        k = ("a", name)
        if not hasattr(s, "_a"): s._a = {}
        if name not in s._a:
            v = s.N("ShaderNodeVertexColor"); v.layer_name = name
            sp = s.N("ShaderNodeSeparateColor"); s.L(v.outputs[0], sp.inputs[0]); s._a[name] = sp
        return s._a[name].outputs[ch]


def shared(g):
    """Noises, edge finder, hollows: the same for every paint in one material."""
    s = SC
    tc = g.N("ShaderNodeTexCoord"); geo = g.N("ShaderNodeNewGeometry")

    def noise(size, detail=5, stretch=(1, 1, 1), rough=.6):
        mp = g.N("ShaderNodeMapping"); mp.inputs["Scale"].default_value = stretch; g.L(tc.outputs["Object"], mp.inputs[0])
        n = g.N("ShaderNodeTexNoise"); n.inputs["Scale"].default_value, n.inputs["Detail"].default_value, n.inputs["Roughness"].default_value = 1 / size, detail, rough
        g.L(mp.outputs[0], n.inputs[0]); return n.outputs[0]
    bev = g.N("ShaderNodeBevel"); bev.samples = 4; bev.inputs[0].default_value = .0045 * s
    d = g.N("ShaderNodeVectorMath"); d.operation = "DOT_PRODUCT"; g.L(bev.outputs[0], d.inputs[0]); g.L(geo.outputs["Normal"], d.inputs[1])
    # outward edges only: hollows give the same angle, the ambient occlusion tells them apart
    ao = g.N("ShaderNodeAmbientOcclusion"); ao.samples = 4; ao.inputs["Distance"].default_value = .05 * s
    sep = g.N("ShaderNodeSeparateXYZ"); g.L(geo.outputs["Normal"], sep.inputs[0])
    return dict(big=noise(.35 * s, 4), mid=noise(.05 * s, 7), edge=g.step(g.math("SUBTRACT", 1, d.outputs["Value"]), .03, .16), n1=noise(.03 * s, 8, rough=.7), n2=noise(.045 * s, 10, rough=.75),
                n3=noise(.02 * s, 3, (1, .06, 1)), ns=noise(.03 * s, 5, (1, 1, .07)), cav=g.step(g.math("SUBTRACT", 1, ao.outputs["AO"]), .25, .8), up=sep.outputs[2],
                nd=noise(.12 * s, 6), nl=noise(.09 * s, 7))


def paint_nodes(g, S, name, updust=1.0, mud=None):
    """The graph of real._build for one paint. Returns colour, roughness, metal."""
    p = LIB[name]; m = g.math
    base = (*kit.lin(p["col"]), 1)
    c = g.mix(g.step(S["big"], .3, .72), base, tuple(v * .86 for v in base[:3]) + (1,))
    c = g.mix(m("MULTIPLY", g.step(S["mid"], .45, .75), .25), c, tuple(min(1, v * 1.2 + .008) for v in base[:3]) + (1,))
    r = m("ADD", p["rough"] - p.get("rv", 0) / 2, m("MULTIPLY", S["mid"], p.get("rv", 0)))
    me = float(p.get("metal", 0))
    if p.get("wear"):
        w = p["wear"]
        chip = m("MULTIPLY", S["edge"], g.step(S["n1"], .60 - .22 * w, .66 - .2 * w))
        spots = m("MULTIPLY", g.step(S["n2"], .76 - .06 * w, .775 - .06 * w), .8 if name.startswith("shell") else .3)
        scr = m("MULTIPLY", g.step(S["n3"], .75, .79), .3 * w)
        chip = m("MAXIMUM", m("MAXIMUM", chip, spots), scr)
        c = g.mix(chip, c, (*kit.lin(p.get("under", "#777777")), 1)); r = g.mix(chip, r, .45, True)
        me = g.mix(chip, me, .6 if p.get("metal") else .15, True)
    if p.get("streak"):
        side = m("SUBTRACT", 1, m("ABSOLUTE", S["up"], clamp=False))
        f = m("MULTIPLY", m("MULTIPLY", g.step(S["ns"], .5, .8), side), p["streak"] * .55 * updust)
        c = g.mix(f, c, (*kit.lin("#2A231C"), 1)); r = g.mix(f, r, .75, True)
    if p.get("dust"):
        up = m("MULTIPLY", m("MULTIPLY", g.step(S["up"], .3, 1), g.step(S["nd"], .35, .7)), updust)
        f = m("MAXIMUM", m("MULTIPLY", S["cav"], .8), up)
        if mud is not None: f = m("MAXIMUM", f, m("MULTIPLY", mud, g.step(S["nl"], .30, .62)))
        f = m("MULTIPLY", f, p["dust"])
        c = g.mix(f, c, (*kit.lin("#6E6250"), 1)); r = g.mix(f, r, .92, True); me = g.mix(f, me, 0.0, True)
    return c, r, me


def close(m, g, b, c, r, me):
    """Ends both chains in RGBA mix nodes, which is what gk.bake reads."""
    one = g.mix(0.0, c, c)
    cc = g.N("ShaderNodeCombineColor"); cc.inputs[0].default_value = 1
    for i, v in ((1, r), (2, me)):
        if isinstance(v, float): cc.inputs[i].default_value = v
        else: g.L(v, cc.inputs[i])
    orm = g.mix(0.0, cc.outputs[0], cc.outputs[0])
    g.L(one, b.inputs["Base Color"])
    s = g.N("ShaderNodeSeparateColor"); g.L(orm, s.inputs[0]); g.L(s.outputs[1], b.inputs["Roughness"]); g.L(s.outputs[2], b.inputs["Metallic"])
    m["col"], m["orm"] = one.node.name, orm.node.name


def own(name, updust=1.0, bevel=.0016):
    """One paint all over: for what Tripo never saw. Edges look rounded in the normal picture."""
    key = f"own_{name}_{updust}"
    if key in D.materials: return D.materials[key]
    m = D.materials.new(key); m.use_nodes = True; nt = m.node_tree; nt.nodes.clear(); g = G(nt)
    o, b = g.N("ShaderNodeOutputMaterial"), g.N("ShaderNodeBsdfPrincipled"); g.L(b.outputs[0], o.inputs[0])
    close(m, g, b, *paint_nodes(g, shared(g), name, updust))
    if bevel:
        bv = g.N("ShaderNodeBevel"); bv.samples = 8; bv.inputs[0].default_value = bevel; g.L(bv.outputs[0], b.inputs["Normal"])
    return m


def tripo(ob, updust=1.0, extra=(), clouds=.45, lo=.50, hi=.62, dark="graphite", normal=1.0):
    """Tripo's object: shell where its picture is light, `dark` where it is dark, `extra` paints by vertex weights."""
    old = ob.data.materials[0]
    T = {}
    for n in old.node_tree.nodes:
        if n.type == "TEX_IMAGE": T["nrm" if "norm" in n.image.name.lower() or n.image.name.lower().startswith("n") else "orm" if "orm" in n.image.name.lower() else "col"] = n.image
    m = D.materials.new("K_" + ob.name); m.use_nodes = True; nt = m.node_tree; nt.nodes.clear(); g = G(nt); M = g.math
    o, b = g.N("ShaderNodeOutputMaterial"), g.N("ShaderNodeBsdfPrincipled"); g.L(b.outputs[0], o.inputs[0])

    def tex(im, data):
        t = g.N("ShaderNodeTexImage"); t.image = im; im.colorspace_settings.name = "Non-Color" if data else "sRGB"; return t.outputs[0]
    S = shared(g)
    col = tex(T["col"], False)
    bw = g.N("ShaderNodeRGBToBW"); g.L(col, bw.inputs[0])
    lum = M("POWER", bw.outputs[0], 1 / 2.2)
    light = g.step(lum, lo, hi)
    light = M("MULTIPLY", M("MAXIMUM", light, g.attr("w4", 0)), M("SUBTRACT", 1, g.attr("w4", 1)))
    mud = g.attr("w4", 2)
    dc, dr, dm = paint_nodes(g, S, dark, updust, mud)
    for k in extra:
        layer, ch = WEIGHTS[k]; w = g.step(g.attr(layer, ch), .35, .65)
        c, r, me = paint_nodes(g, S, k, updust, mud)
        dc, dr, dm = g.mix(w, dc, c), g.mix(w, dr, r, True), g.mix(w, dm, me, True)
    sc_, sr, sm = paint_nodes(g, S, "shell", updust, mud)
    # Tripo's own clouds and streaks on the shell, as light and dark only
    f = M("DIVIDE", lum, .75, clamp=False); f = M("MINIMUM", M("MAXIMUM", f, .72, clamp=False), 1.05, clamp=False)
    f = g.mix(M("MULTIPLY", M("SUBTRACT", 1, g.attr("w4", 0)), clouds), 1.0, f, True)
    mul = g.N("ShaderNodeVectorMath"); mul.operation = "SCALE"; g.L(sc_, mul.inputs[0]); g.L(f, mul.inputs["Scale"])
    c = g.mix(light, dc, mul.outputs[0]); r = g.mix(light, dr, sr, True); me = g.mix(light, dm, sm, True)
    close(m, g, b, c, r, me)
    nm = g.N("ShaderNodeNormalMap"); g.L(tex(T["nrm"], True), nm.inputs[1])
    g.L(M("MULTIPLY", M("SUBTRACT", 1, g.attr("w5", 0)), normal), nm.inputs[0])
    bv = g.N("ShaderNodeBevel"); bv.samples = 6; bv.inputs[0].default_value = .0012; g.L(nm.outputs[0], bv.inputs["Normal"]); g.L(bv.outputs[0], b.inputs["Normal"])
    ob.data.materials[0] = m
    ensure(ob)
    return m


def ensure(ob):
    me = ob.data
    for n in ("w1", "w2", "w3", "w4", "w5"):
        if n not in me.color_attributes:
            me.color_attributes.new(n, "FLOAT_COLOR", "POINT")
            me.color_attributes[n].data.foreach_set("color", np.zeros(len(me.vertices) * 4, np.float32))


def weigh(ob, layer, ch, k):
    """k: weight 0..1 for every vertex; keeps the larger one."""
    ensure(ob); d = ob.data.color_attributes[layer].data
    a = np.empty(len(ob.data.vertices) * 4, np.float32); d.foreach_get("color", a); a = a.reshape(-1, 4)
    a[:, ch] = np.maximum(a[:, ch], np.asarray(k, np.float32)); d.foreach_set("color", a.ravel())


def as_(ob, name, k):
    layer, ch = WEIGHTS[name]; weigh(ob, layer, ch, k); weigh(ob, "w4", 1, k)

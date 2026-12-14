"""Procedural PBR material recipes for RELIEF.

Every recipe builds age into the surface: grime in crevices (cavity), wear on
edges (edge_mask), dust on upward faces (up_mask), and slow colour drift
(large noise). The values are baked per asset, so the cost here is offline.

Colours are sRGB tuples; core.Nodes converts them to linear.
"""
from core import hexc, recipe

# ---------------------------------------------------------------- wood

WOODS = {
    #            light grain        dark grain        roughness
    "oak":      ((0.42, 0.30, 0.19), (0.24, 0.15, 0.09), 0.72),
    "walnut":   ((0.30, 0.20, 0.13), (0.14, 0.09, 0.06), 0.62),
    "pine":     ((0.55, 0.40, 0.25), (0.36, 0.24, 0.13), 0.78),
    "pale":     ((0.66, 0.50, 0.33), (0.50, 0.35, 0.20), 0.80),   # chair 7: clean, new
    "grey":     ((0.36, 0.33, 0.30), (0.20, 0.18, 0.16), 0.88),   # weathered exterior
    "black":    ((0.11, 0.09, 0.08), (0.05, 0.04, 0.035), 0.55),  # painted/sooted
    "red":      ((0.30, 0.10, 0.07), (0.17, 0.05, 0.04), 0.60),   # ledger lectern stain
}


@recipe("wood")
def wood(n, kind="oak", age=1.0, ring_scale=14.0):
    light, dark, rough = WOODS[kind]
    c = n.coords()
    # stretch along Z (board length) so rings become long grain lines
    stretch = n.new("ShaderNodeVectorMath", _operation="MULTIPLY", Vector=c)
    n.inp(stretch, 1).default_value = (1.0, 1.0, 0.08)
    sc = n.out(stretch, "Vector")
    rings = n.wave(sc, ring_scale, distortion=9.0, detail=4.0, kind="RINGS", direction="Z", profile="SAW")
    fibre = n.noise(c, 1.0, detail=2.0)  # placeholder vector warp below
    fine = n.new("ShaderNodeVectorMath", _operation="MULTIPLY", Vector=c)
    n.inp(fine, 1).default_value = (60.0, 60.0, 2.0)
    fibres = n.noise(n.out(fine, "Vector"), 3.0, detail=6.0, rough=0.7)
    g = n.math("ADD", n.math("MULTIPLY", rings, 0.7), n.math("MULTIPLY", fibres, 0.45))
    base = n.ramp(g, [(0.10, light), (0.45, light), (0.80, dark), (1.0, dark)])
    # large blotches of colour drift
    drift = n.noise(c, 3.0, detail=2.0)
    base = n.mix(base, n.mix(base, (0.0, 0.0, 0.0), 0.35, "MULTIPLY"), n.mapr(drift, 0.4, 0.7, 0, 0.5 * age))
    # grime in crevices, lighter worn edges, dust on top
    cav = n.cavity(0.04)
    base = n.mix(base, (0.05, 0.035, 0.025), n.math("MULTIPLY", cav, 0.8 * age))
    edge = n.edge_mask(0.006)
    wear = n.math("MULTIPLY", edge, n.mapr(n.noise(c, 18.0), 0.35, 0.65, 0, 1))
    base = n.mix(base, n.mix(base, (1.4, 1.3, 1.2), 1.0, "MULTIPLY"), n.math("MULTIPLY", wear, 0.6 * age))
    dust = n.math("MULTIPLY", n.up_mask(), n.mapr(n.noise(c, 9.0, detail=5), 0.35, 0.8, 0, 0.45 * age))
    base = n.mix(base, (0.42, 0.40, 0.37), dust)
    r = n.math("ADD", rough, n.math("MULTIPLY", g, 0.12))
    r = n.math("ADD", r, n.math("MULTIPLY", dust, 0.15))
    r = n.math("SUBTRACT", r, n.math("MULTIPLY", wear, 0.25))   # handled edges polish
    h = n.math("ADD", n.math("MULTIPLY", g, 0.6), n.math("MULTIPLY", fibres, 0.4))
    return dict(color=base, rough=r, metal=0.0, height=h, height_scale=0.0012)


# ---------------------------------------------------------------- metals

@recipe("brass")
def brass(n, tarnish=0.6):
    c = n.coords()
    base = (0.58, 0.46, 0.27)
    tarn = n.noise(c, 22.0, detail=8.0, rough=0.65)
    t = n.mapr(tarn, 0.30, 0.70, 0.0, tarnish)
    smudge = n.mapr(n.noise(c, 45.0, detail=3.0), 0.5, 0.8, 0.0, 1.0)
    cav = n.cavity(0.02)
    col = n.mix(base, (0.20, 0.14, 0.07), t)
    col = n.mix(col, (0.14, 0.10, 0.05), n.math("MULTIPLY", smudge, 0.5 * tarnish))
    col = n.mix(col, (0.12, 0.13, 0.08), n.math("MULTIPLY", cav, 0.9))   # verdigris-black in crevices
    edge = n.edge_mask(0.003)
    col = n.mix(col, (0.92, 0.78, 0.48), n.math("MULTIPLY", edge, 0.7))  # polished by hands
    scratches = n.noise(n.out(n.new("ShaderNodeVectorMath", _operation="MULTIPLY", Vector=c,
                                    **{"Vector_001": (80.0, 2.0, 80.0)}), "Vector"), 2.0, detail=3.0)
    r = n.math("ADD", 0.30, n.math("MULTIPLY", t, 0.40))
    r = n.math("ADD", r, n.math("MULTIPLY", smudge, 0.15))
    r = n.math("ADD", r, n.math("MULTIPLY", scratches, 0.1))
    metal = n.math("SUBTRACT", 1.0, n.math("MULTIPLY", cav, 0.6))
    return dict(color=col, rough=r, metal=metal, height=n.math("MULTIPLY", tarn, 0.3), height_scale=0.0004)


@recipe("iron")
def iron(n, rust=0.5, paint=None):
    """Blackened wrought iron, rust blooming in crevices. paint: sRGB tuple
    for painted iron (stove enamel)."""
    c = n.coords()
    dark = paint or (0.07, 0.07, 0.075)
    pits = n.noise(c, 60.0, detail=8.0, rough=0.7)
    blooms = n.noise(c, 10.0, detail=4.0)
    cav = n.cavity(0.03)
    rmask = n.math("ADD", n.mapr(blooms, 0.55, 0.75, 0, rust), n.math("MULTIPLY", cav, rust))
    rmask = n.math("MINIMUM", rmask, 1.0)
    rust_col = n.ramp(pits, [(0.3, (0.30, 0.13, 0.05)), (0.7, (0.16, 0.07, 0.03))])
    col = n.mix(dark, rust_col, rmask)
    edge = n.edge_mask(0.003)
    col = n.mix(col, (0.36, 0.35, 0.34), n.math("MULTIPLY", edge, 0.55))
    metal = n.math("SUBTRACT", 0.85 if paint is None else 0.0, n.math("MULTIPLY", rmask, 0.85))
    metal = n.math("MAXIMUM", metal, n.math("MULTIPLY", edge, 0.9))
    r = n.math("ADD", 0.55, n.math("MULTIPLY", rmask, 0.35))
    r = n.math("SUBTRACT", r, n.math("MULTIPLY", edge, 0.25))
    h = n.math("ADD", n.math("MULTIPLY", pits, 0.4), n.math("MULTIPLY", rmask, 0.6))
    return dict(color=col, rough=r, metal=metal, height=h, height_scale=0.0008)


@recipe("pewter")
def pewter(n):
    c = n.coords()
    d = n.noise(c, 24.0, detail=5.0)
    col = n.mix((0.55, 0.55, 0.53), (0.30, 0.30, 0.29), n.mapr(d, 0.3, 0.7, 0, 1))
    col = n.mix(col, (0.12, 0.12, 0.11), n.math("MULTIPLY", n.cavity(0.02), 0.8))
    return dict(color=col, rough=n.math("ADD", 0.35, n.math("MULTIPLY", d, 0.25)), metal=1.0,
                height=d, height_scale=0.0003)


# ---------------------------------------------------------------- fabrics, organics

@recipe("wool")
def wool(n, color=(0.12, 0.13, 0.16), age=1.0):
    c = n.coords()
    weave_v = n.new("ShaderNodeVectorMath", _operation="SCALE", Vector=c, Scale=420.0)
    w1 = n.wave(n.out(weave_v, "Vector"), 1.0, 0.5, detail=0, kind="BANDS", direction="X")
    w2 = n.wave(n.out(weave_v, "Vector"), 1.0, 0.5, detail=0, kind="BANDS", direction="Z")
    weave = n.math("MULTIPLY", w1, w2)
    fuzz = n.noise(c, 90.0, detail=8.0, rough=0.8)
    blot = n.noise(c, 6.0, detail=3.0)
    col = n.mix(color, n.mix(color, (0.0, 0.0, 0.0), 0.4, "MULTIPLY"), n.mapr(blot, 0.3, 0.8, 0, 0.6))
    col = n.mix(col, n.mix(col, (1.25, 1.25, 1.25), 1.0, "MULTIPLY"), n.math("MULTIPLY", fuzz, 0.5))
    # salt/dust bloom low on hems and on top
    col = n.mix(col, (0.36, 0.35, 0.33), n.math("MULTIPLY", n.up_mask(0.5, 0.95),
                                               n.mapr(n.noise(c, 7.0), 0.45, 0.8, 0, 0.5 * age)))
    col = n.mix(col, (0.03, 0.03, 0.035), n.math("MULTIPLY", n.cavity(0.05), 0.7))
    h = n.math("ADD", n.math("MULTIPLY", weave, 0.5), n.math("MULTIPLY", fuzz, 0.5))
    return dict(color=col, rough=0.95, metal=0.0, height=h, height_scale=0.0006)


@recipe("linen")
def linen(n, color=(0.78, 0.75, 0.68), stain=0.6, stripes=False):
    c = n.coords()
    weave_v = n.new("ShaderNodeVectorMath", _operation="SCALE", Vector=c, Scale=300.0)
    w1 = n.wave(n.out(weave_v, "Vector"), 1.0, 1.5, detail=1, kind="BANDS", direction="X")
    w2 = n.wave(n.out(weave_v, "Vector"), 1.0, 1.5, detail=1, kind="BANDS", direction="Y")
    weave = n.math("MULTIPLY", w1, w2)
    col = color
    if stripes:  # mattress ticking
        st = n.wave(c, 7.0, 0.0, detail=0, kind="BANDS", direction="X", profile="SIN")
        col = n.mix(col, (0.42, 0.42, 0.42), n.mapr(st, 0.88, 0.92, 0, 0.45))
    stains = n.noise(c, 4.0, detail=6.0, rough=0.6)
    col = n.mix(col, (0.48, 0.40, 0.28), n.mapr(stains, 0.55, 0.72, 0, stain))
    col = n.mix(col, (0.10, 0.09, 0.08), n.math("MULTIPLY", n.cavity(0.05), 0.6))
    return dict(color=col, rough=0.9, metal=0.0, height=weave, height_scale=0.0004)


@recipe("leather")
def leather(n, color=(0.30, 0.10, 0.08)):
    c = n.coords()
    cells = n.voronoi(c, 160.0)
    grain = n.noise(c, 40.0, detail=6.0)
    col = n.mix(color, n.mix(color, (0.0, 0.0, 0.0), 0.5, "MULTIPLY"),
                n.mapr(n.noise(c, 3.0), 0.35, 0.75, 0, 0.7))
    edge = n.edge_mask(0.004)
    col = n.mix(col, (0.45, 0.32, 0.22), n.math("MULTIPLY", edge, 0.6))   # scuffed corners
    col = n.mix(col, (0.04, 0.03, 0.03), n.math("MULTIPLY", n.cavity(0.02), 0.6))
    r = n.math("ADD", 0.45, n.math("MULTIPLY", grain, 0.25))
    return dict(color=col, rough=r, metal=0.0, height=n.math("ADD", cells, n.math("MULTIPLY", grain, 0.3)),
                height_scale=0.0003)


@recipe("paper")
def paper(n, color=(0.84, 0.80, 0.68), age=1.0):
    c = n.coords()
    fib = n.noise(c, 120.0, detail=6.0)
    foxing = n.voronoi(c, 9.0, out="Distance")
    col = n.mix(color, (0.62, 0.50, 0.32), n.mapr(foxing, 0.08, 0.0, 0, 0.6 * age))
    col = n.mix(col, (0.55, 0.45, 0.30), n.math("MULTIPLY", n.edge_mask(0.004), 0.7 * age))
    col = n.mix(col, n.mix(col, (0.92, 0.92, 0.92), 1.0, "MULTIPLY"), n.math("MULTIPLY", fib, 0.4))
    return dict(color=col, rough=0.92, metal=0.0, height=fib, height_scale=0.0002)


@recipe("rope")
def rope(n, color=(0.55, 0.47, 0.33)):
    c = n.coords()
    tw = n.new("ShaderNodeVectorMath", _operation="MULTIPLY", Vector=c)
    n.inp(tw, 1).default_value = (1.0, 1.0, 1.0)
    twist = n.wave(n.out(tw, "Vector"), 60.0, 2.0, detail=2.0, kind="BANDS", direction="DIAGONAL")
    fib = n.noise(c, 200.0, detail=4.0)
    col = n.mix(color, n.mix(color, (0.0, 0.0, 0.0), 0.45, "MULTIPLY"), n.mapr(twist, 0.6, 1.0, 0, 1))
    col = n.mix(col, (0.10, 0.08, 0.06), n.mapr(n.noise(c, 4.0), 0.5, 0.75, 0, 0.5))  # handled grime
    return dict(color=col, rough=0.95, metal=0.0, height=n.math("ADD", twist, n.math("MULTIPLY", fib, 0.3)),
                height_scale=0.0015)


@recipe("wax")
def wax(n, color=(0.86, 0.80, 0.62)):
    c = n.coords()
    d = n.noise(c, 8.0, detail=4.0)
    col = n.mix(color, (0.55, 0.45, 0.30), n.math("MULTIPLY", n.cavity(0.02), 0.6))
    return dict(color=col, rough=n.math("ADD", 0.35, n.math("MULTIPLY", d, 0.2)), metal=0.0,
                height=d, height_scale=0.0005)


@recipe("skin")
def skin(n, color=(0.62, 0.50, 0.44), pallor=0.3):
    """Weathered, cold-reddened skin. Pallor desaturates toward grey."""
    c = n.coords()
    pores = n.voronoi(c, 420.0)
    mottle = n.noise(c, 18.0, detail=5.0)
    veins = n.noise(c, 6.0, detail=6.0, distortion=2.0)
    base = n.mix(color, (0.55, 0.53, 0.52), pallor)
    col = n.mix(base, (0.60, 0.30, 0.28), n.mapr(mottle, 0.55, 0.8, 0, 0.35))   # blotchy redness
    col = n.mix(col, (0.38, 0.40, 0.48), n.mapr(veins, 0.62, 0.70, 0, 0.18))     # faint veins
    col = n.mix(col, (0.20, 0.13, 0.11), n.math("MULTIPLY", n.cavity(0.012), 0.7))
    r = n.math("ADD", 0.48, n.math("MULTIPLY", mottle, 0.15))
    h = n.math("ADD", n.math("MULTIPLY", pores, 0.5), n.math("MULTIPLY", mottle, 0.3))
    return dict(color=col, rough=r, metal=0.0, height=h, height_scale=0.00025)


@recipe("hair")
def hair(n, color=(0.55, 0.53, 0.50)):
    c = n.coords()
    s = n.new("ShaderNodeVectorMath", _operation="MULTIPLY", Vector=c)
    n.inp(s, 1).default_value = (300.0, 300.0, 6.0)
    strands = n.noise(n.out(s, "Vector"), 2.0, detail=3.0)
    col = n.mix(color, n.mix(color, (0, 0, 0), 0.5, "MULTIPLY"), strands)
    return dict(color=col, rough=0.55, metal=0.0, height=strands, height_scale=0.0008)


# ---------------------------------------------------------------- architecture

@recipe("plaster")
def plaster(n, color=(0.62, 0.58, 0.50), damp=0.6):
    c = n.coords()
    lumps = n.noise(c, 6.0, detail=8.0, rough=0.65)
    cracks = n.voronoi(c, 2.5, feature="DISTANCE_TO_EDGE")
    crack = n.mapr(cracks, 0.012, 0.0, 0, 1)
    crack = n.math("MULTIPLY", crack, n.mapr(n.noise(c, 1.5), 0.55, 0.65, 0, 1))
    # damp streaks running down from the ceiling and rising from the floor
    sv = n.new("ShaderNodeVectorMath", _operation="MULTIPLY", Vector=c)
    n.inp(sv, 1).default_value = (4.0, 4.0, 0.25)
    streak = n.noise(n.out(sv, "Vector"), 2.0, detail=4.0)
    col = n.mix(color, n.mix(color, (0.7, 0.66, 0.58), 1.0, "MULTIPLY"), n.mapr(lumps, 0.4, 0.7, 0, 1))
    col = n.mix(col, (0.30, 0.27, 0.20), n.mapr(streak, 0.55, 0.75, 0, damp))
    col = n.mix(col, (0.12, 0.10, 0.08), crack)
    col = n.mix(col, (0.10, 0.09, 0.07), n.math("MULTIPLY", n.cavity(0.15), 0.6))
    h = n.math("SUBTRACT", n.math("MULTIPLY", lumps, 0.7), n.math("MULTIPLY", crack, 0.6))
    return dict(color=col, rough=0.92, metal=0.0, height=h, height_scale=0.004)


@recipe("stone")
def stone(n, color=(0.24, 0.24, 0.23), wet=0.4):
    c = n.coords()
    v = n.voronoi(c, 3.5, feature="DISTANCE_TO_EDGE")
    mortar = n.mapr(v, 0.04, 0.0, 0, 1)
    rough_s = n.noise(c, 12.0, detail=8.0, rough=0.7)
    tone = n.voronoi(c, 3.5, out="Color")
    tone_g = n.gray(tone)
    col = n.mix(color, n.mix(color, (0.0, 0.0, 0.0), 0.0), 0.0)
    col = n.mix(col, n.mix(col, (0.55, 0.55, 0.55), 1.0, "MULTIPLY"), n.mapr(tone_g, 0.0, 1.0, 0.0, 0.6))
    col = n.mix(col, n.mix(col, (0.6, 0.6, 0.6), 1.0, "MULTIPLY"), n.mapr(rough_s, 0.3, 0.7, 0, 1))
    col = n.mix(col, (0.05, 0.05, 0.05), mortar)
    wetm = n.mapr(n.noise(c, 1.2), 0.5, 0.7, 0, wet)
    col = n.mix(col, n.mix(col, (0.5, 0.5, 0.5), 1.0, "MULTIPLY"), wetm)
    r = n.math("SUBTRACT", 0.85, n.math("MULTIPLY", wetm, 0.55))
    h = n.math("SUBTRACT", n.math("MULTIPLY", rough_s, 0.5), mortar)
    return dict(color=col, rough=r, metal=0.0, height=h, height_scale=0.01)


@recipe("ash")
def ash(n):
    c = n.coords()
    d = n.noise(c, 30.0, detail=8.0)
    col = n.ramp(d, [(0.3, (0.08, 0.08, 0.08)), (0.6, (0.32, 0.31, 0.30)), (0.8, (0.55, 0.54, 0.52))])
    return dict(color=col, rough=0.98, metal=0.0, height=d, height_scale=0.004)


@recipe("ceramic")
def ceramic(n, color=(0.72, 0.70, 0.62)):
    c = n.coords()
    craz = n.voronoi(c, 40.0, feature="DISTANCE_TO_EDGE")
    col = n.mix(color, (0.35, 0.30, 0.22), n.mapr(craz, 0.02, 0.0, 0, 0.5))
    col = n.mix(col, (0.15, 0.12, 0.10), n.math("MULTIPLY", n.cavity(0.02), 0.6))
    return dict(color=col, rough=0.2, metal=0.0, height=n.mapr(craz, 0.02, 0, 0, 1), height_scale=0.0002)


@recipe("tar")
def tar(n):
    """The dark oil: wet, near black, faint red depth."""
    c = n.coords()
    d = n.noise(c, 3.0, detail=3.0)
    col = n.mix((0.012, 0.010, 0.010), (0.06, 0.012, 0.008), d)
    return dict(color=col, rough=0.08, metal=0.0)


# ---------------------------------------------------------------- live (not baked)

@recipe("glass")
def glass(n, tint=(0.80, 0.84, 0.80), alpha=0.22, grime=0.0):
    return dict(color=tint, rough=0.08, metal=0.0, alpha=alpha, bake=False)


@recipe("flame")
def flame(n, color="#FFD9A0", strength=6.0):
    col = hexc(color)
    return dict(color=col, rough=1.0, metal=0.0, emit=col, emit_strength=strength, bake=False)


@recipe("emissive")
def emissive(n, color="#C8C0A0", strength=1.0):
    col = hexc(color)
    return dict(color=col, rough=0.6, metal=0.0, emit=col, emit_strength=strength, bake=False)


@recipe("flat")
def flat(n, color=(0.5, 0.5, 0.5), rough=0.7, metal=0.0):
    return dict(color=color, rough=rough, metal=metal, bake=False)

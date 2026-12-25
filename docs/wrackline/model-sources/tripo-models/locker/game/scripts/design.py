"""The approved Locker, built from its own script. Only the pieces that differ are kept: one corner, one wheel, one rocket box, one tube.
The rest are mirrored or moved copies, so each gets more of the paint sheet."""
import math, numpy as np, bpy, kit, real as R, style_c_locker as K
from mathutils import Matrix, Vector
_part, _corner0 = kit.part, K._corner
def _corner(sx, sy):
    keep = sx > 0 and sy < 0
    def part(n, *a, **k):
        if n == "fold": n = "fold" if keep else "drop"
        elif n.startswith("wheel"): n = "wheel" if keep else "drop"
        return _part(n, *a, **k)
    rod0 = K.rod
    def rod(p1, p2, r, m, *a, **k):
        p1, p2 = Vector(p1), Vector(p2)
        if m == "chrome": p1 = p1 - Vector((0, 0, .050))                       # damper rod reaches down into its tube, so it can slide
        if r == .011: p1 = p1 - (p2 - p1)                                       # hose gland reaches into the hull, so it stays closed when the arm moves
        return rod0(p1, p2, r, m, *a, **k)
    K.part, K.rod = part, rod; n0 = {q: len(kit.S.parts[q]["objs"]) if q in kit.S.parts else 0 for q in ("fold", "drop")}
    try: _corner0(sx, sy)
    finally: K.part, K.rod = _part, rod0
    # the damper's rod and upper end hang on the hull, its tube and spring on the arm
    P = kit.S.parts["fold" if keep else "drop"]["objs"]
    for o in P[:]:
        v = np.array([x.co for x in o.data.vertices]); lo, hi = v.min(0), v.max(0); c = (lo + hi) / 2
        if abs(abs(c[0]) - .341) < .012 and abs(abs(c[1]) - .392) < .012 and lo[2] > .19 and (o.data.materials[0].name == "chrome" or lo[2] > .315): P.remove(o); kit.S.parts["case"]["objs"].append(o)
K._corner = _corner
def tube_centre(i):
    """Middle of tube i (0 to 8) on the front of the box, after the box was raised by LIFT."""
    a, b = [(a, b) for a in (-1, 0, 1) for b in (-1, 0, 1)][i]
    return K._P(K.PX + a * .1535, .396, .004 + b * .1470) + Vector((0, 0, K.LIFT))
TUBES = [Matrix.Translation(tube_centre(i) - tube_centre(4)) for i in range(9)]
def drop(names):
    for n in names:
        p = kit.S.parts.get(n)
        if not p: continue
        for o in list(p["objs"]): bpy.data.objects.remove(o)
        p["objs"].clear()
def lift_faces():
    """Faces of the approved shape that lie in one plane fight in a game: these move 2 mm apart."""
    box0, prism0 = K.box, K.prism
    def box(size, loc, m, *a, **k):
        if kit.S.current == "core":
            w, d, h = size
            if m == "gunmetal" and w == .214: size = (.1885, d, h)                                   # bezel: butt joints at the corners
            if m == "graphite" and h == .015: loc = (loc[0], loc[1] + .0022, loc[2])                  # bars and brackets in front of the frame
        return box0(size, loc, m, *a, **k)
    def prism(pts, w, m, axis="x", at=0.0, **k):
        if axis == "y" and w == .014: pts = [(x * (1.0066 if abs(abs(x) - .343) < 1e-6 else 1), z) for x, z in pts]
        return prism0(pts, w, m, axis=axis, at=at, **k)
    K.box, K.prism = box, prism
    rod0 = kit.rod
    # the nine bores broke through the lower edge of the muzzle block by half a millimetre: a little narrower, still hidden behind the tube
    kit.rod = lambda p1, p2, r, m, *a, **k: rod0(p1, p2, .0625 if r == .0655 else r, m, *a, **k)
def build():
    K.stencil = lambda *a, **k: None
    lift_faces()
    K.locker()
    drop(["drop", "pod_R"])
    P = kit.S.parts["pod_L"]["objs"]; n = 0
    for o in list(P):
        v = np.array([x.co for x in o.data.vertices]); which = None
        for i in range(9):
            q = v - np.array(tube_centre(i)); f = q @ np.array(K.F); r = np.linalg.norm(q - f[:, None] * np.array(K.F), axis=1)
            if r.max() < .0715 and f.min() > -.21: which = i
        if which is None: continue
        if which == 4: o["rep"] = "tube"; n += 1
        else: P.remove(o); bpy.data.objects.remove(o)
    print("X objects in one tube", n)
    # everything on the turning mount is one piece in the game
    T = kit.S.parts["turret"]["objs"]
    for k in ("race", "sensor", "lamp"): T += kit.S.parts[k]["objs"]; kit.S.parts[k]["objs"].clear()
GL = {"core_glass": 1.0, "lamp": 1 / 5.0}
NEED = ("case", "fold", "wheel", "turret", "core", "pod_L")

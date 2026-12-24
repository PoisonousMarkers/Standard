"""The twelve kinds of containers, and three kinds of rounds, as game models: assets/models/props/<kind>.glb.

  python tools/containers/build.py OUT_FOLDER [kind ...]     (a Python with bpy 5, numpy, scipy and Pillow)

Shapes are built from bevelled pieces in game axes (metres, +Y up, the front is -Z), and must agree with
assets/data/containers.json: where a lid turns, where a hand holds it and what space inside stays free. Each part that
moves is a mesh of its own, named like its "node" there, and drawn shut. "seal" or "seal_on_<part>" is the pale tag of
one that nobody has opened, "lamp" the light of the sealed case. All parts share one baked picture of 1024 (the cargo
box: 2048, rounds: 512) in colour, roughness and relief. paint.py makes the worn paint; here is what differs from kind to kind.
"""
import io, json, math, os, struct, sys
import bpy, bmesh
import numpy as np
from mathutils import Matrix, Vector
from PIL import Image, ImageDraw, ImageFont

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import paint as PT

FONT = os.path.join(HERE, '../../assets/fonts/Barlow-SemiBold.ttf')
# What a piece is made of: the numbers of paint.py's table, and wood with its grain along x, y or z.
SKIN, INNER, STEEL, RUBBER, BOLT, PALE, COPPER, BLACK, GLASS, ACCENT, IRON = 0, 1, 2, 3, 4, 5, 6, 8, 9, 10, 12
WX, WY, WZ, STRAW, MARK = 17, 18, 19, 20, 21


class Kit:
    """Pieces, each on one node."""

    def __init__(self):
        self.pieces, self.node = [], 'body'

    def add(self, bm, cls, smooth=38):
        bmesh.ops.recalc_face_normals(bm, faces=bm.faces)
        if bm.calc_volume(signed=True) < 0:
            bmesh.ops.reverse_faces(bm, faces=bm.faces)
        self.pieces.append((bm, cls, smooth, self.node))
        return bm

    def box(self, x0, x1, y0, y1, z0, z1, cls=SKIN, b=.004, seg=1):
        lo, hi = np.array([min(x0, x1), min(y0, y1), min(z0, z1)], float), np.array([max(x0, x1), max(y0, y1), max(z0, z1)], float)
        bm = bmesh.new()
        bmesh.ops.create_cube(bm, size=1)
        for v in bm.verts:
            v.co = Vector((lo + hi) / 2 + (hi - lo) * np.array(v.co))
        b = min(b, (hi - lo).min() * .45)
        if b > 0:
            bmesh.ops.bevel(bm, geom=list(bm.edges), offset=b, segments=seg, profile=.5, affect='EDGES')
        return self.add(bm, cls)

    def cyl(self, a, b, r, cls=IRON, n=14, r2=None, bev=0.):
        a, b = Vector(a), Vector(b)
        bm = bmesh.new()
        bmesh.ops.create_cone(bm, cap_ends=True, segments=n, radius1=r, radius2=r if r2 is None else r2, depth=(b - a).length)
        if bev:
            bmesh.ops.bevel(bm, geom=[e for e in bm.edges if any(len(f.verts) > 4 for f in e.link_faces)], offset=bev, segments=1, affect='EDGES')
        bm.transform(Matrix.Translation((a + b) / 2) @ (b - a).to_track_quat('Z', 'Y').to_matrix().to_4x4())
        return self.add(bm, cls)

    def pipe(self, points, r, cls=IRON, n=8):
        """A bent bar: one closed tube along the points."""
        P = [Vector(p) for p in points]
        bm, rings, up = bmesh.new(), [], None
        for i, p in enumerate(P):
            d = ((P[min(i + 1, len(P) - 1)] - p).normalized() + (p - P[max(i - 1, 0)]).normalized()).normalized()
            up = (up - d * up.dot(d)).normalized() if up is not None else d.orthogonal().normalized()
            side = d.cross(up)
            rings.append([bm.verts.new(p + r * (math.cos(t) * up + math.sin(t) * side)) for t in np.linspace(0, math.tau, n, endpoint=False)])
        for a, b in zip(rings, rings[1:]):
            for i in range(n):
                bm.faces.new((a[i], a[(i + 1) % n], b[(i + 1) % n], b[i]))
        bm.faces.new(rings[0][::-1]), bm.faces.new(rings[-1])
        return self.add(bm, cls, 60)

    def lathe(self, profile, cls=SKIN, n=36, at=(0, 0), smooth=50):
        """A closed outline of (radius, height) turned about the upright axis."""
        bm, rings = bmesh.new(), []
        for t in np.linspace(0, math.tau, n, endpoint=False):
            rings.append([bm.verts.new((at[0] + r * math.sin(t), y, at[1] + r * math.cos(t))) for r, y in profile])
        for i in range(n):
            a, b = rings[i], rings[(i + 1) % n]
            for k in range(len(profile)):
                m = (k + 1) % len(profile)
                bm.faces.new((a[k], b[k], b[m], a[m]))
        bmesh.ops.remove_doubles(bm, verts=bm.verts, dist=1e-6)
        return self.add(bm, cls, smooth)

    def bolt(self, x, y, z, n=(0, 0, -1), r=.008, cls=BOLT):
        p, n = Vector((x, y, z)), Vector(n)
        self.cyl(p - n * .003, p + n * r * .9, r, cls, 6, r2=r * .8)

    def shell(self, x, y, z, t, cls=SKIN, inner=None, open_='top', b=.004):
        """Panels of a hollow box; the side in open_ is left out."""
        inner = cls if inner is None else inner
        (x0, x1), (y0, y1), (z0, z1) = x, y, z
        self.box(x0, x1, y0, y0 + t, z0, z1, cls, b)
        if open_ != 'top':
            self.box(x0, x1, y1 - t, y1, z0, z1, cls, b)
        top = y1 if open_ == 'top' else y1 - t
        for s0, s1 in ((x0, x0 + t), (x1 - t, x1)):
            self.box(s0, s1, y0 + t, top, z0, z1, cls, b)
        self.box(x0 + t, x1 - t, y0 + t, top, z1 - t, z1, cls, b)
        if open_ != 'front':
            self.box(x0 + t, x1 - t, y0 + t, top, z0, z0 + t, cls, b)

    def louvres(self, x0, x1, y0, n, step=.026, z=0., cls=SKIN, dark=BLACK):
        """Pressed slits: a dark one under each small hood."""
        for i in range(n):
            y = y0 + i * step
            self.box(x0, x1, y, y + .007, z - .0012, z + .004, dark, 0)
            bm = self.box(x0 - .003, x1 + .003, y + .006, y + .016, z - .009, z + .004, cls, .002)
            for v in bm.verts:  # its upper edge lies against the sheet
                if v.co.y > y + .012 and v.co.z < z - .004:
                    v.co.z = z - .001

    def handle(self, x, y, z, half, off, along='x', r=.008, cls=STEEL):
        """A bent bar from the sheet at z out to off and back."""
        a = [(-half, 0), (-half * .97, .7), (-half * .82, 1), (half * .82, 1), (half * .97, .7), (half, 0)]
        self.pipe([(x + (u if along == 'x' else 0), y + (u if along == 'y' else 0), z - v * off) for u, v in a], r, cls)
        for u in (-half, half):
            dx, dy = (u, 0) if along == 'x' else (0, u)
            self.box(x + dx - .014, x + dx + .014, y + dy - .014, y + dy + .014, z - .004, z + .002, cls, .002)

    def tag(self, x, y, z, on=None):
        """The pale tag at the front, on its wire."""
        keep, self.node = self.node, 'seal' + (f'_on_{on}' if on else '')
        self.box(x - .022, x + .022, y - .035, y + .035, z - .0035, z, PALE, .0008)
        for i, half in enumerate((.014, .009, .014, .011)):                            # a few lines of print
            self.box(x - half, x + half, y + .010 - i * .009, y + .0125 - i * .009, z - .0040, z - .0030, BLACK, 0)
        self.pipe([(x, y + .028, z - .001), (x - .004, y + .05, z - .006), (x + .003, y + .075, z - .005), (x, y + .092, z + .002)], .0016, IRON, 5)
        self.node = keep


# --- The twelve -------------------------------------------------------------------------------

def sealed_case(k):
    k.shell((-.585, .585), (.03, .42), (-.345, .345), .035, SKIN, b=.010)
    for s in (-1, 1):
        k.box(s * .60, s * .46, 0, .06, -.33, .33, RUBBER, .010)                       # skids
        for z0, z1 in ((-.36, -.27), (.27, .36)):                                      # corner posts
            k.box(s * .60, s * .50, .02, .405, z0, z1, SKIN, .016, 2)
        for y in (.13, .30):
            k.box(s * .598, s * .575, y, y + .035, -.25, .25, SKIN, .006)
        k.pipe([(s * .588, .235, z) if e else (s * .625, .235, z) for z, e in ((-.13, 1), (-.12, 0), (.12, 0), (.13, 1))], .010, RUBBER)
        for z in (-.13, .13):
            k.box(s * .598, s * .58, .21, .26, z - .02, z + .02, IRON, .003)
    for x in (-.12, .24):                                                        # ribs of the front
        k.box(x - .018, x + .018, .06, .40, -.358, -.34, SKIN, .006)
    k.box(-.075, .075, .235, .325, -.360, -.34, IRON, .005)                            # round the lamp
    k.box(-.585, .585, .400, .4185, -.352, -.338, RUBBER, .003)
    for x in (-.36, .36):                                                              # what the latches turn on
        for d in (-.034, .034):
            k.box(x + d - .006, x + d + .006, .375, .417, -.372, -.345, IRON, .002)
        k.box(x - .045, x + .045, .33, .395, -.352, -.343, IRON, .003)
        k.bolt(x - .03, .345, -.352), k.bolt(x + .03, .345, -.352)
    for x in (-.40, 0, .40):
        k.box(x - .06, x + .06, .36, .417, .340, .356, IRON, .003)
    k.box(-.54, .54, .062, .10, -.30, .30, BLACK, .008)                                # foam bed
    k.node = 'lid'
    k.shell((-.585, .585), (.42, .60), (-.345, .345), .030, SKIN, b=.010)
    k.pieces[-5][0].free(); del k.pieces[-5]                                           # it has no floor, but a top
    k.box(-.585, .585, .572, .602, -.345, .345, SKIN, .012, 2)
    for x in (-.42, -.14, .14, .42):
        k.box(x - .05, x + .05, .598, .618, -.27, .27, SKIN, .007)
    for s in (-1, 1):
        for z0, z1 in ((-.36, -.27), (.27, .36)):
            k.box(s * .60, s * .50, .425, .618, z0, z1, SKIN, .016, 2)
        k.box(s * .36 - .06, s * .36 + .06, .425, .462, -.374, -.34, IRON, .005)      # lips for the hands
    k.box(-.545, .545, .420, .430, -.314, -.306, RUBBER, .002)
    k.box(-.545, .545, .545, .571, -.31, .31, BLACK, .006)
    for x in (-.40, 0, .40):
        k.cyl((x - .06, .42, .348), (x + .06, .42, .348), .010, STEEL, 10)
    for name, x in (('latch_L', .36), ('latch_R', -.36)):
        k.node = name
        k.cyl((x - .028, .40, -.362), (x + .028, .40, -.362), .008, STEEL, 10)
        k.box(x - .026, x + .026, .392, .478, -.386, -.376, STEEL, .003)
        k.box(x - .026, x + .026, .466, .482, -.392, -.374, STEEL, .003)
    k.tag(.12, .345, -.362)
    k.node = 'lamp'
    k.box(-.035, .035, .272, .288, -.3655, -.358, MARK, .002)


def wood_crate(k):
    y0, y1 = .06, .68
    n, gap = 4, .009
    h = (y1 - y0 - gap * (n - 1)) / n
    for i in range(n):
        a = y0 + i * (h + gap)
        for s in (-1, 1):
            k.box(-.525, .525, a, a + h, s * .335, s * .315, WX, .003)
            k.box(s * .548, s * .527, a, a + h, -.335, .335, WZ, .003)
    for s in (-1, 1):
        for x in (-.485, .485):
            k.box(x - .045, x + .045, y0 - .004, y1 - .002, s * .358, s * .336, WY, .004)
            for i in range(n):
                for d in (-.018, .020):
                    k.cyl((x + d, y0 + i * (h + gap) + h * .5 + d, s * .3575), (x + d, y0 + i * (h + gap) + h * .5 + d, s * .3592), .0045, IRON, 7)
        for x in (-.50, .50):                                                          # posts inside
            k.box(x - .022, x + .022, .07, .66, s * .313, s * .270, WY, .004)
        k.box(s * .549, s * .562, .43, .50, -.16, .16, WZ, .004)
        k.pipe([(s * .556, .465, -.10), (s * .585, .42, -.085), (s * .592, .375, -.03), (s * .592, .375, .03), (s * .585, .42, .085), (s * .556, .465, .10)], .011, STRAW)
    for z in (-.27, 0, .27):
        k.box(-.53, .53, 0, .045, z - .045, z + .045, WX, .004)
    for i in range(5):
        k.box(-.525 + i * .2115, -.525 + i * .2115 + .204, .045, .06, -.33, .33, WZ, .002)
    k.box(-.500, .500, .06, .125, -.310, .310, STRAW, .012)
    rng = np.random.default_rng(5)
    for i in range(70):                                                                # wood wool on it
        x, z, a, l = rng.uniform(-.46, .46), rng.uniform(-.27, .27), rng.uniform(0, 6.3), rng.uniform(.03, .08)
        k.pipe([(x - l * math.cos(a), .122, z - l * math.sin(a)), (x + .01, .134 + rng.uniform(0, .012), z), (x + l * math.cos(a + .5), .122, z + l * math.sin(a + .5))], .0028, STRAW, 4)
    k.node = 'lid'
    for i in range(5):
        z = -.358 + i * .1448
        k.box(-.55, .55, .681, .701, z, z + .1378, WX, .003)
    for x in (-.40, .40):
        k.box(x - .045, x + .045, .701, .72, -.352, .352, WZ, .004)
        for i in range(5):
            for d in (-.02, .02):
                k.cyl((x + d, .7198, -.29 + i * .1448 + d), (x + d, .7212, -.29 + i * .1448 + d), .0045, IRON, 7)
    k.box(-.30, .30, .663, .681, -.300, -.262, WX, .003)
    k.tag(.12, .59, -.3355)


def stores_box(k):
    k.shell((-.64, .64), (.05, .62), (-.32, .32), .022, SKIN, b=.006)
    k.box(-.655, .655, .575, .612, -.333, -.318, SKIN, .005)
    k.box(-.655, .655, .575, .612, .318, .331, SKIN, .005)
    for s in (-1, 1):
        k.box(s * .655, s * .638, .575, .612, -.333, .331, SKIN, .005)
        k.box(s * .60, s * .50, 0, .052, -.31, .31, IRON, .006)
        for y in (.16, .33, .47):                                                      # pressed beads
            k.box(-.60, .60, y, y + .030, s * .328, s * .315, SKIN, .009, 2)
        k.box(s * .652, s * .638, .30, .46, -.13, .13, IRON, .004)
        k.pipe([(s * .652, .43, -.10), (s * .672, .425, -.095), (s * .690, .37, -.075), (s * .690, .37, .075), (s * .672, .425, .095), (s * .652, .43, .10)], .009, STEEL)
        for x in (-.63, .63):
            k.box(x - .022, x + .022, .05, .575, s * .332, s * .31, SKIN, .006)
    k.box(-.05, .05, .50, .575, -.340, -.325, IRON, .003)
    k.pipe([(-.018, .53, -.338), (-.018, .53, -.362), (.018, .53, -.362), (.018, .53, -.338)], .005, STEEL)
    k.box(-.60, .60, .072, .09, -.28, .28, WX, .004)
    k.node = 'lid'
    k.box(-.665, .665, .622, .662, -.345, -.325, SKIN, .006)
    k.box(-.665, .665, .622, .662, .322, .335, SKIN, .006)
    for s in (-1, 1):
        k.box(s * .665, s * .647, .622, .662, -.325, .322, SKIN, .006)
    pts = [(-.340, .655), (-.300, .712), (-.22, .728), (.22, .728), (.300, .712), (.333, .655)]
    bm = bmesh.new()                                                                   # the domed top
    rings = [[bm.verts.new((x, y - d, z * (1 - d * 1.5))) for z, y in pts for d in (0,)] + [bm.verts.new((x * .985, y - .018, z * .955)) for z, y in pts[::-1]] for x in (-.66, .66)]
    for i in range(len(rings[0])):
        m = (i + 1) % len(rings[0])
        bm.faces.new((rings[0][i], rings[0][m], rings[1][m], rings[1][i]))
    bm.faces.new(rings[0]), bm.faces.new(rings[1][::-1])
    k.add(bm, SKIN, 30)
    for s in (-1, 1):
        bm = bmesh.new()
        a = [bm.verts.new((s * .6605, y, z)) for z, y in pts]
        b = [bm.verts.new((s * .640, y - .004, z * .99)) for z, y in pts]
        bm.faces.new(a), bm.faces.new(b[::-1])
        for i in range(len(pts)):
            m = (i + 1) % len(pts)
            bm.faces.new((a[i], a[m], b[m], b[i]))
        k.add(bm, SKIN, 30)
    for x in (-.38, 0, .38):
        k.box(x - .035, x + .035, .724, .739, -.21, .21, SKIN, .007, 2)
    k.box(-.034, .034, .505, .665, -.372, -.364, STEEL, .003)                          # the hasp, and a grip on it
    k.box(-.034, .034, .650, .665, -.372, -.338, STEEL, .003)
    k.box(-.070, .070, .592, .608, -.392, -.366, STEEL, .005)
    k.cyl((-.62, .62, .328), (.62, .62, .328), .009, STEEL, 10)
    k.tag(.16, .535, -.3335)


def cargo_box(k):
    X, Y, Z = 1.0, 1.2, .6
    for s in (-1, 1):                                                                  # frame
        for z in (-1, 1):
            k.box(s * X, s * (X - .07), .10, Y - .09, z * Z, z * (Z - .07), SKIN, .008)
            for a, b in ((0, .10), (Y - .10, Y)):
                k.box(s * (X + .004), s * (X - .13), a, b, z * (Z + .004), z * (Z - .12), IRON, .010)   # castings
                k.box(s * (X + .0055), s * X, a + .03, b - .03, z * (Z - .035), z * (Z - .085), BLACK, .010)
                k.box(s * (X - .035), s * (X - .10), a + .032, b - .032, z * (Z + .0055), z * Z, BLACK, .010)
        k.box(-X + .12, X - .12, .03, .10, s * Z, s * (Z - .06), SKIN, .006)
        k.box(-X + .12, X - .12, Y - .085, Y - .005, s * Z, s * (Z - .06), SKIN, .006)
        k.box(s * X, s * (X - .06), .03, .10, -Z + .11, Z - .11, SKIN, .006)
        k.box(s * X, s * (X - .06), Y - .085, Y - .005, -Z + .11, Z - .11, SKIN, .006)
        for x0, x1 in ((.38, .20),):                                                   # pockets for a fork
            k.box(s * x0, s * x1, .040, .092, -Z - .0015, -Z + .004, BLACK, .002)

    def ribbed(a0, a1, y0, y1, at, axis, out):
        """Corrugated sheet from a0 to a1, its waves standing up."""
        n = max(int(round((a1 - a0) / .13)), 1)
        w = (a1 - a0) / n
        pts = [(a0, 0)]
        for i in range(n):
            u = a0 + i * w
            pts += [(u + .10 * w, 0), (u + .30 * w, .024), (u + .70 * w, .024), (u + .90 * w, 0)]
        pts += [(a1, 0)]
        outer = [(a, at + out * d) for a, d in pts]
        inner = [(a, at + out * (d - .012)) for a, d in pts][::-1]
        bm = bmesh.new()
        ring = [[bm.verts.new((a, y, c) if axis == 'x' else (c, y, a)) for a, c in outer + inner] for y in (y0, y1)]
        m = len(ring[0])
        for i in range(m):
            j = (i + 1) % m
            bm.faces.new((ring[0][i], ring[0][j], ring[1][j], ring[1][i]))
        half = len(outer)
        for r in ring:                                                                 # ends, in strips
            for i in range(half - 1):
                bm.faces.new((r[i], r[i + 1], r[m - 2 - i], r[m - 1 - i]))
        k.add(bm, SKIN, 25)

    ribbed(-X + .07, X - .07, .10, Y - .085, Z - .035, 'x', 1)
    for s in (-1, 1):
        ribbed(-Z + .07, Z - .07, .10, Y - .085, s * (X - .035), 'z', s)
    ribbed(.50, X - .07, .10, Y - .085, -Z + .035, 'x', -1)
    ribbed(-X + .07, -.50, .10, Y - .085, -Z + .035, 'x', -1)
    for s in (-1, 1):
        k.box(s * .455, s * .505, .10, Y - .085, -Z + .002, -Z + .06, SKIN, .006)      # door posts
    for i in range(7):                                                                 # roof
        x = -X + .10 + i * .262
        k.box(x, x + .23, Y - .030, Y - .008, -Z + .09, Z - .09, SKIN, .010)
    k.box(-X + .06, X - .06, Y - .045, Y - .026, -Z + .06, Z - .06, SKIN, .003)
    for i in range(5):                                                                 # floor and the lining behind the door
        k.box(-.50, .50, .105, .128, -Z + .065 + i * .211, -Z + .065 + i * .211 + .205, WX, .002)
    for s in (-1, 1):
        k.box(s * .50, s * .48, .128, Y - .05, -Z + .065, .47, WY, .003)
        k.box(s * .48, s * .44, .30, .34, -.45, .46, WZ, .003), k.box(s * .48, s * .44, .85, .89, -.45, .46, WZ, .003)
    k.box(-.48, .48, .128, Y - .05, .47, .49, WX, .003)
    k.box(-.44, .44, .128, .148, -.48, .42, STRAW, .006)
    for y in (.30, .60, .90):
        k.cyl((.448, y - .045, -.590), (.448, y + .045, -.590), .013, STEEL, 10)
    k.node = 'door'
    k.box(-.445, .432, .115, Y - .095, -.585, -.560, SKIN, .004)
    for a, b, c, d in ((-.445, .432, .115, .175), (-.445, .432, 1.045, 1.105), (-.445, -.385, .175, 1.045), (.372, .432, .175, 1.045)):
        k.box(a, b, c, d, -.603, -.584, SKIN, .005)
    for i in range(3):
        k.box(-.34 + i * .245, -.34 + i * .245 + .17, .20, 1.02, -.600, -.584, SKIN, .010)
    k.pipe([(-.30, .135, -.625), (-.30, 1.09, -.625)], .013, STEEL, 10)
    for y in (.15, .42, .80, 1.07):
        k.box(-.335, -.265, y - .02, y + .02, -.632, -.600, IRON, .004)
    k.box(-.440, .425, .120, .128, -.592, -.555, RUBBER, .002)
    k.box(-.10, .20, .56, .67, -.606, -.599, PALE, .002)                               # its plate
    k.node = 'lever'
    k.box(-.330, -.270, .59, .65, -.645, -.612, IRON, .006)
    k.pipe([(-.30, .62, -.642), (-.24, .62, -.655), (-.05, .62, -.660), (-.02, .62, -.656)], .012, STEEL, 10)
    k.cyl((-.17, .62, -.659), (-.055, .62, -.660), .017, RUBBER, 10)
    k.tag(-.375, .43, -.6035, 'door')


def cabinet(k, x, y, z, t, foot=0.):
    """Sheet steel, open at the front."""
    k.shell(x, (y[0] + foot, y[1]), z, t, SKIN, open_='front', b=.003)


def crew_locker(k):
    cabinet(k, (-.40, .40), (0, 1.80), (-.235, .25), .014, .09)
    k.box(-.385, .385, 0, .09, -.215, .235, IRON, .004)
    k.box(-.40, .40, 1.776, 1.80, -.249, -.235, SKIN, .003), k.box(-.40, .40, .09, .118, -.249, -.235, SKIN, .003)
    for s in (-1, 1):
        k.box(s * .40, s * .384, .118, 1.776, -.249, -.235, SKIN, .003)
    k.box(-.012, .012, .104, 1.786, -.246, .236, SKIN, .002)
    for a, b in ((-.386, -.012), (.012, .386)):
        k.box(a, b, .725, .742, -.225, .236, SKIN, .002), k.box(a, b, 1.52, 1.535, -.225, .236, SKIN, .002)

    def door(s, a, b):
        k.box(a, b, .122, 1.772, -.250, -.236, SKIN, .003)
        k.box(a + .012, b - .012, .135, 1.76, -.2535, -.2495, SKIN, .003)
        k.louvres(a + .06, b - .06, 1.60, 5, .025, -.2535), k.louvres(a + .06, b - .06, .20, 5, .025, -.2535)
        k.box((a + b) / 2 - .045, (a + b) / 2 + .045, 1.47, 1.515, -.2565, -.253, PALE if s > 0 else STEEL, .001)
        for d in (-.038, .038):
            k.bolt((a + b) / 2 + d, 1.4925, -.2565, r=.003)
    door(-1, -.382, -.016)
    k.box(-.075, -.045, .97, 1.13, -.258, -.2530, IRON, .003), k.handle(-.06, 1.05, -.257, .05, .028, 'y', .006)
    for y in (.30, .95, 1.60):
        for x in (-.39, .39):
            k.cyl((x, y - .04, -.250), (x, y + .04, -.250), .006, STEEL, 8)
    k.pipe([(.06, 1.46, .0), (.34, 1.46, .0)], .006, STEEL)                            # rail for clothes
    k.node = 'door'
    door(1, .016, .382)
    k.box(.055, .085, .97, 1.13, -.258, -.2530, IRON, .003), k.handle(.07, 1.05, -.257, .055, .028, 'y', .006)
    k.pipe([(.19, .86, -.238), (.19, .86, -.226), (.33, .86, -.226), (.33, .86, -.238)], .003, STEEL, 6)
    k.box(.10, .32, 1.10, 1.34, -.2355, -.2345, PALE, 0)                               # paper stuck inside
    k.tag(.09, .88, -.2545, 'door')


def switch_cabinet(k):
    cabinet(k, (-.40, .40), (0, 1.80), (-.225, .25), .016, .10)
    k.box(-.385, .385, 0, .10, -.205, .235, IRON, .005)
    k.box(-.41, .41, 1.795, 1.812, -.262, .255, SKIN, .004)
    for a, b, c, d in ((-.40, .40, 1.752, 1.796), (-.40, .40, .10, .145), (-.40, -.368, .145, 1.752), (.368, .40, .145, 1.752)):
        k.box(a, b, c, d, -.240, -.224, SKIN, .003)
    for x in (-.24, -.12, .20):
        k.cyl((x, 1.80, .12), (x, 1.86, .12), .026, IRON, 14), k.cyl((x, 1.84, .12), (x, 1.90, .12), .019, RUBBER, 12)
    k.box(-.36, .36, .62, .645, -.21, .236, SKIN, .003)
    k.box(-.35, .35, .66, 1.70, .214, .232, PALE, .002)                                # the board at the back, and what is on it
    for y in (1.52, 1.30):
        k.box(-.31, .31, y - .012, y + .012, .196, .214, STEEL, .002)
        for i in range(9):
            if (i, y) in ((3, 1.30), (7, 1.52)):
                continue
            x = -.27 + i * .066
            k.box(x - .029, x + .029, y - .045, y + .045, .166, .196, BLACK, .003), k.box(x - .007, x + .007, y - .004, y + .022, .154, .168, ACCENT if i % 4 == 1 else STEEL, .002)
    for i, x in enumerate((-.22, -.08, .06, .20)):
        k.box(x - .05, x + .05, .98, 1.13, .170, .214, IRON, .004), k.cyl((x, 1.055, .172), (x, 1.055, .160), .022, COPPER, 14)
        k.pipe([(x, 1.13, .19), (x + .01, 1.18, .182), (x - .02 + .01 * i, 1.22, .186), (x - .012 * i, 1.26, .19)], .006, (COPPER, BLACK, ACCENT, BLACK)[i], 6)
        k.pipe([(x, .98, .19), (x + .012, .90, .180), (x - .015, .78, .186), (x, .66, .19)], .008, BLACK, 6)
    k.node = 'door'
    k.box(-.362, .362, .150, 1.747, -.256, -.241, SKIN, .004)
    k.box(-.335, .335, .175, 1.722, -.2375, -.2425, SKIN, .003)
    for x in (.05, .22):                                                               # two dials
        k.cyl((x, 1.52, -.254), (x, 1.52, -.268), .058, IRON, 22, bev=.003), k.cyl((x, 1.52, -.266), (x, 1.52, -.2692), .049, PALE, 22)
        k.box(x - .0016, x + .0016, 1.51, 1.553, -.2706, -.2690, BLACK, 0), k.cyl((x, 1.52, -.269), (x, 1.52, -.273), .006, BLACK, 8)
    for i, x in enumerate((.02, .09, .16, .23)):
        k.cyl((x, 1.39, -.254), (x, 1.39, -.264), .017, STEEL, 14), k.cyl((x, 1.39, -.262), (x, 1.39, -.274), .012, (ACCENT, BLACK, BLACK, COPPER)[i], 12, r2=.009)
    k.louvres(-.22, .22, .24, 9, .028, -.256)
    k.box(-.335, -.245, .93, 1.19, -.262, -.2550, IRON, .004)
    for y in (.95, 1.17):
        k.bolt(-.32, y, -.262, r=.005), k.bolt(-.26, y, -.262, r=.005)
    for y in (.35, .95, 1.55):
        k.cyl((.366, y - .05, -.250), (.366, y + .05, -.250), .010, STEEL, 10)
    k.node = 'lever'
    k.cyl((-.29, 1.06, -.260), (-.29, 1.06, -.286), .024, STEEL, 16, bev=.003)
    k.box(-.303, -.277, .935, 1.075, -.300, -.284, STEEL, .005)
    k.box(-.306, -.274, .930, 1.005, -.306, -.282, RUBBER, .006)
    k.tag(-.29, .82, -.2565, 'door')


def drawers(k, X, Z, foot, rows, top, grips, skin, front, back, tray, label):
    """rows: lower and upper edge of each drawer, the first one opens."""
    for s in (-1, 1):
        k.box(s * X, s * (X - .018), foot, top, -Z + .022, Z, skin, .003)
    k.box(-X + .018, X - .018, foot, top, Z - .016, Z, skin, .003)
    k.box(-X + .018, X - .018, foot, rows[-1][0] - .006, -Z + .026, Z - .016, skin, .003)
    for a, b in rows:
        k.box(-X + .018, X - .018, b + .003, b + .013, -Z + .026, Z - .016, skin, .002)
    for i, (a, b) in enumerate(rows):
        k.node = 'drawer' if i == 0 else 'body'
        k.box(-X + .021, X - .021, a, b, -Z, -Z + .020, front, .005)
        back(k, a, b, i)
        if i == 0:
            x, y, z0, z1 = tray
            k.box(-x - .012, x + .012, y - .012, y, -Z + .018, z1 + .012, INNER, .002)
            for s in (-1, 1):
                k.box(s * (x + .012), s * x, y, b - .030, -Z + .018, z1 + .012, INNER, .002)
                k.box(s * (x + .024), s * (x + .012), y + .03, y + .045, -Z + .03, z1 + .012, STEEL, .001)
            k.box(-x, x, y, b - .030, z1, z1 + .012, INNER, .002)
        for x in label:
            y = (a + b) / 2 + (.052 if b - a > .19 else .035)
            k.box(x - .045, x + .045, y - .014, y + .014, -Z - .0035, -Z + .002, STEEL, .001), k.box(x - .038, x + .038, y - .009, y + .009, -Z - .0045, -Z - .003, PALE, 0)
    k.node = 'body'


def tool_drawers(k):
    def pull(k, a, b, i):
        y = .90 if i == 0 else (a + b) / 2 + .0
        k.box(-.24, .24, y + .010, y + .022, -.272, -.248, STEEL, .003), k.pipe([(-.24, y, -.250), (-.235, y, -.280), (-.20, y, -.287), (.20, y, -.287), (.235, y, -.280), (.24, y, -.250)], .007, STEEL)
    drawers(k, .345, .250, .10, [(.78, .985), (.555, .765), (.330, .540), (.115, .315)], .995, 1, SKIN, SKIN, pull, (.28, .81, -.21, .13), ())
    k.box(-.35, .35, .995, 1.022, -.262, .252, SKIN, .006)
    k.box(-.335, .335, 1.022, 1.036, -.246, .238, RUBBER, .004)
    k.box(-.35, .35, 1.020, 1.05, .238, .252, SKIN, .003)
    for s in (-1, 1):
        k.box(s * .345, s * .30, .085, .105, -.23, .24, IRON, .003)
        for z in (-.17, .18):
            k.cyl((s * .285, .045, z), (s * .312, .045, z), .044, RUBBER, 20, bev=.006), k.cyl((s * .283, .045, z), (s * .314, .045, z), .018, STEEL, 12)
            k.box(s * .275, s * .322, .078, .10, z - .035, z + .035, IRON, .003)
    k.cyl((.29, .945, -.248), (.29, .945, -.256), .011, STEEL, 14), k.box(.288, .292, .938, .952, -.2572, -.2555, BLACK, 0)
    k.tag(.12, .845, -.2505, 'drawer')


def chart_drawers(k):
    def pull(k, a, b, i):
        y = .80 if i == 0 else (a + b) / 2
        for x in (-.28, .28):                                                          # cup pulls
            bm = k.cyl((x - .045, y + .006, -.374), (x + .045, y + .006, -.374), .026, COPPER, 14, bev=.004)
            for v in bm.verts:
                v.co.z = min(v.co.z, -.372) if v.co.y < y + .02 else v.co.z
            k.box(x - .055, x + .055, y - .010, y + .036, -.3785, -.374, COPPER, .002)
    drawers(k, .535, .365, .13, [(.725, .872), (.565, .715), (.405, .555), (.245, .395)], .885, 2, WY, WX, pull, (.46, .75, -.32, .10), (0,))
    k.box(-.55, .55, .885, .925, -.378, .372, WX, .008, 2)
    k.box(-.55, .55, .925, .95, .355, .372, WX, .004)
    k.box(-.535, .535, .130, .240, -.355, -.336, WX, .004)
    for s in (-1, 1):
        for z in (-.33, .33):
            k.box(s * .535, s * .465, 0, .13, z - .035, z + .035, WY, .008)
        for y0 in (.15, .82):
            k.box(s * .538, s * .505, y0, y0 + .05, -.372, -.34, COPPER, .002)
    for i, (x, r) in enumerate(((-.28, .020), (-.20, .024), (.30, .018))):             # rolled charts on top
        k.cyl((x - .02, .925 + r, -.22 + .05 * i), (x + .05, .925 + r, .30), r, PALE, 12)
    k.tag(.14, .775, -.3655, 'drawer')


def steel_drum(k):
    r, t = .290, .008
    out = [(r, .015), (r, .29), (r + .006, .297), (r + .009, .305), (r + .006, .313), (r, .32), (r, .57), (r + .006, .577), (r + .009, .585), (r + .006, .593), (r, .60), (r, .862), (r + .008, .868), (r + .008, .874)]
    k.lathe(out + [(r - t, .874), (r - t, .035), (.001, .035), (.001, .020), (r - .012, .020), (r - .008, .003), (r + .002, .003), (r + .004, .010)], SKIN, 40, smooth=40)
    k.lathe([(r - t - .001, .28), (r - t - .001, .295), (.001, .295), (.001, .28)], STRAW, 30)
    k.node = 'lid'
    k.lathe([(r + .009, .876), (r + .009, .884), (r + .001, .892), (r - .010, .892), (r - .016, .882), (.001, .882), (.001, .876)], SKIN, 40)
    k.cyl((.10, .881, .13), (.10, .893, .13), .034, STEEL, 16, bev=.003), k.cyl((-.14, .881, -.12), (-.14, .891, -.12), .018, STEEL, 12)
    k.box(.07, .13, .892, .898, .126, .134, STEEL, .001)
    k.node = 'lever'
    ring = [(.306 * math.sin(a), .870, .306 * math.cos(a)) for a in np.linspace(math.radians(166), math.radians(203), 7)]
    k.pipe(ring, .009, STEEL, 8)
    k.box(.075, .125, .855, .888, -.322, -.292, IRON, .004)
    k.pipe([(.10, .87, -.318), (.02, .87, -.332), (-.08, .87, -.338), (-.125, .87, -.335)], .008, STEEL, 8)
    k.cyl((-.05, .87, -.3365), (-.122, .87, -.336), .012, RUBBER, 10)
    k.node = 'body'
    k.pipe([(.305 * math.sin(a), .870, .305 * math.cos(a)) for a in np.linspace(math.radians(205), math.radians(520), 44)], .0075, STEEL, 8)
    k.tag(-.12, .735, -.2765)


def wall_box(k):
    a, b = .95, 1.75
    k.shell((-.30, .30), (a, b), (-.105, .13), .014, SKIN, open_='front', b=.004)
    for x in (-.24, .24):
        for y0, y1 in ((a - .03, a + .02), (b - .02, b + .03)):
            k.box(x - .022, x + .022, y0, y1, .118, .130, SKIN, .003), k.bolt(x, y0 + (.010 if y0 < 1.2 else .040), .118, r=.007)
    for x in (-.14, .02):
        k.cyl((x, a, .02), (x, a - .035, .02), .024, IRON, 14), k.cyl((x, a - .02, .02), (x, a - .09, .02), .017, RUBBER, 12)
    k.cyl((.12, b, .02), (.12, b + .04, .02), .024, IRON, 14), k.cyl((.12, b + .02, .02), (.12, b + .09, .02), .017, RUBBER, 12)
    k.box(-.27, .27, a + .04, b - .04, .100, .114, PALE, .002)
    for i in range(6):                                                                 # fuses, high up and flat
        x = -.20 + i * .08
        k.box(x - .028, x + .028, 1.60, 1.69, .082, .102, BLACK, .003), k.cyl((x, 1.617, .085), (x, 1.673, .085), .010, COPPER if i in (1, 4) else PALE, 10)
        k.pipe([(x, 1.60, .092), (x + .006, 1.50, .086), (x - .01, 1.35 - .03 * i, .090), (x * .6, 1.06, .092)], .004, (BLACK, COPPER, ACCENT)[i % 3], 5)
    k.node = 'door'
    k.box(-.285, .285, a + .016, b - .016, -.122, -.106, SKIN, .006)
    k.box(-.255, .255, a + .05, b - .05, -.128, -.120, SKIN, .006)
    k.box(-.282, .282, a + .019, b - .019, -.1065, -.101, RUBBER, .002)
    k.box(-.250, -.190, 1.26, 1.44, -.133, -.1270, IRON, .003)
    k.box(-.02, .17, 1.51, 1.58, -.1305, -.1275, PALE, .001)
    for y in (1.10, 1.35, 1.60):
        k.cyl((.286, y - .035, -.113), (.286, y + .035, -.113), .009, STEEL, 10)
    k.node = 'lever'
    k.cyl((-.22, 1.35, -.131), (-.22, 1.35, -.158), .018, STEEL, 14, bev=.002)
    k.box(-.231, -.209, 1.235, 1.362, -.176, -.158, STEEL, .005)
    k.tag(-.14, 1.24, -.1285, 'door')


def medicine_box(k):
    a, b = 1.10, 1.75
    k.shell((-.275, .275), (a, b), (-.085, .11), .012, SKIN, open_='front', b=.006)
    k.box(-.20, .20, b, b + .006, -.06, .09, SKIN, .003)
    k.box(-.262, .262, 1.165, 1.176, -.075, .098, SKIN, .002)
    k.node = 'door'
    k.box(-.268, .268, a + .008, b - .008, -.102, -.087, SKIN, .006, 2)
    k.box(-.225, .225, a + .05, b - .05, -.106, -.100, SKIN, .005)
    k.handle(-.22, 1.40, -.104, .055, .030, 'y', .006)
    for y in (1.20, 1.64):
        k.cyl((.268, y - .03, -.095), (.268, y + .03, -.095), .007, STEEL, 10)
    k.box(-.18, .18, 1.20, 1.60, -.0875, -.0862, PALE, 0)
    k.tag(-.15, 1.23, -.1065, 'door')


def safe(k):
    a, b = .05, .80
    k.box(-.31, .31, a, a + .07, -.28, .30, SKIN, .010, 2), k.box(-.31, .31, b - .06, b, -.28, .30, SKIN, .014, 2)
    for s in (-1, 1):
        k.box(s * .31, s * .245, a + .07, b - .06, -.28, .30, SKIN, .010, 2)
        for z in (-.22, .22):
            k.cyl((s * .24, 0, z), (s * .24, .055, z), .035, IRON, 16, r2=.028)
    k.box(-.245, .245, a + .07, b - .06, .22, .30, SKIN, .006)
    k.box(-.245, .245, a + .07, a + .078, -.20, .22, STRAW, 0)
    for y0, y1, x0, x1 in ((.12, .74, -.245, -.232), (.12, .74, .232, .245), (.12, .133, -.232, .232), (.727, .74, -.232, .232)):
        k.box(x0, x1, y0, y1, -.268, -.20, STEEL, .002)
    for y in (.22, .62):
        k.cyl((.285, y - .055, -.300), (.285, y + .055, -.300), .017, STEEL, 14, bev=.004), k.box(.262, .305, y - .045, y + .045, -.296, -.276, IRON, .004)
    k.node = 'door'
    k.box(-.275, .262, .095, .765, -.322, -.284, SKIN, .010, 2)
    k.box(-.228, .228, .137, .723, -.284, -.225, STEEL, .008)
    for a_, b_, c, d in ((-.240, .228, .128, .138), (-.240, .228, .722, .732), (-.240, -.230, .138, .722), (.218, .228, .138, .722)):
        k.box(a_, b_, c, d, -.3245, -.320, COPPER, .001)
    for y in (.25, .43, .61):
        k.cyl((-.225, y, -.255), (-.246, y, -.255), .013, STEEL, 12)
    k.cyl((.06, .46, -.320), (.06, .46, -.334), .055, STEEL, 28, bev=.004), k.cyl((.06, .46, -.332), (.06, .46, -.352), .037, IRON, 24, bev=.005), k.cyl((.06, .46, -.35), (.06, .46, -.360), .020, STEEL, 18, bev=.003)
    for i in range(24):
        t = i * math.tau / 24
        k.box(.06 + .047 * math.cos(t) - .0012, .06 + .047 * math.cos(t) + .0012, .46 + .047 * math.sin(t) - .0012, .46 + .047 * math.sin(t) + .0012, -.3352, -.3335, BLACK, 0)
    k.box(-.09, .13, .60, .665, -.3255, -.321, COPPER, .002)
    k.cyl((-.12, .44, -.320), (-.12, .44, -.332), .036, STEEL, 20, bev=.003)
    k.node = 'lever'
    k.cyl((-.12, .44, -.330), (-.12, .44, -.372), .017, STEEL, 16, bev=.003)
    for t in (90, 210, 330):
        c, s = math.cos(math.radians(t)), math.sin(math.radians(t))
        k.cyl((-.12, .44, -.360), (-.12 + .105 * c, .44 + .105 * s, -.366), .0085, STEEL, 10, r2=.007)
        bm = bmesh.new()
        bmesh.ops.create_uvsphere(bm, u_segments=12, v_segments=8, radius=.014)
        bm.transform(Matrix.Translation((-.12 + .108 * c, .44 + .108 * s, -.366)))
        k.add(bm, BLACK, 60)
    k.tag(.14, .22, -.3225, 'door')


# --- Rounds, as on their icons ------------------------------------------------------------------

def rounds(k, X, Z, tray, nx, nz, step, r, neck, top, case, band=None):
    """A tray without a lid, and in it nx by nz rounds, tips up."""
    k.shell((-X, X), (0, tray), (-Z, Z), .006, SKIN, b=.0025)
    k.box(-X + .006, X - .006, .006, .010, -Z + .006, Z - .006, BLACK, 0)
    for i in range(nx):
        for j in range(nz):
            at = ((i - (nx - 1) / 2) * step, (j - (nz - 1) / 2) * step)
            up = .0016 * math.sin(i * 2.3 + j * 4.1)                                       # they don't all sit alike
            k.lathe([(0, .010), (r, .010), (r, neck + up - .003), (r * .84, neck + up), (0, neck + up)], case, 14, at)
            if band:
                k.lathe([(r * .9, band[0] + up), (r * 1.035, band[0] + up), (r * 1.035, band[1] + up), (r * .9, band[1] + up)], ACCENT, 14, at)
            h = top - neck
            k.lathe([(0, neck + up - .001), (r * .78, neck + up - .001), (r * .70, neck + up + h * .35), (r * .42, neck + up + h * .78), (r * .15, top + up), (0, top + up)], COPPER, 14, at)


def pistol_rounds(k):
    rounds(k, .068, .053, .030, 4, 3, .0305, .0118, .040, .058, PALE)


def rifle_rounds(k):
    rounds(k, .080, .051, .056, 5, 3, .0285, .0110, .082, .122, BOLT, (.062, .071))


def shells(k):
    def shell(at, lying=False):
        n = len(k.pieces)
        k.lathe([(0, 0), (.0195, 0), (.0195, .004), (.0180, .005), (.0180, .024), (0, .024)], BOLT, 20)
        k.lathe([(0, .020), (.0172, .020), (.0172, .073), (.0155, .076), (0, .076)], ACCENT, 20)
        k.lathe([(0, .070), (.0150, .070), (.0150, .0772), (0, .0772)], PALE, 20)
        for t in (0, 90):                                                                  # the folds of the crimp
            c, s = math.cos(math.radians(t + 20)), math.sin(math.radians(t + 20))
            k.pipe([(-.0115 * c, .0772, -.0115 * s), (.0115 * c, .0772, .0115 * s)], .0014, ACCENT, 6)
        m = Matrix.Translation(at)
        if lying:
            m = Matrix.Translation((at[0], .0195, at[2])) @ Matrix.Rotation(math.radians(38), 4, 'Y') @ Matrix.Rotation(math.radians(88.6), 4, 'X')
        for bm, *_ in k.pieces[n:]:
            bm.transform(m)
    shell((-.030, 0, .020)), shell((.016, 0, .034)), shell((.002, 0, -.010))
    shell((.020, 0, -.062), True)


# --- How each is painted -----------------------------------------------------------------------
# Colours: under a grey sky everything loses some, so these are a little stronger than on a photograph.
WOOD = {WX: ('#806444', '#a58a63', .80, 0, .5, 'wood_x'), WY: ('#7a5f41', '#a08660', .80, 0, .5, 'wood_y'), WZ: ('#7d6243', '#a28861', .80, 0, .5, 'wood_z'),
        STRAW: ('#8f7a4e', '#a8935f', .93, 0, .2, 'fibre'), MARK: ('#ffffff', '#ffffff', .5, 0, 0, 'glass')}
OAK = {WX: ('#5b3b22', '#8c6540', .52, 0, .6, 'wood_x'), WY: ('#543620', '#88613c', .54, 0, .6, 'wood_y'), WZ: ('#573822', '#88613c', .54, 0, .6, 'wood_z')}


def coat(skin, under='#6d6a63', rough=.55, wear=1., inner=None):
    return {SKIN: (skin, under, rough, 0, wear, 'paint'), INNER: (inner or skin, under, rough + .08, 0, wear * .6, 'paint'), PALE: ('#c9c4b2', '#a5a08e', .72, 0, .3, 'cloth'),
            COPPER: ('#8a6a3a', '#b9935a', .38, .9, .6, 'copper'), **WOOD}


# text, centre (x, y), height, colour, how much of it is left; `on` one of the materials, `z` above which depth it doesn't lie
KINDS = {
    'sealed_case': dict(make=sealed_case, M=coat('#2d3235', '#5c6062', .62, .55), look=dict(rust=.10, wear=.8),
                        marks=[('MEDICAL STORES', (-.31, .235), .036, '#c9c4b2', .85), ('KEEP SEALED', (-.31, .180), .026, '#c98b2c', .85), ('0417', (.37, .200), .050, '#c9c4b2', .8)]),
    'wood_crate': dict(make=wood_crate, M=coat('#6b5a41'), look=dict(rust=.30, grey=.45),
                       marks=[('HIGH STAITHE', (0, .455), .090, '#231d17', .78), ('KEEP DRY', (0, .300), .070, '#231d17', .72), ('No 114', (.30, .145), .055, '#7c2f22', .75)]),
    'stores_box': dict(make=stores_box, M=coat('#45513c', '#80796a', .60, 1.1, '#3d4636'), look=dict(rust=.75, wear=1.1),
                       marks=[('STORES 6', (-.33, .405), .080, '#c2bda8', .75), ('LONG FLATS WORKS', (-.36, .255), .042, '#c2bda8', .7)]),
    'cargo_box': dict(make=cargo_box, size=2048, M=coat('#66402a', '#857d72', .60, 1.1), look=dict(rust=1.05, wear=1.15),
                      marks=[('WRACK 2207', (-.735, .985), .062, '#cfc9b8', .8), ('MAX 2 400 KG', (.745, .985), .040, '#cfc9b8', .75), ('22', (.745, .60), .23, '#cfc9b8', .85), ('LF-2207', (.05, .615), .055, '#24272a', .9)]),
    'crew_locker': dict(make=crew_locker, M=coat('#4a5751', '#807f77', .52, 1., '#66736b'), look=dict(rust=.55, wear=1.),
                        marks=[('14', (.199, 1.493), .034, '#24272a', .95), ('13', (-.199, 1.493), .034, '#24272a', .9)]),
    'switch_cabinet': dict(make=switch_cabinet, M=coat('#7d827c', '#9a978d', .50, .9, '#8b8f88') | {ACCENT: ('#b5451f', '#8d7a6a', .45, 0, .4, 'paint')}, look=dict(rust=.60, wear=.95),
                           marks=[('▲', (.12, 1.15), .155, '#c99a1d', .92), ('!', (.12, 1.128), .095, '#1f2122', .92), ('PUMP SUPPLY 4', (.12, 1.01), .040, '#24272a', .85), ('KV        A', (.133, 1.505), .018, '#24272a', .9)]),
    'tool_drawers': dict(make=tool_drawers, M=coat('#662b22', '#86827b', .45, 1.15, '#3b3e3f'), look=dict(rust=.40, wear=1.2),
                         marks=[('RATHKE', (-.21, .845), .030, '#cfc9b8', .85)]),
    'chart_drawers': dict(make=chart_drawers, M=coat('#5b3b22', inner='#8a7452') | OAK, look=dict(rust=.10, wear=1.1, grey=.18),
                          marks=[('APPROACHES', (0, .8335), .012, '#24272a', .95), ('SOUNDINGS', (0, .675), .012, '#24272a', .95), ('WRECKS', (0, .515), .012, '#24272a', .95), ('LIGHTS', (0, .355), .012, '#24272a', .95)]),
    'steel_drum': dict(make=steel_drum, M=coat('#273d4f', '#7c7a74', .50, 1.1), look=dict(rust=1.1, wear=1.1),
                       marks=[('LAMP OIL', (.0, .485), .075, '#cfc9b8', .75), ('200 L', (.0, .385), .050, '#cfc9b8', .7)]),
    'wall_box': dict(make=wall_box, M=coat('#6f7a78', '#8f8d85', .52, .95, '#7f8784') | {ACCENT: ('#a8431f', '#8d7a6a', .45, 0, .4, 'paint')}, look=dict(rust=.75, wear=1.),
                     marks=[('FUSES', (.075, 1.545), .046, '#24272a', .92), ('▲', (.075, 1.30), .13, '#c99a1d', .9), ('!', (.075, 1.283), .080, '#1f2122', .9)]),
    'medicine_box': dict(make=medicine_box, M=coat('#b9b8ac', '#77756e', .40, .8, '#b0afa4'), look=dict(rust=.40, wear=.9),
                         marks=[('+', (.02, 1.455), .32, '#2f6b4c', .92), ('FIRST AID', (.02, 1.285), .046, '#2f6b4c', .9)]),
    'safe': dict(make=safe, M=coat('#1f2b25', '#62635d', .42, .9, '#333f38'), look=dict(rust=.25, wear=.9),
                 marks=[('KESTER & SON', (.02, .6325), .027, '#0b0a08', 1.)]),
    'item_bodkin_round': dict(make=pistol_rounds, size=512, M=coat('#343c42', '#6d7072', .55, .8) | {COPPER: ('#a3553a', '#bd7a54', .40, .55, .4, 'copper')}, look=dict(rust=.10, wear=.8, outdoor=.4), marks=[]),
    'item_halyard_round': dict(make=rifle_rounds, size=512, M=coat('#5f7350', '#8a8a7c', .58, .9) | {COPPER: ('#a3553a', '#bd7a54', .40, .55, .4, 'copper'), ACCENT: ('#2f5f49', '#6d7a70', .5, 0, .4, 'paint')},
                               look=dict(rust=.15, wear=.9, outdoor=.4), marks=[]),
    'item_scupper_round': dict(make=shells, size=512, M=coat('#2b5a47') | {ACCENT: ('#2b5a47', '#5d7a6c', .50, 0, .4, 'paint')}, look=dict(rust=.10, wear=.7, outdoor=.4), marks=[]),
}


def lettering(marks, P, N, mid, fine):
    """How much of each mark lies on every point of the front, worn off by the same noise as the paint."""
    out = []
    for text, (cx, cy), height, colour, left in marks:
        S = 256
        font = ImageFont.truetype(FONT, S)
        if text == '▲':
            im = Image.new('L', (S, S), 0)
            d = ImageDraw.Draw(im)
            d.polygon([(S * .5, S * .06), (S * .97, S * .92), (S * .03, S * .92)], fill=255)
            box = (0, 0, S, S)
        elif text == '+':
            im = Image.new('L', (S, S), 0)
            d = ImageDraw.Draw(im)
            d.rectangle((S * .36, S * .06, S * .64, S * .94), fill=255), d.rectangle((S * .06, S * .36, S * .94, S * .64), fill=255)
            box = (0, 0, S, S)
        else:
            box = font.getbbox(text)
            im = Image.new('L', (box[2] + 8, box[3] + 8), 0)
            ImageDraw.Draw(im).text((0, 0), text, 255, font=font)
            im = im.crop(box)
            S = im.size[1]
        a = np.asarray(im, np.float32) / 255
        w = height * a.shape[1] / a.shape[0]
        u, v = (.5 - (P[:, 0] - cx) / w) * a.shape[1], (.5 - (P[:, 1] - cy) / height) * a.shape[0]   # from the front, +x is on the left
        ok = (u >= 0) & (v >= 0) & (u < a.shape[1] - 1) & (v < a.shape[0] - 1) & (N[:, 2] < -.35) & (P[:, 2] < -.02)
        m = np.zeros(len(P), np.float32)
        from scipy import ndimage as nd
        m[ok] = nd.map_coordinates(nd.gaussian_filter(a, .8), [v[ok], u[ok]], order=1)
        out.append((m * PT.ss(.10, .32, left + .10 - (.60 * mid + .40 * fine)) if left < .9 else m * (.78 + .22 * fine), PT.lin(colour)))
    return out


def together(k, size):
    """All pieces in one mesh with one unwrapping. Per triangle: material, node, and three corners."""
    bpy.ops.wm.read_factory_settings(use_empty=True)
    names, obs = [], []
    for bm, cls, smooth, node in k.pieces:
        if node not in names:
            names.append(node)
        me = bpy.data.meshes.new('p')
        bmesh.ops.triangulate(bm, faces=[f for f in bm.faces if len(f.verts) > 4])
        bm.to_mesh(me)
        for key, v in (('c', cls), ('n', names.index(node))):
            me.attributes.new(key, 'INT', 'FACE').data.foreach_set('value', np.full(len(me.polygons), v, np.int32))
        ob = bpy.data.objects.new('p', me)
        bpy.context.scene.collection.objects.link(ob)
        me.set_sharp_from_angle(angle=math.radians(smooth))
        me.polygons.foreach_set('use_smooth', [True] * len(me.polygons))
        ob.select_set(True)
        obs.append(ob)
    bpy.context.view_layer.objects.active = obs[0]
    bpy.ops.object.join()
    ob = bpy.context.view_layer.objects.active
    margin = 2.5 / size
    bpy.ops.object.mode_set(mode='EDIT')
    bpy.ops.mesh.select_all(action='SELECT')
    bpy.ops.uv.smart_project(angle_limit=math.radians(60), island_margin=margin, scale_to_bounds=False)
    bpy.ops.uv.select_all(action='SELECT')
    bpy.ops.uv.average_islands_scale()
    bpy.ops.uv.pack_islands(margin=margin, rotate=True, shape_method='AABB')
    bpy.ops.object.mode_set(mode='OBJECT')
    ob.modifiers.new('w', 'WEIGHTED_NORMAL').keep_sharp = True
    bpy.ops.object.modifier_apply(modifier='w')
    me = ob.data
    me.calc_loop_triangles()

    def get(c, name, n, t):
        a = np.empty(len(c) * n, t)
        c.foreach_get(name, a)
        return a.reshape(-1, n)
    co, lv = get(me.vertices, 'co', 3, np.float32), get(me.loops, 'vertex_index', 1, np.int32)[:, 0]
    no, uv = get(me.corner_normals, 'vector', 3, np.float32), get(me.uv_layers.active.data, 'uv', 2, np.float32)
    T, pi = get(me.loop_triangles, 'loops', 3, np.int32), get(me.loop_triangles, 'polygon_index', 1, np.int32)[:, 0]
    c, n = (get(me.attributes[key].data, 'value', 1, np.int32)[:, 0][pi] for key in 'cn')
    return names, co[lv], no, np.stack([uv[:, 0], 1 - uv[:, 1]], 1), T, c, n


def bake(V, N, U, F, cls, node, size, S, samples=16):
    """Place, normal, hollows and edges of every point of the sheet. The parts stand apart, so an open box is not dark inside."""
    from scipy.sparse import coo_matrix
    from scipy.sparse.csgraph import connected_components
    bpy.ops.wm.read_factory_settings(use_empty=True)
    sc = bpy.context.scene
    sc.render.engine, sc.cycles.device = 'CYCLES', 'CPU'
    sc.render.threads_mode, sc.render.threads = 'FIXED', int(os.environ.get('TH', '4'))
    sc.cycles.use_denoising = sc.cycles.use_adaptive_sampling = False
    apart = np.zeros((node.max() + 1, 3))
    apart[:, 0] = np.arange(node.max() + 1) * 4.
    owner = np.zeros(len(V), int)
    owner[F.reshape(-1)] = np.repeat(node, 3)
    V = V.astype(float) + apart[owner]
    me = bpy.data.meshes.new('m')
    me.from_pydata(V.tolist(), [], F.tolist())
    ob = bpy.data.objects.new('m', me)
    sc.collection.objects.link(ob)
    L = F.reshape(-1)
    w = U[L].copy()
    w[:, 1] = 1 - w[:, 1]
    me.uv_layers.new(name='u').data.foreach_set('uv', w.astype(np.float32).ravel())
    me.normals_split_custom_set(N[L].tolist())
    _, w0 = np.unique((V * 2e4).round().astype(np.int64), axis=0, return_inverse=True)
    W = w0.ravel()[F]
    nv = W.max() + 1
    comp = connected_components(coo_matrix((np.ones(len(F) * 2), (np.r_[W[:, 0], W[:, 1]], np.r_[W[:, 1], W[:, 2]])), shape=(nv, nv)), directed=False)[1][W[:, 0]]
    comp = np.unique(comp, return_inverse=True)[1].ravel()
    me.attributes.new('k', 'FLOAT_VECTOR', 'FACE').data.foreach_set('vector', np.stack([comp + 1., cls + 1., node + 1.], 1).astype(np.float32).ravel())
    a = .5 * np.linalg.norm(np.cross(V[F[:, 1]] - V[F[:, 0]], V[F[:, 2]] - V[F[:, 0]]), axis=1)
    e1, e2 = U[F[:, 1]] - U[F[:, 0]], U[F[:, 2]] - U[F[:, 0]]
    ppm = float((.5 * np.abs(e1[:, 0] * e2[:, 1] - e1[:, 1] * e2[:, 0]).sum() / a.sum()) ** .5 * size)
    mat = bpy.data.materials.new('k')
    mat.use_nodes = True
    T = mat.node_tree
    T.nodes.clear()
    me.materials.append(mat)
    o, e, g = T.nodes.new('ShaderNodeOutputMaterial'), T.nodes.new('ShaderNodeEmission'), T.nodes.new('ShaderNodeNewGeometry')
    T.links.new(e.outputs[0], o.inputs[0])
    im = bpy.data.images.new('t', size, size, float_buffer=True, alpha=True)
    it = T.nodes.new('ShaderNodeTexImage')
    it.image = im
    T.nodes.active = it
    add = T.nodes.new('ShaderNodeVectorMath')
    add.inputs[1].default_value = (1000, 1000, 1000)
    T.links.new(g.outputs['Position'], add.inputs[0])
    va = T.nodes.new('ShaderNodeAttribute')
    va.attribute_name = 'k'
    d1 = max(5 / ppm, .0045 * S)
    hollow, edge = T.nodes.new('ShaderNodeCombineColor'), T.nodes.new('ShaderNodeCombineColor')
    for i, (ins, d, to) in enumerate(((True, d1, edge), (True, d1 * .4, edge), (True, d1 * .16, edge), (False, d1 * 1.6, hollow), (False, .06 * S, hollow), (False, .30 * S, hollow))):
        ao = T.nodes.new('ShaderNodeAmbientOcclusion')
        ao.inside, ao.samples = ins, 4
        ao.inputs['Distance'].default_value = d
        T.links.new(ao.outputs['AO'], to.inputs[i % 3])
    bpy.context.view_layer.objects.active = ob
    ob.select_set(True)
    R = {}
    for name, src, s in (('pos', add.outputs[0], 1), ('nor', g.outputs['Normal'], 1), ('id', va.outputs['Vector'], 1), ('ao', hollow.outputs[0], samples), ('ed', edge.outputs[0], samples)):
        if name == 'ed':  # every piece alone, so that nothing hidden behind it shows through
            cv = np.zeros(len(V), int)
            cv[L] = np.repeat(comp, 3)
            q = int(np.ceil((comp.max() + 1) ** (1 / 3)))
            me.vertices.foreach_set('co', (V + np.stack([cv % q * 20, cv // q % q, cv // q // q], 1) * S * 1.6).astype(np.float32).ravel())
            me.update()
            bpy.context.view_layer.update()
        T.links.new(src, e.inputs[0])
        sc.cycles.samples = s
        im.pixels.foreach_set(np.zeros(size * size * 4, np.float32))
        bpy.ops.object.bake(type='EMIT', margin=0, use_clear=True)
        q = np.empty(size * size * 4, np.float32)
        im.pixels.foreach_get(q)
        R[name] = q.reshape(size, size, 4)[::-1, :, :3].copy()
    cov = R['pos'][:, :, 0] > 1
    ids = R['id'].round().astype(np.int32) - 1
    pos = R['pos'] - 1000 - apart[np.clip(ids[:, :, 2], 0, None)]
    P = V - apart[owner]
    # Where another piece lies right on it nothing shows, but the game's coarse models for the distance may leave that piece out.
    R['ao'][(R['ao'][:, :, 0] < .05) & (R['ao'][:, :, 1] < .05)] = 1
    return dict(cov=cov, pos=pos, nor=R['nor'], ao=R['ao'], ed=R['ed'], comp=ids[:, :, 0], cl=ids[:, :, 1], ppm=ppm, S=S, lo=P.min(0), hi=P.max(0))


def write(path, names, V, N, U, F, node, maps, quality=92):
    blob, views, accessors, meshes, nodes = bytearray(), [], [], [], []

    def view(data, target=None):
        blob.extend(b'\0' * (-len(blob) % 4))
        views.append(dict(buffer=0, byteOffset=len(blob), byteLength=len(data), **({'target': target} if target else {})))
        blob.extend(data)
        return len(views) - 1

    def accessor(a, kind, comp, target):
        d = dict(bufferView=view(a.tobytes(), target), componentType=comp, count=len(a), type=kind)
        if kind == 'VEC3':
            d['min'], d['max'] = [float(x) for x in a.min(0)], [float(x) for x in a.max(0)]
        accessors.append(d)
        return len(accessors) - 1
    images = []
    for a in maps:
        f = io.BytesIO()
        Image.fromarray(a).save(f, 'JPEG', quality=quality, subsampling=0)
        images.append(dict(mimeType='image/jpeg', bufferView=view(f.getvalue())))
    for i, name in enumerate(names):
        t = F[node == i]
        rows, inv = np.unique(np.concatenate([V, N, U], 1)[t.reshape(-1)].astype(np.float32).round(6), axis=0, return_inverse=True)
        n = rows[:, 3:6] / np.maximum(np.linalg.norm(rows[:, 3:6], axis=1, keepdims=True), 1e-9)
        at = dict(POSITION=accessor(rows[:, :3], 'VEC3', 5126, 34962), NORMAL=accessor(n.astype(np.float32), 'VEC3', 5126, 34962), TEXCOORD_0=accessor(rows[:, 6:], 'VEC2', 5126, 34962))
        meshes.append(dict(name=name, primitives=[dict(attributes=at, indices=accessor(inv.ravel().astype(np.uint16 if len(rows) < 65536 else np.uint32), 'SCALAR', 5123 if len(rows) < 65536 else 5125, 34963), material=1 if name == 'lamp' else 0)]))
        nodes.append(dict(mesh=i, name=name))
    surface = dict(name='WRACKLINE baked surface', pbrMetallicRoughness=dict(baseColorTexture=dict(index=0), metallicRoughnessTexture=dict(index=1)), occlusionTexture=dict(index=1), normalTexture=dict(index=2))
    signal = dict(name='White signal', emissiveFactor=[1, 1, 1], pbrMetallicRoughness=dict(baseColorFactor=[.55, .56, .57, 1], metallicFactor=0, roughnessFactor=.3))
    blob.extend(b'\0' * (-len(blob) % 4))
    j = dict(asset=dict(version='2.0', generator='games/wrackline/tools/containers'), scene=0, scenes=[dict(nodes=list(range(len(nodes))))], nodes=nodes, meshes=meshes, materials=[surface, signal][:2 if 'lamp' in names else 1],
             textures=[dict(source=i) for i in range(3)], images=images, accessors=accessors, bufferViews=views, buffers=[dict(byteLength=len(blob))])
    js = json.dumps(j, separators=(',', ':')).encode()
    js += b' ' * (-len(js) % 4)
    with open(path, 'wb') as f:
        f.write(struct.pack('<III', 0x46546C67, 2, 28 + len(js) + len(blob)) + struct.pack('<II', len(js), 0x4E4F534A) + js + struct.pack('<II', len(blob), 0x4E4942) + blob)


def make(kind, folder):
    o = KINDS[kind]
    size = int(os.environ.get('SIZE', o.get('size', 1024)))
    k = Kit()
    o['make'](k)
    names, V, N, U, F, cls, node = together(k, size)
    S = float(np.linalg.norm(V.max(0) - V.min(0)))
    d = bake(V, N, U, F, cls, node, size, S)

    def marks(d, cov, P, N, K, C, col, rgh, met, H, m):
        for a, c in lettering(o['marks'], P, N, m['mid'], m['fine']):
            a = a * .92 * np.isin(K, (SKIN, PALE, COPPER, WX))
            col = col * (1 - a[:, None]) + c * a[:, None]
            rgh, met = rgh * (1 - a) + .62 * a, met * (1 - a)
        return col, rgh, met, H
    maps = PT.paint(d, dict(outdoor=1., wear=1., dust=.10, relief=1.) | o['look'] | dict(M=o['M'], extra=marks))
    write(os.path.join(folder, kind + '.glb'), names, V, N, U, F, node, maps)
    print(f"[{kind}] {len(F)} triangles, {round(d['ppm'])} pixels a metre, {names}, from {V.min(0).round(3)} to {V.max(0).round(3)}", flush=True)


if __name__ == '__main__':
    os.makedirs(sys.argv[1], exist_ok=True)
    for name in sys.argv[2:] or KINDS:
        make(name, sys.argv[1])

"""Rebuild loose props with python tools/props/build.py [name ...].

bounds.json keeps the original collision meshes as local min, max, translation and rotation.
The map reads these boxes when baking cover, including the buried ends of the breakers.
"""
import json
import math
from pathlib import Path
import struct
import sys

import numpy as np

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE.parent / "env"))
from relic_kit import Kit, unit, V

OUT = HERE.parents[1] / "assets/models/env"
BOUNDS = json.loads((HERE / "bounds.json").read_text())
X, Y, Z = np.eye(3)
SIDES = (-1, 1)


class Prop(Kit):
    def _map(self, p, normals, axis, mat):
        if mat == "pipe":
            # Unwrap along the axis. The elbow continues the same strip.
            x, y, z = p.T
            if self.elbow:
                dx, dz = x+.66, z-.49
                along = .84*np.arctan2(np.maximum(dx,0),np.maximum(-dz,0))
                along += np.minimum(dx,0) + np.maximum(dz,0)
            else:
                along = x
            # Distance round the barrel keeps paint chips round across the crown.
            arc = np.arccos(np.clip(-normals[:, 1], -1, 1))
            return self._band("low", p, normals, along/8+.45, .37 + .64*arc)
        if mat == "frame":
            t = unit((axis[2],0,-axis[0])) if abs(axis[1]) < .9 else X
            uv = np.c_[p @ t / 3 + .37, p @ np.cross(axis,t) / 3 + .31]
            self.out.setdefault("frame", []).append((p, normals, uv))
            return
        if mat != "cast":
            return super()._map(p, normals, axis, mat)
        # Keep the tide line at the site's height, even on a sloping face.
        if abs(axis[1]) > .72:
            uv = np.c_[p[:, 0] / 16, .71 - p[:, 2] / 8]
        else:
            u = p @ unit((axis[2], 0, -axis[0])) / 16
            uv = np.c_[u + self.id * .137, .5 + np.clip(p[:, 1] / 8, .004, .496)]
        self.out.setdefault("cast_low", []).append((p, normals, uv))

    def save(self, name):
        boxes = [] if self.far else BOUNDS[name]
        for lo, hi, t, rot in boxes:
            self.col(0, 0, 0, *np.subtract(hi, lo))
        path = OUT / (name + ("_far" if self.far else "") + ".glb")
        self.write(path)
        raw = path.read_bytes()
        size = struct.unpack_from("<I", raw, 12)[0]
        doc = json.loads(raw[20:20 + size])
        binary = bytearray(raw[28 + size:])
        doc["asset"]["generator"] = "wrackline tools/props"
        for i, key in enumerate(self.out):
            if key in ("cast_low", "frame"):
                doc["materials"][i]["name"] = key
                for image in doc["images"][3*i:3*i+3]:
                    image["uri"] = image["uri"].replace("relic", key)
        # Kit normally centres a box at its foot. Keep original transforms and
        # accessor limits verbatim so repeated site bakes round exactly alike.
        for i, (lo, hi, t, rot) in enumerate(boxes):
            node = doc["nodes"][len(self.out) + i]
            node.update(name=f"col_{name}_{i+1}", translation=t, rotation=rot)
            mesh = doc["meshes"][node["mesh"]]
            mesh["name"] = node["name"]
            a = doc["accessors"][mesh["primitives"][0]["attributes"]["POSITION"]]
            a.update(min=lo, max=hi)
            offset = doc["bufferViews"][a["bufferView"]]["byteOffset"]
            corners = [[x, y, z] for x in (lo[0], hi[0]) for y in (lo[1], hi[1]) for z in (lo[2], hi[2])]
            binary[offset:offset + 96] = np.array(corners, "<f4").tobytes()
        data = json.dumps(doc, separators=(",", ":")).encode()
        data += b" " * (-len(data) % 4)
        header = struct.pack("<5I", 0x46546C67, 2, 28 + len(data) + len(binary), len(data), 0x4E4F534A)
        path.write_bytes(header + data + raw[20+size:28+size] + binary)
        print(path.stem, self.triangles(), flush=True)


def flange(k, p, axis, radius):
    r = radius
    if k.far:
        k.turned(p, axis, [(-.14, r), (0, r), (0, r*.66)], n=24)
        return
    k.turned(p, axis, [(-.18, .77*r), (-.11, .85*r), (-.11, r-.018, "edge2"),
                       (-.092, r), (-.021, r, "steel"), (0, r-.021, "slate"),
                       (0, .79*r, "steel"), (.014, .78*r), (.014, .67*r),
                       (-.018, .66*r), (-.19, .66*r)], n=36)
    u = unit(np.cross(axis, Y if abs(axis[1]) < .9 else Z))
    for a in np.arange(12) * math.pi / 6:
        c = p + .88*r*(math.cos(a)*u + math.sin(a)*np.cross(axis, u))
        k.bolt(c, axis, .057*r)
        k.bolt(c-axis*.11, -axis, .064*r, "mud")


def pipe(k, name):
    broken = name.endswith("broken")
    k.elbow = name.endswith("bend")
    if k.elbow:
        # Quarter circle between two short straight spools.
        angles = np.linspace(0, math.pi/2, 6 if k.far else 14)
        path = [(V(-.66, .45, .49) + .84*(X*math.sin(a)-Z*math.cos(a)), X*math.cos(a)+Z*math.sin(a)) for a in angles]
        path = [(V(-1.08, .45, -.35), X)] + path + [(V(.18, .45, .88), Z)]
        r = .55
    else:
        end = 1.28 if broken else 1.98
        path = [(V(x, .50, 0), X) for x in (-end, end-.33 if broken else end)]
        r = .70
    flange(k, path[0][0], -path[0][1], r)
    if not broken:
        flange(k, *path[-1], r)
    else:
        path.append((V(1.12, .50, 0), X))
    n = 14 if k.far else 36
    tear = k.g.uniform(-.14, .15, n) if broken else np.zeros(n)
    rings = []
    for j, (p, axis) in enumerate(path):
        row = []
        for i in range(n):
            a = math.tau*i/n
            normal = Y*math.sin(a) + np.cross(axis, Y)*math.cos(a)
            c = p + axis*(tear[i] if j == len(path)-1 else 0)
            row.append((c + normal*r*.77, c + normal*r*.67, normal))
        rings.append(row)
    for a, b in zip(rings, rings[1:]):
        for i in range(n):
            q = [a[i-1], a[i], b[i], b[i-1]]
            for side, mat in enumerate(("pipe", "mud")):
                normals = [v[2]*(1-2*side) for v in q]
                k.poly([v[side] for v in q], mat, normals, n=normals[0])
    if broken:
        for i, (o, inner, _) in enumerate(rings[-1]):
            p, q, _ = rings[-1][i-1]
            k.poly([p, o, inner, q], "steel", n=X)
    if not k.far:
        for x in ([-.65] if broken else [-.66, .18] if name.endswith("bend") else [-1.31, 1.31]):
            p = path[0][0] + X*(x-path[0][0][0]) if x < 0 or r == .7 else path[-1][0] - Z*.32
            k.turned(p, X if x < 0 or r == .7 else Z, [(-.06, r*.76), (-.05, r*.815), (.05, r*.815), (.06, r*.76)], "slate", 32)
            k.eyelet(p+Y*r*.81, Y, Z, .046)


def freight(k, opened):
    k.box((-3.02, 1.38, -1.16), (3.02, 1.49, 1.16), .025, "slate")
    k.box((-3, -1.1, -1.15), (3, -.98, 1.15), .02, "mech")
    for sign in SIDES:
        k.push(yaw=90*(sign+1))
        k.box((-2.91, -1.04, 1.045), (2.91, 1.39, 1.095), .01, "slate")
        k.box((-3, 1.32, 1.06), (3, 1.49, 1.19), .017, "frame")
        k.box((2.87, -1.1, -1.2), (3.04, 1.50, -1.025), .016, "frame")
        k.box((2.87, -1.1, 1.025), (3.04, 1.50, 1.2), .016, "frame")
        if not k.far:
            for z in (-1.12,1.12):
                for y in (.24, 1.08):
                    k.box((2.864,y-.07,z-.091),(3.048,y+.07,z+.091),.01,"slate")
                    k.bolt((3.047,y,z),X,.032)
            for x in np.linspace(-2.67, 2.67, 20):
                dent = k.g.uniform(.01, .075) if k.g.random() < .25 else .075
                def fold(y, depth):
                    return [(x+a, y, 1.095+b*depth) for a,b in ((-.105,-.1),(-.055,1),(.055,1),(.105,-.1))]
                k.loft([fold(-1, .075), fold(.48, dent), fold(1.34, .075)], "slate", (False,False))
            for z in (-1.12, 1.12):
                k.box((2.84, 1.28, z-.087), (3.05, 1.505, z+.087), .025, "mech")
                k.drum((3.042, 1.395, z), (3.055, 1.395, z), .049, "black", n=10)
        if opened and sign < 0:
            # One door is missing, the other buckled inward.
            k.push((2.89, 0, -1.04), yaw=-28)
            k.box((-.08,-1,0), (0,1.33,1.04), .022, "frame")
            k.pop()
        else:
            for side in SIDES:
                z = .52*side
                k.box((2.81,-1,z-.51), (2.91,1.36,z+.51), .021, "frame")
                if k.far:
                    continue
                for y in (.12,.61,1.08):
                    k.beam((2.92,y,z-.52),(2.92,y,z+.52),.055,.115,"slate",c=.012)
                    k.drum((2.96,y,side*1.034),(2.96,y+.14,side*1.034),.056,"mech",n=10)
                for d in (-.27,.27):
                    k.drum((2.99,-.98,z+d),(2.99,1.39,z+d),.027,"steel",n=8)
                    for y in (.15,1.09):
                        k.box((2.91,y-.04,z+d-.05),(3.03,y+.04,z+d+.05),.01,"mech")
                    k.beam((3.005,.44,z+d),(3.028,.41,z+d+.2),.04,.05,"mech")
        k.pop()


def cast_block(k, lo, hi, broken=False):
    # Each corner is chamfered independently. Missing shoulders expose the tie bars.
    x,y,z = (lo+hi)/2
    w,h,d = (hi-lo)/2
    k.push((x, y, z))
    bevel = min(.065, w*.21, d*.22, h*.25)
    def ring(level, inset, chips):
        a,b = w-inset, d-inset
        i,j,l,m = chips
        return [V(u,level,v) for u,v in ((-a+i,-b),(a-j,-b),(a,-b+j),(a,b-l),(a-l,b),(-a+m,b),(-a,b-m),(-a,-b+i))]
    cuts = k.g.uniform(.68,1.5,4)*bevel
    if k.far:
        k.box((-w,-h,-d),(w,h,d),0,"cast")
        k.pop()
        return
    crown = cuts.copy()
    crown[1] = min(w,d)*(.82 if broken else .46)
    crown[3] = min(w,d)*.37
    rings = [ring(-h,bevel,cuts),ring(-h+bevel,0,cuts),
             ring(h-min(.28,h*.8),0,cuts),ring(h-bevel,0,crown),ring(h,bevel,crown)]
    if broken and h > .47:
        # Retain a full-height bearing surface, with a snapped shoulder and
        # aggregate breaking out across both faces of the opposite end.
        side = k.g.choice(SIDES)
        bite = min(.36, w*.58)
        for layer in rings[-2:]:
            for corner in layer:
                if corner[0]*side > 0:
                    corner[0] -= side*bite
                    corner[1] -= min(.18, h*.24)
        scar = []
        for fraction, depth in ((.18,.02), (.32,.24), (.38,.11), (.42,.36), (.67,.19), (.72,.03)):
            layer = ring(-h+2*h*fraction,0,cuts)
            for corner in layer:
                if corner[0]*side < 0:
                    corner[0] += side*depth*min(w,.54)
                    corner[1] += k.g.uniform(-.02,.02)
            scar.append(layer)
        rings[2:3] = scar + [ring(h*.54,0,cuts),ring(h*.61,0,cuts*1.5)]
        for zbar in (-d*.58,d*.58):
            p = V(side*(w-bite*.44),h*.50,zbar)
            k.tube([p-Y*.14,p,p+Y*.23+side*X*.04,p+Y*(h*.5+.17)+side*X*.17],.021,"mud",7,caps=True)
            p = V(-side*(w-.042),-h*.72,zbar)
            k.tube([p,p+Y*.72*h-X*side*.037,p+Y*1.29*h],.018,"mud",7,caps=True)
    k.loft(rings, "cast")
    if broken:
        for p in [V(w*.68,h,-d*.76), V(w*.47,h,-d*.74)]:
            k.tube([p-Y*min(.54*h,.68),p+Y*.055,p+Y*k.g.uniform(.09,.19)+X*.14],.015,"mud",7,caps=True)
    else:
        for s in SIDES:
            k.grip((s*w*.55-.06,h-.016,0),(s*w*.55+.06,h-.016,0),Y,.018,.068)
    for s in SIDES:
        k.push(yaw=90*(s+1))
        for height in np.linspace(-h*.35,h*.45,max(1,int(h*2.8))):
            if y+height < -.12:
                continue
            for px in (-w*.49,w*.49):
                p = V(px,height,d)
                k.turned(p,Z,[(0,.045),(.008,.038),(.008,.024),(.003,.024),(.003,0,"black")],"mud",10)
        if w>.43 and not broken:
            k.beam((-w+.12,.01,d),(w-.12,.01,d),.022,.026,"cast",c=.006)
        k.pop()
    k.pop()


def concrete(k, name):
    if name.endswith("breaker"):
        base = V(.238,.44,0)
        for axis in (Y,-X-.54*Y,V(.56,-.54,.83),V(.56,-.54,-.83)):
            end = base + axis*(1.42 if axis is Y else 1.20)
            k.beam(base-axis*.19,end,.88,.83,"cast",up=Z if axis is Y else Y,w2=.57,h2=.56,c=.095)
            if not k.far:
                k.beam(end-axis*.2,end-axis*.15,.64,.63,"cast",up=Z if axis is Y else Y,c=.094)
                k.drum(end-axis*.01,end+axis*.012,.068,"mud",n=12)
        if not k.far:
            k.eyelet((.238,1.851,0),Y,X,.054)
    elif name.endswith("slab"):
        for s in SIDES:
            k.push((s*.445,0,-s*.39),yaw=s*5)
            cast_block(k,V(-1.026,-.30,-.42),V(1.026,.37,.42))
            k.push((0,.38,0),yaw=-s*9)
            cast_block(k,V(-1.034,-.015,-.39),V(1.034,.66,.39),True)
            k.pop()
            k.pop()
    else:
        for i,(lo,hi,*_) in enumerate(BOUNDS[name]):
            lo,hi = V(*lo),V(*hi)
            if name.endswith("concrete_f") and i%2:
                lo[1] = 1.107
            if name.endswith("sinker_c") or name.endswith("barrier"):
                cast_block(k,lo,V(hi[0],.32,hi[2]))
                lo = V(lo[0]+.075,.303,lo[2]+.087)
                hi -= V(.075,0,.087)
            cast_block(k,lo,hi,"concrete" in name)


def machine(k, name):
    if name.endswith("boiler"):
        k.drum((-1.67,.72,0),(1.67,.72,0),1.115,"shell",.085,36)
        for s in SIDES:
            p = V(1.66*s,.72,0)
            k.drum(p,p+X*s*.096,.93,"slate",.035,32)
            k.hatch(p+X*s*.096,X*s,Y,1.07,1.18,"shell",cut=.21)
            k.turned((s*1.12,.72,0),X,[(-.11,1.10),(-.09,1.173),(.09,1.173),(.11,1.10)],"mech",32)
            if not k.far:
                for a in np.linspace(-.43,3.58,14):
                    k.bolt(p+X*s*.096+.824*(Y*math.sin(a)+Z*math.cos(a)),X*s,.043)
                k.tube([V(s*.8,1.77,0),V(s*.8,1.89,0),V(s*.8,1.89,s*1.16),V(s*.8,-.27,s*1.16)],.064,"steel",10,4)
                k.vent((0,.67,s*1.11),Z*s,Y,.86,.48,6,.092)
    elif name.endswith("junction_box"):
        k.box((-.69,-.20,-.48),(.69,1.62,.48),.048,"slate")
        k.box((-.78,1.57,-.56),(.78,1.69,.56),.034,"shell")
        for s in SIDES:
            k.hatch((s*.32,.82,.478),Z,Y,.58,1.29,"shell")
            k.vent((s*.687,1.12,0),X*s,Y,.61,.42)
            if not k.far:
                k.tube([V(.66*s,.57,.14),V(.776*s,.57,.14),V(.776*s,-.18,.15)],.043,"rubber",8,4)
        k.hatch((0,.86,-.48),-Z,Y,1.13,1.24)
    elif name.endswith("ship_engine"):
        k.box((-1.27,-.27,-.58),(1.27,.31,.58),.054,"slate")
        k.box((-1.05,.23,-.43),(1.05,1.14,.43),.059,"mech")
        for s in SIDES:
            k.hub((1.115*s,.67,0),X,.49,.37,n=18)
            k.drum((-.95,.813,s*.515),(.95,.813,s*.515),.093,"slate",n=12)
        for x in np.linspace(-.81,.81,5):
            k.box((x-.19,1.07,-.48),(x+.19,1.41,.48),.035,"shell")
            k.box((x-.17,1.39,-.39),(x+.17,1.53,.39),.025,"slate")
            if not k.far:
                for s in SIDES:
                    k.tube([V(x,1.28,s*.44),V(x,1.28,s*.56),V(x,.826,s*.56)],.062,"steel",8,4)
                    k.bolt((x,1.53,s*.29),Y,.037)
                    k.hatch((x,.512,s*.429),Z*s,Y,.292,.29)
    elif name.endswith("pump"):
        k.box((-1.17,-.2,-.56),(1.17,.28,.56),.032,"slate")
        k.hub((-.614,.635,0),X,.501,1.15,8,"shell")
        k.drum((-.08,.64,0),(.52,.64,0),.215,"steel")
        k.drum((.28,.64,0),(.875,.64,0),.548,"shell",.06,32)
        k.drum((.83,.64,0),(1.17,.64,0),.27)
        flange(k,V(1.16,.64,0),X,.34)
        k.box((-.91,.94,-.25),(-.42,1.19,.25),.034,"shell")
        for s in SIDES:
            k.beam((.07,.245,.47*s),(.43,.60,.37*s),.108,.145,"mech",c=.016)
    else:
        k.drum((0,-.2,0),(0,1.13,0),.319,"shell",n=24)
        k.drum((-.5,.686,0),(.5,.686,0),.298,"slate")
        for s in SIDES:
            flange(k,V(.51*s,.686,0),X*s,.395)
        k.hub((0,1.11,0),Y,.358,.25,2)
        k.drum((0,1.19,0),(0,1.59,0),.072,"steel")
        wheel = [V(.35*math.cos(a),1.53,.35*math.sin(a)) for a in np.linspace(0,math.tau,33)]
        k.tube(wheel,.036,"slate",8)
        for q in wheel[:-1:4] if not k.far else ():
            k.beam((0,1.472,0),q,.037,.036,"steel")


def build(name):
    for far in (False,True):
        k = Prop(seed=100+list(BOUNDS).index(name), far=far)
        if "pipe_" in name:
            pipe(k,name)
        elif "container" in name:
            freight(k,name.endswith("open"))
        elif any(part in name for part in ("sinker","breaker","concrete","slab","barrier")):
            concrete(k,name)
        else:
            machine(k,name)
        k.save(name)


if __name__ == "__main__":
    for name in sys.argv[1:] or BOUNDS:
        build(name)

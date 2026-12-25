"""Back-to-back frames: moves arms and legs through wide sweeps in small steps and looks for jumps: python sweep.py FILE"""
import sys; sys.path.insert(0, "/tmp/a/src")
import glbpose as G, rig, numpy as np
js, pcs, im = G.read(sys.argv[1]); P = np.concatenate([p[1][::9] for p in pcs]); W = np.concatenate([p[5][::9] for p in pcs]); nm = np.concatenate([[rig.ORDER[i] for i in p[5][::9].argmax(1)] for p in pcs])
both, arm, leg, spine, head, clav = G.both, G.arm, G.leg, G.spine, G.head, G.clav; S = lambda s: 1 if s == "L" else -1
def d(a, b): a, b = np.radians(a), np.radians(b); return (np.cos(b) * np.sin(a), -np.cos(b) * np.cos(a), np.sin(b))      # a: 0 ahead, 90 out; b: up
mv = {
 "raise ahead": lambda t: both(lambda s: arm(s, np.array(d(8, -85 + 165 * t)) * [S(s), 1, 1], 20 + 40 * t, pole=np.array(d(8, 5 + 165 * t)) * [S(s), 1, 1])),
 "raise out": lambda t: both(lambda s: {**clav(s, 20 * t), **arm(s, np.array(d(85, -80 + 150 * t)) * [S(s), 1, 1], 20)}),
 "swing across": lambda t: both(lambda s: arm(s, np.array(d(95 - 130 * t, -10)) * [S(s), 1, 1], 10 + 90 * t, pole=(-S(s) * .7, -.4, .6))),
 "elbow": lambda t: both(lambda s: arm(s, (.1 * S(s), 0, -1), 150 * t)),
 "leg up": lambda t: both(lambda s: leg(s, -30 + 140 * t, 20 + 110 * t, 5, 10)),
 "leg out": lambda t: leg("L", 20, 20, 50 * t), "look": lambda t: head(-75 + 150 * t, 30 - 60 * t), "bend": lambda t: spine(-20 + 70 * t, -40 + 80 * t)}
N = 90
for k, f in mv.items():
    Q = [rig.skin(P, W, rig.pose(f(i / N))) for i in range(N + 1)]; v = np.array([np.linalg.norm(b - a, axis=1) for a, b in zip(Q, Q[1:])]); j = np.abs(np.diff(v, axis=0)); i, p = np.unravel_index(j.argmax(), j.shape); st, sp = np.unravel_index(v.argmax(), v.shape)
    print(f"{k:13s} fastest {v.max() * 1000:5.1f} mm a frame ({nm[sp]}, frame {st})   biggest change of speed {j.max() * 1000:5.2f} mm ({nm[p]}, frame {i})")

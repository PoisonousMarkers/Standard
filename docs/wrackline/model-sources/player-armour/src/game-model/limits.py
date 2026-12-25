"""The room guns need, measured on a file: python limits.py FILE.glb"""
import sys
sys.path.insert(0, "/tmp/a/src")
import glbpose, rig, numpy as np
js, pcs, _ = glbpose.read(sys.argv[1])
G = [(n, rig.b2g(P), W) for n, P, N, uv, t, W, m in pcs]
def pick(js_, f):
    out = []
    for n, P, W in G:
        k = np.isin(np.array(rig.ORDER)[W.argmax(1)], js_) & f(P)
        out.append(P[k])
    return np.concatenate(out)
trunk = ["chest", "spine2", "spine", "pelvis", "neck", "clav_R", "clav_L"]
q = pick(trunk, lambda P: (abs(P[:, 0]) > .12) & (abs(P[:, 0]) < .21) & (P[:, 1] > 1.30) & (P[:, 1] < 1.43)); print("butt pocket: hard as far ahead as z", q[:, 2].min().round(3), "(asked -0.11)")
for x in (.12, .13, .14, .15, .16, .17): 
    k = q[abs(abs(q[:, 0]) - x) < .005]; print("   x", x, k[:, 2].min().round(3) if len(k) else None, end="")
print()
q = pick(["plate_shoulder_R"], lambda P: P[:, 0] > 0); print("shoulder cap x", q[:, 0].min().round(3), q[:, 0].max().round(3))
q = pick(["head"], lambda P: P[:, 1] < 1.62); print("helmet half width below 1.62:", abs(q[:, 0]).max().round(3), "(.125) lowest", q[:, 1].min().round(3), "(1.50)")
for nm, j, a, b, lim in (("upper arm", ["arm_R", "arm_twist_R"], "arm_R", "fore_R", 6.5), ("forearm", ["fore_R", "fore_twist_R"], "fore_R", "hand_R", 5.5)):
    A, B = rig.b2g(rig.POS[a]), rig.b2g(rig.POS[b]); u = (B - A) / np.linalg.norm(B - A); q = pick(j, lambda P: P[:, 0] > 0); t = (q - A) @ u; r = np.linalg.norm(q - A - t[:, None] * u, axis=1)
    print(nm, "largest radius cm by tenths", [round(float(r[(t / np.linalg.norm(B - A) > i / 5) & (t / np.linalg.norm(B - A) <= (i + 1) / 5)].max(initial=0)) * 100, 1) for i in range(5)], "asked", lim)
q = pick(trunk, lambda P: (P[:, 1] < 1.30) & (P[:, 1] > 1.17)); print("chest front below the pocket z", q[:, 2].min().round(3), "(-0.15)")
q = pick(trunk, lambda P: (P[:, 1] < 1.17) & (P[:, 1] > 1.04)); print("belly z", q[:, 2].min().round(3), "(-0.13)")
q = pick(["plate_hip_R", "pelvis", "pouch_R", "thigh_R"], lambda P: (P[:, 1] > .85) & (P[:, 1] < 1.05)); print("hips x", q[:, 0].max().round(3), "(.22)")
q = pick(trunk, lambda P: P[:, 1] > 1.1); print("back z", q[:, 2].max().round(3), "(+.14)")
q = np.concatenate([P for n, P, W in G]); print("box", q.min(0).round(3), q.max(0).round(3))

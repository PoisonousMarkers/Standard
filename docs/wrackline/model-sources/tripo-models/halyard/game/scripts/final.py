"""Step 3: paints the pictures and writes the game file from built.blend and bakes.npz. final.py out.glb"""
import sys, os, math
sys.path[:0]=["/root/work/gk","/root/work/halyard"]
import bpy, numpy as np
from PIL import Image, ImageFilter
bpy.ops.wm.open_mainfile(filepath="/root/work/halyard/built.blend")
import gk
from gk import *
OUT = sys.argv[1]
B = dict(np.load("/root/work/halyard/bakes.npz")); names = [str(n) for n in B["names"]]; size = B["pair"].shape[0]
srgb = lambda c: np.where(c <= .0031308, c * 12.92, 1.055 * np.maximum(c, 1e-9) ** (1/2.4) - .055)
P, W, kind, colour, pair = B["place"], B["was"], B["kind"], srgb(B["colour"]), B["pair"]; used = pair >= 0
# ---- fine grain in space (no seams): value noise
def noise(p, s, seed):
    q = p / s; i = np.floor(q).astype(np.int64); f = q - i; f = f*f*(3-2*f); out = 0
    for k in range(8):
        o = np.array([k & 1, k >> 1 & 1, k >> 2 & 1]); h = i + o; n = (h[:,0]*73856093 ^ h[:,1]*19349663 ^ h[:,2]*83492791 ^ seed*2654435761) & 0xffffffff; n = ((n ^ n >> 15) * 2246822519) & 0xffffffff; n = ((n ^ n >> 13) * 3266489917) & 0xffffffff
        out = out + ((n ^ n >> 16) & 0xffff) / 65535. * np.prod(np.where(o, f, 1-f), 1)
    return out
# ---- which paint a texel carries: straight from the material of the solid it belongs to
SH, GR, RB = 1, 2, 3
# on the big solids the light mesh knows best which face is wall and which is skin: the dense one is only asked for engraved parts
PC = {n: i for i, n in enumerate(names)}; LC = srgb(np.maximum(B["lmc"], 0))[np.maximum(B["lm"], 0)]; LN = B["lmn"][np.maximum(B["lm"], 0)]; big_ = used & np.isin(pair, [PC["body"], PC["sight"], PC["magazine"]]) & (LC.max(2) > 0) & (LN != "flat_lamp")
say(f"paint taken from the light mesh where they differ: {(big_ & (np.abs(LC - colour).max(2) > .01)).sum() / used.sum():.2%}"); colour = np.where(big_[:,:,None], LC, colour); rk = {n: i for i, n in enumerate(B["lmn"])}
HX = lambda t: np.array([int(t[i:i+2],16)/255 for i in (1,3,5)]); near = lambda t: np.abs(colour - HX(t)).max(2) < .012
cls = np.zeros(pair.shape, int); cls[near("#B4B3AA")] = SH; cls[near("#2E3032")] = GR; cls[near("#1B1C1D") | near("#232526")] = RB; cls *= used
A, O = colour.reshape(-1,3).copy(), np.zeros((size*size,3)); O[:,1:] = kind.reshape(-1,3)[:,1:]
u = np.flatnonzero(used.ravel()); pw = P.reshape(-1,3)[u]; pu = pw + pair.ravel()[u][:,None] * .37; cl = cls.ravel()[u]
nz = B["nor"].reshape(-1,3)[u]; nz = nz[:,2] / (np.linalg.norm(nz, axis=1) + 1e-9)
ao = np.asarray(Image.fromarray((np.clip(B["ao"],0,1)*255).astype(np.uint8)).resize((size,size), Image.BICUBIC), np.float32)/255; ao_ = ao.ravel()[u]
ss = lambda a_, b_, v_: (lambda t: t*t*(3-2*t))(np.clip((v_ - a_) / (b_ - a_), 0, 1))
fine, mid, big = noise(pu, .0009, 1), noise(pu, .006, 2), noise(pu, .035, 3)
O[u,1] = np.select([cl == SH, cl == GR, cl == RB], [.50, .47, .80], O[u,1])
A[u] *= (1 + .030*(fine-.5) + .035*(mid-.5) + .08*(big-.5))[:,None]; O[u,1] += .06*(fine-.5) + .12*(mid-.5) + .10*(big-.5)
sh, gr, rb = cl == SH, cl == GR, cl == RB
# rain streaks: thin, long, only on what stands upright; as in the reference
run = noise(pw * [1, 1, .045], .0030, 21)*.6 + noise(pw * [1, 1, .06], .0013, 22)*.4; where_ = ss(.42, .72, noise(pw * [1, 1, .5], .024, 23)); side_ = 1 - ss(.35, .75, np.abs(nz))
f = sh * side_ * ss(.50, .78, run) * where_ * .34; A[u] = A[u] * (1 - f[:,None]) + HX("#5A5247") * f[:,None]; O[u,1] += f * .3
# old paint a little uneven in tone
f = sh * (noise(pu, .018, 24)*.6 + noise(pu, .007, 25)*.4 - .5) * .09; A[u] *= (1 + f[:,None] * [1, 1, 1.25])
# dry brown dust on what faces up, on the rubber and in the corners
cloud = noise(pw, .030, 11)*.5 + noise(pw, .012, 12)*.3 + noise(pw, .004, 13)*.2; dark_ = gr | rb
w_ = ss(.45, .95, nz) * ss(.38, .66, cloud) * np.where(dark_, .60, .26); w_ = np.maximum(w_, (rb & (pw[:,1] > .10)) * ss(.42, .72, cloud*.6 + noise(pw * [1, 1, .25], .010, 14)*.4) * .45)
w_ = np.maximum(w_, (sh | dark_) * ss(.55, .97, 1 - ao_) * (.2 + .8*ss(.35, .65, cloud)) * np.where(dark_, .42, .38)); w_ *= ~(O[u,2] > .5)
dust = HX("#6B5740") * np.where(dark_, .74, 1.0)[:,None]; A[u] = A[u] * (1 - w_[:,None]) + dust * w_[:,None]; O[u,1] = O[u,1] * (1 - w_) + .86 * w_
# edges: rubbed a little lighter on the dark parts, worn to the primer in a few short places on the shell. The rounded edges show in the normal picture
N0 = B["normal"].reshape(-1,3)[u]; dev = 1 - (N0[:,2] * 2 - 1); edge = ss(.015, .10, dev) * (ao_ > .55); bite = noise(pw, .0042, 31)*.6 + noise(pw, .0016, 32)*.4
f = edge * gr * (.10 + .55 * ss(.52, .68, bite)); A[u] = A[u] * (1 - f[:,None]) + HX("#6E7276") * f[:,None]; O[u,1] -= f * .12
f = edge * sh * ss(.60, .66, bite) * .75; A[u] = A[u] * (1 - f[:,None]) + HX("#77736A") * f[:,None]
# fine stipple on the grip panels
O[u,1] = np.clip(O[u,1], .25, .95)
A, O = A.reshape(size,size,3), O.reshape(size,size,3); O[:,:,0] = ao
N = B["normal"]
from scipy.ndimage import distance_transform_edt
def grow(a, m): j = distance_transform_edt(~m, return_distances=False, return_indices=True); return a[j[0], j[1]]
A, O[:,:,1:] = grow(A, used), grow(O[:,:,1:], used)
L_ = np.linalg.norm(N*2-1, axis=2); good = (L_ > .7) & (N[:,:,2] > .5) & used; say(f"normals missing {(used & ~good).sum()/used.sum():.1%}"); N[used & ~good & ~(L_ > .7)] = (.5,.5,1); N = grow(N, used)
u8 = lambda a: (np.clip(a,0,1)*255+.5).astype(np.uint8)
pics = dict(albedo=u8(A), orm=u8(np.clip(O,0,1)), normal=u8(N))
for k, a in pics.items(): Image.fromarray(a).save(f"/root/work/halyard/hal_{k}.png")
sk = skeleton("/mnt/project-files/art/wrackline/codex-guns/v02/files/halyard.glb")
JOINT = dict(body="receiver", bolt="bolt", barrel="receiver", sight="sight", magazine="magazine")
write(OUT, sk, [(k, D.objects[k + "_g"], JOINT[k], None, None) for k in JOINT], {"albedo": jpeg(pics["albedo"],93), "orm": jpeg(pics["orm"],91), "normal": jpeg(pics["normal"],95)}, "halyard", 1.3518, (0,-.0318,.0565))

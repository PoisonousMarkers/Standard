"""python flick.py <robot> <tag>: per clip, brightness jumps between neighbouring frames, and frames whose change stands out from its neighbours."""
import sys, glob
import numpy as np
from PIL import Image
for a in sys.argv[2:]:
    fs = sorted(glob.glob(f"/home/user/w/out/anim/{a}_{sys.argv[1]}/*.png"))
    im = [np.asarray(Image.open(f).convert("L").resize((212, 120), Image.BOX), dtype=np.float32) for f in fs]
    no = [int(f[-8:-4]) for f in fs]
    d = np.array([np.abs(b - c).mean() if n2 == n1 + 1 else np.nan for b, c, n1, n2 in zip(im, im[1:], no, no[1:])])
    br = np.array([i.mean() for i in im])
    med = np.array([np.nanmedian(d[max(0, i - 4):i + 5]) for i in range(len(d))])
    odd = [(no[i + 1], round(float(d[i]), 2), round(float(med[i]), 2)) for i in range(len(d)) if d[i] > 1.6 * med[i] + .3]
    # there and back again: frame i differs from both neighbours more than they differ from each other
    pop = [no[i] for i in range(1, len(im) - 1) if no[i + 1] - no[i - 1] == 2 and np.abs(im[i] - (im[i - 1] + im[i + 1]) / 2).mean() > .75 * np.abs(im[i + 1] - im[i - 1]).mean() + .15]
    print(a, len(im), "frames, change mean %.2f max %.2f, brightness %.1f..%.1f (step max %.2f)" % (np.nanmean(d), np.nanmax(d), br.min(), br.max(), np.abs(np.diff(br)).max()), "jumps", odd, "pops", pop)

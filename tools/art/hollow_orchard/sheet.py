import sys, os
from PIL import Image
out = sys.argv[1]; files = sys.argv[2:]
ims = [Image.open(f).convert("RGB") for f in files]
s = 560
cols = min(3, len(ims)); rows = (len(ims)+cols-1)//cols
sheet = Image.new("RGB", (cols*s, rows*s), "white")
for i, im in enumerate(ims):
    im = im.resize((s, s))
    sheet.paste(im, ((i%cols)*s, (i//cols)*s))
sheet.save(out)

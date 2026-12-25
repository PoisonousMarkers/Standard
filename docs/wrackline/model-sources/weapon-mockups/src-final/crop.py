"""python crop.py out.jpg img.png x0 y0 x1 y1 (fractions) ... : enlarged cut-outs side by side"""
import sys
from PIL import Image
a=sys.argv[2:];f=[]
while a:
    i=Image.open(a[0]).convert("RGB");x0,y0,x1,y1=map(float,a[1:5]);a=a[5:]
    c=i.crop((int(x0*i.width),int(y0*i.height),int(x1*i.width),int(y1*i.height)));c=c.resize((900,int(900*c.height/c.width)),Image.LANCZOS);f.append(c)
n=2 if len(f)>1 else 1;rows=[f[i:i+n] for i in range(0,len(f),n)];H=[max(c.height for c in r) for r in rows]
s=Image.new("RGB",(900*n,sum(H)));y=0
for r,h in zip(rows,H):
    for k,c in enumerate(r): s.paste(c,(900*k,y))
    y+=h
s.save(sys.argv[1],quality=90)

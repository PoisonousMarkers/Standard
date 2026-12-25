"""python sheet_quick.py out.jpg cols a.png b.png ... : contact sheet to look at"""
import sys
from PIL import Image
o,c=sys.argv[1],int(sys.argv[2]);f=[Image.open(p).convert("RGB") for p in sys.argv[3:]]
w,h=max(i.width for i in f),max(i.height for i in f)
s=Image.new("RGB",(c*w,-(-len(f)//c)*h))
for k,i in enumerate(f): s.paste(i,(k%c*w,k//c*h))
s.save(o,quality=90)

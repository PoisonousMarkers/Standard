import sys
from PIL import Image
f,x,y,w,h,o=sys.argv[1:]
x,y,w,h=map(int,(x,y,w,h)); Image.open(f).crop((x,y,x+w,y+h)).resize((w*2,h*2),3).save(o,quality=92)

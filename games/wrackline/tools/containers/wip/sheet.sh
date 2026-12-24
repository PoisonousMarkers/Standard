#!/bin/bash
# sheet.sh OUT.jpg : shut and open of all twelve, from the game
cd /home/user/standard/build/render/bin; mkdir -p /tmp/cont/sheet
one() { k=$1; timeout 250 xvfb-run -a ./wrackline --loot --loot-shot $((50+k)) --size 960 800 --hidden --novsync --frames 30 --capture /tmp/cont/sheet/$k.a.png >/dev/null 2>&1
 timeout 250 xvfb-run -a ./wrackline --loot --loot-shot $((50+k)) --size 960 800 --hidden --novsync --frames 330 --capture /tmp/cont/sheet/$k.b.png >/dev/null 2>&1; }
for k in ${KS:-0 1 2 3 4 5 6 7 8 9 10 11}; do one $k & [ $((k%2)) = 1 ] && wait; done; wait
/tmp/bl/bin/python -I - "$1" <<'P'
import sys,json,re
from PIL import Image,ImageDraw,ImageFont
d=json.loads(re.sub(r'^\s*//.*$','',open('/home/user/standard/games/wrackline/assets/data/containers.json').read(),flags=re.M))
W,H,g,t=600,500,10,44
f=ImageFont.truetype('/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf',24)
s=Image.new('RGB',(3*(2*W+g)+4*g*2,4*(H+t+g)+g),(24,25,26)); dr=ImageDraw.Draw(s)
for k,(i,c) in enumerate(d.items()):
    x=2*g+k%3*(2*W+3*g); y=g+k//3*(H+t+g)
    dr.text((x+4,y+8),c['name'],font=f,fill=(225,223,215))
    for n,z in enumerate('ab'): s.paste(Image.open(f'/tmp/cont/sheet/{k}.{z}.png').convert('RGB').resize((W,H),Image.LANCZOS),(x+n*(W+4),y+t))
s.save(sys.argv[1],quality=92); print(s.size)
P

#!/bin/bash
# shots.sh KIND OUT "N:F ..." with my json, own glb dir /tmp/h/cabinets/b
kind=$1; out=$2; cd /home/user/standard/build/render/bin || exit 1
k=$(python3 -c "
import re,json,sys
d=json.loads(re.sub(r'^\s*//.*$','',open('/tmp/h/cabinets/my.json').read(),flags=re.M));print(list(d).index(sys.argv[1]))" $kind)
exec 9>/tmp/gl.lock; flock -w 280 9 || { echo no lock; exit 1; }
cp /tmp/h/cabinets/b/$kind.glb wrackline_assets/models/props/
cp wrackline_assets/data/containers.json /tmp/h/cabinets/_cj; cp /tmp/h/cabinets/my.json wrackline_assets/data/containers.json
i=0; for q in $3; do n=${q%:*}; f=${q#*:}; timeout 200 xvfb-run -a ./wrackline --loot --loot-shot $((n+k)) --size 1000 700 --hidden --novsync --frames $f --capture /tmp/h/cabinets/_s$i.png >/tmp/h/cabinets/_log 2>&1 || tail -3 /tmp/h/cabinets/_log; i=$((i+1)); done
cp /tmp/h/cabinets/_cj wrackline_assets/data/containers.json
/tmp/bl/bin/python -I - $i $out <<'P'
import sys
from PIL import Image
n=int(sys.argv[1]); c=min(3,n) if n!=4 else 2
s=Image.new('RGB',(1000*c,700*((n+c-1)//c)))
for i in range(n): s.paste(Image.open(f'/tmp/h/cabinets/_s{i}.png').convert('RGB'),(i%c*1000,i//c*700))
s.save(sys.argv[2],quality=90)
P

#!/bin/bash
# gl1.sh KIND OUT [shots "N:F ..."]: as /tmp/gl.sh, but one picture at a time (two games and a bake don't fit into memory). J=file: another containers.json for the time of the pictures
kind=$1; out=$2; shots=${3:-"50:25 90:25 30:170 70:170"}; cd /home/user/standard/build/render/bin || exit 1
src=${J:-/home/user/standard/games/wrackline/assets/data/containers.json}
k=$(python3 -c "
import re,json,sys
d=json.loads(re.sub(r'^\s*//.*$','',open('$src').read(),flags=re.M));print(list(d).index(sys.argv[1]))" $kind)
t=$(mktemp -d); i=0
for q in $shots; do n=${q%:*}; f=${q#*:}
  for try in 1 2 3; do
    ( flock -w 400 9 || exit 1; cp $src wrackline_assets/data/containers.json; cp ${GLB:-/tmp/cont/b}/$kind.glb wrackline_assets/models/props/
      timeout 200 xvfb-run -a ./wrackline --loot --loot-shot $((n+k)) --size 1000 700 --hidden --novsync --frames $f --capture $t/$i.png >$t/log 2>&1
      cp /home/user/standard/games/wrackline/assets/data/containers.json wrackline_assets/data/ ) 9>/tmp/gl.lock
    [ -f $t/$i.png ] && break; echo "again $q"; sleep 5
  done; i=$((i+1)); done
/tmp/bl/bin/python -I - $t $i $out <<'P'
import sys,os
from PIL import Image
t,n,o=sys.argv[1],int(sys.argv[2]),sys.argv[3]; c=2 if n>1 else 1
s=Image.new('RGB',(1000*c,700*((n+c-1)//c)))
for i in range(n):
    p=f'{t}/{i}.png'
    if os.path.exists(p): s.paste(Image.open(p).convert('RGB').resize((1000,700)),(i%c*1000,i//c*700))
s.save(o,quality=92)
P
rm -r $t

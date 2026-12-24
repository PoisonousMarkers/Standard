#!/bin/sh
# gl1.sh kind "shot:frames ..." out: pictures from the game, one after another (two at once don't fit in the memory)
cd /home/user/standard/build/render/bin || exit 1
exec 9>/tmp/gl.lock; flock 9
W=/home/user/standard/games/wrackline/assets/data/containers.json
k=$(python3 -c "
import re,json,sys
d=json.loads(re.sub(r'^\s*//.*$','',open('$W').read(),flags=re.M));print(list(d).index(sys.argv[1]))" $1)
t=/tmp/h/steelbox/g; mkdir -p $t; rm -f $t/*
mkdir -p wrackline_assets/models/props; cp /tmp/cont/b/$1.glb wrackline_assets/models/props/; cp $W wrackline_assets/data/
i=0
for q in $2; do
 timeout 200 xvfb-run -a ./wrackline --loot --loot-shot $((${q%:*}+k)) --size 1000 700 --hidden --novsync --frames ${q#*:} --capture $t/$i.png >$t/log 2>&1 || tail -3 $t/log
 i=$((i+1))
done
/tmp/bl/bin/python -I - $t $i $3 <<'P'
import sys,os
from PIL import Image
n=int(sys.argv[2]); a=Image.new('RGB',(2000,700*((n+1)//2)))
for i in range(n):
    f=f'{sys.argv[1]}/{i}.png'
    if os.path.exists(f): a.paste(Image.open(f).convert('RGB').resize((1000,700)),(i%2*1000,i//2*700))
a.save(sys.argv[3],quality=92)
P

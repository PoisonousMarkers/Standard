#!/bin/sh
# shot.sh kind out.jpg "view:frames ..." : one game at a time, two together don't fit in the memory
cd /home/user/standard/build/render/bin || exit 1
exec 9>/tmp/gl.lock; flock -w 400 9 || exit 1
K=$1; O=$2; k=$([ $1 = safe ] && echo 11 || echo 0); t=$(mktemp -d)
cp /tmp/cont/b/$K.glb wrackline_assets/models/props/; cp /home/user/standard/games/wrackline/assets/data/containers.json wrackline_assets/data/
n=0; for s in $3; do v=${s%:*}; f=${s#*:}; timeout 150 xvfb-run -a ./wrackline --loot --loot-shot $((v+k)) --size 1000 700 --hidden --novsync --frames $f --capture $t/$n.png >$t/log 2>&1 || tail -2 $t/log; n=$((n+1)); done
/tmp/bl/bin/python -I - $t $O <<'P'
import sys,glob
from PIL import Image
f=sorted(glob.glob(sys.argv[1]+'/*.png'));a=Image.new('RGB',(2000,700*((len(f)+1)//2)))
for i,n in enumerate(f): a.paste(Image.open(n).convert('RGB').resize((1000,700)),(i%2*1000,i//2*700))
a.save(sys.argv[2],quality=92)
P
rm -r $t

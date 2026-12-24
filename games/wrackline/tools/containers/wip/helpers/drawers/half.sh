#!/bin/sh
# half.sh kind frames... : half-open moments from the left corner, one sheet
cd /home/user/standard/build/render/bin; k=$(grep -o '^  "[a-z_]*": {' ../../../games/wrackline/assets/data/containers.json | grep -n "\"$1\"" | cut -d: -f1); k=$((k-1)); kind=$1; shift
exec 9>/tmp/gl.lock; flock 9; cp /tmp/cont/b/$kind.glb wrackline_assets/models/props/
i=0; for v in $@; do timeout 200 xvfb-run -a ./wrackline --loot --loot-shot $((${v%%/*}+k)) --size 1000 700 --hidden --novsync --frames ${v##*/} --capture /tmp/h/drawers/h$i.png >/dev/null 2>&1; i=$((i+1)); done
/tmp/bl/bin/python -I -c "
from PIL import Image
n=$i
a=Image.new('RGB',(2000,700*((n+1)//2)))
for i in range(n): a.paste(Image.open(f'/tmp/h/drawers/h{i}.png').convert('RGB').resize((1000,700)),(i%2*1000,i//2*700))
a.save('/tmp/h/drawers/half.jpg',quality=92)"

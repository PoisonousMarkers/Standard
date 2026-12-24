#!/bin/sh
# gl.sh kind [out]: shut from the right corner, handle, open from the front, open from the left, as one sheet from the game
cd /home/user/standard/build/render/bin || exit 1
exec 9>/tmp/gl.lock; flock 9
k=$(python3 -c "
import re,json,sys
d=json.loads(re.sub(r'^\s*//.*$','',open('/home/user/standard/games/wrackline/assets/data/containers.json').read(),flags=re.M));print(list(d).index(sys.argv[1]))" $1)
o=${2:-/tmp/cont/game_$1.jpg}; t=$(mktemp -d)
cp ${GLB:-/home/user/standard/games/wrackline/assets/models/props}/$1.glb /home/user/standard/games/wrackline/assets/data/containers.json $t/
mkdir -p wrackline_assets/models/props; cp $t/$1.glb wrackline_assets/models/props/; cp $t/containers.json wrackline_assets/data/
run() { timeout 200 xvfb-run -a ./wrackline --loot --loot-shot $1 --size ${4:-1000 700} --hidden --novsync --frames $2 --capture $t/$3.png >$t/log$3 2>&1 || tail -3 $t/log$3; }
run $((50+k)) 25 a & sleep 1; run $((90+k)) 25 b & wait; run $((30+k)) 170 c & sleep 1; run $((70+k)) 170 d & wait
/tmp/bl/bin/python -I - $t $o <<'P'
import sys
from PIL import Image
a=Image.new('RGB',(2000,1400))
for i,n in enumerate('abcd'): a.paste(Image.open(f'{sys.argv[1]}/{n}.png').convert('RGB').resize((1000,700)),(i%2*1000,i//2*700))
a.save(sys.argv[2],quality=92)
P
rm -r $t

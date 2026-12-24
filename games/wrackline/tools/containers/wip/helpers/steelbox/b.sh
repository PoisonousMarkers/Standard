#!/bin/sh
# b.sh kind size samples: bake only, no game
cd /home/user/standard/games/wrackline/tools/containers || exit 1
flock /tmp/bake.lock timeout ${4:-900} /tmp/bl/bin/python make.py bake $1 --size $2 --samples $3 --out /tmp/cont/b 2>&1 | grep -v "^Info\|Baking\|^$"
/tmp/bl/bin/python -I /tmp/tex.py /tmp/cont/b/$1.glb && cp /tmp/cont/tex0.png /tmp/h/steelbox/$1_0.png && cp /tmp/cont/tex1.png /tmp/h/steelbox/$1_1.png

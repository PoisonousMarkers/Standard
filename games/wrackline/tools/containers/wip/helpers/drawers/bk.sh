#!/bin/sh
# as /tmp/bk.sh, but takes the pictures one after the other: two games at once ran out of memory
cd /home/user/standard/games/wrackline/tools/containers || exit 1
s="--size 2048 --samples 4"; [ "$2" = quick ] && s="--size 1024 --samples 3"
flock /tmp/bake.lock timeout 560 /tmp/bl/bin/python make.py bake $1 $s --out /tmp/cont/b 2>&1 | grep -v "^Info\|Baking\|^$"
GLB=/tmp/cont/b /tmp/h/drawers/gl.sh $1

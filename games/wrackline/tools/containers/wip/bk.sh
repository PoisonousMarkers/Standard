#!/bin/sh
# bk.sh kind [quick]: bakes a container (quick: 1024 pictures, about 40 s; else 2048, about 170 s) into /tmp/cont/b and shows it in the game
cd /home/user/standard/games/wrackline/tools/containers || exit 1
s="--size 2048 --samples 4"; [ "$2" = quick ] && s="--size 1024 --samples 3"
flock /tmp/bake.lock timeout 560 /tmp/bl/bin/python make.py bake $1 $s --out /tmp/cont/b 2>&1 | grep -v "^Info\|Baking\|^$"
GLB=/tmp/cont/b /tmp/gl.sh $1 && echo "picture: /tmp/cont/game_$1.jpg"

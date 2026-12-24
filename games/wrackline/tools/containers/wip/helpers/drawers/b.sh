#!/bin/sh
# bake only; pictures come once the game runs again
cd /home/user/standard/games/wrackline/tools/containers
flock /tmp/bake.lock timeout 560 /tmp/bl/bin/python make.py bake $1 --size 1024 --samples 3 --out /tmp/h/drawers/b 2>&1 | grep -v "^Info\|Baking\|^$"

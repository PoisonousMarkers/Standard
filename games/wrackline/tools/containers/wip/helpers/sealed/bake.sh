#!/bin/sh
cd /home/user/standard/games/wrackline/tools/containers
s="--size 2048 --samples 4"; [ "$2" = quick ] && s="--size 1024 --samples 3"
flock -w 6000 /tmp/bake.lock timeout 1500 /tmp/bl/bin/python make.py bake $1 $s --out /tmp/cont/b 2>&1 | grep -v "^Info\|Baking\|^$" | tail -12

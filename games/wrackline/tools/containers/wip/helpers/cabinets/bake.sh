#!/bin/sh
cd /home/user/standard/games/wrackline/tools/containers || exit 1
s="--size ${3:-2048} --samples 4"; [ "$2" = quick ] && s="--size 1024 --samples 3"
mkdir -p /tmp/h/cabinets/b; date
flock /tmp/bake.lock timeout 900 /tmp/bl/bin/python make.py bake $1 $s --out /tmp/h/cabinets/b 2>&1 | grep -v "^Info\|Baking\|^$"
date

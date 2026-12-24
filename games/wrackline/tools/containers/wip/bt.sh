#!/bin/sh
# build then run tests: bt.sh <doctest args>
cd /home/user/standard || exit 1
flock /tmp/wl.lock sh -c 'cmake --build build/render --target wrackline wrackline_tests -j4 2>&1' > /tmp/bt.log
if [ $? -ne 0 ] || grep -q "FAILED:" /tmp/bt.log; then grep -E "error|FAILED:|undefined" -A3 /tmp/bt.log | grep -v ccache | cut -c1-300 | head -60; exit 1; fi
grep -E "games/.*warning" -A3 /tmp/bt.log | head -20
cd build/render/bin && ./wrackline_tests "$@" 2>&1 | grep -v "\[info\]\|\[warning\]" | cut -c1-300 | tail -${LINES_:-45}

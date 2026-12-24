cd /tmp/h/sealed
(./bake.sh safe; cp /tmp/cont/b/safe.glb safe_full.glb; ./shot.sh safe /tmp/cont/game_safe.jpg "50:25 90:25 30:170 70:170") >safe.log 2>&1 &
(./bake.sh sealed_case; cp /tmp/cont/b/sealed_case.glb case_full.glb; ./shot.sh sealed_case /tmp/cont/game_sealed_case.jpg "50:25 90:25 30:170 70:170") >case.log 2>&1 &
wait; echo done >done.txt

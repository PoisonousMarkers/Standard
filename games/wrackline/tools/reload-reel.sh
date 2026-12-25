#!/bin/sh
# Films every reload the old way (version 4's, with the Scupper's five single shells) and the new way, and
# puts the two side by side: reload-game.mp4 (the game's own camera) and reload-side.mp4 (from beside the
# player). See src/ReelScene.h.
#   games/wrackline/tools/reload-reel.sh <folder for the videos> [game|side]
# Needs the render build (build/render, or WRACKLINE=<program>), ffmpeg and, without a screen, xvfb.
# Thirty pictures a second, so the judder of the old one on a fast screen is not in it. The pictures go to
# /tmp/wrackline-reload (REEL_TMP). Without a graphics card: about 25 minutes for both.
set -e
[ -n "$1" ] || { sed -n '2,8s/^# \{0,1\}//p' "$0"; exit 2; }
mkdir -p "$1"
out=$(cd "$1" && pwd)
root=$(cd "$(dirname "$0")/../../.." && pwd)
app=${WRACKLINE:-$root/build/render/bin/wrackline}
tmp=${REEL_TMP:-/tmp/wrackline-reload}
export SD_GPU_DRIVER="${SD_GPU_DRIVER:-vulkan}"
shift

film() { # <old|new> <game|side>
    dir=$tmp/$1-$2
    rm -rf "$dir"
    mkdir -p "$dir"
    [ "$1" = old ] && old=--old || old=
    [ "$2" = side ] && side=--side || side=
    echo "filming the $1 reloads, $2 view"
    xvfb-run -a -s "-screen 0 1600x1000x24" "$app" --reel "$dir" --reloads --every 2 --hidden --novsync --size 800 450 $old $side \
        > "$dir/log.txt" 2>&1 || { tail -20 "$dir/log.txt"; exit 1; }
    grep -q 'reel: .* pictures' "$dir/log.txt" || { echo "the reel did not reach its end:"; tail -20 "$dir/log.txt"; exit 1; }
}

label() { echo "drawtext=text='$1':x=14:y=h-40:fontsize=24:fontcolor=white:box=1:boxcolor=black@0.6:boxborderw=8"; }

for view in ${*:-game side}; do
    film old "$view"
    film new "$view"
    ffmpeg -y -loglevel error -framerate 30 -i "$tmp/old-$view/%05d.png" -framerate 30 -i "$tmp/new-$view/%05d.png" -filter_complex \
        "[0]$(label 'Before')[a];[1]$(label 'New')[b];[a][b]hstack" \
        -c:v libx264 -crf 20 -pix_fmt yuv420p -movflags +faststart "$out/reload-$view.mp4"
    echo "$out/reload-$view.mp4"
done
sed -n 's/.*\] reel: //p' "$tmp"/new-*/log.txt | sort -u # the parts and when they start

#!/bin/sh
# Films the same run through the yard with version 3's movement and with the new one, and puts the two side
# by side: reel-game.mp4 (the game's own camera) and reel-side.mp4 (from beside the player). See src/ReelScene.h.
#   games/wrackline/tools/reel.sh <folder for the videos> [new] [game|side]
#   new      films only the new movement and takes version 3's pictures from last time: they stay the same
#            as long as the old way of moving, the models and the yard do
#   game, side  only that view
# Needs the render build (build/render, or WRACKLINE=<program>), ffmpeg and, without a screen, xvfb.
# The pictures go to /tmp/wrackline-reel (REEL_TMP), about 2.5 GB. Without a graphics card: about 40 minutes for everything.
set -e
[ -n "$1" ] || { sed -n '2,10s/^# \{0,1\}//p' "$0"; exit 2; }
mkdir -p "$1"
out=$(cd "$1" && pwd)
root=$(cd "$(dirname "$0")/../../.." && pwd)
app=${WRACKLINE:-$root/build/render/bin/wrackline}
tmp=${REEL_TMP:-/tmp/wrackline-reel}
export SD_GPU_DRIVER="${SD_GPU_DRIVER:-vulkan}"
width=800 height=450
shift
old=1 views=""
for a in "$@"; do
    case $a in
    new) old=0 ;;
    game|side) views="$views $a" ;;
    *) echo "what is '$a'?"; exit 2 ;;
    esac
done

film() { # <old|new> <game|side>
    dir=$tmp/$1-$2
    rm -rf "$dir"
    mkdir -p "$dir"
    set -- "$1" "$2" --reel "$dir" --hidden --novsync --size $width $height
    [ "$1" = old ] && set -- "$@" --old
    [ "$2" = side ] && set -- "$@" --side
    echo "filming $1, $2 view"
    shift 2
    xvfb-run -a -s "-screen 0 1600x1000x24" "$app" "$@" > "$dir/log.txt" 2>&1 || { tail -20 "$dir/log.txt"; exit 1; }
    grep -q 'reel: .* pictures' "$dir/log.txt" || { echo "the reel did not reach its end:"; tail -20 "$dir/log.txt"; exit 1; }
}

label() { echo "drawtext=text='$1':x=14:y=12:fontsize=24:fontcolor=white:box=1:boxcolor=black@0.6:boxborderw=8"; }

for view in ${views:-game side}; do
    [ $old = 0 ] || film old $view
    film new $view
    ffmpeg -y -loglevel error -framerate 60 -i "$tmp/old-$view/%05d.png" -framerate 60 -i "$tmp/new-$view/%05d.png" -filter_complex \
        "[0]$(label 'Version 3')[a];[1]$(label 'New')[b];[a][b]hstack" \
        -c:v libx264 -crf 20 -pix_fmt yuv420p -movflags +faststart "$out/reel-$view.mp4"
    echo "$out/reel-$view.mp4"
done
sed -n 's/.*\] reel: //p' "$tmp/new-$view/log.txt" # the parts and when they start

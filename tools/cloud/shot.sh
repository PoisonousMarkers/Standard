#!/usr/bin/env bash
# Runs the game of the cloud build without a graphics card or a screen, for example to take a picture:
#   bash tools/cloud/shot.sh --flats --raid-shot 165 --size 1600 900 --frames 60 --capture /tmp/raid.png
#   bash tools/cloud/shot.sh --raid --selftest --hidden
# What can be asked for is in games/wrackline/README.md under "Command line".
set -euo pipefail
cd "$(dirname "$0")/../.."
export SD_GPU_DRIVER=vulkan
exec xvfb-run -a -s "-screen 0 1600x1000x24" ./build/cloud/bin/wrackline "$@"

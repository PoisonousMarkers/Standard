#!/usr/bin/env bash
# Gets a cloud machine (Ubuntu 24.04, no graphics card) ready to work on WRACKLINE: packages, libraries, a first build.
# Run it from anywhere, once for a new machine; again is harmless and only builds what changed.
#   bash tools/cloud/setup.sh              everything
#   bash tools/cloud/setup.sh --no-build   without the first build
# Needs the internet: Ubuntu's packages and github.com. Building and testing afterwards doesn't.
set -euo pipefail
cd "$(dirname "$0")/../.."

sudo=; [ "$(id -u)" = 0 ] || sudo=sudo
$sudo apt-get update -qq
# The first list is LINUX_PACKAGES of .github/workflows/ci.yml, without the sanitizer's runtime.
$sudo env DEBIAN_FRONTEND=noninteractive apt-get install -y -qq --no-install-recommends \
  build-essential cmake git rsync ninja-build glslang-tools \
  libx11-dev libxext-dev libxrandr-dev libxcursor-dev libxfixes-dev libxi-dev libxss-dev libxtst-dev \
  libxkbcommon-dev libwayland-dev wayland-protocols libegl-dev libgl-dev libdrm-dev libgbm-dev \
  libasound2-dev libpulse-dev libudev-dev libdbus-1-dev libvulkan-dev \
  mesa-vulkan-drivers xvfb xauth python3 >/dev/null

# Without it a run with several raids dies inside the software driver. Not every machine allows it.
$sudo sysctl -qw vm.max_map_count=1048576 2>/dev/null || echo "note: vm.max_map_count can't be raised here; long self-tests may crash in the driver"

cmake --preset cloud
[ "${1:-}" = --no-build ] && exit 0

# A compiler takes up to 2 GB: no more of them at once than fit into the memory.
jobs=$(nproc); fit=$(( $(awk '/MemTotal/ {print $2}' /proc/meminfo) / 2000000 ))
[ "$fit" -lt "$jobs" ] && jobs=$(( fit > 0 ? fit : 1 ))
cmake --build --preset cloud --parallel "$jobs" --target wrackline wrackline_tests engine_tests
echo "Ready. Next: AGENTS.md"

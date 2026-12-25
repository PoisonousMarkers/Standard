# Working in this repository

For any coding agent or person who picks this up with nothing but the repository. Read this, then
[`docs/wrackline/STATUS.md`](docs/wrackline/STATUS.md), what is done and what each branch holds, and
[`docs/wrackline/TASKS.md`](docs/wrackline/TASKS.md), the open work cut into tasks. If you were handed one task, its part of `TASKS.md` is enough.

## What is here

| | |
|---|---|
| `engine/`, `shaders/`, `editor/`, `sandbox/` | **Standard**, a 3D engine in C++20 on SDL3's GPU API. Everything about it is in [`README.md`](README.md) |
| `games/wrackline/` | **WRACKLINE**, a single-player third-person extraction shooter against robots. The present work. [Its README](games/wrackline/README.md) has controls, systems and the command line |
| `games/lamplit/`, `games/hollow_orchard/` | Two smaller games. Leave them alone unless asked |
| `docs/wrackline/` | [Status](docs/wrackline/STATUS.md), the design document, reports on each part, sources of models |

The owner is Mark-Ryan (`PoisonousMarkers` on GitHub), who plays the builds on Windows 11 with an RTX 4060.

## Build and test

### In a cloud machine (Codex and the like)

```bash
bash tools/cloud/setup.sh        # packages, libraries and a first build; again: only what changed

cmake --build --preset cloud --target wrackline wrackline_tests engine_tests
ctest --preset cloud -L unit -R wrackline --parallel 4        # the game; without -R all that is built
bash tools/cloud/shot.sh --flats --raid-shot 165 --size 1600 900 --frames 60 --capture /tmp/raid.png
bash tools/cloud/shot.sh --raid --selftest --hidden           # a raid played by itself
```

The `cloud` preset is optimized, has no debug information, links the assets instead of copying them, and leaves out the editor: 1 GB
beside about 3 GB for the clone. The first build takes about 15 minutes on 4 cores, twice that or more on 2.
The other presets need 15 GB or more. It draws with Mesa's software Vulkan, so a picture takes a minute or two and a raid played by itself many.

- **Internet:** the setup needs Ubuntu's package servers and `github.com`. Building, testing and taking pictures need none.
- **After a new source or test file** run `cmake --preset cloud` again: files are found by pattern.
- **Models and places** are made by Python: `python3 -m venv ~/venv && ~/venv/bin/pip install numpy pillow scipy`, then for example
  `cd games/wrackline && ~/venv/bin/python tools/env/build.py keelyard` (two minutes; without a change it writes the same files again). Scripts that say `bpy` need
  Blender as a module: Python 3.13 and `pip install bpy`.
- **Only the PC can** build for Windows by hand, run Direct3D 12, ray tracing and DLSS, measure real frame rates, and play the sounds. GitHub's checks do build and test on Windows. Collect what the PC
  should check and give Mark-Ryan the list.

The repository is large: a whole clone is about 1.7 GB of history and 1 GB of files. This gets old versions only when needed:
`git clone --filter=blob:none https://github.com/PoisonousMarkers/Standard.git`. Don't use `--depth`: joining branches needs the history.

### On Windows and Linux

**Windows** (Developer PowerShell for VS 2026; one-time setup in `README.md`):

```powershell
cmake --preset windows
cmake --build --preset windows-release --target wrackline
.\build\windows\bin\RelWithDebInfo\wrackline.exe
```

**Linux** (Ubuntu 24.04; also without a graphics card, on Mesa's software Vulkan):

```bash
sudo apt-get update && sudo apt-get install -y ninja-build glslang-tools \
  libx11-dev libxext-dev libxrandr-dev libxcursor-dev libxfixes-dev libxi-dev libxss-dev libxtst-dev \
  libxkbcommon-dev libwayland-dev wayland-protocols libegl-dev libgl-dev libdrm-dev libgbm-dev \
  libasound2-dev libpulse-dev libudev-dev libdbus-1-dev libvulkan-dev mesa-vulkan-drivers xvfb

cmake --preset ninja-render                    # optimized, with the picture and play tests
cmake --build --preset ninja-render            # everything: up to an hour on 4 cores
ctest --preset ninja-render -L unit --parallel 4
```

The first configure downloads the libraries from GitHub. Building only what you need is much quicker:
`--target wrackline wrackline_tests`, then `ctest --preset ninja-render -R wrackline -L unit`.
After adding a source or test file, run the configure step again: files are found by pattern.

**Pictures and self-played runs** need a display, here a pretend one:

```bash
export SD_GPU_DRIVER=vulkan
sudo sysctl -w vm.max_map_count=1048576        # or a run with several raids dies inside the software driver
xvfb-run -a -s "-screen 0 1600x1000x24" ctest --preset ninja-render -L "render|gameplay"

# see for yourself what you changed: the last picture is saved
xvfb-run -a ./build/render/bin/wrackline --flats --raid-shot 165 --size 1600 900 --frames 60 --capture /tmp/raid.png
xvfb-run -a ./build/render/bin/wrackline --home --home-shot 20 --size 1600 900 --frames 60 --capture /tmp/town.png
```

The staged moments are listed in the game's README. `--game --selftest` plays the whole game with real keys; it takes about
11 GB of memory on software graphics, so run nothing beside it.

**CI** runs on every pull request and on pushes to `main`, `game/**` and `demo/**`: seven jobs, from half an hour to
three hours (Windows Debug). Push when you mean it, not after every small step.

## Rules

**This repository is public.**

- **Never commit WRACKLINE's sound recordings**, on any branch. Their licence (ElevenLabs) forbids publishing them as loose files. Git ignores
  them; don't force them in. A build without them is silent and skips the tests that listen: that is normal, not a fault.
- No passwords, keys, private addresses or paths from someone's computer. No pictures or models whose licence you don't know. Other games may be
  studied, never copied: no assets, names or look of theirs.

**The game**

- Robots are the only enemies: no rivals, no online play. There is no radiation mechanic; it only explains the sealed suit.
- The tide belongs to the first map only. More maps will come.
- Colours mean something: blue is the player's side, amber marks a weak point, red is danger. Don't use them for decoration.
- What the player should feel, see or pay is Mark-Ryan's choice. If a choice is open, don't settle it quietly: take the design document's
  value or a marked placeholder, go on, and ask. In [`decisions.md`](docs/wrackline/design/decisions.md) only the rows
  marked Mark-Ryan were decided by a person.
- Old saves must still open. A changed file format gets a new version in `SaveVersion` and a test that opens the old one.

**The code**

- Rules are kept apart from the picture: `Sim`, `RaidGame`, `Town` and `Campaign` run without a screen, and that is where tests go.
- Numbers belong in `games/wrackline/assets/data/*.json` or in a tuning struct. One that nobody decided is marked `// PLACEHOLDER`.
- Every change of behaviour comes with a test. Never skip, loosen or delete a test to get green.
- Comments are plain English, short, and say why. Match the code around you.
- After changing a shader, build on Linux and commit the renewed files: `rsync --existing build/cloud/bin/shaders/*.spv shaders/prebuilt/` (a new shader: `cp` it once). Two branches
  that both changed them always conflict there: take either side and build them anew.
- After changing anything solid on the map, print the robots' ways and the paper map again:
  `wrackline --bake-ways games/wrackline/assets/sites/ways` and `python3 games/wrackline/tools/map/chart.py`.
- A new game begins in the town. The first teaching raids are switched off with `Campaign::teaches`; the self-tests still play them.

**Looking at it.** Mark-Ryan's standard is that someone who does this for a living would be impressed. Tests don't see an ugly picture: take captures of
what you changed and look at them, also in motion. Say plainly what you could not check. Without a Windows PC that is always Direct3D 12
and the frame rate.

**Git**

- Work on a branch, open a pull request, and merge only when Mark-Ryan says so. Merge with a merge commit, not a squash: the branches in `STATUS.md` build on these commits.
- Don't rewrite history that has been pushed.
- Few things finished and checked rather than many half done. Unfinished work goes on a `wip/…` branch with a line in `STATUS.md`.
- Several threads at once: who may touch what, and how branches are joined, is at the end of `TASKS.md`.
- Update `STATUS.md` and `TASKS.md` in the same pull request.

# Brief for the bug hunt in WRACKLINE

WRACKLINE is a third-person extraction shooter in our own C++ engine; the game is `games/wrackline`. Start: common base 12.
We look for what is BROKEN in whole rounds (main menu, High Staithe, raid, way out or going down, report, town again) and fix it.
How it looks, balance and new features belong to others. Read `games/wrackline/README.md` first ("The game", "A raid on the real Flats", controls).

## The bar
Mark-Ryan (absent, can't answer): somebody who does this for a living should be impressed. Try to break it the way an impatient player
would, not the way the existing self-tests do. A suspicion from reading code is not a fault until you have made it happen: write the failing
test or run first, then fix, then see it pass. Look for the cause, not the symptom. Don't weaken, skip or delete an existing test to get
green; if a test asserts the wrong behaviour, say so in your report.

## Working
- Your own git worktree and branch are named in your task. Work only there. Commit there in small commits, one fault each, message says what
  a player would have seen. End commit messages with these two lines:
  `Co-Authored-By: Claude Opus 5.6 <noreply@anthropic.com>`
  `Claude-Session: (private page, not reachable)`
- NEVER push, open pull requests, or touch GitHub. Don't write into /mnt/project-files. Send no messages to anyone; report to me at the end.
- Build: `cmake --preset ninja-render -DCMAKE_C_COMPILER_LAUNCHER=ccache -DCMAKE_CXX_COMPILER_LAUNCHER=ccache -DCMAKE_EXE_LINKER_FLAGS=-fuse-ld=mold`
  then `nice cmake --build --preset ninja-render --target wrackline_tests` (and `wrackline` when you need the app). ccache is shared with the main
  checkout, whose first build may still run: read code until `/home/user/notes/built` exists, then build; it will be fast.
- 4 cores and 15 GB are shared by four of us, without a graphics card (llvmpipe). Never run more than ONE copy of the app at a time, always
  `xvfb-run -a` with `--hidden --size 320 180`, SD_GPU_DRIVER=vulkan, and a private `XDG_DATA_HOME=$(mktemp -d)` so saves don't collide.
  Set a timeout on everything. Prefer tests without a screen (`wrackline_tests -tc="..."`, RaidGame / Campaign / Sim run without one).
- Tests are doctest, in `games/wrackline/tests/test_*.cpp`. Put new ones in a NEW file (named in your task), quick enough for the suite (a few
  seconds together); longer hunts get an option or a separate tool that is not in the suite.
- Style: match the code around it: short comments that say why, plain English, no new dependencies. Small hooks in shared files, because a dozen other branches
  change the same files at the same time. No reformatting, no renames.
- After a failing test, run only that one again while you fix; the whole `wrackline_tests` once at the end.
- Parts other people are changing right now: robots' behaviour, HomeScreen/StorageScreen/PackScreen looks, gun mods, hands and guns' looks, graphics, sites'
  files and models, sounds. A small, clear fault there: fix it. A large one: describe it exactly (how to make it happen, cause, file:line) and leave it.

## Report (your last message, under 700 words)
1. Faults fixed: what a player saw, cause, commit, the test that proves it. 2. Faults found and not fixed, with how to reproduce them and whose part it is.
3. What you tried that held up. 4. What you could not check. Say plainly what you did not run. Mark any fault that could break a demo being packaged right now
(crash, lost progress, can't finish a raid) with DEMO.

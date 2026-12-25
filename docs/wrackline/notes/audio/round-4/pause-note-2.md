# Sound: paused on 24 December, about 17:00 UTC
Handed over: `wrackline-sound-round-4.bundle`, commit `ed92f632` (see round-4-report.md).
Two helpers for the next part stopped at the usage limit before they changed anything. The working tree is clean at `ed92f632`.
Mark-Ryan asked for fewer helpers, so do the rest without them.
To do: 1. own motor loops for the nine new robots (`driveFor` in Soundscape.cpp), Heron's shot and take-off, Rookery docking (now BoltHome:10), missiles
in flight, Gannet's pass, Gantry beam ends. 2. Long bursts, bullets passing close, falling cases, muffled barrels. 3. Containers (`open_wood` and so on).
4. Halyard, Scupper and Donkey further apart; the rest of critique.md.

## Stopped by Mark-Ryan, 24 December 21:15 UTC: "stop sound ... for now"
Go on only when Mark-Ryan asks. Nothing of part 2 is started: no recordings, no credits, no code.
Then: build on the newest base (was `714fbf26`, wrackline-base-16, see demo-everything/START-HERE.md); tests that need recordings carry
needsRecordings() from tests/Recordings.h; list new and changed .ogg files in the hand-over; no sounds on GitHub; work without helpers.

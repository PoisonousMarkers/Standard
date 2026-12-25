# WRACKLINE: a better reload

22 December 2026. Ryan said "the reload can be better" and nothing more, so what is wrong with it below is **my reading, not Ryan's**.

**Nobody has played this yet.** It was measured by tests and seen in pictures from the engine on Linux. Whether it feels better only a person can say.

## In short

- In the old reload the picture, the sound and the rules each kept their own time: the magazine left the gun up to about half a second before it was heard, and nothing was heard when the new one clicked in. The free hand and the gun jumped whenever a reload was broken off.
- The new reload runs all of it from one timeline. **Reload times are unchanged.** The Scupper has its newly decided drum: 6 shots, whole drum, 2.4 s.
- **F6 switches between the old and the new reload while you play**, even in the middle of one.
- From the player's own camera the gain is modest: you see the gun come up, the body turn and the arm work, but the magazine itself is mostly hidden behind the body. The larger change on screen is in the side view, and in what you hear.

## 1. Where it is, and how to look at it

- Videos, before on the left and new on the right: `reload-game.mp4` (what the player sees) and `reload-side.mp4` (from beside the player). They have no sound.
- Stills: `before-after-side.jpg` and `before-after-game.jpg`.
- Code: `reload.bundle`, branch `claude/project-thread-u8wib9`, commit `dfaf6a7`. It sits on the movement work (`9906cc8`, `../movement-feel/movement-feel.bundle`), which sits on demo v4 (`77ebcb1`). It is not joined to anything, pushed or merged.

The "before" side is demo v4's reload, so its Scupper still loads five single shells. That part of the comparison shows two changes at once: the new rule and the new picture.

## 2. What was wrong, and what is different

| | Before | Now |
|---|---|---|
| Halyard magazine leaves the gun / is heard | 0.42 s / 0.85 s | 0.68 s / 0.63 s |
| New magazine clicks in | no sound of its own; one sound at the end | heard when it is seen to seat, within 0.05 s |
| Halyard from empty | the same movement, only slower | the bolt is pulled first and knocked home at the end |
| Scupper and Bodkin from empty | nothing special | bolt or slide stays back, and closes at the end |
| Scupper | the whole drum came off and on once for every shell | one drum change |
| Broken off (bandage, roll, gun change) | gun turns up to 34 degrees and the hand moves up to 67 cm in one picture | both ease over |
| A gun left without its magazine | drawn with it | drawn without it, until it is reloaded |
| R pressed in a roll, during a gun change, or on the exact step of a shot | lost | kept for 0.8 s |
| On a fast screen | moves only 60 times a second, so it judders | moves in every picture |

The head also looks down at the gun, and the gun kicks a little when a magazine goes in.

**What the gun models allow.** Each gun is one mesh, but its magazine, bolt and sight are on their own bones, so they can move by themselves. The limits: only one magazine can be shown per gun, so the old and the new one are never seen together, and a different magazine shape needs a new model. There is no pouch on the body for the drum, so it shrinks out of sight at the hip for a few pictures. No model was changed: the Halyard is still 1.08 m and the sights are where they were.

## 3. How it was tested

### Automated tests

- All **140 unit tests pass** on Linux. Nine are new for this, plus one existing sound test that was widened to the new sounds. Four measuring tools are skipped because they only print numbers.
- They cover: same clock and same rounds as the old reload (100,800 steps over all guns and both ways to load); sound against picture at 30, 60 and 144 pictures a second; the hand staying with the magazine; no jumps when broken off by a bandage, a gun change, F6, sprinting or turning; the kept R; and the two proposals below.
- With the tests forced onto the old reload, four of the five that check the picture fail, so they do catch what was wrong. The fifth (the hand holds the magazine) passes on both.
- With F6 on "old", the drawn figure is **identical** to the build from before this work: 10,769 lines of positions, no difference.
- They found real faults in my own first version, now fixed: a magazine that jumped when a reload was taken up again, and a hand that skipped about 10 cm.
- **Two existing tests were changed**, because the Scupper's rule changed. The kill-time table now expects 10.53 s instead of 9.0 s for the Scupper against the front of a Bulwark; the design sheet says 10.5 s. The test for loading shell by shell now switches that rule on itself.
- **The game's own self-test does not fully pass here: 21 of 23 checks do.** "R reloads" and "F4 goes to the old movement" fail. Both also fail in the build from before this work on the same machine. The likely cause is that this machine has no graphics card and takes several game steps per picture, so the check comes before the key press arrives. It should be run once on the PC.

### Seen in the engine

- Every reload in the videos, in stills from both cameras: all three guns, jogging, a roll in the middle, and the Scupper on the left shoulder.

### Not tested

- Nobody has played it, and nobody has listened to the new sounds. They are generated, and the tests only check that they exist and when they play.
- Not built or run on Windows. The cost per picture was not measured.
- The videos were made one picture at a time, at 30 pictures a second, so the judder of the old one is not visible in them.

## 4. Proposals, for Ryan to decide

Both rules are built and switched off, in the new **Reloading** section of F1.

1. **Seated Magazine Counts.** If you are interrupted after the new magazine has clicked in, the gun is loaded. Today that magazine is thrown away and you start again from "magazine out". I recommend it: it matches what you see and hear.
2. **Broken Off Keeps Its Time.** A normal Halyard reload that is interrupted and taken up again becomes the slower from-empty one, 1.82 s left instead of 1.32 s. I recommend switching this on too.
3. **Reload times.** I would leave them until someone has played this. A reload that can be read may already feel faster.
4. **A camera that shows more**, for example coming slightly closer during a reload. It is the only way to really show the magazine to the player, but it moves the view in a fight. Not built.

## 5. Files changed

All in `games/wrackline/`. New: `src/Reload.h/.cpp` (the timeline), `tests/test_reload.cpp`, `tools/reload-reel.sh`.

| File | What |
|---|---|
| `src/PlayerModel.h/.cpp` | the new picture beside the old one. **The demo and the movement work are also in this file**, so take care when joining |
| `src/Guns.h/.cpp`, `src/Sim.cpp`, `src/Robots.h`, `src/Sounds.cpp` | the kept R, the two proposals, the new sounds |
| `src/Tuning.h/.cpp`, `assets/data/weapons.json` | the Reloading section; the Scupper's 6 shots and 2.4 s |
| `src/YardScene.cpp`, `src/Menu.cpp`, `src/ReelScene.h/.cpp`, `src/main.cpp` | F6, its line in the controls, the films, F6 in the self-test |
| `tests/Feel.h`, `tests/test_guns.cpp`, `tests/test_sounds.cpp`, `README.md` | tests and instructions |

Also seen and left alone: in `test_guns.cpp`, the check that a broken-off reload is shorter when taken up again seems to end before it has checked anything. The new tests cover that case.

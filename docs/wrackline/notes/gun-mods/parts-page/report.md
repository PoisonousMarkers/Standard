# Gun parts you can see, and a simpler page

22 December 2026. Commit `f3a10cc` on top of the joined demo (`d1d2dff`), on its own branch, packed in `../gun-parts.bundle`. Nothing was pushed or merged, and the demo, its Windows build, Pass 02 and the PC were not touched. **Nobody has played this yet.**

## What changed

- **The page is simple now.** A large picture of the gun, its slots, and up to three picture cards for the slot you look at. Each card has a name, one thing the part is good for and one it costs. The table of numbers is gone. The numbers themselves are unchanged and still in `../kill-times.md`.
- **Every part has a model.** All 16 are stand-ins made by a script. The guns are cut into pieces when they load, so a part takes the place of the standard one; it is no longer a shape on top of it.
- **You see the swap.** On the page the old part slides off, fades, and the new one slides on. Away from the bench the player does it by hand in the same 4 seconds: the free hand takes the part off, puts it away at the belt and brings the new one. It uses two sounds the game already has.
- **The raid keeps running** while the page is open away from the bench, as decided today. At the yard's bench the game still pauses.
- **The plan for Codex** is `../models/plan.md`. No order was sent.

## Try it

Unpack from any copy of the repository that has commit `d1d2dff`:

```
git fetch gun-parts.bundle claude/project-thread-bf3a2p:gun-parts
git worktree add ../standard-gun-parts gun-parts
```

Press **G** at the bench or anywhere else. `--bench --swap halyard_barrel_muffled` opens the page and changes a part at once. `--fit 59 --swap scupper_magazine_large` shows the swap in the hands.

## Tested

- All 587 game tests pass (2,238,900 checks). New ones: every slot of the three guns gets its piece and no triangle is lost, every part has a model whose tip is where the shot leaves, a part only changes over while it is out of sight, and a gun that is not in the hands comes into them first.
- The yard's and the raid's self-tests pass. The raid's now also checks that the raid goes on behind the page and that a hit closes it.
- Seen as pictures: the page for all three guns, in a raid and on a 4:3 window, and swaps of a magazine, a sight, a cassette and pistol rounds.
- Not tested: a gamepad on the new page, the Windows build, and the sounds (this machine has no sound).
- Loading the 16 parts and cutting the guns adds roughly a quarter of a second to the start here.

## Choices I made, easy to change

1. Away from the bench the page closes when you are hit or press W, A, S or D. A hit does not stop the change itself; walking does.
2. Changing a part of a gun on your back brings that gun into your hands first, so it takes a little longer than 4 seconds.
3. The few words on each card (`gain` and `cost` in `gun_mods.json`). They name the most important effect only.
4. At the bench the swap is only shown on the page and takes no game time.

## Depends on

- **New reload** (`../../reload/`): it conflicts with this branch in the same eight files in which it already conflicts with the joined demo, so no new files are added to that merge. `PlayerModel` needs care: both move the free hand and the magazine. Its Scupper cassette of 6 is not in this base.
- **Menus thread:** the page uses the shared colours and buttons of `ItemUi.h` and will follow their new look.
- **Codex's models:** they replace the stand-ins by file name. All wait for the check of which comparison board matches the established style.

## Changed existing files

`GunBench`, `GunParts` and `GunMods` are this work's own. Small hooks: `Yard` (loads the pieces), `PlayerModel` (hand and part during a change), `SimMods` (gun into the hands, two sounds), `YardScene`, `PackScene`, `RaidScene` (page without a pause), `FitScene` and `main` (options for pictures). New: `GunArt`, `gun_pieces.json`, `models/gun-parts/`, `tools/gun_parts.py`, `test_gun_art.cpp`.

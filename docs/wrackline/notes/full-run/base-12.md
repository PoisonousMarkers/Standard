# Common base 12

Branch `wrackline-full-run`, commit cc55ed55db50dec6e4e8adb870b481c7cc41ff45, in `wrackline-base-12.bundle` (31644740 B, SHA-256 0c601c4e23c88700f5dfc72f71ceea10d824785467b2d795c108848d940b8298).
It needs only f2370dc11081dd364ecfc693ec05852ee9b0ea90, which is common base 11. Pictures: `base-12-pictures/`.

## New since base 11
- **Twelve guns**, all with the look of the approved weapon sheet, in the hands, on the ground, on the back and in the inventory. Each has its
  own flash, kick, smoke and cases. Levels I to IV at an upgrade table. Vest, stim, quiet boots and the big pack do something in a raid, and
  can be seen on the body.
- **The Gantry fights**: ring, beam, eighteen missiles, knees and wreck.
- **One settings page** that opens from any menu and is kept in settings.json.
- **A page while the map loads** (`RaidPages::arrive`, `Page::Arrive`). Before, the raid began among plain white walls, because walls and ground
  come in over many frames.
- **Muzzle fire** starts at the bore, has a warm edge round a white core, differs from shot to shot and lights the floor far less. The colours
  are in the pictures now: run `tools/flash_warm.py` after `tools/fx_make.py`.
- **Heavy blasts** are white for a moment and then dark smoke and clods. The Gantry's beam is thicker, boils, throws sparks, leaves a glowing
  and then a burnt spot. Its ring gets thicker and brighter in the last half second.
- **Hands**: the front hand closes round the fore end. Guns on the back sit higher, in straps on the pack. The gun moves more in a reload.
- **Kick**: nine of the twelve guns pushed the body only as hard as a pistol. Each has its own strength now (`Trunk.cpp`).
- **Inventory pictures** of the guns are 384 wide and as high as the gun, not square. `tools/guns/render_icons.py` makes them.
- `--capture-from M` with `--capture x.png` saves every frame from M on.

## Where the join with base 11 needed a choice
- `FlatsLand::files()` gives the site files; `sites()` is the list for the shared land. SiteView and test_flats use `files()`.
- Base 10's effects stayed. My own muzzle star was thrown out, and only the table for twelve guns was added.

## Checked, on Linux without a graphics card
- 927 of 927 game tests (9 skipped) on the final commit.
- All eight self-tests on the final commit: yard, raid, home, storage, loot, tide, game (the whole round) and flats (the real map, all nine
  exits). Don't run flats beside other copies of the game: 15 GB of memory were not enough for four.
- 574 of 574 engine tests, before the last commit, which changes only the game.
- Films frame by frame: firing, reload, beam, missiles, blasts. Repaired on the way: light that jumped in the Gantry's pictures, a bolt that stood still on
  the Sprat, white smoke blobs at the muzzle.
- A fresh critic scored the pictures before the second pass: guns 6.5, hands and arms 4, gear 4.5, muzzle fire 3, blasts 4,
  Gantry's beam and rings 5.5, reload 3.5, inventory pictures 6.

## My own scores after the second pass
Nobody else has judged this state, so take them with care.
Guns 6.5, hands and arms 6, gear 6, muzzle fire 6.5, blasts 5.5, beam and rings 7, reload 5, inventory pictures 8. The bar is 8.

## Still weak
- **Reload**: readable, but still stiff. The elbow goes high behind the back while the hand is at the pouch. It wants hand-made key poses.
- **Blasts**: the first frame is a pale ball without much shape.
- **The hip** on the right carries holster, pistol and pouch in one heap.
- **Guns**: nine of the twelve have no parts to swap yet, and the parts of the first three are in the older style.
- **Two of the same gun**: only the first is used.
- **Sound**: guns without a recording of their own share one with a neighbour. The Gantry doesn't react to noise.
- **Reflections** on the real map come from one fixed place.

## Not checked
Windows, a real graphics card, frame rate, how long the loading page stands there on a player's computer, and a person playing it.

## Choices I made alone
- Fire has a warm edge but is never orange, because amber means "you hit a weak point".
- Two black straps hold a gun on the back.
- The loading page shows the picture of the Flats from the main menu, the name of the ground and the tide.

## Next in line, not in here
`wrackline-line-gun.bundle`, then `wrackline-first-raids.bundle`. Both start from an older state and have to be joined.

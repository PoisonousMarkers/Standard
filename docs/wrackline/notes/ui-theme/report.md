# WRACKLINE: menus, inventory and market in the look of the game

The look is the one the game already has: white ceramic plates with rivets and black intake bars, dark glass, blue for you
and your ways out. Amber is now only on weak points, so the old amber buttons and titles are gone.

## What changed

| Screen | Now |
| --- | --- |
| Main menu | A picture of the Flats at low tide with a scavenger and a Drover. A sign on every entry. Controls and settings open beside it. **High Staithe** can be opened from here |
| Pause menu | The same plates and signs |
| Storage, pack, supply case | A picture in every slot, with name, count and weight. A plate shows the chosen item larger |
| Trade | A picture of each trader's shop, a picture on every row, and a large one of what you are buying or selling |
| Contracts | Large pictures of what is asked for |
| Workshops | A picture of each room, darker until it is built, and pictures of what it costs |
| Build | Pictures of the things you can build and of what they take |
| Raid pages and the report after a raid | What you set out with, brought home or lost, in pictures |

There are 66 item pictures, 34 signs, 5 rooms, 3 shops, and the scenes of the Flats and of High Staithe. The letters are Barlow and Jost, both
free to use in a game (Open Font License).

## Good to know

- Most item pictures are stand-ins that I built from simple shapes. Ten come from Astra's first set, which still
  waits for a yes. A finished picture replaces one by having the same file name in `assets/ui/items`.
- The 16 gun part pictures are taken from the stand-in models of the gun parts work, so they match.
- What you own in High Staithe is still separate from what you take into a real raid.
- No townspeople are shown, because it is not decided whether there are any to see.
- One fault from joining the demo and the market is fixed: the town's pretend raid also visited the small test copies
  of the sites.

## The branches

`wrackline-ui.bundle` holds two branches on top of `d1d2dff`, the joined demo:

- `wrackline-ui`: the demo, the market and the new look.
- `wrackline-ui-gun-parts`: the same with the gun parts page (`f3a10cc`) joined in. They merged without a conflict,
  and the parts page has the same plates.

    git fetch wrackline-ui.bundle wrackline-ui wrackline-ui-gun-parts

Checked on Linux with a software renderer: every page at 1600 x 900, and the main ones also at 1024 x 768, 1280 x 720 and
3440 x 1440. On `wrackline-ui` all 659 unit tests pass, and so do the five self-tests that press real keys. On
`wrackline-ui-gun-parts` it is all 664 and the same five; its last commit is only the look of the parts page, and after
it the tests about gun parts and the self-tests of the yard and the raid were run again. It was not built on Windows.

Nothing was pushed or merged into the joined demo, and nothing on the PC was changed.

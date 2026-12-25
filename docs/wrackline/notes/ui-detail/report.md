# WRACKLINE: more detail on every screen

The same look as before (white ceramic, dark glass, blue for you, amber only for weak points), but no longer plain. The
words are the same, apart from the line of the cover under the title.

| Screen | What is new |
| --- | --- |
| Main menu | It stands on a large ceramic plate like the one on the cover, with cracks, bolts and a hose. Raid and High Staithe have a picture |
| Everywhere | Worn plates, metal frames with ceramic corners, a faint sea chart behind the glass, hoses that join the panels, signs on the headings, keys drawn as keys |
| Storage and pack | You stand in the free room under the pack. Things lie in a light of the colour of their kind. Empty slots show what belongs there |
| Trade | Each trader has a sign. The chosen row is ceramic |
| Contracts and workshops | A white lamp is lit when it can be done now. Levels light up |
| Gun parts | The gun lies on a lit work mat, and every part has its own tray. Words and tier buttons are as they were |
| Raid display | A tide staff shows the sea against your ground. The magazine has a mark for each round. Pictures of your gun, gadgets and bandages |
| Pages before, during and after a raid | The same plates, with drifting mist over the picture |

Pages that were too tall for a very wide screen used to be cut off at the bottom. They are now shown a little smaller.

## The branch

`wrackline-ui-detail.bundle` holds the branch `wrackline-ui-detail`. It starts from `d1d2dff`, the joined demo, and has
everything of `wrackline-ui-gun-parts` and the gun part tiers in it.

    git fetch wrackline-ui-detail.bundle wrackline-ui-detail

Checked on Linux with a software renderer, at 1600 x 900, 1280 x 720, 1024 x 768 and 3440 x 1440. The unit tests pass, and
so do the five self-tests that press real keys. It was not built on Windows, and the speed on a real graphics card was not measured.

Nothing was pushed or merged, and nothing on the PC was changed.

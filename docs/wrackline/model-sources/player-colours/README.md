# Player colours: where this stands (paused 23 December 2026, 14:25 UTC)

**Stopped at 14:41 UTC: Mark-Ryan now wants five new armoured designs instead (`../player-armour/README.md`). Kept because the way to swap looks may be useful later.**

Mark-Ryan asked for today's player "in different colours", as real game models, plus one numbered sheet. Paused at their
request (three jobs at a time). Nothing is merged; the demo thread has not been given anything yet.

## What works
- Nine trial sets on one set of models: 1 Storm green (today's), 2 Harbour navy, 3 Breaker blue, 4 Blackwater, 5 Reef teal,
  6 Urchin violet, 7 Kelp lime, 8 Gull grey, 9 Anemone. `first-look-in-the-game.jpg` shows them in the engine.
- Shape, joints, weights and names are not touched by the tools: they rewrite only the texture coordinates, materials and pictures
  (player, three packs, two vests, quiet boots). A check that proves this for every file is still to be written.
- Every part has its own place in three 2048 pictures (cloth, hard, gear). Folds, taped seams, wear, mud, shine and shade are
  shared; each set is three JPGs, about 2.6 MB. The holster stays neutral brown and its file is unchanged.
- In the game: `--colours ID or number`, and F7 in the test areas shows the next set (F7 is built but has not been pressed yet).
- `wrackline-player-colours-wip.bundle`: branch on common base 12 (cc55ed5). It builds on Linux. No tests have been run on it.

## Going on
`work/` holds the tools, with paths under /tmp/w (engine checkout in /tmp/w/eng, original models in /tmp/w/pc/orig).
Order: atlas.py, bake.sh 2048, go.sh 2048 [ids], export.py 2048, build, then all.sh for pictures of all sets.
`reference/` has the photos studied (Open Images) and their ids.

Left to do: look at front and close-ups again (mud patches on the boots are too blobby, helmet speckle, vest plates), settle on
about eight sets, look at packs, vests and quiet boots close up, movement check for flicker, clean tools into
tools/player_colours, same-shape check, tests and self-tests, a fresh critic and a second full pass, final numbered sheet,
hand over to the demo thread.

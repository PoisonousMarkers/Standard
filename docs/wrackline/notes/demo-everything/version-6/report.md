# The demo, version 6 (common base 14)

Commit `ac2ed8dd9ed74542202566b14e5a235e17a7f0de`, branch `wrackline-base-14`, in `wrackline-everything-6.bundle` (139,517,154 B, SHA-256 `35e4d9adf496593d75a378e633ec8a666cc4c5f18f7618feb9128a22d7fb02e9`). It needs `7d5586c0` (version 5), so version 5 stays as it is and either can be taken. `guide.md` says how to play it and what is new, `PC-STEPS.md` what is to be done on the PC.

**On GitHub** it is the branch `claude/project-thread-izxjc2` of the public repository, not merged into `main`. That copy has no Wrackline sounds, in its history either: the terms of ElevenLabs ([sound effects](https://elevenlabs.io/sound-effects-terms)) don't allow giving their sounds out as loose audio files. The same code has other commit numbers there (`057a188e` is `ac2ed8dd`). `main` has 14 newer commits and a merge conflicts in 11 files of the engine, which needs work of its own. Sounds of Hollow Orchard and Lamplit, and on side branches those of RELIEF, were already public there.

## What is new, and how to take it out again

Each is one merge of its own. `git revert -m 1 <commit>` takes one out. They touch some of the same files, so a revert can need a hand, and I have not tried each one.

| What | Commit | The easy way out |
|---|---|---|
| Player looks: helmets, armour, colours | `1b6d4f08` | |
| Gun parts in the inventory, for all twelve guns | `2359845f` | |
| Nine new robots | `c3b7aa61`, with `461c744e` (they know of each other) | delete `"visitors"` in `assets/data/deal_flats.json`: none of them come any more |
| High Staithe to walk in | `a254fb61`, with `c588c6df` (fitting stand) and `15ac705b` (repaired people) | delete `assets/town/staithe.json`: the pages are back alone, as in version 5 |
| Smarter robots | `385905e1` | |
| No raid like the one before | `a46bd2cb` | delete `assets/data/deal_flats.json`: every raid is as the ground was written down. Then the new robots don't come either |
| Skills: legs, hands, ears | `c86f6352` | |
| The story: 24 pages, 10 notes, 3 contracts, 3 endings, and the page Ledger | `fd9f194c` | none. Don't delete `assets/data/story.json` or `townspeople.json`: the game doesn't start without them |

## Made while joining

- **A raid could wait forever for its ground.** If you left a place while it was still loading, the next one asked for the same models and never got them. The walkable town made that easy to run into. It is an old fault of the engine (`AsyncLoader`), repaired in `9a37053c` with a test. **Version 5 has the same fault.** Its own self-tests never ran into it.
- **The new robots turn up in the normal game.** Until now only a command-line option showed them. From the second raid on, one flier, one walker and one heavy machine take over a post that suits them, at least 80 m from where you set out. All nine have been out after the eighth raid at the latest, if there was a post for each. They count towards the danger of the raid, so others make room. The page before the raid says which were seen.
- `--robots` also works on a dealt raid, and the map no longer goes missing with it.
- The page about heavy patrols names the Mantlet and the Bailiff too.
- The figure on the Looks page fills its panel; the lamp where you arrive in town is softer; Esc is only said to close a page when it does.

- Bringing home nothing but a register page no longer says "You found nothing this time".
- The four new fliers left grey boxes as wrecks. They leave a larger Lark wreck now, until they have their own.
- The nine tabs of the town fit beside a place; a hinge covered the end of "Ledger".
- In the test town, F8 and F9 wait while an ending is told. The hint about new contracts no longer counts the story's. An older game says that sheets wait in the ledger.
- Skilled ears hear the nine new robots as well, from as far as the sounds they borrow carry.
- The list of heavy machines on the page before a raid moved to the side with room. The other side was full to the edge.

## Checked, on Linux without a graphics card

On exactly this version, except where it says otherwise:

- All 1,133 game tests pass; 12 more skip themselves. They ran just before the last two changes (narrower tabs in town, wrecks of the new fliers); after those, the tests of what they touch ran again, and the self-tests of loot, raid and the whole game.
- All seven self-tests end with 0: the whole game with three raids, the raid, the town, the map with every way out, loot, storage, tide.
- All 592 engine tests pass. The engine hasn't changed since.
- Seen in pictures: town, people at the stove, ledger, a page of the register, story contracts, an ending, skills, looks, fitting stand, gun parts, convoy, loose load, fog, map, page before a raid, all nine new robots.
- Three helpers read the joined code, checked the guide and this report against the code, and searched the history for passwords and private details (none).

The story's own thread reports for its branch, before it was joined (these are its claims, not results of this version):

- All 1,017 tests passed, 12 skipped by their own marks. They ran in parts, because a time limit cut off the first run.
- The self-tests of the town and of the whole game passed.
- One test plays the ledger with keys from the first note to an ending. Another checks that no sheet runs off its paper at four window sizes.
- It looked at all 24 pages, most notes, the last sheet, the story contracts and the endings in pictures.

## Not checked

- Windows, a real graphics card, the frame rate, a real gamepad, how it sounds, and a person playing it.
- The Direct3D version of `fog_over.frag.hlsl`. It takes a third texture now. Windows compiles it from source; only the Vulkan version ran here.
- Going on with a real save of version 5 by hand. A test opens a file without story, skills and looks, and nothing is lost.
- Taking each feature out again. `deal_flats.json` and `staithe.json` are the safe way, as the table says.

## Known to be weak

- **The town is heavy**: up to about 2,000 draws in the widest view, and 3 to 5 million triangles. Measure it first on the PC.
- The new robots borrow the sounds of the old ones. Their strength in the deal is a first guess, from a test player who does not shoot back.
- Rain, fog and squalls cut how far machines see and hear by guessed numbers.
- You can walk through a convoy's sled. The search flight has no searchlights.
- Gear on the ground takes on the colours you chose for yourself.
- The Breacher helmet's cheek sinks up to 3 cm into the longest rifle's stock.
- **The story has been read by its author and one critic only.** Whether it moves anybody, and whether the plot is clear at one page a raid, needs a person.
- Its pace is an estimate: 0.7 to 1 page a raid, so about 30 raids for all 24. It was not simulated.
- The people in town have names and lines in `townspeople.json`, but nothing in the town shows them. Two people of the story have no figure there.
- Some people in the paintings of the endings have small tears in their clothes. The ledger page and the endings have no sounds of their own, and the text is English only.
- The new HUD is not in this version. It comes afterwards.

## For Mark-Ryan to decide

- After playing: each of the features above, keep it, change it or take it out. The rest of the open questions were answered on 24 December.
- Whether three new robots a raid is right, and whether they should come from the second raid on.

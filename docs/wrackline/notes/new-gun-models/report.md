# The improved guns in the game (24 December 2026)

All twelve improved designs and the 45 Halyard, Scupper and Bodkin attachments are game models, with new item pictures.

- **Code**: `wrackline-guns-improved.bundle`, branch `guns-improved`, three commits on top of base 12 (`cc55ed55`). Not pushed.
- **Models**: `models/` and `models/parts/`. They are made by `tools/guns/export_guns.py` from the approved drawings.
- **Pictures**: `twelve-guns-on-the-player.jpg` (armoured player, movement round 3), `attachments-on-the-guns.jpg` (base 12 player).

## What changed in the code
- The front end of the Scupper's body (mesh `foretip`) is not drawn with a barrel 5 cm or more shorter than the standard one. A new test covers it.
- `export_guns.py` and `light.py` close folded faces, lift faces that lie in one plane by 0.1 mm, and paint lettering at double size.
- `export_holster.py` has its own copy of the old painting code. The holster file itself is unchanged.
- The README names the new tools.

## Checked
- Base 12: 927 of 928 tests passed in the full run. The one that failed was the new foretip test, whose limit was too strict. After correcting the test it passes. The seven self-tests pass, a whole raid on the Long Flats included.
- Joined with movement round 3 and the armoured player (`4bb7a5f4`, no merge conflicts): 974 of 977 pass.
- All 45 attachments were looked at on their guns on the base 12 player. One swap (Scupper short barrel) was looked at from start to end.
- Hands, muzzle and slots are where they were, except the Fid's muzzle (2 mm ahead), the Kedge's (5 mm back) and the Bollard's eye point.

## Open
1. **Three tests fail once joined with movement round 3.** They pass there with the old guns.
   - "a shot goes through the chest and then the head", Halyard: the head peaks at 1.025 s, the chest at 1.042 s.
   - "the hand has the magazine wherever it goes", Scupper: 0.0969 m, limit 0.095.
   - "nothing jumps in a reload", only in "old and new", which switches reload style in the middle: Halyard gun 9.7 m/s, limit 8; Scupper magazine 10.1 m/s, limit 10.
2. **Donkey**: on the armoured player the front hand does not reach the front grip when standing. The old model shows the same (`donkey-front-hand-old-gun-above-new-below.jpg`).
3. **Video memory**, worked out from picture sizes: twelve guns about 513 MB, before about 336. The 45 attachments about 169 MB, before nearly nothing. All are loaded at the start, uncompressed. Texture compression, or loading only the guns in use, would cut this. Frame rate on a real graphics card was not measured.
4. **From about 10 cm away** fine metal edges on the attachments are a little uneven.
5. In an earlier measurement with work-in-progress movement code, a gun on the back came closer to the arms in a roll (Halyard 64 mm into them, before 25). Not measured again on round 3.
6. The other nine guns still have no attachments.

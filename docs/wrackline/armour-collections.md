# Armour collections

A whole set puts on three fitted pieces and three dyes. All six remain interchangeable, including with the original suit.
All five are free on first opening Looks, including in an existing campaign. They change no equipment statistics.

## What carries across from premium cosmetics

- Warframe offers a skin, coordinating accessories and a palette, with pieces also available separately.
  [Mesa Heirloom](https://www.warframe.com/en/heirloom/mesa) and the [July 2026 release notes](https://www.warframe.com/en/patch-notes/pc/43-0-7)
  suggest a useful test for a collection. Would a player keep one part even after changing the rest?
- Blizzard offers alternate configurations and colour choices within a single high-end skin.
  [Mythic Shop](https://overwatch.blizzard.com/en-gb/news/24075006/). Here a named outfit is a shortcut to six ordinary Looks choices.
  A preview can be abandoned without changing any of them.
- Riot describes carrying a consistent set of shapes through a family of models.
  [The story of Reaver](https://playvalorant.com/en-us/news/dev/true-to-form-the-story-of-reaver/).
  For a third-person game, put the identifying shape on the back of the head and repeat it on the shoulders where it survives a large pack.

These are examples of what publishers include. They do not establish what players would pay or which feature sells a set.

## Read from behind

| Set | Profile | Close detail | Palette |
| --- | --- | --- | --- |
| Caisson | Three round pressure housings on a broad helmet | Fluted grilles, eight fasteners, wrist gauge | Patinated green, dark brown, pale mint |
| Tern | Two swept vanes over a light shell | Tapered inserts and pinned roots | Porcelain, charcoal, citron |
| Sounder | Five listening reeds and one tall mast | Recessed slots and a stepped signal scale | Heather, aubergine, lilac |
| Shale | Downward points on overlapping lames | Exposed edges and diagonal inlays | Basalt, silt, warm ivory |
| Bobbin | Circular reels and squared ear guards | Concentric windings, hub and retaining arms | Clay, leaf, yellow-green |

The base files provide the seal, visor, plates, cloth, wear and dye masks. ArmourFittings adds chamfered geometry at model load.
Rubber, enamel, alloy and inlay each share a mesh within a slot. The enamel and inlay follow the plate and mark dyes.
The fittings move with the existing rigid joints. They have no hit volumes and do not change weapon handling.
The mirror rebuilds the same surfaces before posing its untextured model. The trim identity is part of the renderer cache key
even when the base file and all dyes are identical.

## Review

Use the game options below with the normal Windows capture settings. Substitute any of the five lower-case set names.

- `--home --home-shot 18 --looks set=tern` opens a preview.
- `--fit 32 --looks set=caisson --wears 122` shows the player with a pack and vest.
- `--fit 43 --looks set=shale,helmet=sounder --wears 132` shows a mixed outfit running with a large pack.
- `--flats --raid-shot 165 --looks set=bobbin` shows the outfit at play distance.
- Compare the Fight stop in the Flats benchmark with and without the set, at the same quality and resolution.

## Windows review, 26 December 2026

Source at `846f88c`, RelWithDebInfo, Direct3D 12. All 26 focused cases passed (659,511 assertions)
using `--test-case=looks*,wardrobe*,demo:*`. The standalone test log contains warnings for the default
gun-mod data path. The game had that file under wrackline_assets and the field and mirror logs did not report that warning.

- Compared fronts and backs of all five, the Looks mirror, and running sequences with the large pack.
  The first pictures showed the shoulder shell cutting through the reel and vane. Raised the mounts, added
  the overhead pressure guards and line guides, then captured all five again.
- For the light and heavy foundations, used Tern and Caisson with the Halyard IV in Flats shot 173.
  That temporary build used RaidScene.cpp and wracker.glb from `6242cf4`. The shoulder hardware followed
  the arm from rest through running and aiming. Neither file is in the cosmetics delta.
- Independent source review in a separate worktree found no blocker. Follow-up checks cover the exact
  mounting joints on both sides and a controller-only route between pages.

The Fight stop ran at native 1920 × 1080 High on an RTX 4060. Each process measured 1,200 frames and 53 shots.
Runs are in order. The 1% column is frame time in milliseconds, lower is better.

| Outfit | Mean FPS | Slowest 1% (ms) | GPU memory (MB) | Ready (s) |
| --- | ---: | ---: | ---: | ---: |
| Issued | 135.27 | 13.95 | 2266 | 6.7 |
| Bobbin | 121.52 | 14.72 | 2351 | 6.9 |
| Caisson | 127.24 | 13.87 | 2351 | 7.0 |
| Issued again | 130.52 | 13.81 | 2266 | 6.5 |

Both outfits cost 85 MB more on the card, of which 84 MB was pictures. The comparison includes the
existing alternate models and dye pipeline as well as the fittings. One run per outfit cannot isolate
the cost of the extra geometry. The other three sets have visual checks only for performance-sensitive poses.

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

# WRACKLINE quality scorecard, version 2

23 December 2026. Made for the loop "score, find the biggest gap, fix, score again". The bar is the finish of current
extraction shooters (ARC Raiders, Marathon, Hunt: Showdown, Escape from Tarkov). It is their quality, never their look, names or
assets. WRACKLINE keeps its own style: off-white ceramic plates on dark graphite machines, a drained seabed under a pale,
overcast sky, blue for the player, amber only for weak points.

## What the scores mean

| Score | Meaning |
|---|---|
| 0 | Not there |
| 2 | Prototype: grey boxes, stand-ins, default look |
| 4 | Early alpha: real pieces, but clearly unfinished or not fitting together |
| 6 | A small studio could release it |
| 8 | Would not stand out as worse beside a current extraction shooter |
| 10 | Among the best in that field |

Half points are allowed. A judge scores only what is in the pictures or the numbers, and names the view for every
statement. What can't be seen is "not judged", never guessed.

## What is judged

| # | Field | Weight | What 8 asks for |
|---|---|---|---|
| 1 | Environments | 20 | Every place is recognisable at a glance and has landmarks for finding the way. Ground, buildings and props have material, wear, wetness and dirt, and sit into each other. Detail at three sizes: skyline, building, hand. Nothing repeats visibly. Traces of who was here |
| 2 | Lighting and post effects | 15 | One clear mood. Contact shadows and bounced light, no flat grey areas, no floating things. Fog gives depth. Exposure, bloom and colour are held back and help reading. No banding, shimmer or hard shadow steps |
| 3 | Character and animation | 13 | Believable body, cloth and gear. Weight shifts, starts, stops, turns and landings. Feet stay planted. Aim, lean and hit reactions blend. No stiff or broken pose in any frame |
| 4 | Guns and hands | 12 | Hands really hold and work the gun. Reloads read as mechanical steps. Recoil, muzzle flash, shells and smoke. Materials hold up close to the camera |
| 5 | Robots | 13 | Silhouettes read at 50 m, each kind different. They sit heavy on the ground. State (calm, searching, fighting) can be seen. Damage shows: plates off, sparks, wreck |
| 6 | Effects | 10 | Impacts by material, tracers, explosions with light, smoke and debris, water splashes and wakes, dust, weather. They fit the light of the scene |
| 7 | Screens | 10 | Loot and state readable at a glance, one visual language, clear order, nothing overlapping. The raid display stays out of the way |
| 8 | Sound | 7 | Every event has a sound with several takes, near and far versions of guns, places with their own air, machines you can place and tell apart by ear, even loudness |
| 9 | Frame rate | not in the total | 60 pictures a second at 1440p on a mid-range card. Can't be measured here: only draw calls, triangles and passes are noted, until it runs on a real graphics card |

The total is the weighted mean of fields 1 to 8, out of 10. A field without a score is left out and said so.

## Added in version 2 (23 December 2026)

Mark-Ryan's newer standard: someone who does this for a living would be impressed, and small things are noticed, such as one tree or the water in
the background looking fake. The fields, weights and the 0 to 10 scale stay as they were, so that rounds can be compared. New is how it is judged:
- Next to real references (`refs/`): six official pictures of ARC Raiders and two photographs of real mudflats. The official pictures are
  chosen and staged by their makers, so they show the best of that game, not its average. 8 is "would not stand out as worse" beside them.
- Three judges score. Five picky specialists look for faults, each in one part, zoomed in: places with light and water, body with guns, robots with
  effects, screens, and motion from frame to frame.
- Pictures one after another are checked for flicker and jumps, by measurement and by eye.
- The game plays a whole raid by itself on foot, and pictures of that count as much as staged ones.

## How a round goes

1. `views.txt` is the fixed list of pictures, always in the same order, 1600 x 900, same seed, same moment. A view that can no longer
   be taken is marked, not swapped. New views get new numbers and count from the next round on.
2. Three judges who made none of it score alone. The field's score is the median. If they differ by more than 2 points,
   the reasons are read and noted.
3. From round 2 on, a judge also sees old and new side by side **without being told which is newer** and says which is better, for each field.
   A change stays only if that comparison doesn't come out worse and the tests still pass.
4. The gaps are ordered by weight times distance to 8, and go to the thread that owns the part.
5. If the total rises by less than 0.3 in two rounds in a row, the loop stops and the reasons go to Mark-Ryan.

## Limits

- These are Claude's scores. They are not players' opinions, and nobody has compared them with players'.
- Pictures come from a software renderer. A real graphics card may differ.
- Pictures don't show feel. Clips are seen as strips of still pictures.
- No judge can hear. Sound is scored from the list of events, the number of takes and measurements, which says nothing about whether it sounds good.

## Where the bar comes from

- ARC Raiders' sound team: live recordings near, middle and far; each machine has its own pattern that changes with what it does;
  rules for the place decide what you hear; a backpack that sounds fuller when it is fuller. https://arcraiders.com/news/soundscapes-blog
- Its makers on the world and the robots: objects blended into the ground, machines that feel heavy and industrial through
  physics and procedural animation, sound instead of screen elements for distance and threat.
  https://www.unrealengine.com/en-US/developer-interviews/embark-studios-build-the-award-winning-arc-raiders-with-unreal-engine
- Digital Foundry, as reported by iXBT: an even frame rate came from leaving expensive techniques out, while the look stays cohesive
  and clear. https://ixbt.games/en/news/2025/11/09/arc-raiders-pokazala-rekordnuiu-proizvoditelnost-na-pk-obzor-digital-foundry.html
- Marathon's weak spot in its open test: loot that blends into the scenery and icons that don't say what they are.
  https://comicbook.com/gaming/feature/marathon-has-the-gameplay-but-the-ui-needs-serious-work/

The wording of "what 8 asks for" is Claude's own, drawn from these and from general knowledge of the games.

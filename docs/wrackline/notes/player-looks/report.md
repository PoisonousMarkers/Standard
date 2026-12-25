# Player looks: swappable armour and colours

A new page, **Looks**, in the town. You see yourself on the left and can turn round. On the right you change how your armour looks.

## What you can change

| | |
|---|---|
| Helmet | Regular, Runner, Rigger, Breacher, Watcher |
| Arms | Regular, Light, Heavy |
| Legs | Regular, Light, Heavy |
| Plates | nine colours |
| Cloth | six colours |
| Marks and lights | six colours |

All of it mixes freely. The colours also go onto the packs, vests and boots you wear. The holster keeps its own.

## What I chose

- **Looks only.** No part changes how you move, what you carry or how you get hurt. Armour that protects stays with the vests.
- **You buy each one once, with the town's chits.** What you have on now is free. A part costs 40 to 150, a colour 20 to 40. All prices are placeholders in `assets/data/looks.json`.
- **They are never lost.** They are not items, take no room, and stay yours when you go down.
- **You can try everything on before you pay.**
- **No chest slot,** because the vests already replace the chest.
- **No amber or red lights,** because amber means a weak point on the machines.

## Try it

`wrackline --home`, then the page Looks. `--looks helmet=runner,arms=heavy,plates=rust` puts looks on in the yard and with `--fit`.

## Merging

`player-looks.bundle` holds the branch `claude/project-thread-v5prrz`, two commits, d569f997 and d045a938, on top of 85af6212 (early base 13 with movement round 3b). It is not part of base 13.
Nothing was pushed or merged. A saved game from before opens as usual and starts with the regular look.

For the town scene: the dress of the player is `campaign.wardrobe.dress()`, in HomeScene `m_wardrobe->dress()`. Set it as `art.dress` before
`Art::loadModels`. The page is called `Looks`.

## Checked

- All 995 tests pass, 14 of them new: buying, keeping, old and damaged saved games, and the page with the mouse, the keys and the gamepad.
- The town's own test run and the whole game's (menu, town, three raids, stop and go on) both pass. They play in the regular look.
- The guns stay out of the thickest parts in the four movements I measured. The Breacher helmet's cheek sinks up to 3 cm into the stock
  of the longest rifle. You don't see it in the pictures.
- Everything was drawn without a graphics card, so I could not judge speed. The first time you try a new colour, the picture takes a
  moment to change.

## Seen on the way, not changed

- The engine's `renderPreview`, which draws the small pictures of guns, lights things from the opposite side: it uses the shader of the
  mirrored reflection probe. My page works round it. Putting it right in the engine would change the light in the gun pictures.
- When the regular suit kneels, there is a small hole and a black patch on the inside of the left thigh, and the kneecap sits low.
  Both were there before.

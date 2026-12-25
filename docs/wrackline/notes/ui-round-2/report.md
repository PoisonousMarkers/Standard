# Screens, round 1 of raising the game

Bundle `wrackline-screens-2.bundle`, branch `wrackline-screens-2`, one commit on top of 1d4799d (`wrackline-everything-2`).

| Asked for | Done |
| --- | --- |
| Raid display always fully open | The two nearest ways out that can be used, or the next to open. V (LB on a pad), held: all of them, the water in numbers, the clock |
| Messages that pile up and contradict | One at a time. A new line on the tide replaces the old one; "your pack is full" and the like come first |
| Page after a raid | Worth in chits, best find, found and brought back apart. Out: High Staithe behind it. Down: your pack on the seabed, what you lost, and where it waits |
| Names over the pictures, small grey text | One line under the picture; a part's tier is one to three marks. Slot text about an eighth larger and lighter, details in the storage about 1 point larger |
| Danger marks across the figure | A wide ring that keeps off the figure. Dashes: searches. A bar that fills: notices you. Red: hunts you. Two points: about to fire |
| Gadgets through the open pack | Hidden while the pack is open, and so is the aim |

Also changed: marks for "it notices you" were amber and are white now, because amber means a weak point. Times of the
ways out count down like the clock ("Closes in 14:56") instead of naming a second clock.

Checked: all 757 unit tests passed; after that only the ring's size, a count for the self-test and the READMEs
changed, and the 62 tests on those parts were run again. The six self-tests passed (`--home`, `--storage`, `--loot`, `--raid`, the yard,
`--game`), the last two raid ones again at the end. Looked at in 1600x900, 1280x720, 1024x768 and 3440x1440.

Not checked: a Windows build, and speed on a real graphics card.

Left for others: the test wording is with "Complete a full run, start to end". Prices are placeholders, so two boxes of
medicine and three cables are worth 18 chits; that makes a good raid look poor on the new page.

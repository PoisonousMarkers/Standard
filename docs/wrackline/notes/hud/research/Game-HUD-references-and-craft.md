# Let every HUD mark earn its place

The best current HUDs become detailed by showing more truth inside a few fixed blocks, not by adding blocks or ornament. Extraction shooters have largely settled on one layout: health bottom left or bottom centre, weapon bottom right, compass top centre. For a salvage diver's HUD, keep that layout and draw it like diving equipment: scales whose ticks have values, plates that break one at a time, a tide-clock arc for the deadline, and small engraved print outside the data. Two limits decide most of the rest. A bright overcast sky defeats thin light type, so data needs near-solid graphite behind it. The colour rules leave no colour for "warning", so the player's own low states must change form, by inverting to a ceramic plate with graphite digits, instead of turning amber or red. Layout, contrast and text size rest on good evidence. Animation timing does not: apart from Valve's older published code, no studio studied gives milliseconds, so most timings here are proposals.

**Labels.** **[S]** a linked source says it. **[M]** our own measurement: from screenshots (about ±15%), by calculation, or read in Wrackline's code on 23 December 2026. **[P]** a proposal to be tuned by eye. Sizes are pixels at 1920×1080.

## Five principles carry detail without clutter

**1. Keep the layout familiar and spend originality on material.** ARC Raiders puts the compass top centre with the countdown below it, shield and health bottom left, and weapon, ammunition and last quick item bottom right [S] ([ARC Raiders Wiki](https://arcraiders.wiki/wiki/Game_UI)). Strong games then repeat one signature. The Cycle used a 45° cut everywhere [S] ([Dan Pratt](https://prattatatat.com/blog-full/2021/12/21/the-cycle-frontier)). Wrackline's could be a ceramic plate with one clipped corner and one slotted screw [P].

**2. Show the inactive part.** ARC dims leading zeros and collapses the stowed gun to a strip [M] ([Fonts In Use](https://fontsinuse.com/uses/75579/arc-raiders-video-game)). Marathon hatches lost shield instead of leaving a gap [M] ([Too Much Gaming](https://www.toomuchgaming.net/blog-news/marathon-review)).

**3. Keep ornament at a third of the data's strength.** Cyberpunk 2077's style manual sets frame lines at 30% and plates at 80–95%, and a state change alters only the frame and one tint [S] ([Vilimovský](https://www.behance.net/gallery/133185623/Cyberpunk-2077User-Interface-%28Part-2%29)). Its decoration still shared the red of functional elements, and some players tried to read it as information [S] ([Interface In Game](https://interfaceingame.com/articles/cyberpunk-2077-ux-ui-critique), [SuperJump](https://medium.com/super-jump/a-ux-analysis-of-cyberpunk-2077s-hud-f74afe6b9961)).

**4. Give every tick a value and every colour one meaning.** The gauge standard IS 3624 keeps extra markings to a minimum, preferably outside the pointer's sweep [S] ([IS 3624](https://law.resource.org/pub/in/bis/S05/is.3624.1987.pdf)). A real cylinder gauge separates major from minor ticks by width, 3.5:1, and hardly by length, 1.3:1 [M] ([DirZone](https://www.dirdirect.com/products/dirzone-52mm-spg-black)). Equal-width ticks look fake [P].

**5. Put urgency near the aim and state in the corners.** Objects crowd each other when their spacing is under about half their distance from the point of gaze, and larger letters do not help [S] ([Pelli & Tillman](https://www.cns.nyu.edu/~david/courses/perceptionGrad/Readings/Pelli-NatNeurosci2008.pdf)). Distant colour changes were missed 24% of the time, while motion was noticed almost always [S] ([Bartram et al.](https://www.interruptions.net/literature/Bartram-IJHCS03.pdf)). A corner alert must therefore change brightness or move, and each corner block needs one large number with clear space around it.

## The colour rules demand solid plates and inverted warnings

The off-white, blue, amber and red below are the game's own values. The graphite `#1B1E22` is an assumed plate colour, blended in sRGB over a pale sky of grey 220 [M].

| Ink | On solid graphite | Plate opacity for 3:1 | Plate opacity for 4.5:1 | On ceramic |
|---|---|---|---|---|
| Off-white `#F2F4F5` | 15.2 | 42% | 57% | 1.3 |
| Player blue `#4DA3FF` | 6.4 | 73% | 87% | 1.9 |
| Amber `#FFA326` | 8.4 | 64% | 78% | 1.4 |
| Red `#FF5A4A` | 5.4 | 79% | 93% | 2.2 |

Microsoft asks for 4.5:1 on text and gameplay icons and 3:1 on large elements [S] ([XAG 102](https://docs.xbox.com/build/game-principles/accessibility/xag-deep-dives/xag-102-contrast)), measured at the worst part of the background [S] ([XAG 102, Microsoft Learn](https://learn.microsoft.com/en-us/gaming/accessibility/xbox-accessibility-guidelines/102)). A subtle 35% scrim gives off-white only 2.6:1 [M]. **Use 90% graphite behind data and feather only the empty margin** [P]. If the engine blends in linear light, off-white needs 79% and blue 97% [M], so test the final frame. Print only graphite on ceramic (12:1) [M].

Shearwater's dive computers solve the warning problem without colour: a warning is a steady inverted block, a critical alert flashes between inverted and normal [S] ([NERD 2 manual](https://www.divegearexpress.com/amfile/file/download/file/35/product/7454/)). **Adopt that as the only low-state language** [P]. Selection may also use ceramic, but only on a header or tile; an inverted number always means low [P].

Wrackline's code currently breaks the colour and tick rules in these places [M]:

| Today | Change to [P] |
|---|---|
| Aim dot turns amber on any robot | Amber only when the shot would hit a weak point |
| Blocked-muzzle cross is amber | Off-white hollow circle with a slash |
| Low health, broken vest, exhaustion and empty gun are red | Inversion, hatching or outline |
| Kill mark is red | Off-white |
| Open ways out are green | Blue, filled when open and outlined when shut |
| Vest bar always has 10 segments, so 5 or 7.5 points each | Plates of 25 points |

## One shared recipe makes the blocks look finished

Build every panel in this order [P]: soft shadow; 90% graphite plate; texture under 10%, on the plate only; track in a dark version of the fill; fill with a 1 px bright leading edge; ticks; frame at 30%; number at 100%; engraved print outside the data at 25–35%. Three line weights suffice: 1 px for decoration, 2 px for frames and icons, 3–5 px for emphasis.

**Type.** The minimum body height is 18 px on PC and 26 px on console, with capitals only for one- or two-word labels [S] ([XAG 101](https://docs.xbox.com/build/game-principles/accessibility/xag-deep-dives/xag-101-text-display)). Wrackline's raid text is 21 [M]. Use primary values of 40–56 px, secondary 24–28 and labels 18–21 [P]. ARC Raiders sets body text in Barlow [S] ([Fonts In Use](https://fontsinuse.com/uses/75579/arc-raiders-video-game)), which Wrackline also ships [M]. A more distinctive, openly licensed pair is DINish for readings, with tabular figures [S] ([GitHub](https://github.com/playbeing/dinish)), and Routed Gothic, an engraving style [S] ([webonastick](https://webonastick.com/routed-gothic/)), for text that never changes [P]. Maker, type and serial may appear once per block and must stay identical everywhere [P].

**Margin.** Broadcast guidance keeps graphics 5% from each edge, or 96 and 54 px [S] ([EBU R 95](https://tech.ebu.ch/docs/r/r095.pdf)). Wrackline uses 36 [M]. Move to 96/54 with a safe-area slider; for PC only, 67/38 is a reasonable lower limit [P].

**Tilt and motion.** Returnal's corner panels lean about 1.5–2.3° [M] ([PlayStation Blog](https://blog.playstation.com/?p=348960)). Try 1.5°, and drop it if small text softens [P]. Common timing [P]: appear in 150 ms, leave in 120 ms, hold 4 s after the last change, fade out over 400 ms, return within 100 ms. Fade to nothing rather than to a faint ghost.

**Density.** Allow three to five blocks when calm and at most seven in a fight [P].

## Concrete values per element

### Health and vest: one scale, two or three plates

**Evidence.** Segments should express a rule: Marathon's shield regenerates to the next 20-point pip [S] ([Bungie](https://www.bungie.net/7/en/News/Article/marathon_symbiosys_update_preview)). In a television test, health as a number at the top gave the best escape rate (76%) and a bar there the worst (46%), although players preferred the bar [S] ([Peacocke et al.](https://www.yorku.ca/mack/ec2018.html)). ARC's block spans about 15% of the width [M] ([Fonts In Use](https://fontsinuse.com/uses/75579/arc-raiders-video-game)).

**Proposal.** Bottom left, 330 × 100 px. Health is a 44 px number plus a continuous 300 × 14 px off-white bar with block ticks at 25, 50 and 75 and hairlines every 5. The vest sits above as separate blue plates of 25 points: two for the 50 vest, three for the 75. A damaged plate drains; a broken one keeps a cracked outline, because vests do not mend in a raid. On damage the fill cuts at once, the lost part stays hatched for 350 ms, then drains over 400 ms. While bandaging, hatch the bar up to its final value. Stamina is a 3 px line, hidden 600 ms after refilling.

### Weapon and ammunition: count what you can see

**Evidence.** ARC's active gun gets a solid white header with black text, the stowed one a thin strip [M] ([Fonts In Use](https://fontsinuse.com/uses/75579/arc-raiders-video-game)). Hunt draws one mark per round [M] ([Timo Danter](https://timodanter.artstation.com/projects/Nqz8ad)). An ammunition number beside the gun beat every corner display, with about 35% fewer wasted trigger pulls than corner icons [S] ([Peacocke et al.](https://www.yorku.ca/mack/ieee_gem2015.html)).

**Proposal.** Bottom right, 300 × 104 px: ceramic header with the gun's name in graphite, magazine 46 px, reserve 24 px at 65%, and a flat silhouette of the real model with its parts. Show one tick per round up to 40, then 20 equal shares; spent ticks stay as dark slots. Change the count when the magazine seats. At 25%, invert the magazine number. When empty, treat it as critical and show the reload key near the aim after 250 ms.

### Gadgets: each slot explains itself

**Evidence.** This is the weakest-sourced area. Destiny 2 shows empty, charging, ready and extra charges through outline, fill, brightness and small bars, without text [M] ([Klaverweide](https://www.behance.net/gallery/60073341/Destiny-2-UI-Visual-Design)).

**Proposal.** 52 px tiles left of the weapon, 8 px apart. The chosen tile is ceramic with a graphite icon; the others are graphite with an off-white icon. Always show an 18 px count. An empty tile keeps a 30% outline. A use shows a 40 px ring at the aim, running for the true time.

### Tide and raid time: a tide clock cut in half

**Evidence.** A tide clock turns once per tide, high water at the top and low at the bottom [S] ([Wikipedia](https://en.wikipedia.org/wiki/Tide_clock)). Dive computers separate how long you may stay from how long you need to surface [S] ([NERD 2 manual](https://www.divegearexpress.com/amfile/file/download/file/35/product/7454/)). ARC's HUD clock shows only the end of the round; each exit's own countdown is on the map [S] ([ARC Raiders Wiki](https://arcraiders.wiki/wiki/Game_UI)).

**Proposal.** Under the compass, hang a 180 × 64 px arc: the lower half of a tide dial, a pale wedge as the hand, a block tick every 5 minutes, a hairline every minute, and a full-width end mark reading WATER BACK. Put minutes inside at 40 px and seconds at 20. A movable **blue** mark shows the latest moment to leave for the nearest usable way out; omit it if travel time cannot be estimated honestly. After the blue mark, invert the digits. In the last minute, flash them as critical. The arc stays linear in time. The existing tide staff shows height and may follow the sea's real curve, but the two must not share a scale. Announce a way out opening or closing beside the dial.

### Compass: a card behind a fixed line

**Evidence.** ARC's tape covers about a third of the screen, has no background and fades at its ends [M] ([Fonts In Use](https://fontsinuse.com/uses/75579/arc-raiders-video-game)); counting ticks in the saved crop gives 5° steps [M]. Extractions appear on it only within about 400 m and when faced [S] ([ARC Raiders Wiki](https://arcraiders.wiki/wiki/Game_UI)). A compass alone guides poorly: players took 56.4 s to reach a waypoint, against 21.6 s with a guide line [S] ([Peacocke et al.](https://www.yorku.ca/mack/ec2018.html)).

**Proposal.** 660 px for 110°, or 6 px per degree. Hairlines every 5°, 3 px blocks with letters every 45°, a fixed centre line and a three-figure bearing on a graphite plate. Give the whole tape a feathered graphite bed, unlike ARC, because this sky is bright. Fade the outer 12%. Ways out are blue and stay at the tape's end with a chevron. Move ticks at sub-pixel precision to avoid shimmer.

### World markers: quiet in the middle, clamped at the edge

**Evidence.** Xonotic's shipped settings clamp markers 6% from the edge, fade them to 25% near the crosshair and never shrink them below half size [S] ([Xonotic](https://gitlab.com/xonotic/xonotic-data.pk3dir/-/raw/master/xonotic-client.cfg)).

**Proposal.** Use those values. Icons are 32 px with a 2 px graphite outline; distance is 18 px in whole metres on a small plate. Show at most two ways out plus the lost pack. Add an up or down chevron beyond 3 m of height difference. Use one sign everywhere.

### Detection: shape first, red only when hunted

**Evidence.** ARC machines carry the state themselves: blue on patrol, yellow when alerted, red in combat [S, search extract] ([ARC Raiders Wiki](https://arcraiders.wiki/wiki/ARC)). Horizon adds a flashing red diamond for an incoming attack and a draining ring for a fading search [S] ([Horizon critique](https://medium.com/@a_kill_/horizon-zero-dawn-ui-critique-79663362429)). Yellow and blue are both taken here.

**Proposal.** Keep Wrackline's existing vocabulary: a filling bar for noticing, three dashes for searching, red for hunting, two points for about to fire. Noticing and searching stay off-white. Marks are 34° wide and 5 px thick; on lock they snap to 8 px within 80 ms, then shrink. The fire warning must start on the same frame as the machine's own light and sound. Show at most four, merge any within 20°, and dim marks for visible machines to 40%.

### Being hit: a wedge that turns with you

**Evidence.** Valve's published Team Fortress 2 code slides a wedge inward over 100 ms, scales it with damage, keeps it for 1–2 s and fades it over the last 30% [S] ([Source SDK](https://raw.githubusercontent.com/ValveSoftware/source-sdk-2013/master/src/game/client/tf/tf_hud_damageindicator.cpp)). The health test's authors advise against blood splatter [S] ([Peacocke et al.](https://www.yorku.ca/mack/ec2018.html)).

**Proposal.** A red wedge 14–40° wide by damage, living 0.9–1.8 s, sliding 30 px inward on a ring separate from the detection marks. Update its angle every frame. Hollow means the vest took it, solid means health did. A breaking plate adds one 250 ms edge flash at 25% and a crack sound.

### Hit confirmation: five results, five shapes

**Evidence.** Helldivers 2 separates ricochet, partial and full penetration by marker [S] ([U.GG](https://u.gg/hd2/guides/armor-pen-helldivers2)). ARC's developers reject damage numbers and health bars and rely on sparks, smoke, sound and lasting damage [S] ([GamingBolt](https://gamingbolt.com/?p=631203)). Xonotic's hit pulse lasts 200 ms [S] ([crosshair code](https://gitlab.com/xonotic/xonotic-data.pk3dir/-/raw/master/qcsrc/client/hud/crosshair.qc)).

**Proposal.** No numbers.

| Result | Mark | Life |
|---|---|---|
| Plain hit | Four off-white ticks, 9 × 2 px | 200 ms |
| Ricochet | Two hollow grey chevrons facing outward | 160 ms |
| Weak point | Four **amber** tapered ticks, 14 × 3 px | 260 ms |
| Part broken | Ring opening from 14 to 34 px; amber only if it was a weak point | 320 ms |
| Kill | Off-white ticks closing into an X | 440 ms |

A stronger result replaces a weaker one. A repeat restarts the hold without dropping to zero opacity, or automatic fire will flicker.

### Pick-ups: one lane, merged rows

**Evidence.** Xonotic shows pick-ups for 3 s with a 0.15 s fade [S] ([Xonotic HUD settings](https://gitlab.com/xonotic/xonotic-data.pk3dir/-/raw/master/_hud_common.cfg)). ARC uses a dark card with thumbnail and bold name [M] ([GamesRadar](https://www.gamesradar.com/games/third-person-shooter/weather-monitor-system-project/)).

**Proposal.** Right edge above the weapon, at most five rows of 30 px: icon, name in sentence case, count, weight. Slide 16 px in 140 ms; keep 3 s, or 4.5 s for rare finds. The same item within 1.5 s raises the count. Mark rarity with one to four pips, since colour is reserved.

### Prompts: at the object, then smaller

**Evidence.** ARC places a small dark strip with key cap and capitals at the object [M] ([GameSpot](https://www.gamespot.com/articles/arc-raiders-on-the-map-quest-guide/1100-6537701/)). A Hunt player disliked a large mid-screen key prompt that could not shrink to an icon [S] ([Steam](https://steamcommunity.com/app/594650/discussions/8/4517758633224977920/)).

**Proposal.** 30 px ceramic key cap with a graphite letter, verb and object at 20 px. Show it within 2.5 m, with only a dot out to 8 m. A 3 px ring around the key shows hold time. After three uses, shorten to key plus icon. A rival item must score 15% better to take focus, which stops flicker over loot piles.

### Low states: invert, pulse, settle

**Evidence.** Half-Life 2's script, as shipped with Garry's Mod, gives one strong flash and then pulses every 0.8 s [S] ([animation script](https://raw.githubusercontent.com/Facepunch/garrysmod/master/garrysmod/scripts/HudAnimations.txt)). Safety allows at most three flashes in any second [S] ([W3C](https://www.w3.org/WAI/WCAG22/Understanding/three-flashes-or-below-threshold.html)). Returnal reserves cracks, glitch and vignette for near death [S] ([PlayStation Blog](https://blog.playstation.com/?p=348960)).

**Proposal.**

| State | Enters | Look |
|---|---|---|
| Low | Health 35%, magazine 25% | Number inverts, steady |
| Critical | Health 15%, magazine empty, last minute | Three pulses at 1 Hz, then steady; larger plate |
| Near death | Same as critical health | Graphite darkening on the outer 12%, heartbeat; no red, no blur |
| Recovered | Health above 40% | Clears within 300 ms |

Show "- -" for missing data, never 0. Offer a switch for pulses and darkening.

## What could not be verified

**Timing and size.** No current extraction shooter or crafted action game studied publishes milliseconds, fade delays or HUD pixel sizes. Sourced timings come from Valve and Xonotic code, which is first-person and older.

**Coverage.** Evidence is thin for Delta Force, Arena Breakout and Dark and Darker, and absent for The Division 2, Control and Remnant 2. No source describes in detail how current extraction shooters show hit direction, and no "you are seen" meter was documented apart from Marathon's area alert, whose meaning is our reading. Whether ARC shows any hit marker is disputed.

**Source quality.** Several pages were read only as search extracts or through a summarising reader; reopen them before quoting. The HUD experiments used small groups, one on a television 15 feet away.

**Untested here.** No study was found comparing an arc, a staff and a number for reading a deadline, so the tide dial is reasoned from instruments, not proven. The contrast figures assume a plate colour and sRGB blending. Colour-blind play and flash safety need real tests. Wrackline was read as code, not seen running.

## Conclusion

The theme's strict colours are an advantage. With amber and red withheld from the player's own problems, any amber on screen means "shoot here" and any red means "this wants to kill you".

Fix the colour conflicts and plate opacity first, then build the vest plates, tide dial and hit shapes, which carry most of the new meaning. Judge each at game speed over the brightest sky and a muzzle flash. Then switch all decoration off: if the HUD reads better without it, the decoration is still too loud.

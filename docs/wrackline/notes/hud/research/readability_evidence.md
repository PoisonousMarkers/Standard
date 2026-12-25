# HUD readability, layout, density and accessibility: evidence and checkable rules

Researched 23 December 2026. How to read this:
- **Cited Findings** = what a page says. Pages were read through a fetch tool that summarises, so treat quotation marks as "as extracted", not proof-read against the original.
- **Inferences** = my own reasoning or arithmetic. **CALC** = I computed it (sRGB, WCAG relative-luminance formula). Nothing here was measured on a real build.
- **[memory]** = remembered, not checked this session.

## 1. Which rules can a HUD be checked against? (the checklist)

### Takeaway
A pale overcast sky is the worst case for a white HUD. White on a 200–220 grey sky is only 1.4–1.7:1 against a 4.5:1 target, so every light glyph needs a dark plate, or at least a dark outline, that passes on the brightest frame. Published standards settle size, contrast, flashing and safe areas. They do not settle fade timings or element counts, which are marked as judgement.

### Cited Findings
Type S = the number is in the source. Type I = my threshold, with the source or reasoning behind it.

| # | Check (at 1920x1080 unless stated) | Pass value | Type | Basis |
|---|---|---|---|---|
| 1 | Smallest text, PC | ≥18 px body height (descender to ascender) | S | [XAG 101](https://docs.xbox.com/build/game-principles/accessibility/xag-deep-dives/xag-101-text-display) |
| 2 | Smallest text, console/TV | ≥26 px (52 px at 4K) | S | [XAG 101](https://docs.xbox.com/build/game-principles/accessibility/xag-deep-dives/xag-101-text-display) |
| 3 | Smallest text, handheld | Never <14 px, aim ≥18 px (at 720p: 9 and 12 px) | S | [Microsoft handheld guidelines](https://learn.microsoft.com/en-us/gaming/gdk/docs/gdk-dev/pc-dev/handheld/handheld-guidelines-and-testcases) |
| 4 | Subtitles | ≥46 px by default or option; ≤40 characters a line; 2 lines | S | [Game Accessibility Guidelines](https://gameaccessibilityguidelines.com/if-any-subtitles-captions-are-used-present-them-in-a-clear-easy-to-read-way/) |
| 5 | Text and gameplay-relevant icons vs background | ≥4.5:1 | S | [XAG 102](https://docs.xbox.com/build/game-principles/accessibility/xag-deep-dives/xag-102-contrast) |
| 6 | Large text/elements (≥36 px PC, ≥52 px console) | ≥3:1 | S | [XAG 102](https://docs.xbox.com/build/game-principles/accessibility/xag-deep-dives/xag-102-contrast) |
| 7 | Inactive/greyed text | ≥3:1 | S | [XAG 102](https://docs.xbox.com/build/game-principles/accessibility/xag-deep-dives/xag-102-contrast) |
| 8 | High-contrast HUD option | ≥7:1 for every element | S | [XAG 102](https://docs.xbox.com/build/game-principles/accessibility/xag-deep-dives/xag-102-contrast) |
| 9 | Where contrast is measured | At the lowest-contrast part of the backing, so brightest sky for light text | S | [XAG 102](https://learn.microsoft.com/en-us/gaming/accessibility/xbox-accessibility-guidelines/102) |
| 10 | Stroke width | 10–16% of character height, never <1 px | S (draft office-display standard) | [HFES 100-2026 draft](https://www.hfes.org/Portals/0/Uploads/BSR%20HFES%20100-2026%20Draft%20%28003%29.pdf) |
| 11 | Tracking | ≥0.12 × font size (stated for blocks of 2+ lines) | S | [XAG 101](https://learn.microsoft.com/da-dk/gaming/accessibility/xbox-accessibility-guidelines/101) |
| 12 | ALL CAPS | Labels of 1–2 words only; sentence case available for anything longer | S | [XAG 101](https://docs.xbox.com/build/game-principles/accessibility/xag-deep-dives/xag-101-text-display) |
| 13 | HUD/text scale | Up to 200% of minimum size, icons scale too, nothing lost | S | [XAG 101](https://docs.xbox.com/build/game-principles/accessibility/xag-deep-dives/xag-101-text-display) |
| 14 | Safe margin | All HUD graphics ≥5% in: 96 px left/right, 54 px top/bottom (pixels are CALC) | S | [EBU R 95](https://tech.ebu.ch/docs/r/r095.pdf) |
| 15 | Flashing | ≤3 flashes in any second | S | [WCAG 2.3.1](https://www.w3.org/WAI/WCAG22/Understanding/three-flashes-or-below-threshold.html), [XAG 118](https://learn.microsoft.com/en-us/gaming/accessibility/xbox-accessibility-guidelines/118) |
| 16 | Colour | Never the only signal; every coloured state also has shape, icon, pattern or text | S | [XAG 103](https://learn.microsoft.com/en-gb/gaming/accessibility/xbox-accessibility-guidelines/103) |
| 17 | Message time | ≥0.3 s per word as a floor | S | [BBC guidance, restated by Clevercast](https://clevercast.com/bbc-subtitling-guidelines) |
| 18 | Typefaces | 2 | S (one practitioner) | [UI/UX art director article](https://bootcamp.uxdesign.cc/7-obvious-beginner-mistakes-with-your-games-hud-from-a-ui-ux-art-director-d852e255184a) |
| 19 | "Look here" colours | 1 hot-action colour | S (one practitioner) | [Same article](https://bootcamp.uxdesign.cc/7-obvious-beginner-mistakes-with-your-games-hud-from-a-ui-ux-art-director-d852e255184a) |

### Inferences
| # | Check | Pass value (judgement) | Reasoning |
|---|---|---|---|
| 20 | Dark plate behind white text over a 220-grey sky | Effective opacity ≥50% for 4.5:1, ≥64% for 7:1; off-white needs ≥56% / ≥70% | CALC, sRGB-space blend; see section 2 |
| 21 | Same, if the engine blends UI in linear light | ≥75% (white), ≥81% (off-white) for 4.5:1 | CALC. Find out which blend the build uses, and check the final frame |
| 22 | Amber, red or blue text on a plate | Needs a darker plate than white: ~70% for amber, ~80% for light blue; mid red fails even at 80% | CALC; see section 5 |
| 23 | Warning pulse | ≤1 Hz, soft ease in and out | Well under 3 a second; matches the "slow" cues in Bartram's study |
| 24 | Message time in combat | 1.5 s + 0.35 s × words, minimum 3 s | About 1 s to notice motion, then BBC reading pace, plus slack. Example: 6 words = 3.6 s |
| 25 | Animation | In 150–225 ms decelerating; out 100–200 ms accelerating; nothing >400 ms except idle fades | Material Design numbers, trimmed for games |
| 26 | Idle fade | Hold 3–5 s after last change, fade out 300–500 ms, return in ≤150 ms | Judgement; only one weak precedent found (3 s) |
| 27 | Weight tiers | Exactly three visible levels: value > label > decoration. A squint or blur test shows values first | Practitioner hierarchy advice |
| 28 | Outer margins | One margin value on all four corners, tolerance 0 px by visual edge, not box edge | Craft judgement |
| 29 | Icon set | One stroke weight, one corner radius, one grid, one perspective | Craft judgement |
| 30 | Ultra-wide | HUD anchored to a centred 16:9 frame by default, with an option to push outward | See section 6 |

### Gaps
- No standard gives a maximum number of HUD elements, an idle-fade time or an icon stroke weight. Any such number is taste or convention.

## 2. What sizes, stroke weights and contrast keep HUD text readable, including over a bright overcast scene?

### Takeaway
Use 18 px as the hard PC floor and 26 px as the TV floor. Over pale sky, text colour cannot fix contrast; only darkening what is directly behind the glyph can. A solid backing was the fastest-read treatment in the outdoor-background study found.

### Cited Findings
**Size**
- XAG 101 minimum body heights: console 26 px at 1080p and 52 px at 4K; PC/VR 18 px and 36 px; mobile/streaming 18 px at 100 DPI, 36 at 200, 72 at 400. These are launch defaults that players should be able to enlarge — [Xbox docs, current page](https://docs.xbox.com/build/game-principles/accessibility/xag-deep-dives/xag-101-text-display). The archived copy gives the same numbers — [Microsoft Learn](https://learn.microsoft.com/da-dk/gaming/accessibility/xbox-accessibility-guidelines/101)
- Size means highest ascender to lowest descender. Faint pixels under 2:1 contrast do not count — [XAG 101](https://learn.microsoft.com/da-dk/gaming/accessibility/xbox-accessibility-guidelines/101)
- Handheld: text and "user-actionable symbols" legible from 12 inches; at 1080p floor 14 px, recommended 18; at 720p floor 9, recommended 12 — [Microsoft handheld guidelines](https://learn.microsoft.com/en-us/gaming/gdk/docs/gdk-dev/pc-dev/handheld/handheld-guidelines-and-testcases)
- Subtitles no smaller than 46 px at 1080p, by default or option — [Game Accessibility Guidelines](https://gameaccessibilityguidelines.com/if-any-subtitles-captions-are-used-present-them-in-a-clear-easy-to-read-way/)
- A practitioner quoted in 2020 recommended 28 px, against an 80 px TV-industry norm (extracted text; units and context not verified) — [Game Developer](https://gamedeveloper.com/design/legible-font-still-one-of-the-biggest-accessibility-issues-in-games)
- Viewing distances used by one UI art director: under 5 ft PC, up to 10 ft console — [Bootcamp/UX Design](https://bootcamp.uxdesign.cc/7-obvious-beginner-mistakes-with-your-games-hud-from-a-ui-ux-art-director-d852e255184a)

**Shape and weight**
- Draft HFES 100-2026: x-height ≥16 arcmin, comfortable ≥22, kept under 30. Text under 3:1 contrast should be ≥30 arcmin. Stroke 10–16% of character height, at least 1 px. Width-to-height 0.6–0.9 preferred, about 0.71 for capitals and numerals. Written for office displays, and a draft — [HFES draft](https://www.hfes.org/Portals/0/Uploads/BSR%20HFES%20100-2026%20Draft%20%28003%29.pdf)
- XAG 101 lists weight as something to consider but sets no number. It asks for a sans-serif option — [XAG 101](https://learn.microsoft.com/da-dk/gaming/accessibility/xbox-accessibility-guidelines/101)

**Contrast and changing backgrounds**
- 4.5:1 standard, 3:1 large or inactive, 7:1 high-contrast mode — [XAG 102](https://docs.xbox.com/build/game-principles/accessibility/xag-deep-dives/xag-102-contrast)
- Over a non-solid background, measure against the lowest-contrast area — [XAG 102](https://learn.microsoft.com/en-us/gaming/accessibility/xbox-accessibility-guidelines/102)
- It recommends offering a solid background with adjustable opacity. It credits For Honor's icons with both a white outline (survives dark scenes) and a black outline (survives light scenes) — [XAG 102](https://learn.microsoft.com/en-us/gaming/accessibility/xbox-accessibility-guidelines/102)
- Outdoor text study, 18 people, 6 backgrounds including sky and foliage: text on a solid "billboard" was read fastest, green next, red worst; style effect F(5,85)=19.86, p<.001. Brighter surroundings slowed several unbacked styles but not the billboard. Limits: see-through AR glasses, blue text on white, and the backing hides the scene — [Gabbard et al., IEEE VR 2005](https://ed-swan.github.io/publications/papers/2005_Gabbard-etal_Text-Drawing-Styles_IEEE-VR.pdf)
- UI art director's advice: black strokes or dark backing shapes behind text — [Bootcamp/UX Design](https://bootcamp.uxdesign.cc/7-obvious-beginner-mistakes-with-your-games-hud-from-a-ui-ux-art-director-d852e255184a)

### Inferences
**CALC: contrast with no backing**

| Background grey (sRGB) | White | Off-white (236,232,222) | Near-black (16) |
|---|---|---|---|
| 117 | 4.6 | 3.8 | 4.1 |
| 150 | 3.0 | 2.4 | 6.4 |
| 170 | 2.3 | 1.9 | 8.2 |
| 200 | 1.7 | 1.4 | 11.4 |
| 220 | 1.4 | 1.1 | 13.9 |

- Pure white only passes 4.5:1 on greys at or below about 118. Overcast sky, fog, snow and pale concrete all fail.

**CALC: lowest opacity of a near-black plate (12,14,16)**

| Text / scene grey | sRGB blend: 3:1 | 4.5:1 | 7:1 | Linear blend: 4.5:1 |
|---|---|---|---|---|
| White / 200 | 28% | 44% | 60% | 69% |
| White / 220 | 35% | 50% | 64% | 75% |
| White / 235 | 39% | 53% | 66% | 79% |
| Off-white / 200 | 36% | 52% | 67% | 77% |
| Off-white / 220 | 42% | 56% | 70% | 81% |

- The popular 20–35% "subtle" scrim therefore fails over sky even for pure white. White on a 35% plate over 220 grey is 3.0:1, off-white 2.5:1.
- Suggested layering, cheapest first:
  1. Dark plate or a feathered gradient at the opacities above, directly behind text.
  2. A 1–2 px near-black outline at ~80–90% on every glyph and thin line, so it survives where the plate feathers out.
  3. A soft shadow (4–8 px) as an extra only. A blurred shadow has low peak opacity, so it does not reach 4.5:1 by itself.
  4. Background blur removes busy detail (branches, grass) but does **not** darken. Always pair blur with darkening.
- Stroke: at 18–26 px body height, 2 px strokes are a sensible floor for glyphs and icon lines; 1 px hairlines should be decoration only. Hairline or "light" weights lose contrast to anti-aliasing.
- CALC, visual size of body height: 26 px on a 55-inch TV at 10 ft is about 19 arcmin; 18 px there is 13. On a 27-inch monitor at 65 cm, 18 px is 30 arcmin. The standard's 16/22 figures are for x-height, which is roughly half of body height, so TV minimums are tight and primary TV values should be well above 26 px.
- Suggested ladder at 1080p: primary value 40–56 px, secondary 24–28 px, labels 18–20 px on PC (26 on TV).
- Test on five frames: brightest sky, snow or pale concrete, foliage, dark interior, muzzle flash. Sample the final tone-mapped frame.

### Gaps
- No public PlayStation, EA or Ubisoft document with a pixel minimum was found. Searches returned player-facing pages only. Studio-internal rules exist but are not citable here.
- No study was found that tests blur, outline and shadow separately on game footage.

## 3. Where do players look, how much do they notice at the edges, and does a HUD hurt performance or immersion?

### Takeaway
Players watch the centre and read little in the corners without looking there. Edges are good for "something changed" and poor for "what exactly". Evidence that removing the HUD helps immersion is small and applies to experts. Evidence on diegetic displays is mixed: ammo on the gun is good, blood splatter for health is bad.

### Cited Findings
**Gaze**
- Call of Duty: Modern Warfare 2 clips, 38 mostly inexperienced viewers: fixations moved closer to the screen centre over 6 minutes, and closer still while aiming; further out at the start of firing and on unexpected events. HUD areas were not analysed, and people watched rather than played — [J. Eye Movement Research, 2021](https://pmc.ncbi.nlm.nih.gov/articles/PMC8566014)
- Simple online road-crossing game, hundreds of people per experiment: an unexpected object was noticed by 69% when near and ahead, 38% far ahead, 47.5% near behind and 8.5% far behind. Location mattered much more than whether it moved — [Wood & Simons, 2019](https://pmc.ncbi.nlm.nih.gov/articles/PMC6470233)
- Obstacle-avoidance game: moving the score closer to the gaze hotspot did not clearly improve performance, and a score *below* the play area did better than in the top or bottom corner. Small poster paper; the text gives no statistics — [Caroux et al., HCII 2009](https://core.ac.uk/download/54021564.pdf)

**Peripheral vision**
- Objects crowd each other when spacing is under about half their distance from the point of gaze (Bouma's law). A crowded object cannot be recognised, and bigger letters do not help; spacing does — [Pelli & Tillman, 2008](https://www.cns.nyu.edu/~david/courses/perceptionGrad/Readings/Pelli-NatNeurosci2008.pdf)
- A games user researcher's rules: in the periphery light/dark works, hue and fine detail do not; more than one character is very hard to read; motion and brief flashes are noticed; keep elements apart. The benefit goes mainly to experienced players — [Tilford, Game Developer, 2016](https://gamedeveloper.com/design/perceiving-without-looking-designing-huds-for-peripheral-vision)
- Icons of ~1° on a wide display, 12 people. Colour changes: 5.5% missed near (7–20°), 24% missed far (40–52°), 2.3 s and 4.6 s to detect. Motion: near 100% detected in about 1 s in both zones. Shape changes: up to ~18% error and 2.0 → 4.4 s — [Bartram, Ware & Calvert, 2003](https://www.interruptions.net/literature/Bartram-IJHCS03.pdf)
- Same paper: slow, small movements on the spot are "excellent candidates" for notification. Icons that travel across the screen were by far the most distracting. Slow blink was among the least distracting but also least detected (89% within 10 s) — [Bartram et al.](https://www.interruptions.net/literature/Bartram-IJHCS03.pdf)

**Performance and immersion**
- Battlefield 3, HUD on vs off, 24 people: experts' immersion averaged 133.8 without and 119.0 with the HUD; novices 124.5 and 126.3. The interaction just missed significance (p=0.051), and no performance data was reported. One level, tiny cells — [Iacovides et al., CHI PLAY 2015](https://discovery-pp.ucl.ac.uk/1470398/1/chip0179-iacovidesA.pdf)
- Custom FPS, 20 regular players: an ammo number beside the gun beat all corner displays, with about 35% fewer wasted trigger pulls than corner icons (p<.0001). 80% called it helpful and 70% chose it as favourite. 45% said the corner bar hindered them — [Peacocke et al., GEM 2015](https://www.yorku.ca/mack/ieee_gem2015.html)
- Follow-up with four experiments, 75-inch TV at 15 ft. **Health:** a number at top of HUD gave the best escape rate (76%) and a bar at top the worst (46%), although people *preferred* the bar. The authors say blood splatter "should be avoided". **Weapon:** no significant difference between displays. **Navigation:** guide line 21.6 s to waypoint, compass 56.4 s, with 42% of compass trials unfinished. Overall, neither HUD nor diegetic is best across the board — [Peacocke et al., Entertainment Computing 2018](https://www.yorku.ca/mack/ec2018.html)
- Four experiments on action games: changing information tied to the main task changed performance and experience, especially for experienced players; changes to less relevant physical features such as size and colour had no measurable effect (abstract only) — [Caroux et al., 2023](https://econpapers.repec.org/RePEc:taf:tbitxx:v:42:y:2023:i:10:p:1466-1486)
- FPS and RTS eye-tracking and interviews: an always-present HUD can help players understand the game world; composition and spatial organisation strongly shape experience, differing by genre and expertise (abstract only) — [Caroux & Isbister, 2016](https://eld.bl.uk/catalog/100030366866_0x000001)

### Inferences
- CALC: with 5% margins, a corner sits about 25° from centre on a 27-inch monitor at 65 cm, and about 12° on a 55-inch TV at 10 ft. Bottom centre is about 13° and 6°. PC players therefore see corners worse than TV players do.
- Placement by urgency: hit, reload and interact feedback within a few degrees of the reticle; damage direction in a ring around it; health and ammo in bottom corners or lower centre; objectives and compass at the top; kill feed and score furthest out.
- For corner alerts, change **brightness and motion** first and hue second. A bar turning from white to red with no other change will often be missed.
- Give corner items one big number each and clear space round it. Decoration jammed against the number costs recognition.
- Show health as a number *and* a bar: the number did best in the test, the bar was preferred.
- A compass alone is a weak navigation aid. Pair it with a distance and a world marker.
- "Adding detail" should mean better information tied to the main task, not ornament; that is where the 2023 study found effects.

### Gaps
- No study was found giving the percentage of gaze time on minimap, ammo or health in a modern shooter. Do not quote a figure for it.
- Full texts of Caroux 2016 and 2023 were not readable (one blocked, one paywalled). Their design recommendations are therefore missing.

## 4. How much should be on screen, and for how long?

### Takeaway
Practitioners agree on ranking, grouping, and hiding what is not needed, but nobody publishes a defensible element count or fade time. Reading-time and motion-duration figures are better grounded.

### Cited Findings
**Density**
- Too much on screen is mistake #1 in a UI art director's list: rank every item, make some opt-in, fade or hide widgets once learned, and clump equal or related items (health, mana, stamina) — [Bootcamp/UX Design](https://bootcamp.uxdesign.cc/7-obvious-beginner-mistakes-with-your-games-hud-from-a-ui-ux-art-director-d852e255184a)
- Splash Damage UX/UI designer: show "only the most important information", sketch primary and secondary tiers, group them, and keep an unlock notice subtle but present until acknowledged — [80 Level](https://80.lv/articles/how-to-build-interfaces-for-video-games/)
- Former Ubisoft, DICE and Guerrilla UI designer: match the amount of UI to the player's state. The focused, "lean in" player wants UI only if absolutely necessary — [Salama, UX Collective, 2019](https://uxdesign.cc/pacing-information-flow-in-aaa-games-ad68f0745627)
- Review of a DICE LA art-direction talk: shooters use lighter UI effects because the HUD "shouldn't draw too much attention"; two UI colours look more cohesive; aligned elements act as visual anchors (second-hand notes) — [Medium review](https://medium.com/@donxu29/review-art-direction-for-aaa-ui-d5f82ab0005b)
- The Long Dark's HUD drops numbers from condition meters because the player only needs high/low and rising/falling (a blogger's reading) — [Game Developer](https://gamedeveloper.com/design/long-dark-survival-game-hud-ui)

**Timing**
- 160–180 words a minute, 0.33–0.375 s per word; floor around 0.3 s per word, such as 1.2 s for 4 words (third-party restatement of BBC guidance) — [Clevercast](https://clevercast.com/bbc-subtitling-guidelines)
- Accessibility writer: toasts at least 6 s; formula 5 s plus 1 s per 120 words. That formula looks wrong as extracted, since 120 words a second is not a reading speed, so use only the 6 s — [Access * Ability](https://buttondown.com/access-ability/archive/designing-toast-messages-for-accessibility-5277)
- Material Design (original version): desktop 150–200 ms; mobile ~300 ms; enter ~225; exit ~195; over 400 ms may feel slow. Enter: decelerate, cubic-bezier(0,0,0.2,1). Exit: accelerate, (0.4,0,1,1). Move or resize: (0.4,0,0.2,1). Leaving but may return: (0.4,0,0.6,1) — [Material motion](https://m1.material.io/motion/duration-easing.html)
- One fade precedent: a Kingdom Come: Deliverance mod hides the compass 3 s after it appears, and hides health/stamina when uninjured and out of combat. This is a mod, not studio practice — [Nexus Mods](https://www.nexusmods.com/kingdomcomedeliverance/mods/455)
- XAG 117: where moving or auto-updating content sits beside text, players should be able to pause, hide or disable it — [XAG 117](https://learn.microsoft.com/en-us/gaming/accessibility/xbox-accessibility-guidelines/117)

### Inferences
- **Message times** (1.5 s + 0.35 s per word, minimum 3 s): 3 words 3 s; 6 words 3.6 s; 10 words 5 s; 15 words 6.8 s. Keep combat messages to 6 words or fewer. Show one at a time and queue the rest. Must-know text should also be recoverable (objective screen or log).
- **Density budget (taste, not evidence):** calm exploration 1–3 elements; combat 5–7 groups; never more than one animated at a time except under fire.
- **Always on in combat:** reticle, ammo, health when not full. **On change:** weapon name, fire mode, objective, pickups, stance. **On request:** compass detail, full objective, inventory counts.
- **Idle fades:** 3–5 s hold, 300–500 ms out, ≤150 ms back. Fade to 0, or stay at full contrast: a resting state at 30–40% opacity is unreadable and still clutters. Never fade a low-ammo or low-health state.
- **Detail within, not more elements:** a rich ammo block can carry magazine count, reserve, fire mode, calibre icon and a magazine-shaped fill in one footprint. Test: at a one-second glance only the main number should register; the rest appears when you look.
- Numbers that change under fire should snap, not count up; animate the bar's trailing "lost health" segment instead (common convention [memory]). Use fixed-width numerals so digits do not jitter.

### Gaps
- Nielsen Norman Group's animation article could not be read (fetch service limit on two attempts). From [memory], it gives about 100–500 ms, with exits shorter than entrances. Check before quoting.
- Current Material snackbar time (4–10 s [memory]) was not verified.
- No official studio figure for HUD fade delay was found.

## 5. How should blue, amber, red and white be used, and what limits apply to pulsing warnings?

### Takeaway
White, amber and blue are separable for most colour-blind players, but mid red on grey is the weak link: it has almost no brightness contrast with mid-grey and looks darker still to protanopes. Reserve red for a plate or a large shape with a light icon, always with a second cue. Keep pulses near 1 Hz.

### Cited Findings
**Colour**
- Colour alone should never carry information; add shape, pattern, icon or text. If colour is unavoidable, let players choose it — [XAG 103](https://learn.microsoft.com/en-gb/gaming/accessibility/xbox-accessibility-guidelines/103)
- Red versus green for targeting icons is a known problem — [XAG 102](https://learn.microsoft.com/en-us/gaming/accessibility/xbox-accessibility-guidelines/102)
- To protanopes dark red looks almost black. Use vermilion (RGB 100%, 32%, 0%) or a light red instead, avoid red on black, and use thicker lines and bigger symbols so colours separate — [Okabe & Ito](https://jfly.uni-koeln.de/color). (The hex code shown in the extraction does not match those percentages; the percentages give about 255,82,0.)
- Simulation filters are a development aid, not a substitute for colour-blind testers — [XAG 103](https://learn.microsoft.com/en-gb/gaming/accessibility/xbox-accessibility-guidelines/103)
- Saturated red text was the slowest to read over outdoor backgrounds — [Gabbard et al., 2005](https://ed-swan.github.io/publications/papers/2005_Gabbard-etal_Text-Drawing-Styles_IEEE-VR.pdf)
- Keep to one "hot" colour and avoid an all-red HUD — [Bootcamp/UX Design](https://bootcamp.uxdesign.cc/7-obvious-beginner-mistakes-with-your-games-hud-from-a-ui-ux-art-director-d852e255184a)

**Flashing**
- WCAG 2.3.1: fails above three general or red flashes in any second, unless the flashing area is under 25% of any 10° of the visual field (0.006 steradian). A general flash is a pair of opposing luminance changes of ≥10% where the darker state is below 0.80. Red flash involves saturated red, R/(R+G+B) ≥0.8 — [W3C](https://www.w3.org/WAI/WCAG22/Understanding/three-flashes-or-below-threshold.html)
- XAG 118 uses similar tests: more than about 3 a second, about 20% or more of the screen. Lower-intensity flashing can also fail if it goes on for long. Test every game with a tool such as the Harding FPA — [XAG 118](https://learn.microsoft.com/en-us/gaming/accessibility/xbox-accessibility-guidelines/118)

### Inferences
**CALC: contrast of colours on plain grey, and on a near-black plate over 220-grey sky (sRGB blend)**

| Colour | on grey 60 | on 120 | on 200 | on 60% plate | on 70% plate | on 80% plate |
|---|---|---|---|---|---|---|
| White | 11.0 | 4.4 | 1.7 | 6.3 | 8.6 | 11.9 |
| Amber 255,176,0 | 6.0 | 2.4 | 1.1 | 3.4 | 4.7 | 6.5 |
| Light blue 90,170,255 | 4.5 | 1.8 | 1.5 | 2.6 | 3.6 | 4.9 |
| Light red 255,90,80 | 3.6 | 1.4 | 1.8 | 2.0 | 2.8 | 3.9 |
| Red 220,40,40 | 2.3 | 1.1 | 2.9 | 1.3 | 1.8 | 2.5 |

- Red 220,40,40 on mid-grey is 1.1:1: nearly invisible without hue. Danger states should be white text or icon on a solid red plate, or red with a white or near-black outline.
- Keep the critical *number* white. Put the colour in the bar, bracket, icon or underline.
- Suggested meanings: white = normal, amber = caution, red = danger, blue = friendly/objective. Separate amber from red by shape too (outline triangle versus filled octagon, or one chevron versus two) and by brightness, since red-green colour blindness pulls them together.
- Desaturated grey scenes make a small, saturated accent stand out strongly, so one accent is enough.
- CALC: the WCAG area limit is only about 1.3% of a 27-inch screen at 65 cm (~26,000 px at 1080p, about 160×160 px). A screen-edge vignette is far above it. The rate limit is therefore the one that matters: never above 3 a second, target ≤1 Hz.
- After 3–4 pulses, settle to a steady warning state. This also serves XAG 118's point on long flashing. Provide an option to disable pulses and vignettes.
- Saturated reds (220,40,40 has a linear red share of 0.94) count as "saturated red", so red vignettes face the stricter red-flash test.

### Gaps
- No game-specific study on amber versus red discrimination in peripheral HUDs was found.
- Real pass/fail for flashing needs a Harding or PEAT run on captured video; these notes cannot certify it.

## 6. Which safe areas, aspect ratios and HUD options should be supported?

### Takeaway
Keep everything 5% in from each edge, hold ultra-wide HUDs near a centred 16:9 frame, and offer scale, opacity, colour and safe-zone controls, which current big shooters do.

### Cited Findings
- EBU R 95 v1.1 (June 2017): action-safe 3.5%, graphics-safe 5% on every side, for 16:9; older 4:3 and 14:9 guidance was dropped — [EBU R 95](https://tech.ebu.ch/docs/r/r095.pdf)
- Unreal's documentation shows a debug safe zone of 0.9, meaning 5% each side (that reading is mine) — [Epic docs](https://dev.epicgames.com/documentation/en-us/unreal-engine/umg-safe-zones-in-unreal-engine)
- Valve: players use many aspect ratios, "not just 16:9 or 16:10", so support play at them — [Steamworks](https://partner.steamgames.com/doc/steamhardware/recommendations)
- Community argument for centring on ultra-wide: edge-pinned HUDs send the eye far from the action. Destiny 2 and Horizon Forbidden West are named as centred, Fortnite and Star Wars Battlefront II as edge-pinned. A toggle is suggested (forum post) — [PCGamingWiki](https://community.pcgamingwiki.com/topic/6072-proposal-evaluate-centering-of-hud-elements-on-ultrawide-displays)
- **Battlefield 6** offers: HUD element size and opacity; minimap size; per-type icon intensity, scale and opacity; crosshair opacity, colour and thickness; hit-marker colours; deuteranopia/protanopia/tritanopia profiles plus custom RGB; subtitle size in three steps and background opacity 0–100; motion blur 0–100; camera shake 50–150; reduced sprint bob — [EA](https://www.ea.com/en-ca/able/resources/battlefield-6)
- **DOOM: The Dark Ages** offers: HUD scale above or below 1.0; separate font scale and subtitle scale; horizontal and vertical safe-zone spacing; HUD aspect ratio independent of the window; a high-contrast HUD mode that puts a background behind elements; colour-blind modes; world desaturation 10–100%; toggles for weapon bob, shake, chromatic aberration — [Bethesda](https://slayersclub.bethesda.net/en-EU/article/doom-the-dark-ages-accessibility-guide)

### Inferences
- Pixel margins at 5% (CALC): 1920×1080 = 96 / 54; 2560×1440 = 128 / 72; 3840×2160 = 192 / 108. PC-only shooters often sit closer [memory]; 3.5% (67 / 38) is a sensible lower bound.
- Equal *visual* margins look better than 96 vs 54. A uniform 64 px, for example, clears vertical graphics-safe but not horizontal, so if TV matters, use 96 / 54 or a safe-zone slider.
- Ultra-wide (CALC): centring a 16:9 HUD on 3440×1440 leaves 440 px unused at each side. On a 34-inch screen at 70 cm this brings the corner from about 28° to 21° from centre.
- 4:3 and 16:10: anchor to corners and centre rather than absolute positions; check that bottom-centre and bottom-corner blocks do not collide at 1024×768 and 1280×800 with 200% text.
- Minimum option set: HUD scale; text scale; HUD opacity; plate opacity (0–100); colour preset plus custom; crosshair colour, size and outline; safe zone; dynamic/always/off per group; subtitle size and backing; pulse and vignette off; shake and bob off.

### Gaps
- No default values or slider steps are given on either official game page.
- No controlled study of ultra-wide HUD placement was found.

## 7. What makes a HUD look amateur?

### Takeaway
The published critiques agree on overload, weak hierarchy, too much colour, poor type, uneven grouping, and testing only on a black canvas. The finer points (margins, icon weights, opacity) are common craft knowledge that I could not source to a named art director.

### Cited Findings
- Seven mistakes from a self-described UI/UX art director (unnamed on the page): too much information; not testing in context; bad typography; overused colour; dull number-only information; poor clumping and spacing; ignoring the medium. "Every HUD functions perfectly well in Photoshop on a 16:9 screen against a black background" — [Bootcamp/UX Design](https://bootcamp.uxdesign.cc/7-obvious-beginner-mistakes-with-your-games-hud-from-a-ui-ux-art-director-d852e255184a)
- Horizon Zero Dawn critique: one colour reused for unrelated meanings confuses; element icons too tiny inside their frames; important stats small and tucked away; weapon-wheel centre overloaded. Author's credentials not stated — [Medium](https://medium.com/@a_kill_/horizon-zero-dawn-ui-critique-79663362429)
- Tilford names Helldivers' ammo counter as crowded by its neighbours, and The Witcher 3's adrenaline meter as confusable with the similar curve of the stamina bar next to it — [Game Developer](https://gamedeveloper.com/design/perceiving-without-looking-designing-huds-for-peripheral-vision)
- Theme should drive form: Gears of War's fonts and icons are "chunky, dirty and monochromatic" to match its mood; make a style guide early — [80 Level](https://80.lv/articles/how-to-build-interfaces-for-video-games/)
- Align HUD elements so they act as anchors, and keep a small set of colours for UI only — [Review of DICE LA talk](https://medium.com/@donxu29/review-art-direction-for-aaa-ui-d5f82ab0005b)

### Inferences
Look-for list (craft judgement, not sourced):

| Symptom | Check or fix |
|---|---|
| Uneven margins | Overlay one guide box; every outer visual edge touches it |
| Random gaps | All spacing from one scale (4, 8, 12, 16, 24, 32 px) |
| Mixed icon weights | View all icons side by side at final size; same stroke, corner and fill style |
| Everything the same weight | Blur the frame 8–10 px; the main number must still dominate |
| Tiny wide-spaced caps everywhere | Caps labels ≤2 words, ≤1 per group, ≥18 px |
| Too many typefaces | 1 display/numeral + 1 text face, 2–3 weights in total |
| Default opacity (everything at 50% white) | Text at 90–100%; put transparency in the plate, not the glyph |
| Ornament louder than data | Brackets, ticks and noise stay below label brightness |
| Fake detail (meaningless serials, crosses, scan lines) | Each mark must encode something or be cut |
| Pure white, razor-sharp vectors over a filmic image | Slightly off-white, a hint of texture or softness, but still ≥4.5:1 |
| Jittering digits | Tabular numerals, right-aligned counters |
| Blurry edges | Snap to whole pixels at 1080p, 1440p and 4K; author icons per size or as vectors/SDF |
| Everything animates | One motion at a time, shared easing |

### Gaps
- The best-known talk, "Art Direction for AAA UI" (DICE LA), was only reachable through a reviewer's notes. The one transcript-style page found was empty of content.
- No named art director's critique was found that specifically covers margins, icon stroke weight or default opacity.


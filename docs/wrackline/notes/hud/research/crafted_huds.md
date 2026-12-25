# Crafted, detailed, world-tied HUDs: how they carry detail without clutter

**How to read the labels**
- **[SRC]** = a source says it (linked).
- **[SEEN]** = I looked at the picture and describe or measure it. Pixel sizes are scaled to a 1920 px wide frame, so treat them as ±15 %.
- **[INFER]** = my reading or recommendation.
- **[MEMORY]** = from general knowledge; no source opened. Check it before relying on it.

**How well each game is documented**

| Game | Strength | Basis |
|---|---|---|
| Dead Space 1–3 | Strong | Full transcript of the UI lead's 2013 GDC talk |
| Cyberpunk 2077 | Strong | Senior UI artist's published style-manual pages, with opacities, hex values and assembly drawings; two outside critiques |
| Destiny 2 | Strong | Visual design lead's published HUD sheets and type spec; UX director's portfolio text |
| Returnal | Strong | UI/UX director's article plus in-game captures |
| The Division (first game) | Strong | GDC talk transcript plus a UI artist's portfolio (reticle states, tilted panels). **Not The Division 2** |
| Battlefield 2042 / 6 | Medium | 2042 visual target by its additional UI art director; BF6 only through player complaints |
| Alien: Isolation, Pacific Drive, Metro Exodus | Medium | Developer interviews; a video-essay transcript for Metro |
| Death Stranding 1/2 | Thin | Only the complaints are documented; no designer source found |
| Horizon | Thin | Studio and icon-artist portfolios, little on the HUD itself |
| Star Wars Outlaws, Titanfall 2 | Very thin | One press opinion / nothing usable |
| Control, Remnant 2, Deep Rock Galactic, The Last of Us Part II, S.T.A.L.K.E.R. 2, Dead Space 2023 | None | Nothing citable found |

**Pictures saved** in `/home/user/hud-research/pictures/crafted/` (12 files, cropped from full-page screenshots of the artists' own pages, so slightly soft):

| File | What it shows |
|---|---|
| `cyberpunk2077_item_cell_layers.png`, `cyberpunk2077_button_layers.png` | Exploded layer stacks with opacities per state |
| `destiny2_type_spec_hud.png` | Type sizes, weights, tracking |
| `destiny2_hud_elements_a.png` | Health bar states, ability tiles, pickups, banners |
| `destiny2_hud_elements_b_healthbars.png` | Enemy and boss bars by rank |
| `destiny2_hud_elements_c.png` | Super ring states, weapon/ammo block, objective tags |
| `returnal_hud_gameplay.png`, `returnal_hud_lowhealth.png`, `returnal_menu_crt.png` | Real captures: tilted panels, CRT texture, decoration vs data |
| `battlefield2042_hud_target.png` | Weapon slots, squad list, objective banner |
| `division_reticle_states.png` | Six weapon reticles: rest, spread, hit, reload |
| `division_inventory_3d_ar.png` | Tilted glass panels in world space |

---

## What are the layers of a finished HUD element, and how subtle are they?

### Takeaway
A finished element is a small stack: near-opaque dark plate, thin frame at about 30 % opacity, bright data, one accent, and a few tiny ticks. Richness comes from keeping frame and decoration at a third of the strength of the data and changing only two layers when the state changes.

### Cited Findings

**Cyberpunk 2077: exact layer recipe** — all from [Vilimovský, Cyberpunk 2077 UI Part 2, Behance](https://www.behance.net/gallery/133185623/Cyberpunk-2077User-Interface-%28Part-2%29), read off the manual pages
- [SRC] Item cell at rest: foreground line (red) **30 %**, dark-blue background **95 %**, side-bracket line **30 %**, side-bracket background **95 %**, accent **30 %**. Content (weapon picture, price, tags) sits above at full strength.
- [SRC] States change only two things. Frame goes 30 % → **100 %**, and one extra tint layer of the same red is added:

| State | Frame line | Added tint | Dark plate (button / cell) |
|---|---|---|---|
| Idle | 30 % | none | 80 % / 95 % |
| Hover | 100 % | 10 % | same |
| Active | 100 % | 40 % | same |
| Click flash | 100 % (with glow, seen on button) | 70 % | same |

- [SRC] A cell is assembled from three parts: **bracket** (narrow notched strip), **gapper** (a thin dark filler) and **cell** (chamfered corner). The gapper "prevents the background leaking" and is called most important for tooltips, popups and notifications.
- [SRC] Palette: red `#F75049`, cyan `#5EF6FF` as "a cooling highlight", white, darkest blue `#0E0E17`. The plate is a tinted near-black, never pure black. Secondary hues are reserved for rarity, currency and quest meaning.
- [SRC] Two typefaces with strict jobs: Rajdhani carries information; Orbitron is for "less important to read applications, as fluff and decoration mostly".
- Caveat: the author says not all the shown designs are 1:1 in the game.

**Destiny 2: type and bars** — [Klaverweide, Destiny 2 UI + Visual Design, Behance](https://www.behance.net/gallery/60073341/Destiny-2-UI-Visual-Design)
- [SRC] Global minimum type: **22 pt** regular (tracking 10) or **20 pt** medium (tracking 30). The smaller the text, the heavier and wider it is set. (Reference resolution not stated.)
- [SRC] HUD header 23 pt bold, tracking 25. Sub-header 20 pt medium, tracking 40. Description 22 pt italic, 24 leading. Large number 48 pt bold. Tracked title 35 pt, tracking 375. Button labels 24 pt, tracking 205.
- [SEEN] Whole HUD hierarchy is one type family; contrast comes from weight, tracking and case.
- [SEEN] Weapon block: active weapon white on a plate barely lighter than the scene; stowed weapons smaller at about **60 % grey** (`#999`). Ammo in the magazine is roughly 2× the height of reserve ammo, in its own box behind a thin vertical divider. A brighter horizontal rule sits under the active row, a dimmer one between stowed rows.
- [SEEN] Health bar: thin outlined track, dark empty part, coloured fill, and a **paler segment ahead of the fill** showing incoming change ("+35").
- [SEEN] Enemy bars: rank is told by badge shape and segment count (plain, thirds, more for bosses). The empty part keeps only a hairline baseline. Tiny corner ticks (~3–5 px) sit just outside the bar.
- [SEEN] Ability tiles: empty = outline only; charging = the tile fills from the bottom with a dim colour under a grey icon; ready = solid bright tile with white icon; extra charges = short bars under the tile. One tile carries four states with no text.
- [SEEN] Super ring: dim ring → blue arc → yellow full ring → yellow ring plus hairline construction circles. **Fine ornament appears only at the climax state.**

**Returnal: detail as instrument** — captures from [PlayStation Blog](https://blog.playstation.com/?p=348960)
- [SEEN] Health block about **230 × 75 px**: three boxed cells per row (icon | small reserve ladder | bar). Row height ~35 px, bar fill ~19 px, frame lines ~2 px in muted teal. Plate is dark green-black, distinctly tinted from the scene.
- [SEEN] The empty part of the bar is a mid-dark teal, so capacity reads without a number. Low fill turns amber with a faint dot-matrix texture and a slight glow.
- [SEEN] Vertical micro-labels (~5 px tall) run along the panel's outer edge. They are unreadable, dim, and outside the frame, so nobody mistakes them for data.
- [SEEN] The minimap (~300 × 170 px) has a compass strip fused on top, with ticks at regular steps and only four letters. Its background is contour texture at very low contrast. Player is yellow, enemies red, everything else teal.
- [SEEN] The CRT menu has code-like serials (`// SYS.00.HY.CL_02`), ghost grid and hatch marks at roughly 20–35 % brightness, while headings and values are near white.

**Battlefield 2042 visual target** — [Blanke, Behance](https://www.behance.net/gallery/133078223/Battlefield-2042)
- [SEEN] Selected weapon slot inverts completely: solid cyan with black weapon silhouette. The other slot is a dark teal plate with a cyan silhouette. Ammo count sits small in the slot's top-right corner. Segmented green gadget bar above, ~4 px high.
- [SEEN] Objective banner: thin label, bold line below, and one short "signal" line with glow and pixel break-up running off to the right. That is the only ornament on it.

**The Division** — [Savoie GDC talk](https://www.youtube.com/watch?v=H1MLtML0np0); [Michalczyk portfolio](https://michalczyk.myportfolio.com/tom-clancys-the-division)
- [SRC] A blurred background behind the element "is what adds a lot of readability to the UI elements in our game". It was the UI programmer's default habit.
- [SRC] Mostly flat colours and gradients, not textures; shapes are built as vectors. Shadow stacks are shared parts ("how many shadow layers to use" is a reusable setting).
- [SRC] The toolkit separates **widgets** (take space, carry function) from **graphics** ("used to add flavor", sized relative to the widget).
- [SEEN] Every weapon has its own reticle built from the same parts (hairline arcs, short dashes, dots), and a small orange arc beside it shows magazine level. Hit = red marks added *inside* the same shape.

**Horizon**
- [SRC] Icons are drawn as vectors, then given a common material by a custom filter system, so hundreds of icons share one texture — [icon artist's portfolio](https://lizzywanders.dunked.com/horizon-forbidden-west)

### Inferences
- [INFER] **The working ratio.** Data 90–100 %, secondary data ~60 %, frame ~30 %, decoration 15–30 %, noise/texture under ~10 %. Plate 80–95 % where text is critical. The 30 / 80 / 95 / 10 / 40 / 70 figures are Cyberpunk's; 60 % is measured on Destiny 2; the rest is my extension.
- [INFER] **Build order for a health block:** soft shadow or blur → tinted near-black plate → faint texture → empty track (dark version of the fill hue) → delayed damage segment → fill → 1 px bright edge at the fill's end → segment cuts → frame line → icon cell → number → corner ticks → micro-label outside.
- [INFER] **Three line weights are enough** at 1080p: 1 px hairline (ticks, dividers), 2 px (frame), 3–5 px (active or emphasis).
- [INFER] **Real secondary information beats fake information.** Magazine arc, reserve ladder, incoming-heal segment, compass ticks and extra-charge bars all look like detail and all mean something.
- [INFER] Put decoration outside the data box, in a different typeface or size, and in a duller colour.

### Gaps
- Pixel sizes are measured from web screenshots, not from the studios' files.
- No published blur radius, shadow size or noise strength was found.
- No layer breakdown found for The Division 2, Horizon's HUD, Titanfall 2, Control or Remnant 2.

---

## How do designers create a physical or diegetic feel in a flat overlay?

### Takeaway
The strongest tool is a consistent small tilt or curve applied to all panels as if they sit on one surface, plus one believable reason for that surface (eye implant, visor, projector). Every source that discusses it stresses keeping the effect subtle.

### Cited Findings

**Curvature and tilt**
- [SRC] Cyberpunk: the HUD "is projected upon the eyeball's lens"; they tried spherical deformation, but "to keep HUD functional this curvature had to be a rather subtle detail" — [manual page 11](https://www.behance.net/gallery/133185623/Cyberpunk-2077User-Interface-%28Part-2%29)
- [SRC] An outside critique credits the slight distortion and optional chromatic aberration with making the HUD feel part of the character's optics — [Interface In Game](https://interfaceingame.com/articles/cyberpunk-2077-ux-ui-critique)
- [SEEN] **Measured tilt.** Returnal's corner panels lean about **1.5–2.3°**; the 2042 target's weapon slots about **2°**. In both, the panel's *outer* end opens up or down away from the screen centre, as if each corner panel were turned to face the player.
- [SEEN] The Division's inventory uses a much stronger version: the panel is visibly larger at its outer edge, with foreground character overlapping the scene. It suits a menu, not combat data.
- [SRC] The Division's early HUD sat inside the environment, tilted with the view and moved subtly with the character — [HUDS+GUIS, 2013](https://www.hudsandguis.com/home/2013/06/26/tom-clancys-the-division-interface-design)

**Lag behind the camera**
- [SRC] Metroid Prime (outside the list, but the classic case): the HUD blurs when you jump, judders on landing, and shifts on fast turns, long drops and damage — [Space Ape UI breakdown](https://medium.com/the-space-ape-games-experience/ui-breakdown-metroid-prime-c22cdfbce0bc) (search extract only)

**Light and exposure**
- [SRC] Dead Space built its UI from the particle-effects system because no in-world UI tool existed: "It glows and it creates light because it creates light because they're particles." It also sorts correctly in depth — [Ignacio, GDC 2013](https://www.youtube.com/watch?v=pXGWJRV1Zoc)
- [SRC] The Division's UI shares the game's shaders and reads its depth and normal buffers; it shipped with seven render passes. Any 3D artist's shader could be used on UI — [Savoie](https://www.youtube.com/watch?v=H1MLtML0np0)
- [SRC] When dimming the world behind a screen, The Division does not use fixed grey but "a color that sort of makes sense to the current state of the world" — [Savoie Q&A](https://www.youtube.com/watch?v=H1MLtML0np0)

**Wear, glitch, period hardware**
- [SRC] Dead Space borrowed flickering fluorescent tubes, dental lamps, TV static and scan lines. "To make something look broken but not low quality is a hard bar." Early wobbly type failed QA because it could not be read, so readability won — [Ignacio](https://www.youtube.com/watch?v=pXGWJRV1Zoc)
- [SRC] Dead Space 3's vintage holograms imitate several stacked glass plates rather than light in air — [Ignacio](https://www.youtube.com/watch?v=pXGWJRV1Zoc)
- [SRC] Alien: Isolation ran its graphics through VHS and curved tube TVs, crushing cables and holding magnets to the set; "when it's digital, it can quite often feel very cold" — [Engadget, Alistair Hope](https://www.engadget.com/2014/10/07/alien-isolation-launch-interview/)
- [SRC] Returnal: teal comes from early monochrome CRTs and night-vision gear; the only ambient effects allowed are those that imitate a CRT; "no fancy gradients, transitions or effects" — [PlayStation Blog](https://blog.playstation.com/?p=348960)
- [SRC] Returnal cracks the visor glass and adds glitches **only near death** — [same](https://blog.playstation.com/?p=348960)

**Moving information into the world**
- [SRC] Dead Space put health on the character's spine. Ornate versions were tried; "simplicity sort of won". Important world UI sits about 1.5 m above the ground, because play-testers did not look higher or lower — [Ignacio](https://www.youtube.com/watch?v=pXGWJRV1Zoc)
- [SRC] Division rule: every element was framed as information the character also sees — [Savoie](https://www.youtube.com/watch?v=H1MLtML0np0)
- [SRC] Metro Exodus: objective on a wrist compass, map on a physical board, filter changes every few minutes, cracks to patch by hand — [Game Maker's Toolkit transcript](https://amara.org/subtitles/FRCN2F4ENtoc/en/1/download/Why%20Metro%20Exodus%20is%20so%20Immersive%20%20Game%20Makers%20Toolkit.en.txt)
- [SRC] Pacific Drive moved upgrading from menus onto the car itself, wanting it sensory but "snappy" — [Game Developer, Seth Rosen](https://gamedeveloper.com/business/how-pacific-drive-uses-a-diegetic-ui-to-help-players-fall-in-love-with-a-car-)

### Inferences
- [INFER] **Tilt recipe:** 1.5–2° per corner panel, same vanishing logic for all; centre-screen items stay flat. Do it once in the final HUD draw, not per element, so everything agrees.
- [INFER] **Lag recipe (starting point, no source):** shift the whole HUD 4–10 px opposite the turn, critically damped, settle in ~150–250 ms, hard clamp, reticle excluded, setting to turn it off. Two depth groups with slightly different amounts read as parallax.
- [INFER] **Chromatic edge:** 0.5–1 px, outer third of the screen only, never on small text; raise it for ~100 ms on a hit.
- [INFER] **Exposure:** draw the HUD after tone-mapping so it is stable, and let only the *plate* respond, getting darker when the area behind is bright. This is the fix for Death Stranding 2's reported problem below.
- [INFER] Scratches and dust belong on plate edges and corners at under ~10 %, and should be lit by the scene or by hits. Static full-strength scratches read as a dirty image.

### Gaps
- No studio source gives numbers for HUD lag, curvature or aberration.
- The Metroid Prime 4 HUD artist explained the redesign ([Polygon](https://www.polygon.com/gaming/24197414/metroid-prime-4-beyond-samus-aran-visor-hud-view-redesign/)), but the page could not be opened.

---

## Motion: timing, chip-away bars, low-state pulses, transitions, easing

### Takeaway
Studios say timing mattered a lot but do not publish milliseconds. What they do publish is the *character* of the motion: pick one motion language that matches the fictional device and use it everywhere.

### Cited Findings
- [SRC] Returnal: "little to no directional motion. Everything flickers on and off." No layered pop-ups. The team "iterated a lot to find the perfect animation timings" but gives none — [PlayStation Blog](https://blog.playstation.com/?p=348960)
- [SRC] Returnal, near death: cracks, glitch, vignette, flashing icon, suit lights, colour change, animation, voice, audio and haptics together; everything else stays quiet — [same](https://blog.playstation.com/?p=348960)
- [SRC] Returnal: alt-fire charge is mainly a rising sound that resolves in a distinct cue and haptic pulse, so the eye can stay on target — [same](https://blog.playstation.com/?p=348960)
- [SRC] Dead Space: health is blue above half, yellow as caution, red when desperate, and flashes red when low; oxygen counts in tenths, which feels faster and more urgent — [Giant Bomb analysis](https://www.giantbomb.com/profile/gamer_152/blog/markers-i-a-deep-dive-into-dead-spaces-ui/249377/) (player analysis, not the studio)
- [SRC] Dead Space spent its best animation on the front end and simplified in-game, since players "forgive" plainer UI after seeing the rich version — [Ignacio](https://www.youtube.com/watch?v=pXGWJRV1Zoc)
- [SRC] Cyberpunk's click is a **70 % flash** over a 40 % active state: overshoot in brightness, not position — [manual](https://www.behance.net/gallery/133185623/Cyberpunk-2077User-Interface-%28Part-2%29)
- [SEEN] Division reticle sheet: spread = parts move apart; hit = red marks start at the centre and travel outward in two drawn steps — [portfolio](https://michalczyk.myportfolio.com/tom-clancys-the-division)
- [SRC] The Division map shows the world for a moment on opening, then fades it, because world plus map together was "too noisy" — [Savoie](https://www.youtube.com/watch?v=H1MLtML0np0)
- [SRC] General UI guidance, **not game-specific**: most animations 100–500 ms, simple feedback ~100 ms, larger changes 200–300 ms, exit faster than entry (300 in, 200–250 out), ease-out by default, never linear. The article calls these rules of thumb — [Nielsen Norman Group](https://www.nngroup.com/articles/animation-duration/)

### Inferences
[INFER] Starting values in milliseconds. These are mine, built on the general guidance above. Tune by eye:

| Event | Suggestion |
|---|---|
| Hit marker | On in 1 frame, hold 60–80, fade 100–150 |
| Ammo tick | Instant number; 1.06–1.1 scale or brightness pop, 80–100 |
| Damage, real bar | Drops within 1–3 frames; player must see truth at once |
| Damage, delayed segment | Holds 350–500, then drains 250–400 ease-in-out; restarts hold if hit again |
| Healing | Pale target segment appears first, fill catches up 300–500 |
| Low health | One strong flash at the threshold, then slow pulse ~0.8–1.2 s, varying brightness 70–100 %, never fully off |
| Weapon swap | Old out 80–120, new in 150–200 with 40–60 offset; number appears first, ornament last |
| Objective banner | In 200–300, hold 2.5–4 s, out 150–200 |
| Count roll | 300–600, last digits slowest; never on ammo |
| Idle hide | 3–5 s after last change, fade 400–600; return in under 100 |
| Boot-up | 600–900 once per life: frame → ticks → data, staggered 30–50 |

- [INFER] Animate brightness and opacity near the reticle; keep position changes for the edges.
- [INFER] Idle motion should be almost nothing: one slow scan or a flicker every several seconds.

### Gaps
- **No game source with concrete milliseconds was found.** The table above is not evidence of what any studio ships.
- Delayed-bar defaults in a common Unity tool ([Feel progress bar](https://feel-docs.moremountains.com/mm-progress-bar.html)) could not be opened.
- [MEMORY] Titanfall 2 is often praised for its cockpit boot-up and core-ready moment; I found no breakdown to cite.

---

## What did their UI artists and directors say?

### Takeaway
They agree on three points: put what matters at the point of attention, hide or dim the rest, and drop the concept when it hurts use.

### Cited Findings
- [SRC] Dead Space's strict colour code: blue/white = interactive, red = locked, amber = scenery only. Reason: nobody stops to study a UI — [Ignacio](https://www.youtube.com/watch?v=pXGWJRV1Zoc)
- [SRC] Dead Space 3's weapon bench kept the character in view and spread data over several in-world screens. The team itself used the debug menu instead. It was rebuilt as one plain screen: "fun and usability is more important" — [Ignacio](https://www.youtube.com/watch?v=pXGWJRV1Zoc)
- [SRC] The beautiful 3D hologram map of Dead Space 1 went largely unused because it did not turn with the player. A last-minute line on the floor became the iconic solution — [Ignacio](https://www.youtube.com/watch?v=pXGWJRV1Zoc)
- [SRC] "We only present the player with what needs at the time"; "Simplify and hide." — [Kill Screen](https://www.killscreen.com/how-dead-space-3-pulled-dieter-rams-and-instagram/)
- [SRC] Returnal: critical information goes in and near the reticle, some on the character and world, the rest in the periphery — [PlayStation Blog](https://blog.playstation.com/?p=348960)
- [SRC] Destiny: elements appear only when needed, and permanent ones must be readable from across a room — [Candland portfolio](https://david-candland.squarespace.com/destiny)
- [SRC] Destiny 2 split tough enemies' bars into thirds, because a continuous bar hid progress and phase changes, and dropped the enemy level number because colour already said it — [Game Developer](https://gamedeveloper.com/design/ux-enhancements-from-destiny-1-to-destiny-2) (outside analysis)
- [SRC] Cyberpunk: red was chosen for its military, hostile origin although it fights convention. "There were a few side steps with different colours", but none felt right — [Behance](https://www.behance.net/gallery/133185623/Cyberpunk-2077User-Interface-%28Part-2%29)
- [SRC] The Division: fast iteration mattered most; artists saw changes in the running game on save, always with live data — [Savoie](https://www.youtube.com/watch?v=H1MLtML0np0)
- [SRC] Four checks when judging a themed UI: readability, personality (does the theme show without characters or scenery?), implication (is interactive distinct from decoration?), scale. "Am I looking at the game's info or the info styling?" — [Steph Chow, GDC](https://www.youtube.com/watch?v=ONYmBBZiBj8)

### Inferences
- [INFER] The two Dead Space failures share a cause: beauty that asked the player to do extra work.
- [INFER] Judge the HUD at game speed over the brightest and darkest scenes, not as a still on black.

### Gaps
- Destiny's 2016 talk and the 2023 Cyberpunk UI technology talk ([GDC Vault](https://gdcvault.com/play/1034160/User-Interface-in-Cyberpunk-2077), members only) were not accessible in full.
- No designer interview found for Horizon Forbidden West's, Death Stranding's or Outlaws' HUD.

---

## Which HUDs were criticised, and exactly why?

### Takeaway
Over-detailed HUDs fail when ornament looks like data and shares its colour. Over-minimal or over-pretty ones fail on contrast, text size, and information sitting where it can leave the view.

### Cited Findings

**Too much**
- [SRC] Cyberpunk 2077: decorative elements share almost the same red as functional ones, so they compete. Suggested cure: own colour, smaller size, lower opacity — [Interface In Game](https://interfaceingame.com/articles/cyberpunk-2077-ux-ui-critique)
- [SRC] Some players "were trying to read those elements, thinking they were giving extra info" — [SuperJump](https://medium.com/super-jump/a-ux-analysis-of-cyberpunk-2077s-hud-f74afe6b9961)
- [SRC] Red means ornament, description *and* error; five variations of one action-button component; minimap zoom too close and not adapted to speed when driving — [SuperJump](https://medium.com/super-jump/a-ux-analysis-of-cyberpunk-2077s-hud-f74afe6b9961), [Interface In Game](https://interfaceingame.com/articles/cyberpunk-2077-ux-ui-critique)
- [SRC] The same critics praise it for hiding full health, showing stamina only while draining, and giving the RAM bar a unique silhouette — [Interface In Game](https://interfaceingame.com/articles/cyberpunk-2077-ux-ui-critique)
- [SRC] Battlefield 6: players report "so much visual noise" compared with the beta ([Steam](https://steamcommunity.com/app/2807960/discussions/0/591784592221192793/)), and ask for equipment to disappear when unused, as in the campaign ([EA Forums](https://forums.ea.com/discussions/battlefield-6-general-discussion-en/clean-hud/13553285)). One player's workaround, lowering UI brightness, also darkens menus ([Reddit](https://www.reddit.com/r/Battlefield6/comments/1onkklb/minimalist_hud_issues/)). Search extracts of individual players, not measured opinion.

**Too little, too small, too faint**
- [SRC] Death Stranding: tiny text across menus and emails, bad enough to need a patch — [Polygon](https://www.polygon.com/2019/11/27/20985640/death-stranding-tiny-font-increase-text-size-patch/), [Engadget](https://www.engadget.com/2019-12-06-death-stranding-update-text-size-vehicles-odradek.html). The Director's Cut size option still missed many parts of the UI — [Can I Play That?](https://caniplaythat.com/2021/09/23/death-stranding-directors-cut-accessibility-review-can-i-play-that/) (search extracts)
- [SRC] Death Stranding 2: looks great at night, but can be "absolutely impossible" to see in bright areas ([Reddit](https://www.reddit.com/r/DeathStranding/comments/1lk4hbr/ds2_anyone_else_having_trouble_seeing_the_ui_when/)); the complaint is contrast, not size ([ResetEra](https://www.resetera.com/threads/why-is-small-text-still-an-issue-in-modern-games-2025-edition.1231767/)). Individual players, search extracts.
- [SRC] Dead Space: when the camera is boxed in, the spine bar can slide into a corner or out of view just when it matters — [Giant Bomb](https://www.giantbomb.com/profile/gamer_152/blog/markers-i-a-deep-dive-into-dead-spaces-ui/249377/)

**Peripheral vision**
- [SRC] Edge-of-screen elements should be big and stark, and signal by brightness rather than colour. Neighbouring meters with the same shape crowd each other; give each its own silhouette — [Game Developer](https://www.gamedeveloper.com/design/perceiving-without-looking-designing-huds-for-peripheral-vision) (search extract)

### Inferences — clutter test
1. [INFER] Turn all decoration off. If the HUD reads the same, the decoration is safe. If it reads better, it is too strong.
2. [INFER] Can a new player tell which marks are data in one second? If not, change colour, size or position of the ornament.
3. [INFER] Put a white sky and a muzzle flash behind every element. Text must survive both.
4. [INFER] Blur the frame to about 10 px. The player should still see health level, magazine level and which weapon is active.
5. [INFER] One hue, one meaning. The theme colour must not also be the danger colour.
6. [INFER] At rest, only 3–5 elements visible. Detail is earned by events.

### Gaps
- No critical source found for Horizon, Control, Remnant 2, The Division 2, Deep Rock Galactic, The Last of Us Part II or S.T.A.L.K.E.R. 2.
- The page-reading allowance shared by all researchers ran out, so sources marked "search extract" were read only as excerpts. Open them before quoting.

# Combat feedback elements of shooter HUDs: exact behaviour

How to read these notes
- **Cited Findings** = what a source says. Links marked *(snippet)* were read only as a search-result excerpt, not as a full page. Other web pages were read through a summarising page reader, so treat wording as paraphrase unless in quotation marks.
- **Inferences** carry one of two tags. **[memory]** = recalled from playing/reading, no source opened. **[proposal]** = a recommended build value, not a claim about any game.
- Commercial games almost never publish HUD timings. The hard milliseconds below come from readable source and script files: Half-Life 2 (HL2) animation script as shipped with Garry's Mod, Valve's Source SDK 2013 (Team Fortress 2), and Xonotic. They are first-person shooters, but the timings transfer.
- Valve sizes are in "proportional" units. I convert at x2.25 (480-line canvas to 1080p); that factor is [memory].
- Page reading stopped partway: the shared page-fetch budget ran out (HTTP 403). I opened no further web pages after that and used search excerpts and public source files instead. The ARC Raiders wiki page in section 3 was refused, but its text came back as a search excerpt; it is marked as such. Pages never read are listed under Gaps.

## 1. Reticle: spread, weapon shapes, charge/heat, blocked muzzle, off-target tint, reload

### Takeaway
Keep one small, always-honest aim point, and hang state on it as separate layers: spread arms, one thin ring (charge OR heat OR reload), and a blocked mark placed where the shot will really land. A big red cross over the target is a documented mistake.

### Cited Findings
**Spread and shape**
- Use a cross for weapons that need precise shooting, a circle for wide-spread weapons, and scale marks for projectiles with strong drop; the dynamic parts should show current spread — [Game Developer crosshair methodology](https://www.gamedeveloper.com/design/-ux-design-methodology-of-keeping-cross-hair-design-on-track)
- Too small gets lost during camera motion; too large hides targets at mid/long range. Show character state (running, reloading, healing, charging) through crosshair shape, without hurting the aiming function — [same article](https://www.gamedeveloper.com/design/-ux-design-methodology-of-keeping-cross-hair-design-on-track)
- Destiny 2 rebuilt hip-fire reticles so shotgun reticles scale with field of view and match pellet spread at any setting — [MP1st on Season 21](https://mp1st.com/news/destiny-2-season-21-weapon-changes-detailed-updated-reticles-weapon-rotation-in-inspection-screen-and-more)
- Halo: Reach "bloom" widens the reticle under sustained fire; from Halo 4 zooming reduces bloom — [Halopedia](https://www.halopedia.org/Reticle)

**Charge, heat, perk state on the reticle**
- Destiny 2 has a small vocabulary of reticle add-ons: charge meter (Fusion Rifles, Sword guard energy), perk counter as pips (grenade or shot counts), perk progress meter, perk-active indicator; Vex Mythoclast combines a meter and a counter — [MP1st](https://mp1st.com/news/destiny-2-season-21-weapon-changes-detailed-updated-reticles-weapon-rotation-in-inspection-screen-and-more)
- Halo charge weapons: the reticle shrinks to show when to release (Plasma Pistol in Halo 3, Incineration Cannon in Halo 5); Reach shows a smaller inner reticle instead — [Halopedia](https://www.halopedia.org/Reticle)
- Xonotic draws rings round the crosshair: charge ring at alpha 0.15, size 2x; heat ring that goes from alpha 0.2 (cold) to 0.5 and pure red (hot); separate ammo/reload ring at size 2.5x, alpha 0.2. Crosshair changes blend over 0.4 s — [Xonotic crosshairs.cfg](https://gitlab.com/xonotic/xonotic-data.pk3dir/-/raw/master/crosshairs.cfg)

**Target tint and range**
- Halo: normal blue, red over an enemy, green over an ally. Out of range it stays blue, so the tint also says "in range". A small centre dot appears over a head for weapons that can headshot — [Halopedia](https://www.halopedia.org/Reticle)
- Do not tint on target unless the shot has a high chance to hit; it misleads with arcing weapons at mid/long range — [Game Developer](https://www.gamedeveloper.com/design/-ux-design-methodology-of-keeping-cross-hair-design-on-track)

**Third person: true aim and blocked muzzle**
- Helldivers 2 shows two aim marks in third person: a fixed centre dot and a moving circle for where the weapon really points. Players call it the "true reticle"; some dislike it but admit they would miss more without it — [Reddit thread *(snippet)*](https://www.reddit.com/r/Helldivers/comments/1alypgr/anyone_else_find_the_true_reticle_really_annoying/); [Facebook answer page *(snippet, weak source)*](https://www.facebook.com/fb-answers/helldivers-2-reticle-settings-and-customization/)
- Deadlock draws a large red cross at the crosshair when cover blocks the shot. Players say it hides the enemy and even health bars, and ask for an off switch or stronger impact effects on the cover instead (posts July 2024 and Feb 2026) — [Deadlock forum](https://forums.playdeadlock.com/threads/ui-shooting-around-cover-produces-a-big-red-cross-at-your-crosshair-obscuring-targets-from-view.11454)
- Xonotic's method: trace camera to aim point, then trace a box from the gun's muzzle to that point. If the second trace ends short of the aim point by more than the box size, the state is "hit obstruction": the crosshair blurs and drops to 75% alpha (first person) — [crosshair.qc](https://gitlab.com/xonotic/xonotic-data.pk3dir/-/raw/master/qcsrc/client/hud/crosshair.qc). In its third-person mode, on by default, the crosshair moves to where the shot will really hit — [crosshairs.cfg](https://gitlab.com/xonotic/xonotic-data.pk3dir/-/raw/master/crosshairs.cfg)

### Inferences
- [memory] The Division 2 varies reticle shape by weapon class (T or cross for rifles, bracket/circle for shotguns). Remnant 2 and Warframe also vary per weapon. Splatoon shows a range-sensitive reticle that changes when a target is in reach and puts a mark where a wall blocks the shot. I could not source any of these; do not quote as fact.
- [proposal] Build values at 1080p:

| Layer | Value |
|---|---|
| Centre dot | 3 px, plus 1 px dark outline at 60% |
| Spread arms | 8-10 px long, 2 px thick; gap = tan(spread half-angle) / tan(vertical FOV / 2) x 540 px, minimum 4 px |
| Bloom | widen within 1 frame of the shot; recover exponentially, time constant 120-180 ms |
| Aim-in / weapon change | 120 ms morph, not a cut |
| Per weapon | rifle = 4 arms; SMG = 3 arms (no top); shotgun = broken circle at true pellet cone; marksman = dot + 2 side ticks; launcher = dot + 3 drop marks; beam/charge = dot + ring |
| State ring | radius 24-28 px, 2-3 px stroke, one use at a time; priority reload > overheat > charge |
| Heat | ring fills; colour change at 75%; at 100% ring breaks and drains to show lockout |
| Reload | ring fills clockwise over the true reload time; dot stays, arms fade to 30% |

- [proposal] Blocked mark: two traces as above. When muzzle hit and camera hit differ by > 0.25 m, put a 10 px hollow mark (circle with slash) at the *projected muzzle impact*, dim the reticle to 60%, keep the centre clear. Debounce 80 ms on, 120 ms off so it does not flicker at cover edges.
- [proposal] Tint only when the muzzle trace hits a machine within effective range; ease 80 ms in, 150 ms out. Never tint while blocked.

### Gaps
- No source found for exact pixel sizes or spread curves in ARC Raiders, Helldivers 2, The Division 2, Remnant 2, Warframe or Splatoon. Two Splatoon searches returned nothing usable.

## 2. Hit markers and damage confirmation

### Takeaway
Encode the *result against armour* in the marker. Helldivers 2 is the clearest model for armour (red full, white partial, ricochet none); Halo 5 is the clearest for weak point and kill shapes. ARC Raiders argues for no numbers at all, letting sparks, smoke and broken plates do the work. Real flash lengths sit around 100-200 ms.

### Cited Findings
**Armour-aware markers**
- Helldivers 2: penetration below armour = ricochet, no damage, with a blue flash and small ricochet icon; equal = white marker, partial damage; above = red marker, 100% — [U.GG guide](https://u.gg/hd2/guides/armor-pen-helldivers2)
- **Conflict:** partial damage is 50% in [U.GG](https://u.gg/hd2/guides/armor-pen-helldivers2) but 65% in the [Helldivers wiki](https://helldivers.wiki.gg/wiki/Getting_Started). Colours agree. One guide may predate a balance change; I did not find the patch note.

**Shape by result**
- Halo from Halo 4: four short lines in an X pattern round the reticle. Halo 5: they animate outward; weak-spot hit turns them into red arrows; a kill adds a red X in the centre; ally hit is green — [Halopedia](https://www.halopedia.org/Reticle)
- Apex Legends "Crosshair Damage Feedback": Default = X plus a shield-level icon; Alternative = X only; Off — [EA accessibility page](https://www.ea.com/able/resources/apex-legends/pc/features)
- Call of Duty 4 marks hits with a white cross and kills with a red one in a mode without crosshair; Escape from Tarkov shows nothing — [Game Developer](https://www.gamedeveloper.com/design/-ux-design-methodology-of-keeping-cross-hair-design-on-track)

**Duration**
- Xonotic: on hit a value jumps to 1 and decays at 5 per second, so the pulse lasts **200 ms**; 0.5 x sin(value) is added to the crosshair's scale, so up to +0.42 (my arithmetic; the visible percentage depends on the base scale) — [crosshair.qc](https://gitlab.com/xonotic/xonotic-data.pk3dir/-/raw/master/qcsrc/client/hud/crosshair.qc), [crosshairs.cfg](https://gitlab.com/xonotic/xonotic-data.pk3dir/-/raw/master/crosshairs.cfg)
- A popular Team Fortress 2 community HUD (not Valve's default) recolours the crosshair instantly on damage and restores it after **100 ms**, no fade — [takyahud animations](https://raw.githubusercontent.com/takram/takyahud/master/takyahud/scripts/HudAnimations_tf.txt)

**Sound**
- Xonotic: hit sound plays at most every **50 ms**; optional pitch scaling by damage from 0.75x to 1.5x around a nominal 25 damage — [xonotic-client.cfg](https://gitlab.com/xonotic/xonotic-data.pk3dir/-/raw/master/xonotic-client.cfg)
- Team Fortress 2: separate hit and killing-blow sounds, each at volume 0.75, pitch interpolated between damage <= 10 and >= 150 — [Source SDK tf_hud_account.cpp](https://raw.githubusercontent.com/ValveSoftware/source-sdk-2013/master/src/game/client/tf/tf_hud_account.cpp)
- Overwatch has a distinct "dink" for headshots — [Facebook answer page *(snippet, weak source)*](https://www.facebook.com/fb-answers/head-hit-volume-overwatch/)

**Numbers or none**
- ARC Raiders' Stefan Strandberg: "If you put a damage number on top, or a health bar, that's redundant. Now you're playing the Excel sheet of a game!" An earlier build had health bars. The game relies on sound, effects, smoke, sparks and lasting damage on machines — [GamingBolt](https://gamingbolt.com/?p=631203)
- Whether ARC Raiders has a reticle hit marker is disputed: a mod author says it does not really have one ([Steam Workshop *(snippet)*](https://steamcommunity.com/sharedfiles/filedetails/?id=3619484618)); a Reddit user says "hitmarkers are in the game" but describes sparks and blood ([Reddit *(snippet)*](https://www.reddit.com/r/ArcRaiders/comments/1ofw7oc/something_i_havent_discussion_about_hit_markers/)). Most likely: confirmation is in the world, not on the reticle.
- Critic's case against: hit markers are "overused and often misused" and tempt studios to tone down impact effects; the writer accepts them in PvP — [PC Gamer](https://www.pcgamer.com/games/fps/hit-markers-are-an-fps-crutch/)
- Warframe number colours: white normal, yellow/orange/red rising crit tiers, blue on shields, grey on invulnerable targets. "Enhanced" mode gives big hits and crits priority, small ticks vanish sooner, high crits linger; size option 50-300; since Update 36 numbers fly further from the target to clear the view — [Warframe wiki](https://wiki.warframe.com/w/Damage_Numbers)
- The Division (first game): white for body shots once armour is gone, red for headshots — [VG247 *(snippet)*](https://www.vg247.com/the-division-combat-pc-ps4-xbox-one)
- Apex damage numbers: Stacking (default, sums recent damage), Floating (one per hit), Both, Off — [EA](https://www.ea.com/able/resources/apex-legends/pc/features)
- Number timings: TF2 text lives **2.0 s** and fades over the second half; hits from one source within **0.2 s** can merge (off by default) — [tf_hud_account.cpp](https://raw.githubusercontent.com/ValveSoftware/source-sdk-2013/master/src/game/client/tf/tf_hud_account.cpp). Xonotic: **3 s** world text, **1.3 s** when the target is off screen or very close; font 10 at <= 25 damage to 16 at >= 140; new hits add to the old number while its alpha is above 65% — [xonotic-client.cfg](https://gitlab.com/xonotic/xonotic-data.pk3dir/-/raw/master/xonotic-client.cfg)

### Inferences
- [proposal] No numbers by default (option: Off / Stacked). Five distinct marks that differ in **shape as well as colour**:

| Result | Shape at 1080p | Life (pop / hold / fade) | Sound |
|---|---|---|---|
| Plain hit | 4 diagonal ticks, 9 x 2 px, 7 px from centre, off-white | 30 / 60 / 110 ms = 200 | short dry tick |
| Armour, reduced | same ticks at half length, grey, 1 px gap in each | 30 / 40 / 90 ms = 160 | dull metal thud |
| Ricochet, no damage | 2 small open chevrons facing outward, cool blue-grey; plus spark in world | 0 / 60 / 100 ms = 160 | high glancing ping |
| Weak point | 4 ticks, 14 x 3 px, amber, tapered; move outward 4 px | 30 / 90 / 140 ms = 260 | bright two-part click |
| Part broken | thin ring bursts from 14 to 34 px + small part icon beside reticle for 700 ms | ring 320 ms | crack + falling metal |
| Kill | 4 ticks meet into an X with red-orange core, 16 px | 40 / 180 / 220 ms = 440 | low thump, delayed 40 ms |

- [proposal] Priority kill > part broken > weak point > plain > armour > ricochet. A stronger result replaces a weaker one; an equal one restarts at the hold phase (do not re-pop, or automatic fire will strobe). Sound gate 50 ms, one voice per result. Shotgun pellets in one frame merge to the best result.
- [proposal] Restart must not drop alpha to zero; otherwise back-to-back frames flicker at 600+ rounds per minute.

### Gaps
- No published millisecond values for markers in any commercial title requested. Destiny 2, The Division 2 and Remnant 2 part/shield-break marks could not be sourced. [memory] Destiny 2 uses yellow for precision numbers; Apex colours numbers by shield tier.

## 3. Enemy state: detection, off-screen threats, pre-shot warning, part health

### Takeaway
For machines, put the state on the machine itself (scanner light: blue, yellow, red) and back it with one screen-space arc per watcher, showing direction and fill. Horizon adds two useful extra states: "attack coming" and "losing interest".

### Cited Findings
- ARC Raiders scanner light: **blue** = patrol, **yellow** = alerted and investigating, **red** = target found, combat. If shot while patrolling it can jump straight to red; light shifts between red and yellow as players leave and re-enter scanner range — [ARC Raiders wiki *(long snippet)*](https://arcraiders.wiki/wiki/ARC). Another wiki says each type also plays a sound on lock-on — [Fandom *(snippet)*](https://arc-raiders.fandom.com/wiki/ARC). They differ slightly on blue (idle patrol vs mildly curious).
- Horizon Zero Dawn: a yellow icon fills toward red; yellow circle = scanning; red circle = knows you are there; **flashing red diamond = attack coming**; a countdown ring drains as machines give up the search. The reviewer notes the game never explains this — [Horizon UI critique](https://medium.com/@a_kill_/horizon-zero-dawn-ui-critique-79663362429)
- The Last of Us Part II: Awareness Indicators warn when enemies are about to spot you and from which direction. Options **Off / Stealth / Always**; "Always" keeps them in combat and is recommended for deaf and hard-of-hearing players — [PlayStation Blog *(snippet)*](https://blog.playstation.com/2020/06/09/the-last-of-us-part-ii-accessibility-features-detailed/)
- Metal Gear Solid V: a white bar means an enemy noticed something and will investigate; red means spotted. Reflex Mode then slows time so you can silence that enemy — [Gamer Guides](https://gamerguides.com/metal-gear-solid-v-the-phantom-pain/guide/the-basics-6/gameplay-9/stealth-and-combat). The mark is a white arc on screen — [Stack Exchange *(snippet)*](https://gaming.stackexchange.com/questions/164366/what-is-the-definition-of-undetected-in-metal-gear-solid-ground-zeroes)
- Hitman 3: a yellow marker mid-screen when someone notices you; at 100% you are detected. A white circle above a head marks people who can see through your disguise — [Gamepressure](https://www.gamepressure.com/hitman-iii/stealth/zde21e)
- Horizon: a build-up indicator fills as elemental damage is applied; when full the state triggers and a second indicator counts it down as a ring — [Horizon UI critique](https://medium.com/@a_kill_/horizon-zero-dawn-ui-critique-79663362429)
- Turret health in Xonotic can be shown only for a short time after it is hurt (option), and turret markers have a maximum distance — [xonotic-client.cfg](https://gitlab.com/xonotic/xonotic-data.pk3dir/-/raw/master/xonotic-client.cfg)

### Inferences
- [memory] Far Cry (3 onward) uses a directional crescent that fills white and then alerts; Splinter Cell: Blacklist shows a directional indicator plus a ghost silhouette at last known position; MGSV Reflex lasts a few seconds. Not sourced.
- [proposal] Awareness arc at 1080p: ring radius 190 px round screen centre; each arc 34 degrees wide, 5 px thick, outer 1 px dark line. Fill grows from the arc's centre to both ends.

| State | Arc | Motion | Exit |
|---|---|---|---|
| Unaware | hidden | - | - |
| Noticing (0-50%) | pale outline, fill rising | fade in 120 ms once fill > 5% | fill falls at half the rise rate; hide 400 ms after 0 |
| Searching (50-99%) | amber | slow 1 Hz breathing, +/-10% alpha | draining ring over real search time |
| Locked (100%) | red, snaps to 8 px thick in 80 ms, one 300 ms flash | then shrinks to a small wedge, 50% alpha | hides after 1.5 s if machine is on screen |
| About to fire | red diamond on that wedge | appears 400-600 ms before a light shot, 900-1200 ms before a heavy one; brackets close in over that time | clears on fire |

- [proposal] Show at most 4 arcs; merge arcs closer than 20 degrees and keep the highest state. Pre-shot warning must match the machine's own light and sound start frame. Off-screen warnings are full strength, on-screen ones 40%, because the machine itself is visible.
- [proposal] Part health: no floating bar for small machines. For large ones show a thin silhouette panel (about 220 x 120 px) with armour plates as outlines that go cracked, then empty; reveal for 4 s after a part is damaged.

### Gaps
- The camera-and-attacks article and the Witchfire warning-system post by its developers look directly relevant ([Signals & Light](https://signalsandlight.substack.com/p/how-do-enemy-attacks-work-with-the), [The Astronauts](https://www.theastronauts.com/2022/07/what-is-the-warning-system-and-how-it-works-in-witchfire/)) but could not be opened. No claim here relies on them.
- The official MGSV guide PDF has an on-screen-display chapter ([Piggyback](https://www.piggyback.com/us/wp-content/uploads/sites/6/2020/04/MGSV_UE_003-055_150903_ML.pdf)); seen only as an excerpt. Worth opening.
- No numeric fill rates or pre-shot lead times found for any title.

## 4. Getting hit: direction, screen effects, shield break, low health

### Takeaway
Best-documented model is TF2's: a wedge that slides inward in 100 ms, scales with damage, holds for 70% of its life and lasts 1-2 s. Keep full-screen red for heavy hits only, and under 3 flashes per second.

### Cited Findings
- TF2 directional wedge, exact defaults: spawns at radius 140 and slides to 120 units (about 315 to 270 px) in **0.1 s**; width 10-100 units (22-225 px), height 20-100 (45-225 px), both scaled linearly by damage 0-100; life **1.0 s** at minimum to **2.0 s** at 100+ damage; full alpha for the first **70%** of life, then linear fade; origin jittered by 0.1 so exact positions are not given away — [tf_hud_damageindicator.cpp](https://raw.githubusercontent.com/ValveSoftware/source-sdk-2013/master/src/game/client/tf/tf_hud_damageindicator.cpp)
- HL2 splits hits at **25 damage**: low gives a side bar, high covers more of the screen. Sectors: 45-135 degrees one side, 225-315 the other, 135-225 behind — [hud_damageindicator.cpp](https://raw.githubusercontent.com/ValveSoftware/source-sdk-2013/master/src/game/client/hl2/hud_damageindicator.cpp)
- HL2 timings: low hit = orange-red flash at alpha 200, settles to red by 0.3 s, fades from 0.3 s over 0.5 s (**0.8 s total**). High hit = alpha 255, red by 0.4 s, fades over 2.4 s (**2.8 s total**). Behind = both sides at once; front = nothing. Damage types get their own tint: burn orange, poison pale yellow, plasma blue, acid green, each 0.5-1.2 s — [HL2/Garry's Mod HudAnimations.txt](https://raw.githubusercontent.com/Facepunch/garrysmod/master/garrysmod/scripts/HudAnimations.txt)
- Overwatch grows the indicator with hit size; Destiny 2 shows direction in 3D including height, and a strong hit takes over the full screen; Battlefield: Bad Company 2 desaturates and vignettes as damage adds up — [UX analysis of damage indicators](https://medium.com/@jasper.stephenson/a-ux-analysis-of-first-person-shooter-damage-indicators-59ac9d41caf8)
- Apex Legends offers the incoming-damage arrow as 3D (default), 2D, or both — [EA](https://www.ea.com/able/resources/apex-legends/pc/features)
- Metal Gear Solid V: damage visuals grow in size and the palette shifts to red as injuries mount — [Piggyback guide *(snippet)*](https://www.piggyback.com/us/wp-content/uploads/sites/6/2020/04/MGSV_UE_003-055_150903_ML.pdf)
- Xonotic shakes the HUD itself when hurt, scaled from 10 to 130 damage, and has a "gentle" mode that swaps the damage image for a white flash — [_hud_common.cfg](https://gitlab.com/xonotic/xonotic-data.pk3dir/-/raw/master/_hud_common.cfg), [xonotic-client.cfg](https://gitlab.com/xonotic/xonotic-data.pk3dir/-/raw/master/xonotic-client.cfg)
- Low health: HL2 triggers at 20 health, one strong flash, then a pulse every **0.8 s** (0.1 s up, 0.8 s ease down) that loops until healed — [HudAnimations.txt](https://raw.githubusercontent.com/Facepunch/garrysmod/master/garrysmod/scripts/HudAnimations.txt). Xonotic blinks the bar under 40 of 200 — [_hud_common.cfg](https://gitlab.com/xonotic/xonotic-data.pk3dir/-/raw/master/_hud_common.cfg)
- Safety limit: no more than three general or red flashes in any one second — [W3C WCAG 2.3.1 *(snippet)*](https://www.w3.org/WAI/WCAG21/Understanding/three-flashes-or-below-threshold). Game guideline: avoid more than three flashes a second covering 25%+ of the screen — [Game Accessibility Guidelines *(snippet)*](https://gameaccessibilityguidelines.com/avoid-flickering-images-and-repetitive-patterns/)

### Inferences
- [proposal] Damage wedge: radius 300 sliding to 270 px over 100 ms; arc 14-40 degrees by damage; life 0.9-1.8 s; updates its angle every frame as the player turns, so turning toward the red puts it at the top. Merge hits from the same source within 200 ms: refresh life, take the larger size.
- [proposal] Shield hits tint the wedge pale blue; health hits red. Mixed hit = blue wedge with a red inner edge.
- [proposal] Shield break: shield bar cracks and empties in 80 ms; one full-frame edge flash at 25% alpha, 250 ms; a short glass-and-power-down sound; health bar brightens for 400 ms to say "this now matters". Do not repeat within 1 s.
- [proposal] Low health (<= 30%): edge vignette on the outer 12% of the screen, 25-35% alpha, 1.1 Hz with the heartbeat; no centre tint, no blur on the aim area; stop within 300 ms of healing above 35% (hysteresis).

### Gaps
- No source found for shield-break visuals or sounds in ARC Raiders, Apex or The Division 2.

## 5. Health, segments, armour, over-heal, healing preview, stamina

### Takeaway
Segments are only worth drawing if they are real rules. Hunt is the model: each block heals on its own only while it is not empty. ARC Raiders is the warning case: its shield is damage reduction, not a second bar, and players misread it.

### Cited Findings
- Hunt: 150 health split into blocks of 50 and 25 — [Steam discussion *(snippet)*](https://steamcommunity.com/app/594650/discussions/8/3196988875711756372/). A partly emptied block regenerates; a fully emptied one needs healing. Weak Vitality Shot 75, full 150 — [Hunt wiki *(snippet)*](https://huntshowdown.wiki.gg/wiki/Hunters)
- Player-timed: 5 s to regenerate one 25 block; Vitality Shot takes 3.25 s — [Reddit test *(snippet)*](https://www.reddit.com/r/HuntShowdown/comments/1d4jbub/i_timed_how_long_every_healing_item_takes_to_heal/)
- Hunt puts status on the bar itself: small or large flame for burning (4 s / 6 s to put out); one, two or three blood drops for bleeding (2 / 4 / 6 s to stop). Burned blocks look scorched — [Hunt conditions](https://huntshowdown.fandom.com/wiki/Conditions)
- ARC Raiders shields only cut damage: Light 40%, Medium 42.5%, Heavy 52.5%, until broken; some health is always lost. Bandage = 20 health over 10 s, Herbal 35 over the same time, Sterilized 50 — [PC Gamer](https://www.pcgamer.com/games/action/im-dying-way-less-in-arc-raiders-now-that-i-know-how-healing-actually-works)
- Horizon hides the health bar at full health with Dynamic HUD on — [Horizon UI critique](https://medium.com/@a_kill_/horizon-zero-dawn-ui-critique-79663362429)
- HL2's sprint/oxygen bar hides itself at full (0.4 s fade), turns from yellow to red under **25%**, and the panel grows by 10 units for each thing using it — [HudAnimations.txt](https://raw.githubusercontent.com/Facepunch/garrysmod/master/garrysmod/scripts/HudAnimations.txt)
- HL2 on any health change: digits brighten in 0.1 s and ease back over 1.2 s, glow fades over 2 s — [same file](https://raw.githubusercontent.com/Facepunch/garrysmod/master/garrysmod/scripts/HudAnimations.txt)
- TF2 community HUD: over-heal and dying each use a 0.6 s pulse loop, different colour — [takyahud](https://raw.githubusercontent.com/takram/takyahud/master/takyahud/scripts/HudAnimations_tf.txt)

### Inferences
- [memory] Apex draws shields as 2-5 blocks of 25 in tier colours above the health bar. The Division 2 draws armour as the main segmented bar over a thin health bar, with bonus armour as an extra overlay. Neither was sourced.
- [proposal] Bar behaviour (all values at 1080p; bar about 320 x 12 px, 3 px gaps between blocks):

| Event | Behaviour |
|---|---|
| Damage | fill cuts instantly; lost part stays as a pale "ghost", waits 350 ms, drains over 400 ms ease-out |
| Heal over time | preview: hatched block up to the final value, 40% alpha, fixed; solid fill moves through it at the true rate |
| Item selected, not used | same preview at 20% alpha, so waste is visible before use |
| Block emptied | outline stays, inside goes dark with a small cut mark; clear "will not come back alone" look |
| Over-heal | 4 px strip above the bar, drains at true rate |
| Shield/armour | separate row, plates of one unit each; damaged plate shows level; broken plate leaves a cracked outline |
| Stamina | thin 3 px line under health; hidden at full after 600 ms; amber < 25%; on empty, 2 shakes of 3 px and locked colour until it can be used again |

- [proposal] If a shield is damage reduction rather than extra health, do not draw it as part of the same bar. Use a separate plate icon with its own charge.

### Gaps
- Hunt update page with official regeneration numbers and the ARC Raiders shield-segment page could not be opened. The Division 2 armour display is unsourced.

## 6. Ammunition and weapon block

### Takeaway
Magazine large, reserve small. Every change gets a short brightening; low ammo repeats a warning; empty changes colour permanently until fixed. The card should resize for weapons that lack a magazine.

### Cited Findings
- HL2 on shot: digits go bright within 0.1 s and ease back by 0.85 s, glow decays over 1.5 s. On reload or pick-up: colour bright by 0.15 s, eases over 1.5 s. On empty: bright red in 0.2 s, settles to dull red over 1.2 s and **stays** — [HudAnimations.txt](https://raw.githubusercontent.com/Facepunch/garrysmod/master/garrysmod/scripts/HudAnimations.txt)
- HL2 weapon change: the ammo panel background flashes yellow for 0.1 s and eases out over 1.0 s; panel moves and resizes over **0.4 s** for weapons with no magazine or with secondary ammo; the secondary counter fades in 0.1 s — [same file](https://raw.githubusercontent.com/Facepunch/garrysmod/master/garrysmod/scripts/HudAnimations.txt)
- HL2 weapon selection: opens in 0.1 s; after idling fades with 0.5 s delay plus 1.0 s; explicit close 0.1 s — [same file](https://raw.githubusercontent.com/Facepunch/garrysmod/master/garrysmod/scripts/HudAnimations.txt)
- TF2 community HUD low-ammo warning blinks on a **0.25 s** loop (4 per second), recolouring magazine and reserve — [takyahud](https://raw.githubusercontent.com/takram/takyahud/master/takyahud/scripts/HudAnimations_tf.txt). It is small, but the rate exceeds the three-per-second flash rule, so do not copy it for anything large.
- Horizon's weapon wheel shows the ammo each slot fires rather than the weapon — [Horizon UI critique](https://medium.com/@a_kill_/horizon-zero-dawn-ui-critique-79663362429)
- Helldivers 2 has per-weapon functions (fire mode, rounds per minute, scope range, flashlight). Players complain when the game forgets them — [Steam discussion *(snippet)*](https://steamcommunity.com/app/553850/discussions/0/568162597763991661/)

### Inferences
- [memory] ARC Raiders, Hunt and Tarkov-likes show the weapon silhouette with magazine/reserve; Helldivers 2 counts spare magazines instead of loose rounds. Not sourced.
- [proposal] Weapon block at bottom right, about 300 x 92 px:
  - Magazine 44 px tabular digits; reserve 22 px at 65% alpha; weapon silhouette 150 x 44 px, one flat tone, drawn from the real model outline.
  - Visual magazine: one tick per round up to 40; above that, 20 ticks of equal share. A spent tick drops 6 px and fades over 120 ms.
  - Low at <= 25% of magazine: digits amber, one pulse, then steady. Critical at <= 3 rounds: red, 1.5 Hz pulse on the digits only. Empty with reserve: "reload" key cap by the reticle after 250 ms. Empty with none: silhouette goes to outline only.
  - Fire mode: 1 / 3 / full row of bullet marks, 200 ms highlight on change, small click.
  - Attachments: up to 4 icons of 16 px under the silhouette; full strength for 2 s after a swap, then 35%.
  - Swap: old card slides 24 px and fades in 120 ms, new one arrives in 160 ms; other weapons' names show for 1.5 s.
  - Reload: count changes at the frame the magazine goes in, not at the end of the animation.

### Gaps
- No source for exact low-ammo thresholds in the requested games.

## 7. Gadgets, consumables, throw arc, quick wheel

### Takeaway
Weakest-sourced area. Firm lessons: slow time rather than pause for a wheel, show what each slot *does*, and stop the selection jumping when the stick returns to centre.

### Cited Findings
- Horizon's wheel sits on the right with a dark scrim behind, slows the game rather than pausing it, and crafts by holding a button on the selected slice. Elemental colour appears only on the highlighted slice. Four weapons at once is called a major limitation — [Horizon UI critique](https://medium.com/@a_kill_/horizon-zero-dawn-ui-critique-79663362429)
- ARC Raiders' developers note planned work on the Quick Wheel to prevent inaccurate switching or "jumping" from one slot to another — [ARC Raiders wiki, Update 1.47.0 *(snippet)*](https://arcraiders.wiki/wiki/Update:1.47.0). Players also report it as unreliable — [Reddit *(snippet)*](https://www.reddit.com/r/ArcRaiders/comments/1wp9qrv/embark_please_fix_quickuse_wheel/)
- A fix in ARC Raiders 1.29.0 made fire input buffer during dodge rolls and climbs; the same courtesy applies to gadget keys — [Insider Gaming *(snippet)*](https://insider-gaming.com/arc-raiders-update-1-29-0-full-patch-notes/)
- Provide alternatives to holding buttons down — [Game Accessibility Guidelines *(snippet)*](https://gameaccessibilityguidelines.com/full-list/)

### Inferences
- [proposal] Slot: 52 px square; count at lower right (18 px); empty = outline at 30%, count hidden. Cooldown = clockwise wipe over a darkened icon plus whole seconds; decimals under 3 s; ready = 200 ms brighten and one soft tick, never a loop.
- [proposal] Hold-to-use: 40 px ring, 4 px stroke, linear over the true use time; released early, drains 3x faster; finish = 120 ms flash. Show the healing preview (section 5) at the same moment. If moving cancels it, say so in the prompt.
- [proposal] Throw arc: 24-32 dots spaced by equal *time*, 5 px near to 2 px far, fading over the last 20%; stop at first solid hit and show one bounce at 50% alpha. Landing mark = ring laid on the surface normal, drawn at the real blast radius, 2 px line. Arc turns to the "blocked" look when the hand path is obstructed. Ease the end point with a 60 ms filter so it does not jitter on rough ground.
- [proposal] Wheel: 8 slices, opens after 180 ms hold (a tap uses the last item); time to 30% over 100 ms in single player; dead zone 25% of stick; selection *latches* - returning to centre keeps the last slice; 6 degrees hysteresis at slice borders.

### Gaps
- No source found for throw-arc or landing-mark numbers, nor for hold times in any requested game.

## 8. Compass strip and world markers

### Takeaway
Xonotic publishes a complete, tuned rule set for world markers: 6% edge inset, fade near the crosshair, fade near the edge, shrink with distance, floors on both. Use it as the starting point.

### Cited Findings
- Xonotic marker defaults — [xonotic-client.cfg](https://gitlab.com/xonotic/xonotic-data.pk3dir/-/raw/master/xonotic-client.cfg):

| Rule | Value |
|---|---|
| Edge clamp | 6% of screen in from each side (at 1080p: 115 px sides, 65 px top/bottom, my arithmetic) |
| Near crosshair | alpha falls to 25% as it comes within 150 virtual px of centre |
| Near screen edge | alpha falls to 50% within 50 virtual px |
| Distance | scale falls to 70%; scale floor 0.5, alpha floor 0.4 |
| Icon / text | 32 / 12 virtual px, upper case |

- Off-screen maths: subtract screen centre; if behind the camera add 180 degrees to the arrow and flip; scale the offset by the larger axis so it lands on the inset rectangle; rotate the arrow by atan2 — [waypointsprites.qc](https://gitlab.com/xonotic/xonotic-data.pk3dir/-/raw/master/qcsrc/common/mutators/mutator/waypoints/waypointsprites.qc)
- Another engine's rule for points behind you: place them low on the side to turn toward (right if straight behind), never at top or bottom, because those read as "above" or "below" — [Spawnite HUD docs *(snippet)*](https://wiki.spawnite.com/engine/ui/hud/)
- A commercial Unreal compass kit lists the expected features: scrolling tick tape, icons placed by heading, distance text, edge arrows, above/below mark, per-type fade and maximum distance, visible-count limit ordered by **tracked > priority > distance** — [Unreal forum *(snippet)*](https://forums.unrealengine.com/t/released-compass-objective-marker-system-c-runtime-waypoints-off-screen-arrows/2875373)
- Horizon's objective marker shows only distance; the compass guides without distracting — [Horizon UI critique](https://medium.com/@a_kill_/horizon-zero-dawn-ui-critique-79663362429)
- Far Cry's radar uses a triangle pointing up or down for enemies above or below, and a circle for the same level — [Reddit *(snippet)*](https://www.reddit.com/r/farcry/comments/qklaop/enemy_markings_on_the_mini_radar_dots_and/)
- Apex lets players set pings to a faded, partly transparent style — [EA](https://www.ea.com/able/resources/apex-legends/pc/features)

### Inferences
- [proposal] Compass: 720 px wide showing 120 degrees (6 px per degree), at y = 36 px. Minor tick every 5 degrees, 6 px; medium every 15, 10 px with number; letters at 45-degree steps, N/E/S/W 18 px bold, NE etc. 14 px at 70%. Fade the outer 12% each side. Fixed centre caret with the bearing number under it.
- [proposal] Position every tick from the live camera angle with sub-pixel placement; do not round to whole pixels or slow turns will shimmer. Wrap with ((angle + 540) mod 360) - 180.
- [proposal] Objective and squad icons clamp to the strip end with a chevron; loot and noise icons just fade out. When the target is within 5 degrees of straight behind, keep the current side until it passes 10 degrees, so it does not jump ends.
- [proposal] Height mark: small up/down chevron when height difference > 3 m, removed below 2 m.
- [proposal] Distance text: metres, whole numbers, 5 m steps beyond 100 m, 0.1 km steps beyond 1 km; update at most 5 times a second. Hide under 5 m, where the item itself is visible.
- [proposal] Ping: ring drops from 2.0x to 1.0x in 180 ms, two outward rings over 600 ms, then steady; enemy ping lasts 8 s, place ping 30 s, last 1 s fades. Same glyph in world, on compass and on map.

### Gaps
- No measured compass data (degrees shown, tick step) found for ARC Raiders, Hunt, PUBG or Apex.

## 9. Notifications and pick-ups

### Takeaway
About 3 s on screen, almost no fade-in, short fade-out, merge repeats, and shorten life when the list is long. Separate lanes stop a pick-up covering a warning.

### Cited Findings
- Xonotic pick-up line: **3 s** including a **0.15 s** fade-out — [_hud_common.cfg](https://gitlab.com/xonotic/xonotic-data.pk3dir/-/raw/master/_hud_common.cfg)
- Xonotic centre messages: 3 s, no fade-in, 0.15 s fade-out; older messages dim progressively (down to 50% in the first pass, again in a second) — [same file](https://gitlab.com/xonotic/xonotic-data.pk3dir/-/raw/master/_hud_common.cfg)
- TF2 floating amounts: 2.0 s life; when too many are queued, life is cut by 0.5-1.5 s as the count goes from 10 to 15; entries from one source inside the batch window are summed — [tf_hud_account.cpp](https://raw.githubusercontent.com/ValveSoftware/source-sdk-2013/master/src/game/client/tf/tf_hud_account.cpp)
- HL2 hint: 0.5 s fade-in, two attention blinks at 0.5 s and 1.5 s, starts to fade at 12 s — [HudAnimations.txt](https://raw.githubusercontent.com/Facepunch/garrysmod/master/garrysmod/scripts/HudAnimations.txt)
- TF2 community HUD quest notice slides in and out from the right edge in 0.4 s, ease-out — [takyahud](https://raw.githubusercontent.com/takram/takyahud/master/takyahud/scripts/HudAnimations_tf.txt)
- Xonotic's crosshair also gives a small pulse on item pick-up (0.25 at speed 4) — [crosshairs.cfg](https://gitlab.com/xonotic/xonotic-data.pk3dir/-/raw/master/crosshairs.cfg)
- ARC Raiders keeps connection and performance warnings apart, on the right edge, coloured yellow, orange, red by severity — [Nerdschalk](https://nerdschalk.com/arc-raiders-right-side-screen-icons-explained-meanings-fixes-and-locations-for-optimal-raids/)

### Inferences
- [proposal] Three lanes: **critical** (top centre, one at a time: raid timer, extraction, squad down), **objective** (upper left, one plus queue), **feed** (right side, max 5 rows).
- [proposal] Feed row 28 px high: 20 px icon, name, "x3", rarity as a 3 px left bar *and* 1-4 pips (never colour alone). In: 16 px slide, 140 ms ease-out. Life 3 s common, 4.5 s rare. Same item within 1.5 s adds to the row, restarts its life and bumps the count to 1.15x for 120 ms. Rows close gaps over 160 ms.
- [proposal] Priority queue: critical interrupts and holds objective messages; objective minimum 2.5 s before it can be replaced; during combat (shot fired or hit in last 4 s) hold everything below critical except pick-ups. Drop queued items older than 10 s.

### Gaps
- No published stacking or priority rules found for the requested games.

## 10. Interaction prompts and item cards

### Takeaway
Keep a compact prompt by default and offer a full card as a setting, as Apex does. Text and contrast have hard numbers from Microsoft.

### Cited Findings
- Apex "Interact Prompt Style": Default shows weapon and item details for ground loot; Compact shows less. "Button Hints" can be switched off — [EA](https://www.ea.com/able/resources/apex-legends/pc/features)
- Horizon projects loot icons upward from a destroyed machine; the reviewer calls them loud but wanted — [Horizon UI critique](https://medium.com/@a_kill_/horizon-zero-dawn-ui-critique-79663362429)
- Contrast: 4.5:1 for standard text and for visuals that carry gameplay information, 3:1 for large ones, 7:1 for all UI in a high-contrast mode. "Large" at 1080p = 52 px on console, 36 px on PC. Over moving backgrounds, measure against the worst area and use a backing with adjustable opacity or outlines — [Xbox Accessibility Guideline 102](https://learn.microsoft.com/en-us/gaming/accessibility/xbox-accessibility-guidelines/102)

### Inferences
- [memory] Xbox guideline 101 sets a minimum text size of about 26 px on console and 18 px on PC at 1080p. Could not open the page; verify before quoting.
- [proposal] Key cap: 28 px square, 1.5 px outline, 16 px letter; wide keys stretch. Switch keyboard/controller glyphs on the last input used, within 100 ms.
- [proposal] Appears under 2.5 m when within 12 degrees of the view centre, fade 100 ms; between 2.5 and 8 m show only a 6 px dot. Focus needs a 15% better score to move to another item, so prompts do not flicker over loot piles.
- [proposal] Hold ring runs round the key cap, 3 px: loot 0.3 s, container 0.8 s, revive or extraction true time. Early release drains in 150 ms. Offer "press once" as an option.
- [proposal] Item card, 240 px wide: name (20 px), rarity bar and pips, worth and weight on one line (16 px), and a "fits / too heavy" result. Compare arrows only against the item it would replace. Anchor above the item, clamp to 6% screen inset, never cover the reticle's 80 px circle.

### Gaps
- No source for ARC Raiders' ground-item card contents or for any title's hold times. Not verified.

## 11. Cross-cutting: what to build first and what needs checking

### Takeaway
The reusable lesson is timing shape: instant attack, short hold, slower ease-out. Nearly every sourced element does this.

### Cited Findings
- Typical attack is 0-100 ms and decay 0.5-1.5 s across HL2's health, ammo and damage animations — [HudAnimations.txt](https://raw.githubusercontent.com/Facepunch/garrysmod/master/garrysmod/scripts/HudAnimations.txt)
- Any repeating or flashing element should stay at or under three flashes a second — [W3C *(snippet)*](https://www.w3.org/WAI/WCAG21/Understanding/three-flashes-or-below-threshold)

### Inferences
- [proposal] Suggested order by effect on feel: hit-result markers with sound; damage wedge; muzzle-blocked mark; awareness arc tied to machine light; healing preview; ammo states; world-marker fades; then feed and cards.
- [proposal] Frame checks: fire at 900 rounds per minute into armour and look for strobing; stand at a cover edge and look for blocked-mark flicker; turn past a marker that is straight behind; stand over a loot pile; take shield and health damage in the same frame.

### Gaps
- Pages not read because the fetch budget ran out: Bungie's accessibility update, Xbox guideline 101, an ARC Raiders health/shield page, a write-up of The Division's interface, Hunt update 1.6.2, and the two attack-warning articles in section 3.
- GDC material exists but was not watched: ["Lessons Learned Creating UI for 'The Division'"](https://gdcvault.com/play/1024026/contactUs) and [Game Developer's post on it](https://gamedeveloper.com/design/video-designing-a-new-ui-system-for-i-the-division-i-). Found by search only.
- No screenshots or video were examined, so nothing here is a pixel measurement of a shipped game.

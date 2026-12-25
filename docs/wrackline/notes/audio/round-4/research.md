# Sound research: mud steps, guns, environment, prompting (24 December)

Desk research only: nothing generated, measured or listened to. Pages were read through a text extractor, not watched or heard; video talks were not covered.
**[S]** = said by the source. **[I]** = my own inference or starting value. Source weight: **A** = developers, researchers, official docs; **B** = working sound designers' or library makers' own guides; **C** = vendor blog, forum or small project.
It does not repeat section 4 of `pause-note.md`.

## 0. Found in our own code (read, not run)
- `step_silt` asks for "soft squelch **and** small suck" in one 0.5 s recording, cut at 0.35 s. So plant and pull-out are one lump, at one moment.
- `import_audio.py` marks a take down by 35 points for a loud second attack more than 0.12 s after the peak (`"single": 0.12`). A take with a separate, natural pull-out is therefore the one least likely to be chosen.
- One set of 8 takes serves every gait. Only volume (x0.35 to 1), a little pitch and distance change. There is one event per step in `PlayerMotor.cpp`, none when a foot lifts.
- Hard, silt, water and metal steps are all levelled to the same -17 dB in the list.
- Every gun layer has **one** take. The 6 to 8 variants of a gun are that same recording moved by about +-1.8 % pitch, +-0.8 dB and +-10 % of layer start time. Eleven of the twelve guns share the **same crack** recording (not the Kedge) and all twelve the **same sub**. `tail_open` keeps 2 takes for all guns.

## 1. Mud footsteps
**Materials and layers**
- [S, B] Designers' recipes: a heap of soaked toilet paper worked with the fingers, close mic, mixed with other steps; a wet sponge or rag "with the right timing (heel / toes)"; earth and water in a tub. <https://epicsound.com/2013/04/walking-swamps-or-wet-mud>
- [S, B] The maker of a mud library recorded foot squishes, foot suction and shovel splats as separate things, in thick mud. <https://therecordist.com/the-making-of-ultimate-mud/>
- [S, B] A step is two events: heel, short, hard and low; toe, softer and higher. Water is recorded as its own layer and added later; he uses a wet towel on concrete for wet ground. High-pass near 80 to 100 Hz. <https://cemtuncer.co.uk/rehber/foley-ayak-sesi-yuzey-ayakkabi-senkron>
- [S, A] Ghost of Yotei runs cloth and gear with only 10 sounds each: soft, medium and hard for cloth, gear and body, plus one surface layer. Weapon-on-back sounds play "often, but not always". On a change of ground, old and new surface crossfade over several steps. <https://bradleymeyer.com/wp-core/2026/03/14/the-sound-design-of-ghost-of-yotei-character-foley/>
- [S, A] Helldivers 2 fought repetition with more layers (held weapon, armour, backpack, stowed weapon), mostly recorded for walk, jog and sprint. <https://www.asoundeffect.com/helldivers-2-game-sound-design/>

**Timing of plant and pull-out**
- [S, A] Measured on mud: force rises on the way in, relaxes while held, turns to suction on the way out, and ends when the neck of mud breaks. In **very wet** mud suction is weak. <https://arxiv.org/html/2403.02617v1>
- [S, A] A foot is on the ground for about 60 % of its cycle in walking, <https://pressbooks.calstate.edu/humanneuromechanics/?p=48>, and about 38 % in running. <https://www.physio-pedia.com/Running_Biomechanics>
- [S, C] Usual rates: walk a step every 0.5 to 0.6 s, run every 0.3 to 0.35 s. <https://www.sloyd.ai/blog/footstep-sound-effects-for-games>
- [S, A] A walking simulation used 69 ms from heel to toe as its base. <https://www.lucaturchet.it/PUBLIC_DOWNLOADS/publications/book_chapters/An_Investigation_on_Temporal_Aspects_in_the_Audio-Haptic_Simulation_of_Footsteps.pdf>
- [I] Together: at a 0.55 s walk a foot lifts about 0.66 s after it landed, which is **about 0.11 s after the other foot lands**. At a 0.33 s run it lifts about 0.25 s after landing, before the next step. Today's suck comes within 0.35 s of the same foot's plant, so it is too early at a walk. This is probably a large part of "really bad".

**Loudness and irritation**
- [S, C] A small game had the same complaint: its mud and water splash "sounds like an airgun". The splash ignored gait and sat 27 dB over a walking step. Fix: tie it to the step, 4 dB **under** it. The author calculated this and did not check it by ear. <https://github.com/DSul3791/DynastyALWL/pull/2156>
- [S, A] Yotei turns cloth and gear down the longer the player keeps running, and resets when they stop or change speed, because layers grow tiring. The horse's **footsteps** get the same treatment; the page does not say so of the hero's own. (same Yotei page)
- [S, B] In film, steps sit 10 to 15 dB under dialogue. (cemtuncer, above) No published figure for steps against ambience in a game was found.
- [S, C] 4 takes is a practical minimum, 6 to 8 plus pitch for ground that is walked on all the time. (sloyd, above)
- [I] The wet squelch is the memorable part, so it is what tires. Let the dull weight carry every step; make squelch and suck quieter, varied and sometimes absent.

**Games to listen to**
- [S, A] The Last of Us Part II: 40 surfaces, water in six depths, and wet socks that sound for a while until they dry. <https://asoundeffect.com/the-last-of-us-part-ii-sound/>
- [S, A] Hunt: Showdown: boots turn to squelching in a storm, while rain masks steps. <https://huntshowdown.com/news/behind-the-storm-technical-design-of-thundershower-in-hunt-showdown>
- No developer interview about mud steps in detail was found. No source gave separate recipes for crouch or landing in mud.

## 2. Guns on open flat land
- [S, B] Transient 5 to 20 ms, about 2 to 6 kHz; middle 300 Hz to 1.5 kHz; body 60 to 200 Hz for 80 to 250 ms; mechanism 30 to 80 ms from the blast. Outdoors: one delayed slap, then sparse, filtered repeats, **not** a dense room reverb. A "paper-thin" shot lacks one of these phases. In rapid fire he pulls the body down to about 60 %. <https://cemtuncer.co.uk/rehber/silah-sesi-tasarimi-transient-govde-kuyruk-katmanlari>
- [S, A] A real muzzle blast lasts only 3 to 5 ms, and the ground gives a reflection of its own. A supersonic bullet adds a separate crack. <https://fdn.montana.edu/rmaher/publications/maher_aac_0406.pdf>
- [I] So the size of a gun is mostly what comes after the crack. On empty flats that is a low, wide roll with few clear echoes; slaps belong near the Barrage, hulls and halls. A slap's delay is twice the distance / 343 m/s: a wall at 60 m answers after 0.35 s.
- [S, B] Tail kept apart from the bang, so the place can choose it; slap delay from a ray and the speed of sound; at 400 m the crack is filtered off and the low tail is raised. <https://www.arcellasound.com/post/the-outdoor-echo-problem-architecting-raycasted-weapon-tails-and-slapback-delays-in-wwise>
- [S, A] DICE: mechanism, body, punch; separate near, medium, far and very far versions for others' guns; a different view for first, third and "far" person. <https://www.slideshare.net/slideshow/panel-audio-four-guns-west/7215986>
- [S, A] ARC Raiders records a gun close, hundreds of metres off, and once between. <https://arcraiders.com/news/soundscapes-blog>
- [S, B] Sustained fire: a different **first** shot, then random singles (8 or 9 per gun); each tail fades when the next shot comes; only the last tail rings out. <https://www.gamemasteraudio.com/automatic-gun-sounds-guide/>
- [S, B] For size: several body recordings, saturation, a kick-like sub, energy near 80 Hz for small speakers, clipping before the limiter, small shifts between crack and body. A mechanism click just before the crack can make a gun feel bigger. <https://www.liortega.com/post/first-person-shooter-gun-sound-design>
- [S, B] Stacked attacks can make one ugly peak; millisecond offsets prevent it. <https://splice.com/blog/design-weapon-sound-video-games/>
- [I] No source treats generated shots directly. Our likely tell is sameness: one source moved by 2 % is the same shot. Use 3 or 4 real takes per layer, and a few that differ in tone.
- Gap: no source gives a tail length for open flats. The 0.5 to 4 s range in the gunshot guide covers all spaces.

## 3. Environment
- [S, A] Yotei: four mono wind emitters round the player, each reading the ground where it stands and reacting to wind speed and time of day. Rain does the same: a ray from the sky finds the surface, which picks the sound. Birds and gusts are single points, not in the bed. <https://www.asoundeffect.com/ghost-of-yotei-game-audio/>
- [S, A] Hunt's storm: a quiet surround rain to join things, drips by material where rays land, a rumbling wind bed, wind howling through doors, rattling compounds, far thunder. (Hunt link above)
- [S, A] Helldivers 2: a bed per biome, extra layers fading in and out, placed one-shots, and one constant weather layer. (Helldivers link above)
- [S, A] Alan Wake 2 gained most from rain placed by hand on objects: roofs inside and out, gutters, drains, leaks, puddles. <https://www.asoundeffect.com/alan-wake-2-game-audio/>
- [S, A] Wind near the ground is full of high frequencies; tame it near walls and buildings; whistling layers can take strong pitch movement. Birds go quiet as danger nears. <https://blog.audiokinetic.com/en/designing-ambience-systems-in-wwise/>
- [S, B] A thesis on game wind: split it into low rumble, middle tone and high turbulence, each with its own job; pitch, filter and level follow the weather; gusts are separate mono sounds. <https://www.theseus.fi/bitstream/10024/908491/2/Kääriä_Pyry.pdf>
- [S, A] Yonder: small birds call more often, more at dawn and dusk, hardly any at noon; one bird has 16 files. <https://www.gamedeveloper.com/audio/yonder-the-cloud-catcher-chronicles-an-episodic-audio-journal-episode-two-40-species-of-noise>
- [S, B] On real Thames mud, bubbling and popping is heard **when the wind drops**. <https://radiolento.podbean.com/e/low-tide-on-the-thames-estuary-the-benfleet-creek-no-loud-noises-and-best-with-headphones/>
- [S, B] A rain tool builds rain from distant, space and close layers, and treats number of drops and strength of drops as separate controls. <https://manuals.boomlibrary.com/rain-manual.html>
- [I] So: mud popping is its own quiet layer that opens as wind falls; surf comes only from the sea side; rain on mud is dull, rain on steel is the readable one. Halls: wind through openings, drips and rare metal ticks as points, with the outside filtered down.
- Gap: nothing solid was found on rain on cloth, on seconds between one-shots, or on derelict concrete halls.

## 4. ElevenLabs prompts
- [S, A] v3 **does** loop: the 2 November changelog and API page allow `loop`, and ElevenLabs' own repository records a live check. <https://elevenlabs.io/docs/changelog/2026/11/2> <https://github.com/elevenlabs/skills/pull/148> Its developer blog still says v2 only. <https://elevenlabs.io/blog/sfx-v3-for-developers> v2 is removed on 1 March 2027.
- [S, A] API duration 0.5 to 30 s (another official page says from 0.1); influence 0 to 1, default 0.3; higher follows the words more and varies less. <https://elevenlabs.io/docs/api-reference/text-to-sound-effects/convert.md>
- [S, A] One short, concrete prompt for one sound; several sounds are better made apart and joined in an editor. 450 characters. <https://elevenlabs.io/docs/eleven-creative/playground/sound-effects.md>
- [S, A] Counts are not always obeyed. Describe the action, setting and atmosphere, and try other words for the same event. WAV at 48 kHz for sounds that do not loop. A set duration costs 40 credits a second. <https://elevenlabs.io/docs/overview/capabilities/sound-effects.md>
- [S, B] A user test of v3, 7 prompts with 4 takes each: "three footsteps" gave more than three every time; sounds that the prompt **excluded** still leaked into 2 of 4; loops still needed their joins checked. <https://airevolution-news.com/elevenlabs-sound-effects-prompts/>
- [S, C] An older v2 test: put source, material, weight, action and space in the prompt; long prompts describe a scene, not a sound. <https://fuser.studio/articles/elevenlabs-sound-effects-guide>
- [I] Avoid "no birds, no waves" in our bed prompts; say what is there. For steps, ask for **material actions** ("wet clay pressed slowly by a heavy sole") instead of "footstep" or "squelch". Use 0.3 for variety, 0.5 to 0.7 when takes wander. Nobody published a tested value for guns or mud.

## 5. Targets and actions (numbers are my starting values unless a source is named above; tune by ear)
1. Split mud into four sets: **weight** (dull thud), **press** (soft squash), **pull** (suck and small pop), **water film**. Never ask for two in one prompt.
2. Send a foot-lift event. Pull at about 0.11 s after the other foot lands at a walk, about 0.25 s after the same foot's plant at a run; best taken from the animated foot itself.
3. Levels against the weight layer: press -4 to -6 dB, pull -8 to -12 dB, water at least -4 dB. High-pass 80 Hz, soften 2 to 5 kHz.
4. Pull plays on about 60 % of walking steps, 30 % at a run, never twice the same take. 8 takes each of weight and press, 6 of pull.
5. By gait: crouch = slow press, almost no weight; run = more weight, shorter press, small spatter; landing = own heavy splat, then a pull when the player moves off.
6. By ground: damp silt = weight only; deep mud = strong pull; very wet = more water, **less** suck. Crossfade over 3 or 4 steps.
7. After 8 s of steady movement take press, pull and gear down 3 to 5 dB over 10 s; reset on stopping or a new gait.
8. Change the importer so that a pull or a two-part sound is not marked down for a second attack.
9. Add quiet cloth and gear per step (soft, medium, hard), often but not always, no breath.
10. Guns: at least 3 different body, crack and sub takes per gun, and a first shot of its own; stop sharing one crack across all guns.
11. Open tail: 4 or more takes, about 1.5 to 3 s, low and wide, no hall. Slap only when a ray hits something big within about 150 m, delay 2d/343. Fade the old tail on each new shot; let the last one ring.
12. Sustained fire: from the fourth shot pull the body down a little and the top 1 to 2 dB. Mechanism 30 to 80 ms after the crack. Check all shots on a small speaker.
13. Wind in three layers driven by `skyLook(clock).wind`, with 4 emitters; gusts as points every 12 to 40 s, faster in a squall; low-pass and creaks indoors.
14. Rain as bed + near drops by surface (mud, concrete, steel, water) from short rays; number and strength of drops set apart; close drops on the hood very quiet.
15. Flats: popping mud only in low wind, surf only from the sea side, birds rarer with wind and silent near a hunting machine. Then compare old and new mud on a 5-minute walk, by ear, before anything else is polished.

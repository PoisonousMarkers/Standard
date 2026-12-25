# WRACKLINE: game design document, v0.2

> Copied on 25 December 2026 from the design document in Figma, words only. The game has moved on since: where they differ, the code, `../STATUS.md` and the data files are right.

*01 WORLD*

## The Shift is still working

The company left in one night, six years ago, and nobody has told its armed machines to stop. The game has several maps. The first is the Long Flats, a bay that a tidal power wall empties and refills twice a day. The other maps are still open.

*A Bulwark, the heaviest patrol*

*A Lark on patrol*

**First map: The Long Flats.** 

Forty kilometres of seabed behind the Morrow Barrage: wet silt, data cable halls, grounded ships and sealed service buildings. It is under nine metres of water most of the day.

**Machines: The Shift.** 

A sealed, armed fleet that repairs itself, built by Morrow Tidal to protect its site. Anyone not on their list is an intruder, and they shoot intruders. On the Long Flats they patrol in every dry hour.

**People: Wrackers.** 

Scavengers from High Staithe, a town built on a beached car ferry beside the Long Flats. Their name comes from the wrack line, the strip of wreckage a tide leaves behind. The player wears future armour and is covered from head to foot, face included. The reason is that the area is radiated.

### What drives the story

**Mystery: Someone is editing the inventory.** 

New entries have started to appear on the list of things the machines guard: a stove, a bicycle, a child's boat. Things only a person in High Staithe would know about.

**How it is told: Found, not played at you.** 

Machine logs, site notices, radio chatter and what the machines choose to protect. No cutscenes inside a raid.

### Four pillars

**1: Every raid has an end.** 

On the first map it is the tide. Water, not a countdown, opens the map, squeezes it and ends the raid.

**2: Every machine is a different fight.** 

Six machines, six weapons and six ways to win. Sneaking past is still an option.

**3: Take what you can see.** 

Loot lies in rooms and in supply cases. What you shoot off a machine, you can carry too.

**4: The way home is a choice.** 

Early exits are safe but far. Late exits are close, loud and short on time.

*02 THE RAID · FIRST MAP*

## Twenty-five minutes of low water

On every map you go in, loot, and leave by an exit. The times and exits below belong to the Long Flats, where the sea falls, holds, then comes back faster than you would like. The deepest places have the best loot, open last and flood first.

### Water height during a raid

*0 min*

*5 min*

*10 min*

*15 min*

*20 min*

*25 min*

*+5 m*

*Causeway, floods 22:21*

*+3 m*

*Marigold lightship, floods 21:05*

*0 m*

*Pumphouse Nine, floods 19:30*

*−2 m*

*Settling Ponds, floods 18:30*

*−4 m*

*Cable Halls, floods 17:28*

*−6 m*

*Keelyard, floods 16:19*

*−8 m*

*Outfall, floods 14:50*

Ebb

Slack water

Flood

The red line is the water. Each horizontal line is the ground at one site, and the site floods where the red line crosses it on the right.

### How a raid on the Long Flats goes

| TIME | PHASE | WHAT CHANGES | WHAT YOU MIGHT DO |
|---|---|---|---|
| 0:00 to 4:00 | Ebb | You start on the high ground. Sites open from shallow to deep as the water leaves. Outfall opens at 3:15. | Race for depth, or loot the high ground first |
| 4:00 to 13:00 | Slack water | Everything is dry. The Shift is at full strength and Gantry starts its rounds. | Loot, stalk machines, fight, start heading back |
| 13:00 to 20:00 | Flood | Low ground fills and shortcuts vanish. Boats can reach the bell buoys. Gantry drives out to deep water at 20:00. | Leave now, or squeeze in one more building |
| 20:00 to 25:00 | Last water | Only islands and the lightship are left. Last boat goes at 24:30. At 25:00 the sea takes whatever you carry. | Swim light, or make a stand |

### Four ways out of the Long Flats

| EXIT | OPEN | HOW IT WORKS | THE CATCH |
|---|---|---|---|
| Causeway gate | 0:00 to 22:21 | Walk through. Always free. | A long, open walk uphill from anything valuable |
| Skips | 4:00 to 20:00 | Cable cars on three pylons. Call one and wait 40 s. Each pylon works once a raid. | The winch is heard from 120 m |
| Boats | From 17:30 at Keelyard, 18:30 at Cable Halls and 20:30 at Pumphouse Nine, to 24:30 | Ring a bell buoy once the water there is 2 m deep. The boat comes in 45 s. | The bell is heard from 200 m, and you wait in the water |
| Service hatch | Any time | Needs a hatch key, which is used up. Silent and instant. | Keys are rare and take up a slot |

*03 MACHINES*

## The Shift

Six sealed fighters. Each is built around one kind of weapon, and each has its own way to be beaten.

*Drover, rotary gun*

*Lark, two forward guns*

*Bulwark, rail gun and shell pods*

*Picker, pulse emitters*

*Locker, 18 rockets*

*Gantry, beam and missiles*

| MACHINE | ITS ROLE IN A FIGHT | HOW IT FIGHTS | HOW TO BEAT IT | WHAT YOU TAKE |
|---|---|---|---|---|
| Lark, 1.1 m wide, core 45 | Strafes you from the air | Dives over you with two guns, 12 pairs of shots along a line at 4 damage each. Then climbs away for 6 s | Step off the line, or get under a roof. Hit the amber camera underneath as it climbs | Camera glass, fan motor |
| Picker, 0.55 m, core 60 | Rushes you at close range | Races in, stops, and fires six pulses at knee height, 4 damage each, out to 8 m | Jump the pulses or step onto a ledge, then hit the amber battery on its back as it pulls away | Pulse emitters, battery |
| Drover, 1.5 m, core 240 | Holds you at medium range | A rotary gun: bursts of 12 shots at 3 damage. Rams for 25 if the gun is gone | Get behind it while its louvres are open, or break its wheels. It cannot climb a ledge | Wheel motor, shell plates, gun barrels |
| Locker, 1.0 m, core 180 | Closes a lane with rockets | Two pods of nine rockets. Each pod sweeps a 12 m wide strip, 14 damage a rocket. Then it reloads for 6 s | Solid cover stops the rockets. Go round while it reloads and hit the amber core behind the pods. It cannot aim inside 8 m | Rocket motors, wiring |
| Bulwark, 2.5 m, core 700 | Breaks your cover from far away | Rail gun for 70; it hums and settles before it fires. Lobs three shells over cover for 40 each | Stay behind concrete, then hit the radiator on its back or roof while it cools | Rail gun coils, ceramic plate, power cell |
| Gantry, 14 m, core 1,500 | Turns the ground under it into a trap | A beam straight down, 5 m wide, 50 damage a second. 18 missiles land around it to close the ways out | Get out from under it when it stops, between its missiles. Break a leg drive (900 each) so it kneels, then hit the amber core on its back | Beam emitter, master cell |

### Machines work with each other

**Combine: Each covers another's gap.** 

A Locker closes the lane while a Picker rushes in. A Lark drives you out of cover and into a Drover's line. No more than two start an attack in the same second.

**Distract: Broken things get attention.** 

Cut a cable or tip a crate and the nearest machine leaves its route to deal with it.

**Escalate: Noise brings the right machine.** 

One shot brings a Drover or a Lark. A long fight brings a Bulwark.

### Rules every machine follows

**Heat: Sealed until they run hot.** 

Firing heats a Drover or a Bulwark. Its louvres open, and the radiator glows amber and takes 2.5 times damage. Closed louvres count as a plate. The other four always show one amber spot.

**Lamps: You can read its mood.** 

White, slow pulse: working. White, sweeping: curious or searching. Red, steady: hostile. The pattern changes as well as the colour, so it works for colour-blind players. Amber only ever means a weak point.

**Warning: No hit without a tell.** 

Every attack has a sound and a movement at least 0.6 s before it lands. That is all: no line, no ring on the ground, no light before the shot and nothing on the display (Mark-Ryan, 25 December 2026).

**First map: The tide moves them too.** 

On the Long Flats, machines do not work under water. When it reaches their hull they stop and head for high ground, except Gantry, which heads out to deep water. Late in the raid the dry spots get crowded.

*04 MAPS · FIRST MAP*

## The Long Flats

The first of several maps, 900 by 900 m. The other maps are open: no place, number or date is set. High ground at the shore, deepest at the Barrage. Jogging from top to bottom takes about three and a half minutes.

| MORROW BARRAGE | SHORE AND HIGH STAITHE |
|---|---|
| Causeway | Marigold lightship |
| Pumphouse Nine | Settling Ponds |
| Cable Halls | Keelyard |

Outfall

*Skip*

*Skip*

*Skip*

*Bell*

*Bell*

*Bell*

**Layout: Depth is risk.** 

Loot value rises toward the Barrage, and so does the walk home. Lighter ground on the map is higher.

**Sight lines: Open silt, broken by work.** 

Trenches, concrete blocks and beached hulls give cover every 15 to 25 m on main routes. Crossing open silt is a choice.

**Routes: Three ways to every site.** 

One quick and open, one covered and slow, and one that only exists while the water is low.

**Landmarks: Never lost.** 

The Barrage, the lightship's mast and Gantry can be seen from almost anywhere.

**Size check: 160 seconds.** 

Causeway to Outfall is about 700 m, which takes 160 seconds at a 4.4 m/s jog. Getting back takes longer, because you are loaded.

### Sites

| SITE | GROUND | DRY | WHAT IT IS | WHY GO |
|---|---|---|---|---|
| Causeway | +5 m | 0:00 to 22:21 | Raised road, checkpoint and tide gates | Start point, free exit, basic supplies |
| Marigold lightship | +3 m | 0:00 to 21:05 | An old lightship, older than the Barrage, grounded on a sandbank | Radio parts. The last dry place to make a stand |
| Pumphouse Nine | 0 m | 1:05 to 19:30 | Sealed pump station with flooded lower floors | Motors, tools, hatch keys |
| Settling Ponds | −2 m | 1:38 to 18:30 | Grid of concrete tanks and walkways | Chemicals and medicine. Pickers hunt between the tanks |
| Cable Halls | −4 m | 2:07 to 17:28 | Long halls where the seabed data cables come ashore | Copper, optics. Close-range fights |
| Keelyard | −6 m | 2:38 to 16:19 | Automated dry dock where the machines repair each other | Machine parts, weapon plans, the most Drovers |
| Outfall | −8 m | 3:15 to 14:50 | Turbine tunnels at the foot of the Barrage | The rarest loot, for eleven and a half minutes |

*05 NO RIVALS*

## Only machines against you

Mark-Ryan decided that WRACKLINE is PvE with no rivals. Every robot stays. This board lists what the rivals used to do, so each gap can be settled. The last column holds proposals by Claude, and none of them is decided.

**Stays: All six machines.** 

Their weapons, weak points, numbers and places do not change.

**Stays: The first map and its exits.** 

Its raid times, its flooding and its four ways out do not change.

**Stays: High Staithe.** 

The town and its workshops do not change.

### What the rivals used to do

| GAP | WHAT RIVALS DID | WHAT THE DOCUMENT SAYS NOW | PROPOSAL, NOT DECIDED |
|---|---|---|---|
| Tension | Made each raid hard to predict | Only the machines put pressure on you, and on the first map the tide | Vary machine routes more, and test the tension in steps 2 and 3 |
| Loot and exits | Could reach a site, a skip or a float before you | Nothing competes with you. Floats always arrive | Limit floats to one a raid. Check the target of two raids in three again in step 3 |
| Useful people | Sold ammunition, marked supply cases, gave bandages, joined the Gantry fight | Removed, with the rescue in raid four | Some could return as townspeople who never go on a raid |
| Radio room | Level 2 showed which rivals were out | To be decided | Level 2 shows where heavy machines will patrol |
| Mr Ames | Was listed as a rival, and also starts the mystery | Still in act 2 and the ledger pages, because the story needs him | Keep him as a story character who never fights or loots |
| Gun mods | Dropped the mods on their guns | Mods come from supply cases and plans only | Raise the chance above one case in three if mods feel rare |
| Guns against people | Had their own head hits and kill times | Removed. Guns only need to work on machines | None needed |
| Blue light | Told rivals you were peaceful | Only part of the player's look | None needed |

*06 GUNS AND GEAR*

## Salvaged from the company

Two guns, one tool and three quick slots. Every gun has a job, and the starter pistol can still beat every machine that is not a boss.

*Halyard rifle*

*Scupper shotgun*

| GUN | DAMAGE | SHOTS A MINUTE | MAGAZINE | TO PLATES | WEIGHT | JOB |
|---|---|---|---|---|---|---|
| Halyard rifle | 18 | 514 | 28 | 60% | 4 kg | All-round. Weak points at medium range |
| Scupper shotgun | 81 | 67 | 6 | 140% | 4 kg | Strips plates up close |
| Bodkin pistol | 20 | 300 | 12 | 50% | 1 kg | Quiet and quick. In every free kit |
| Sprat machine pistol | 12 | 900 | 32 | 35% | 2.5 kg | Shreds bare parts and small machines |
| Longshore rifle | 64 | 80 | 6 | 90% | 5.5 kg | Weak points past 60 m |
| Donkey belt gun | 26 | 600 | 80 | 110% | 14 kg | Stops a Bulwark. You walk while it is out |

The first three are in the movement and shooting test. The rest come with the full raid. Proposed modifications for the first three are on board 13. Mockups of all twelve planned guns are on the Art direction page.

### The line gun, our signature tool

**Strip: Winch a plate off.** 

Fire a line up to 25 m into a plate, fix the other end to something heavy and hold the winch for 2.5 s. The plate tears off, whatever its health.

**Trip: Pull small machines down.** 

Clip a Picker or one of a Drover's wheels and pull. It tips over for 3 s with its weak point showing.

**Travel: Make your own route.** 

Fix a line between two points and slide along it. It stays for the raid.

### Things to throw and carry

**Decoy bell: Makes noise for 12 s.** 

Machines go to it before they go to you.

**Fog pot: 6 m of smoke for 15 s.** 

Blocks sight, the Bulwark's aiming line, a Locker's aim and a Lark's dive.

**Limpet charge: 150 to one plate.** 

Sticks where you place it. 2 s fuse.

**Bandage and stim: 40 health in 3 s, or full stamina.** 

You can walk while using either. Health never comes back by itself, only from items. Firing, jumping, rolling, reloading or changing gun stops a bandage early. You keep what it healed, but it is used up.

*07 LOOT*

## Heavy, visible and worth the walk

You can take what you can see. Weight is the main limit, because it slows you down on the way home.

**Pack: 20 slots, 45 kg.** 

Slots stop you taking everything. Weight makes you choose between money and speed.

**Dry pouch: 2 slots, always kept.** 

Small items only, up to 1 kg each. Whatever is in it comes home even if you do not.

**Floats, first map: Send it ahead.** 

On the Long Flats, tie up to 15 kg to a float and let the flood carry it in.

**Supply cases: The main place to look.** 

Three to five sealed company cases at each site, in places that change each raid. A white light means unopened. Opening one takes 3 s and is heard from 15 m.

| KIND | EXAMPLES | WEIGHT EACH | WHERE FROM, FIRST MAP | USED FOR |
|---|---|---|---|---|
| Scrap | Shell plates, copper cable, bolts | 1 to 4 kg | Everywhere, all machines | Repairs, basic crafting, small sales |
| Parts | Wheel motor, camera glass, gun coil, pump valve | 0.5 to 3 kg | Wrecked machines, workshops, supply cases | Guns, workshop upgrades |
| Gun mods | Barrels, magazines, sights, stocks | 0.2 to 0.9 kg | Supply cases | Changing how a gun behaves. Proposed on board 13 |
| Power | Power cell, capacitor bank | 1 to 6 kg | Keelyard, Cable Halls. Bulwark and Gantry wrecks | Better guns, the line gun, boat fuel |
| Goods | Medicine, books, tools, tinned food | 0.2 to 2 kg | Settling Ponds, lightship, checkpoint | Contracts and town morale |
| Plans | Weapon and workshop drawings | 0.1 kg | Keelyard, Outfall | New things to build, learned for good |
| Ledger pages | Pages of the machines' inventory | 0.1 kg | Keelyard and Outfall offices, Mr Ames | The story |

### Money and pace

**Target, first map: A raid lasts about 18 minutes.** 

Most players should leave before the last water. Outfall runs take the full 25.

**Target: Two raids in three succeed.** 

On the default difficulty, after the first five hours.

**Target: Something new every two raids.** 

A gun, a plan, a workshop level or a page of story.

*08 HOME*

## High Staithe

A town on a beached car ferry. You plan, repair and spend here between raids on every map, and it changes to show what you have brought back.

| WORKSHOP | LEVEL 1 | LEVEL 2 | LEVEL 3 |
|---|---|---|---|
| Gun bench | Repair, craft ammunition, fit mods, Scupper | Halyard. Build sights and magazines from plans | Longshore, Sprat, Donkey. Build barrels and stocks from plans |
| Net loft | Bandages, bigger pack | Vest of 50 points, fog pots | Vest of 75 points, quiet boots |
| Winch room | Line gun | Longer line, faster winch | Two lines at once |
| Radio room | Forecast for the raid: tide and weather on the first map | To be decided, see board 05 | Hear Gantry's position |
| Boathouse, first map | Boats come in 45 s | Boats come in 30 s | Choose where one boat waits |

### Skills

**Legs: Eight steps.** 

Longer sprints, quieter jogging, faster climbing, better swimming.

**Hands: Eight steps.** 

Faster reloads, looting and repairs, steadier aim after a sprint.

**Ears: Eight steps.** 

Hear machines further away, tell them apart by sound, find supply cases.

### The main story, across several maps

**Act 1: Who are they?.** 

Learn the machines' routes and find the first new inventory pages. Opens Keelyard.

**Act 2: Who is writing?.** 

Follow the entries, and Mr Ames, to the foot of the Barrage. Opens Outfall.

**Act 3: What goes on the list?.** 

Reach the control room and decide what the machines should count as theirs. Three endings.

The story runs across several maps. The three acts above were drafted when there was only the Long Flats, so they will change when the story is written. How many maps there are, what they are and how long the story lasts are open.

*09 LOSING AND LEARNING*

## Tense, never cruel

Losing a kit should make a story, not make someone stop playing. Being offline lets us be kinder than online games in this genre can be.

**Losing: One chance to fetch your pack.** 

If you go down, you lose what you carried, except the dry pouch. Next raid your pack is marked on your map, and after that raid it is gone. On the Long Flats the tide leaves it on the wrack line above the place you fell.

**Free kit: You can always go out.** 

A Bodkin, 24 rounds, one bandage and a small pack, free every time. It is weak but it can win.

**Stopping: Your time is respected.** 

The game pauses, and the raid pauses with it. Quitting mid-raid saves and resumes where you were. There are no daily tasks and no forced wipes.

### Difficulty

| SETTING | EASY | NORMAL (DEFAULT) | HARD |
|---|---|---|---|
| Raid length, first map | 32 minutes | 25 minutes | 20 minutes |
| Damage you take | 60% | 100% | 130% |
| Notice time | 150% | 100% | 75% |
| When you go down | Keep everything but loot | Lose it, one raid to get it back | Lose it for good |

### The first hour, on the first map

| RAID | TEACHES | HOW |
|---|---|---|
| 1 | Moving and leaving | A short tide with only the Causeway and the lightship. No gun, and one Drover to watch from far away. Bring back a radio valve. |
| 2 | Watching machines | Follow a Drover's route to Pumphouse Nine. You get the Bodkin, and can get through without using it. |
| 3 | Plates and radiators | A lone Drover blocks the way out. A ledge it cannot climb gives you a way behind it. |
| 4 | Reading the tide | The full 25 minutes and the first boat. |

### Accessibility

All text scales to 150%. Every sound cue that matters has an on-screen direction mark. Lamp states use pattern as well as colour. Hold and toggle settings for aim, sprint and crouch. Camera shake off switch. Full key and button remapping. Aim assist for gamepad, with three strengths.

*10 SOUND*

## You hear it before you see it

Sound tells you what is near, what mood it is in and how long you have. Music stays out of the way.

**Machines: Each has a voice.** 

Drover: tyres rolling, then barrels spinning up. Lark: a fan whine that climbs before it dives. Picker: a light rattle, then a rising chirp. Locker: a clank as the pods lift. Bulwark: a long charge. Gantry: a deep hum before the beam.

**Tide, first map: The clock you can hear.** 

Trickling as the sea leaves, near silence at slack water, then a low roar from the Barrage at 13:00 that grows until the end.

**Guns: Heavy and close.** 

A hard front, a short body and a long tail over open ground. Indoors the tail is short and bright.

**Alarm, first map: The Barrage horn.** 

Sounds at 13:00, 20:00 and 24:00. You learn what each one means.

**Music: Only at the edges.** 

A slow theme for the walk out, nothing during the raid, and a small brass band when you get home with something good.

**Voices: Short and human.** 

On the Long Flats, radio chatter from High Staithe stops when you pass Pumphouse Nine.

*11 ENGINE*

## What the full game needs from Standard

The movement and shooting page lists the work for the first test. This is what comes after it.

| SYSTEM | ALREADY IN THE ENGINE | TO ADD |
|---|---|---|
| Tide, first map | Water volumes with waves and floating objects. The surface follows the object's height, so it can rise and fall | A tide clock that drives one 900 m volume. Testing how it looks and runs at that size. Wet ground that dries |
| Machines and water | Navigation mesh with obstacles that can be added while playing | Cutting flooded ground out of the mesh as the water rises, in bands of 1 m |
| Gantry | Joints with motors, animated models, navigation for person-sized agents | Moving a 14 m machine on its own route, wheels that follow the ground, a beam, and missiles that mark where they will land |
| The Flats, first map | Terrain with painted layers, streaming in cells, baked and ray-traced light | A 900 m map split into cells, and silt that shows footprints and tracks |
| Loot and pack | Item data, a sample inventory screen | Weight, slots, dropped items as objects, workshops and crafting |
| Saving | Save slots, autosave, play state of a running scene | Saving the raid clock and machines in the middle of a raid |
| Sound | 3D sound with walls, reverb zones, five volume groups | Sounds as events that machines can hear |

*12 PLAN*

## Build it in playable steps

Each step ends with something you can play and a question it has to answer. We only move on when the answer is yes. The steps cover the first map. Later maps are not planned yet.

| STEP | NAME | WHAT IS IN IT | IT IS DONE WHEN |
|---|---|---|---|
| 1 | Test yard | Movement, three guns, Drover, Lark, Picker and Bulwark in grey boxes | Moving and shooting feel good on their own |
| 2 | Tide test | Grey-box Flats, rising water, one exit, machines on routes | Watching the water come in makes you want to leave |
| 3 | Full raid | All exits, loot and weight, gun mods, losing and finding your pack | People ask for one more raid without being offered a reward |
| 4 | Finished slice | Cable Halls and Keelyard with final art and sound, five machines, High Staithe with two workshops | It could be shown to the public |
| 5 | Whole first map | All seven sites, Gantry, all guns, the first map's part of the story | It can be played from start to end |
| 6 | Polish | Balance, difficulty settings, accessibility, performance | Targets on boards 07 and 09 are met |

### Biggest risks

| RISK | WHY IT MATTERS | WHAT WE DO ABOUT IT |
|---|---|---|
| Raids lack tension without rivals | This genre is known for its human opponents, and we have none | Lean on machines, and on the tide on the first map. Test that in steps 2 and 3. Proposals are on board 05 |
| The water is slow or ugly at full size | The whole first map rests on it | Test one 900 m volume at the start of step 2, before building the map |
| Too many machines for one small project | Six machines means six models, rigs and behaviours | Five for the finished slice. Gantry waits for step 5 |
| Raids become routine | Solo games do not get surprises from strangers | Routes, weather and supply case places change each raid. Machines react to each other |
| Too close to ARC Raiders | It has the same genre, camera and robot enemies, and our first map is on a coast | Keep the sealed machines at the front of everything we show, and the tide when we show the first map |
| The machines read as ordinary military drones | Armed, sealed robots are easy to mix up with those in other games | Lead with the radiators that open, and on the first map with the mud and the tide. No camouflage and no army markings |

*13 GUN MODIFICATIONS · PROPOSAL*

## Every part is a trade

Swap parts to change how a gun behaves. Each mod gives something and costs something, so none is simply better. These are starting numbers that nobody has played yet.

### Halyard: barrel, magazine and sight

| MOD | SLOT | WHAT YOU GAIN | WHAT IT COSTS |
|---|---|---|---|
| Long barrel | Barrel | Full damage to 60 m instead of 40. Aimed spread 0.09° instead of 0.15° | Aims in 0.30 s instead of 0.22. Swaps in 0.55 s instead of 0.45. 0.6 kg heavier |
| Muffled barrel | Barrel | Heard from 108 m instead of 180, about the same as a plain Bodkin | Does 45% to plates instead of 60%. Full damage to 25 m. 0.4 kg heavier |
| Long magazine | Magazine | 40 rounds instead of 28 | Reloads in 2.9 s, or 3.4 s from empty. 0.7 kg heavier |
| Heavy rounds | Magazine | 26 damage instead of 18. An open Drover radiator takes 4 shots instead of 6 | 300 shots a minute instead of 514. 20 rounds. 60% more recoil. 0.3 kg heavier |
| Magnified sight | Sight | Far targets look about 1.6 times bigger (25° view instead of 40°) | You see less around you. Aims in 0.30 s instead of 0.22. 0.4 kg heavier |
| Open sight | Sight | Aims in 0.15 s instead of 0.22, with a wider 46° view | Aimed spread 0.35° instead of 0.15° |

### Scupper: barrel, cassette and stock

| MOD | SLOT | WHAT YOU GAIN | WHAT IT COSTS |
|---|---|---|---|
| Choke | Barrel | Aimed spread 1.6° instead of 2.4°. Full damage to 14 m instead of 10 | Does 105% to plates instead of 140%, so a Drover's nose takes two shots instead of one. 0.3 kg heavier |
| Short barrel | Barrel | Aims in 0.17 s instead of 0.24. 0.5 kg lighter | Aimed spread 3.4° instead of 2.4°. Full damage only to 6 m |
| Slug cassette | Cassette | One 70 damage slug instead of pellets. Accurate, with full damage to 30 m | 4 rounds instead of 6. Does 100% to plates. 30% more recoil. Wild from the hip |
| Large cassette | Cassette | 9 rounds instead of 6 | Reloads in 3.4 s instead of 2.4. 0.8 kg heavier |
| Heavy stock | Stock | 40% less recoil | Swaps in 0.60 s instead of 0.45. 0.8 kg heavier |
| Folding stock | Stock | Swaps in 0.28 s instead of 0.45. 0.4 kg lighter | 40% more recoil |

### Bodkin: barrel and magazine

| MOD | SLOT | WHAT YOU GAIN | WHAT IT COSTS |
|---|---|---|---|
| Long barrel | Barrel | Full damage to 40 m instead of 25. Aimed spread 0.15° instead of 0.25° | Aims in 0.22 s instead of 0.16. Swaps in 0.38 s instead of 0.30. 0.2 kg heavier |
| Muffled barrel | Barrel | Heard from 44 m instead of 110 | Full damage to 15 m. Slower bullets. 0.2 kg heavier |
| Long magazine | Magazine | 18 rounds instead of 12 | Reloads in 2.1 s instead of 1.5. 0.3 kg heavier |
| Breaker rounds | Magazine | Does 110% to plates instead of 50%. A Drover's nose plate takes 5 shots instead of 9 | 17 damage instead of 20. 8 rounds instead of 12 |

One mod for each slot, and each mod fits one gun. An empty slot has the standard part, which is free and cannot be lost. When several mods change the same number, the order you fit them in makes no difference. These are the first 16 mods. Mockups of the newer set of 45, in three tiers, are on the Art direction page.

### Found, fitted and lost

**Found: In supply cases.** 

About one supply case in three holds a mod. Plans from Keelyard and Outfall let you build one at home for good.

**Fitted: At the bench, or some in the field.** 

Fit any mod for free at the gun bench. In a raid you can change a sight or a magazine by standing still for 4 s. Barrels and stocks need the bench.

**Lost: They go down with the gun.** 

If you go down, fitted mods stay in your pack, which you can fetch for one raid. A loose sight or magazine can ride in the dry pouch. The free Bodkin always has standard parts.

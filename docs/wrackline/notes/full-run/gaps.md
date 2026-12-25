# What a full run of WRACKLINE still lacks

23 December 2026. Checked by reading the code at `2045bf3` against the design document in Figma and the notes in `wrackline-design/`. Nothing was played for this list.

A full run here means: main menu, town, choosing gear, the raid, a way out or going down, the report, and back in town with what you carried.

**In short:** the town and the raid are two separate games with two saves. The raid itself is mostly there. Much of what the town sells does nothing in a raid, and there is no beginning and no end around it.

"Proposal" means it stands in the design, but no person has confirmed it.

## 1. Breaks the run

| Gap | How it is now | What the design says | Who |
|---|---|---|---|
| Town and raid are not joined | "Go out" makes up a raid. Two saves, two lists of what you own | One loop: pick a kit, get out, spend what you brought back | Full run, now |
| You can't choose what you take | A raid packs all your gear by itself. The storage page only feeds the made-up raid | Pick a kit in High Staithe | Full run, now |
| No way back to town | The page after a raid leads to the raid's own start page. Traders and contracts never see a real raid | Same loop | Full run, now |
| No "New game" or "Continue" | The menu is a list of test areas. F8 in the town wipes everything without asking | Not specified | Full run, now |
| Test keys in a real raid | T skips a minute, K takes 50 health, and the screen says so | Nothing | Full run, now |
| Workshop levels do nothing in a raid | Boat wait, forecast and others are read by nothing | Boats 45 s, then 30 s, then you choose where one waits (proposal) | Full run, now |

## 2. You can buy it, but it does nothing

| Thing | What the design says | Who |
|---|---|---|
| Vest | Takes 50 or 75 damage before your health does (proposal). Whether it refills isn't said | Full run |
| Stim | Full stamina (proposal). Time and key aren't said | Full run |
| Quiet boots | Only the name (proposal) | Full run |
| Sprat, Longshore, Donkey | Can be built and bought, but can't be fired | Full run, with the 12 guns |
| Line gun | Tears off a plate in 2.5 s, trips machines, makes a way across (proposal) | Not taken yet. Its key, G, now opens the gun parts |

## 3. Missing altogether

| Gap | What the design says | Who |
|---|---|---|
| The other nine guns, gun levels I to IV, the upgrade table | `weapons-tiers.json`. Mark-Ryan asked for the levels. The 12-gun plan is a proposal | Full run |
| The Gantry's fight | 14 m, core 1,500, a beam under it, 18 missiles, legs that break (proposal). Without it four gun parts and the master cell can't be got | Full run |
| First raids that teach | Four of them, from "no gun, bring back a radio valve" to the full 25 minutes (proposal) | Not taken yet |
| Story, ledger pages, ending | Three acts and three endings. The endings are an open question, and no page is written | Needs Mark-Ryan |
| Settings | Text size, keys, toggles, field of view. Now only mouse speed and volume | Full run, after the graphics page is in |
| Skills | Legs, Hands, Ears, eight steps each, without numbers | Needs Mark-Ryan |

## 4. Thinner than the design, but it doesn't stop a run

- No map. The lost pack has a beam and an arrow instead.
- The same nine machines on the same routes in every raid, and the hatch key always in the same hut.
- One to three supply cases at a site instead of three to five, because the test ground is small.
- No compass or marks for sounds. No weather. No floats for heavy loot.
- The bigger pack can't be got.

Places, looks and sounds are other threads' work and are left out here.

## 5. Not to be built

Other scavengers and radiation. Mark-Ryan decided against both.

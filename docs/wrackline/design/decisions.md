# Decisions and open questions

> Copied on 25 December 2026 from the design document in Figma, words only. The game has moved on since: where they differ, the code, `../STATUS.md` and the data files are right.

*DECISIONS*

## What is settled and what is open

Only the rows marked Mark-Ryan were chosen by a person. The rest are proposals by Claude and are easy to change.

| DATE | DECISION | BY | WHY |
|---|---|---|---|
| 22 December 2026 | Extraction shooter with robots, like ARC Raiders | Mark-Ryan | The brief |
| 22 December 2026 | Single-player, with robots as the only enemies | Mark-Ryan | Chosen over online rivals and over co-op |
| 22 December 2026 | Healing comes only from items | Mark-Ryan | Chosen over health that comes back by itself |
| 22 December 2026 | The sidestep is a roll | Mark-Ryan | Asked for after the first test build. The roll's numbers are proposals |
| 22 December 2026 | Style C, sealed near-future machines | Mark-Ryan | Chosen from three styles. It covers the robots, the guns and this document |
| 22 December 2026 | All six machines are pure fighters | Mark-Ryan | The Lark no longer calls, the Picker no longer steals, the Locker no longer hides or stores loot, and the Gantry no longer carries containers |
| 22 December 2026 | Guns can be modified by swapping parts | Mark-Ryan | Swapped parts change how a gun behaves |
| 22 December 2026 | The player is fully covered, face included | Mark-Ryan | The reason is radiation. It explains the suit only, and there is no radiation mechanic |
| 22 December 2026 | PvE only, with no rivals | Mark-Ryan | Every robot stays. The computer-run rivals are gone, and board 05 lists the gaps they leave |
| 23 December 2026 | The tide is only the first map | Mark-Ryan | The game has several maps. What the other maps are is still open |
| 23 December 2026 | The story runs across several maps | Mark-Ryan | The first draft was set on the Long Flats only. The number of maps is still open |
| 25 December 2026 | Spend one looted Shell plate in a raid to repair up to 25 points on the equipped vest | Mark-Ryan | Spare plates give you a reason to search wrecks when your armour is low |
| 23 December 2026 | The player wears future armour | Mark-Ryan | The present suit looks out of place beside the guns and machines. Mark-Ryan picks one of five designs |
| 22 December 2026 | An original world, name and robots | Proposed | Keeps the game ours while staying in the genre |
| 22 December 2026 | Working title WRACKLINE | Proposed | A quick web search found no game with this name. There is one called Wrack. A proper trademark check is still needed |
| 22 December 2026 | The tide is the raid timer on the first map | Proposed | A clock you can see, and it uses the engine's water |
| 22 December 2026 | Third-person camera | Proposed | Matches the reference and shows off movement |
| 22 December 2026 | Six machines | Proposed | A small set that can be finished: Lark, Picker, Drover, Locker, Bulwark and Gantry |
| 22 December 2026 | Drover and Bulwark weak points open when they run hot | Proposed | Their closed louvres hide the radiator until they cool down. The other four always show one weak point |
| 22 December 2026 | The machines are a fleet the company left running | Proposed | Explains why they are sealed, clean and all alike |
| 22 December 2026 | Loot comes from rooms, supply cases and wrecks | Proposed | Replaces the loot that Pickers, Lockers and the Gantry used to hold |
| 22 December 2026 | Sixteen first gun mods, each with a gain and a cost | Proposed | A small set to test the idea on the first three guns. See board 13 of the GDD |
| 22 December 2026 | No forced wipes | Proposed | A regular complaint about the reference game. See the sources below |

### Open questions

| QUESTION | WHAT IT DEPENDS ON | ANSWER BY |
|---|---|---|
| Is WRACKLINE the final name? | Whether you still like it now that the tide is one map of several, and a trademark check | Before anything is shown in public |
| What brings the tension that rivals would have brought? | Which proposals on board 05 you accept, and playing the tide test | Start of step 3 |
| Does 900 m of moving water run well? | A test in the engine | Start of step 2 |
| What are the three endings? | The story outline being accepted | Step 4 |
| What ends a raid on the other maps? | The first map has the tide. Nothing is chosen for the others | Before a second map is designed |
| How many maps, and how many in the first release? | How much there is time to build | Before a second map is designed |
| What happens to boats, floats and the boathouse on other maps? | They only work with a tide | Before a second map is designed |

### Sources on the reference game

| WHAT WE TOOK FROM IT | SOURCE |
|---|---|
| Raids of about half an hour, squads of up to three, exits by lift, metro or keyed hatch | Wccftech roundup |
| Its wipe system was paused until early 2027. Tight departure windows and the rewards were among the complaints | GamesRadar |
| Players are split on fighting each other, and later machines feel less distinct than the first ones | Insider Gaming, six months later |
| It has a coastal map with a ruined resort and a dockyard. We found no mention of the water level changing in a raid, but our setting is close enough to need care | Epic Games Store, Riven Tides |

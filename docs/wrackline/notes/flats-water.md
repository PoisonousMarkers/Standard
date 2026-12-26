# Long Flats water and access review

## Flooded store at Settling Ponds

In the shipped Ponds file the hut store floor is at world height −2 m. The opening at local x 52–54, z 3.7–4.3 ends 2.4 m above the floor. The ceiling is 3.8 m up. Start inside at local (53, 0.1, 1), wait for buoyancy, then swim towards +Z without jumping. At the starting sea level of +2 m, the 1.8 m body presses against the ceiling with its feet roughly 2 m above the floor. Clearing the door requires feet below 0.6 m. Previously buoyancy kept pushing up and there was no downward input. The [earlier bug hunt](bug-hunt/where-we-are.md) also reported suspected traps at Marigold, Pumphouse Nine and Cable Halls. Those locations still need individual replays.

PlayerMotor checks for a lower passage after 0.4 seconds of trying to swim forward with almost no progress. It requires a solid overhead, checks body clearance down to the first floor, leaves climbable ledges alone, and uses normal collision and swimming motion to go under the lintel. Releasing, reversing or jumping cancels the descent. A surface probe starting inside a wall no longer lifts a swimmer unless attempting a climb. The 0.4 second delay follows the earlier ground investigation and is provisional. Solids, robot navigation and tide timing are unchanged.

## Evidence and remaining checks

- New tests matching `flats water:*` use the shipped Ponds axis-aligned solids at sea heights +0.3, +2 and +7 m. Check departure and resurfacing. A separate wall and jetty fixture checks surface height, collision and climbing, including an open-water overhang too high to climb. The fixture reads the Ponds file directly via the configured test data directory. These tests await the shared Windows build queue.
- Existing `tide water:*` cases cover ebb and flood. The `flats: machines stand on their ways*` and `flats: on foot from site to site*` cases cover robot navigation and walking. Rerun these alongside the swimmer checks. Robot paths use the site's solid boxes and coarser terrain. They cannot establish that a swimmer clears a submerged opening.
- Inspected existing `WorldAfter/ponds_hut.png` and `demo4/cable-halls_yard-east.png` in the local checks folder. Both show exposed approaches. Neither shows a submerged swimmer. No new screenshots, motion review, tests or FPS measurements in this pass.
- Camera risk to reproduce on the same Ponds route at +2 and +7 m. Look up and turn while approaching the store door. Check whether the camera jumps above the roof, clips inside concrete or loses sight of the swimmer. In `Sim::camera` the final height clamp to water plus 0.3 m can override collision clearance. Removing the clamp risks black underwater frames. This needs visual verification and remains unchanged.

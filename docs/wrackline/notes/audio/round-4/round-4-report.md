# Sound, round 4: mud, guns, environment, new robots (24 December)

Bundle `wrackline-sound-round-4.bundle`, branch `wrackline-sound-3`, commit `ed92f632`, two commits on common base 14 (`15ac705b`).
Contains ElevenLabs sounds: not for the public GitHub repository.

## New
- **Mud:** the old step had 0 to 7 % of its energy under 300 Hz and was cut at 0.35 s. Now a step is weight and press (walk 8, run 8), a pull-out
  when the boot lifts, own landing, slide and roll, quiet straps and cloth. Long walks get softer. `Steps.*`.
- **Guns:** all twelve rebuilt from three or four real takes per layer with a small powered layer; the Bollard's wrong pump is out. Echo by place
  (open, small room, tunnel, hall, hull). Nine guns have their own reloads.
- **Being hit** is heard at any distance; steel sounds like steel in a raid.
- **Real map:** the raid's sound no longer follows the grey test map. The Barrage is at +z. Wind and rain follow the weather, new squall, room echo.
- **Town and halls:** kettle, sewing machine and valve radio are out; soft power, air and small machines are in.
- **Nine new robots and the Gantry:** own notice, hostile, warning, shot, fall.

## Hooks in existing files
PlayerMotor, Sim, Robots.h (`Fx::FootLift`, `FxEvent::steady`), Sounds, Soundscape, RaidSounds, TownSounds, RaidScene, YardScene (`shotTail()`).

## Checked
- On `69e98362`: all unit tests, self-tests raid, home, storage and game (a whole round on the real map).
- On `ed92f632` (levels and takes only): 151 sound and hearing tests, game self-test; its sound output peaks at 0.80 and never clips.
- Credits: 2,762 (63,825 to 66,587 of 142,364).

## Not checked, still weak
- Nobody has listened to any of it. Everything was chosen by measuring.
- In a squall the wind and rain cover a walking step by about 2 dB. A choice, easily changed (`amb_squall` volume).
- The new robots still move with an older robot's motor sound; the Heron's shot, rookery docking and rockets in flight are borrowed or silent.
- Sustained fire, falling cases, bullets passing close and muffled barrels are not done. Containers all sound like the company's case.
- Halyard, Scupper and Donkey are the most alike of the guns. `critique.md` has the rest.

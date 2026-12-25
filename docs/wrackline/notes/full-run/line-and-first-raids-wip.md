# Line gun and teaching raids: saved halfway, 23 December 2026

`line-and-first-raids-wip.bundle` holds two separate branches. Both sit on common base 12 (cc55ed55), which you need first.
SHA-256: e35441777f3d11d72b30776a7fbecf35bfc1f9ad15029118f44920e1c9622de8

| Branch | Joined with base 12 | Unfinished work on top |
|---|---|---|
| `wrackline-full-run-line` | efc76ed2 | e6a9196d |
| `wrackline-full-run-teach` | 7be22cd0 | a45b55d0 |

This is not a new common base. Go on building from base 12. The older `wrackline-line-gun.bundle` and
`wrackline-first-raids.bundle` are replaced by this one.

## Line gun
- In the join: real models for the gun, hook, anchor and trolley, an inventory picture, drawing and putting away, a body that hangs and swings, sounds.
- In the unfinished part: hands go over from the line to the trolley, thicker trolley bar, an anchor in front of the eye fades,
  climbing off a line stays out of the wall, pictures 32 and 33 on the real map, and a test of lines over the whole map.
- State: it compiles. Films of a ride in the yard and on the real map were running when it was stopped, so nobody has looked at these last changes in motion.
- No result of the unit tests or self-tests is on record for either commit. Treat both as untested.

## Teaching raids
- In the join: the four raids are on the real Long Flats, the loading page comes first, hints have their own pane with keys, `--game --first --selftest` plays all four.
- In the unfinished part: the page before a raid names machines, ways home and keys; hints wait while the pack is open; clearer wording; the report names the next raid.
- State: it compiles, and the 16 tests of the first raids pass. The other 936 were not run on it.
- The playthrough of all four raids had not started when it was stopped. No result of the other self-tests is on record.

## Still to do
1. Look at the last changes of both, then run all unit tests and self-tests.
2. Join the two branches. Both change RaidScene, main.cpp and the README.
3. A fresh critic, another full pass, then hand over to the demo thread.
4. The HUD thread is reworking Hud.cpp and RaidHud.cpp. Both branches change those two files, so that join needs care.
   It asked what these two parts need on the screen, and has no answer yet.

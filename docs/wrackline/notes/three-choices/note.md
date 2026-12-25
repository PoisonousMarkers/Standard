# Three small changes for the version after base 14

`three-choices.bundle`, branch `wrackline-three-choices`, on top of 15ac705b (tag base14-candidate). Separate commits:

- 70c945ca A gun that is lost for good leaves its level behind: the next one built of its kind has it again
- d987c019 A skip is out of order in about 40% of the raids, not 60%
- 6726e27e Test: the camera stands 10 cm further to the side
- f5897594 The camera stands where it was again: 10 cm to the side did not show the rifle
- da373c42 The page after a raid says which raised guns are gone for good, and that their level is kept

**Lost guns.** A raised gun (level II to IV) counts as lost for good when it is neither home nor in a pack that still waits. Its level is kept in the town's save under the optional key `lost guns`, so older saves load. The next gun of that kind you *build* has the level again, once for each gun lost. A bought gun starts at level I. The build page says "Comes back at level III". The page after a raid names the raised guns that are gone and says that the next one built has the level again (`--flats --raid-shot 54 --skills 8,5,3`, page-after-raid.png).

**Skips.** One skip is out of order in about 40% of the raids. Measured over 1,500 raids: each of the three was shut in 13%.

**Camera.** Back at 45 cm: 10 cm further to the side hardly showed the rifle, and 25 cm not much more. The test and its undoing cancel each other out in the end result. The new way of holding the gun is with "Make movement feel fluid and dynamic".

**Tests.** All 1,139 test cases passed (12 skipped as designed) with everything above. After that only the wording of the line about lost guns changed; the 187 campaign and raid tests passed again.

**Not done.** The self-tests of the whole game (`--selftest`) were not run on this state. The rebuilt gun was tested in code and not played.

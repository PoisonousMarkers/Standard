# Independent review of the inventory work at 78aff4e

Copied unchanged from the reviewer's report, 22 December 2026, 19:13 UTC. All ten were open then. Not a handoff.

Review of `git diff d25e7b3 78aff4e` (games/wrackline). The repository is unchanged (`git status` is clean, HEAD is still 78aff4e). My programs are in /tmp/review: r1.cpp, fz.cpp, ui.cpp, trip.cpp.

With the shipped items.json and loot.json I found no way to lose or double things through normal play on the storage screen. Findings 1 and 4 need a data edit, and finding 2 needs a bad save file. I reproduced all 10 findings; where I ran only part of one, it says so.

**1. Pack.cpp:250-258 `fitPart`: exchanging a part destroys the rest of its stack.**
- Condition: a mod with `"stack"` above 1. `parseItems` accepts that; only guns are forced to 1. The shipped mods are all 1, so today it takes one edit, or a live reload, of items.json.
- Cause: after `after.take(slot, 1)` the slot still holds the other parts. `move(data, hand, 0, after, slot, 1)` then takes the exchange branch, swaps the remainder into the local `hand`, and `hand` is thrown away.
- Steps: mod stack 3; Halyard in the kit with the open sight on it; three magnified sights in the storage. Fit one of them. 0 are left in the storage, and there should be 2.
- Fix: call `move` into that slot only when `after.slots[slot]` is empty, otherwise use `moveAny`. Or treat a non-empty `hand` afterwards as failure.

**2. Home.cpp:353-370 `HomeFile::give`: a load that fails does change things.**
- Cause: the rollback runs `load(save())` on every section up to and including the one that failed. That round trip is not neutral.
- (a) Items missing from items.json are dropped. Steps: own 3 bolts and 2 medicine, reload items.json without bolts (they are still kept in memory), then load a readable file whose "home" section has a mistake. `load` returns false and the bolts are gone for good.
- (b) A bag over its limit is moved around. Steps: put 9 shell plates in the pack, take the worn pack off, then do a failed load. 7 of the 9 plates are now in the storage.
- Fix: do not roll back the section that returned false, since `Home::load` already changes nothing on failure. For earlier sections, parse all first and then commit, or snapshot the objects instead of JSON.

**3. LootScene.cpp:177 and YardScene.cpp:316 / :134: going down on a trip can be undone.**
- In the 1.5 s between dying and `endTrip(false)` (LootScene.cpp:195-198), F10 calls `endTrip(true)`. That brings home the kit and everything found. I ran the real scene headless: health 0, then F10 half a second later, gives `gotOut 1` with gun, pack and loot all home.
- In the same window F5 restarts the area. I reproduced that the player is alive again and the trip goes on. "Restart area" in the pause menu makes the same `play()` call; I read that one and did not run it.
- Fix: allow F10 only when `m_sim->alive()`. On a trip, latch "went down" once, and ignore restart or treat it as `endTrip(false)`.

**4. Pack.cpp:242-247 and :254 `fitPart`, reached from Home.cpp:128: a free-kit part becomes the player's.**
- Condition: loot.json's "free kit" lists a gun part. The parser allows it; the shipped kit has none.
- Cause: the part's `free` mark is dropped when it goes on a gun. Only free guns are refused, not free parts.
- Steps: free kit with `bodkin_magazine_long`; own a Bodkin in the storage; drag the free part onto it; strip the gun. The storage now holds one owned long magazine, and this can be repeated.
- Fix: refuse when the part that `split(1)` would take is free (`part.free > 0`).

**5. Pack.cpp:419-432 `Pack::fit`: the slot limit can be bypassed.**
- Cause: the bag shrinks only down to its last used slot, and the empty slots before that one stay usable. `Home::fit` handles this for the storage (Home.cpp:25-27), but the pack does not.
- Steps: wear a pack, put one ledger page in slot 20, take the pack off. All 20 slots still accept things, although "Pocket Slots" is 4. I filled 20. The weight limit still holds.
- Fix: when over the wanted size, free slots must not count as room, as in `Home::fit`. The slot indexes will shift, so the screens need a refresh.

**6. StorageScreen.cpp:259-279 `refreshList`, with StorageScene.cpp:62-72: the storage list is stale after a reload.**
- Cause: the list is rebuilt only when the stacks change, not when the data does. The reload callback calls `home->fit()` but never marks the screen stale.
- Steps: screen open, reload items.json with "bolts" renamed and "medicine" removed. The slots still read "Bolts" and "Medicine" while the middle panel shows the new name. E on the removed item does nothing and says nothing. It stays so until a stack, shelf or order changes.
- By reading only: the pouch's "up to N kg" label and grid width are also fixed when the screen is built (lines 505 and 509).
- No stale pointer or crash was found here.
- Fix: a `dataChanged()` on the screen that sets `stale = true`, called from the watcher.

**7. Pack.cpp:61-72 `stackFrom` and Home.cpp:305-312 `Home::load`: damaged numbers are accepted silently.**
- Cause: `get<int>()` truncates. Count 4294967297 loads as 1, count 1.9 loads as 1, and `true` loads as 1, all with success and no warning. A count of 1e300 was refused by the range check, but only after an out-of-range double-to-int cast, which is undefined behaviour.
- `"raid": 2147483647` also loads. The next `setOut()` overflows at Home.cpp:257 (UBSan reports it) and the saved raid number is negative. `Home::load` then refuses that file ("the raid has an odd number"), so the player's own save locks them out.
- Fix: one helper that requires `is_number_integer()` and range-checks as i64. Cap `raid` well below INT_MAX.

**8. HomeFile never stamps the game's data version (Home.cpp:337-350).**
- Cause: `HomeFile::save` uses the low-level `SaveSystem::write`, which does not fill in `meta.gameVersion`, so it is always 0. `read` checks it.
- Steps: `saves.setGameVersion(2, 1)`, save, load. The file just written is refused: "from an old version of the game … (0 < 1)".
- This is dormant, because wrackline does not call `setGameVersion` yet. The first call with an oldest loadable version of 1 or more would shut every player out.
- Fix: `d.meta.gameVersion = m_saves.gameVersion();`.

**9. StorageScene.cpp:33 and Home.cpp:335 `HomeFile::exists()`: a surviving backup is ignored.**
- Cause: `exists()` looks only at the main file, but `load()` can also recover from the `.bak`. With the main file missing, the scene takes the new-game branch, fills in sample things and saves. The save after that overwrites the backup.
- I reproduced `exists() == false` while `load() == true`. The overwrite follows from reading `SaveSystem::write`.
- This needs the main file to be removed from outside, because the engine's own rename never leaves it missing.
- Fix: `return m_saves.exists(m_slot) || m_saves.hasBackup(m_slot);`.

**10. StorageScreen.cpp, the Tab handling in `update` (`tabWas` / `back()`): one Tab press does two things while something is held.**
- Cause: the UI moves the focus to the next widget, then `update` sees Tab held and puts the held stack back.
- Steps: Enter on Bolts, then Tab. The hand is empty, the screen is still open, and the focus is on another slot.
- Fix: remember the focus before the UI update and restore it when `back()` only emptied the hand, or handle Tab in only one place.

**Checked and clean**
- A 60-seed run of up to 3000 random steps each, under ASan and UBSan: moves, stripping, tidying, sameAgain, freeKit, raids, call-offs, save/load, and reloads that changed stack sizes, weights, limits and removed items. Nothing was lost or doubled, and no free thing got into the storage. Mod stacks were kept at 1 there because of finding 1.
- The d-pad reaches every slot, and every button that was enabled, at three window sizes.
- The storage screen's CPU time per frame is 0.17 ms with 60 stacks, 1.3 ms with 300 and 4.8 ms with 1000.
- The shipped `--storage --selftest` passes headless.

**Not looked at:** the new tests' own correctness, how the screens look when drawn, a real gamepad or window, Windows behaviour, the numbers in Compare.cpp against the design, and code outside this diff beyond the UI, input and save files it calls.

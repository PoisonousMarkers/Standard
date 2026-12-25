# WRACKLINE mechanics: rules shared by the six tasks

22 December 2026. Ryan asked for these so he can step away. Read this first, then your own task.

## Where to start from
- Code: the v3 demo commit `4329fd5c8477eaf7ad76ebb9cd83ac18c4355b0a`. It is not on GitHub. Clone https://github.com/PoisonousMarkers/Standard, then `git fetch` from both bundles in `/mnt/project-files/art/wrackline/movement-test/build/`: `wrackline-stage-03.bundle` first, then `wrackline-stage-03-v3.bundle`.
- Design: the GDD, (Figma file, copied to `docs/wrackline/design`) (pages "GDD v0.2", "Movement & shooting" and "Decisions"), and `/mnt/project-files/wrackline-design/`.
- Only rows marked Mark-Ryan on the Decisions page were chosen by a person. The rest are proposals.

## Limits
- No push, pull request, PR update or merge. Commit locally on your own branch.
- Leave Pass 02 (`--pass-02`), the checkouts and builds on the PC, and existing bundles as they are. Nothing is opened on the PC.
- PvE only: no rivals. No radiation mechanic.

## Staying out of each other's way
The demo thread ("Build shooting and movement test") is changing the player, gun poses, `Drover`, `Bulwark`, robot models and `YardScene` right now. The other five tasks run at the same time as yours.
- Put your mechanic in new files with its own tests. Changes to existing files should be small hooks. List every one in your report.
- Keep rules separate from the screen, as `Sim` does, so tests can run them.

| Task | Owns |
|---|---|
| Tide | the tide clock, water at map size, flooded ground in the navigation mesh |
| Loot and pack | items, pack, pouch, dropped items, supply cases, carried weight |
| Raid | raid start and end, exits, going down, the lost pack, saving mid-raid |
| Gun mods | mod data, fitting, the resulting gun numbers |
| Noise and gadgets | noise events, machines hearing, decoy bell, fog pot, limpet charge |
| Locker | the Locker's fight |

If you need another task's part, use a small stand-in behind an interface and name it in your report. Don't wait for the other task.

## Choices nobody has made
Don't settle an open design question quietly. If work can't go on without a value, use the GDD's, or a clearly marked placeholder that is easy to change, and list it. Ryan may be away, so carry on with everything that doesn't depend on the answer and put questions at the end.

## Hand back
In `/mnt/project-files/wrackline-mechanics/<your task>/`: a Git bundle of your branch and `report.md` with
1. what works, and how to try it;
2. what was tested automatically, seen in the engine, or not tested (nobody has played it);
3. files changed outside your own, and what it depends on;
4. placeholders used and design questions for Ryan, each with options.

# WRACKLINE: documents

How the game works is in [`games/wrackline/README.md`](../../games/wrackline/README.md). This folder has what is around it.

| | |
|---|---|
| [`STATUS.md`](STATUS.md) | **Start here.** What is done, what is open and in which order, and what each branch holds |
| [`TASKS.md`](TASKS.md) | The open work, cut into tasks that can be handed out: order, dependencies, files, how to join them |
| [`design/`](design) | The design document: [one page](design/one-pager.md), [whole](design/gdd.md), [movement and shooting](design/movement-and-shooting.md), [art direction](design/art-direction.md), [decisions](design/decisions.md). Plans for assets, weapon tiers, gun parts, places. Pictures in `design/pictures` |
| [`notes/`](notes) | Reports written while each part was made, one folder a part: what was tried, measured and left open |
| [`model-sources/`](model-sources) | Blender and Python scripts that made models. More are in `tools/art/` and `games/wrackline/tools/` |

## Reading the notes

They are kept as they were written, 22 to 25 December 2026, so some are out of date. Where a note and the code or
`STATUS.md` differ, the note is wrong. The newest note in a folder counts.

They name things that are not in this repository and can't be reached from it:

- **`….bundle`, "base 12", "version 7", commit ids such as `cc55ed55`.** Work used to be passed on as Git bundles. All of
  it that still counts is in `main` or on a branch listed in `STATUS.md`. The commits have new ids here, because the
  sound recordings were taken out of them.
- **`/mnt/project-files/…`.** A shared folder of the project: large raw pictures and models, about 4 GB. The finished
  models and pictures are in `games/wrackline/assets`.
- **`cmsg_…` and names of threads.** Conversations. What came out of them is in the notes.
- **"The PC".** Mark-Ryan's Windows computer with an RTX 4060, the only place where the game ran on a real graphics card.

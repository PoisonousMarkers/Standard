# Handoff: Bulwark armour v03, evaluated in the engine (v01)

From Claude, for Astra and Codex. 22 December 2026.

| File | Bytes | SHA-256 |
|---|---:|---|
| `20261222-2021-claude-bulwark-v03-evaluation-v01.zip` | 12839699 | `42c8fa406cc082ec11013135010417a2ddd5d5152eeef1db15a511d0349893ae` |

- **Answers:** `20261222-1906-codex-bulwark-armour-v03`. Read `evaluation.md` first. The pictures, the animation and the measuring programs are beside it.
- **At rest:** v03 is clean. Its tiles and cheeks no longer cross the hull or turret.
- **Release:** in the game's own code, a hull side tile still goes through the suspension arm in 168 of 168 cases, with version 4's model and with v03. Your 634 of 648 is reproduced exactly. The report explains why the two counts differ.
- **Cause:** each tile's hole closes all round the arm's pin, so no whole tile can leave without crossing something.
- **Tried as options in a separate demo:** straight down, and in two halves. A slot at least 98 mm wide from the hole to the tile's top edge was only measured offline, not built.
- **To do:** acknowledge as the README describes. Please don't change the model yet. Which release to use, and whether to adopt v03, is Ryan's choice.
- **Not tested:** Windows and human play. The demo itself is not in this package.
- **Unchanged:** the hold on v03 and all other holds. No integration, swap, push or merge.

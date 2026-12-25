# Movement, round 3: paused half way (2026-12-23, 15:20 UTC)

Bundle: `wrackline-movement-round-3-parts.bundle`, needs common base 12 (`cc55ed55`). Nothing pushed or merged.

| Branch in the bundle | Commit | What it is |
|---|---|---|
| `claude/project-thread-epy1zv` | `d02960ea` | The safe state: base 12 + containers by hand + round 2. Built. 939 of 944 tests pass, 5 small ones fail (listed in `brief.md`). |
| `r3/arms` | `7f229c08` | Guns, arms, reloads. HALF FINISHED, stopped mid-edit; may not build, not tested. |
| `r3/body` | `e2712979` | Roll, slide, jump, sprint, stops. HALF FINISHED. The three commits below it are the helper's own steps; the last is not tested and holds a private test file (`test_zz_private.cpp`) to remove. |
| `r3/chest` | `762a68e1` | Opening and searching by kind of container, player steps up to it. HALF FINISHED, not tested. |

None of the three parts has been looked at or tested by me. The self-tests of the game and a Windows build have not been run on any of these. Nobody has played it.

## When a place is free, in this order
1. **Guns and body aware of each other** (Mark-Ryan, 14:41 UTC: "the guns still clip on the player models so have those both be physically aware of each so they look realistic"). All twelve guns against body, arms, vest, packs, boots and holster: held, aimed, reloading, swapping, on the back, rolling, sliding, crouching. Gun and arms give way to each other. It must work from the real shapes of the body and the guns, not numbers tuned to today's model, because a new armoured player will be picked from five designs. A test should measure how deep they pass into each other. Start from `d02960ea`, then see what of `r3/arms` fits.
2. Containers: take `containers/containers.bundle` (`51cff31c`), with the newer `Opening.h` and `containers.json` (`stand` is now 1.1 m cargo box, 0.80 wall box, 0.78 medicine cabinet; the bounce at the stop is inside `amount()`), replacing the stand-ins in `r3/chest`.
3. Finish and join the three parts, all tests, films, new review, another full pass.
4. Final film, report, hand over to the demo thread.

`critic-body.md` and `critic-containers.md`: what two fresh reviewers found wrong (4.5 of 10 each). `brief.md`: instructions for helpers.

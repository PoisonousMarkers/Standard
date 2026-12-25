# Containers in the futuristic look: where this stopped (24 December, 17:10 UTC)

Branch `wrackline-containers-14`, on common base 14 (`15ac705b`). Saved in the middle of the work. **Not tested as a whole, not ready to join a demo.**

## Finished code, tested before the join
- Openings: a part can make a second slide (`also`), a container can have more shelves (`more`), found things lie side by side.
- The drum lid falls as the movement work made it. The tests ran once after the join: 13 of 14 container tests passed.
  The one that failed checks models against data, because the models in `assets/` were still old.
- Two drum places moved (causeway, ponds) so that the lid has room. The machine paths (`--bake-ways`), "deal:" and "flats:" tests still have to run.

## Models
- `assets/models/props/<kind>.glb`: still my OLD look (wood, varnish, old safe). They don't match `containers.json` in five kinds. Don't use them in a demo.
- `wip/models/<kind>.glb`: the NEW look, eleven of twelve, with pictures from the game in `wip/pictures/`. None has gone through the critic or the game's tests.
  - Full pictures (2048 or more): cargo_box (3072), chart_drawers, crew_locker, sealed_case, tool_drawers
  - Rough bakes only (1024), look again and bake in full: safe, stores_box, wood_crate, medicine_box, wall_box, switch_cabinet
- steel_drum: not started in the new look.
- The new-look sources are `sealed.py`, `steelbox.py`, `cabinets.py`, `drawers.py`, `loose.py` with the shared words in `tech.py`.
  A model in `wip/models` can be a little older than its source. `wip/helpers/` holds the helpers' scratch scripts.

## To do
1. Drum in the new look. Crate: darker and dirtier sand, posts that meet the plates.
2. Full bake of the six rough ones, copy all to `assets/models/props`, names that no longer fit ("Wooden crate", "Ship's safe", "Chart drawers").
3. Critic, second round, look at the opening frames, day, night and dark halls.
4. Paths, whole test suite, self-tests.
5. `build.py` and `paint.py` made the demo's present container models and still make the rounds that lie about; README names them for the containers.

`brief.md` has the rules of the look, `critique.md` the faults of the first version. Tool: `make.py` with a Python that has bpy 5.3.1; `bk.sh`, `gl.sh` are the wrappers used here (paths of that machine).

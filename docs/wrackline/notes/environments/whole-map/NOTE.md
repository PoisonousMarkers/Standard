# The whole map, ready to join (24 December, 20:55 UTC)

`wrackline-map-4.bundle`, branch `env-map`, commit fe098ca9, stands on version 7 (32b7c71e, merged in). Needs that and fd9f194c. Replaces map-3.

**Checks on this state:** engine tests 612 of 612; game tests: full run had two failures (paper map, one convoy), both repaired, and all tests of ground, sites, chart, happenings, deals, tide and raid run again: pass.
`--flats --selftest`, `--game --selftest`, `--game --first --selftest`: all passed. `flats.py check`: all well but one block 1.2 m beside a convoy's way, which the convoys pass. `wrackline_deal_lab --check`: one line about a bend at Cable Halls, both convoys over it arrive.

**New since map-3:** version 7 joined, robots' ways baked, paper map printed anew (roads only where roads run), convoys' ways kept free, Keelyard's loot, 17 models without layer fighting (settle.py takes finished models now), mussel beds and cobbles.

**When joining:** after any change of solids: `wrackline --bake-ways games/wrackline/assets/sites/ways` from a binary whose assets are the repository's, and `tools/map/chart.py`. New look for puddles in shaders/mesh.frag.hlsl.

**Still open:** frame rate on a graphics card not measured (many views 4 to 6 million triangles); plants not seen in motion on a PC; no fresh critic yet; the ribbed wall with DLSS off.

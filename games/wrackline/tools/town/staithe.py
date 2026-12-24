"""High Staithe, the town on the car deck of a beached ferry: python staithe.py    (NumPy only)

Writes assets/models/town/staithe*.glb (what you see) and assets/town/staithe.json (what the game needs to know: what is
solid, the lamps, the places you can go to, who is where). Nothing is placed by hand in the game.

Metres, +Y up, the deck at y = 0. The bow, its ramp and the Flats are at -Z, the stern at +Z, the ship's sides at x = +-9.
A stall is drawn in its own space: x along its counter, z from the counter (0) back to the ship's side, customers at -z.

`since` says when a thing is there: "" always, "gun_bench 2" from level 2 of that workshop, "morale 10" from that much
morale. Each such group is a model of its own, so the town changes with what you bring home.
"""
from commons import *  # noqa: F403
from hall import *  # noqa: F403
from parts import *  # noqa: F403
from stalls import *  # noqa: F403
from workshops import *  # noqa: F403


def build():
    t = Town(); ship(t); outside(t)
    # Right side (x > 0), from the stern to the bow, then the left. yaw turns a stall's customers' side to the aisle.
    for f, side, z in ((radio_room, 1, 10.6), (gun_bench, 1, 4.0), (gunsmith, 1, -2.6), (chandler, 1, -9.4), (breaker, 1, -17.2),
                       (stores, -1, 10.6), (net_loft, -1, 4.0), (winch_room, -1, -2.6), (boathouse, -1, -10.9)):
        with t.at(side * AISLE, 0, z, 90 * side): f(t)
    with t.at(0, 0, 10.2): notices(t)
    with t.at(0, 0, 17.0): mess(t)
    life(t)
    with t.at(-AISLE, 0, 17.2, -90): fitting(t)
    more(t)
    kit.TEXTURES = "../../textures/town/"
    out = t.out; out["places"].sort(key=lambda p: p["key"] == "ledger"); models = []
    for since, m in t.groups.items():
        if not m.parts: continue
        name = "staithe" + ("_" + since.replace(" ", "_") if since else ""); m.write(GAME / f"assets/models/town/{name}.glb"); d = dict(model=f"models/town/{name}.glb")
        if since: d["since"] = since
        models.append(d); print(f"{name:28s} {m.triangles():7d} triangles")
    out["models"] = models; out["start"] = dict(at=[.35, 0, 7.0], yaw=0); out["back"] = dict(at=[0, 0, BOW + 3.2], yaw=180); out["hall"] = dict(lo=[-HALF, -.5, BOW], hi=[HALF, HIGH, STERN]); out["name"] = "High Staithe"
    del out["signs"]
    p = GAME / "assets/town/staithe.json"; p.parent.mkdir(parents=True, exist_ok=True)
    p.write_text("{\n" + ",\n".join(f'  {json.dumps(k)}: ' + ("[\n    " + ",\n    ".join(json.dumps(e) for e in v) + "\n  ]" if isinstance(v, list) else json.dumps(v)) for k, v in out.items()) + "\n}\n")
    print({k: len(v) for k, v in out.items()})


if __name__ == "__main__": build()

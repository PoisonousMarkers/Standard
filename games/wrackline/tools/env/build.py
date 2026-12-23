"""Builds places: python build.py <site> [...]    e.g. cable-halls. Writes assets/sites/<site>.json and its model."""
import importlib, sys, time
from pathlib import Path
sys.path.insert(0, str(Path(__file__).resolve().parent))
from dress import dress

GAME = Path(__file__).resolve().parents[2]


def build(key):
    t = time.time()
    mod = importlib.import_module(key.replace("-", "_"))
    s = mod.layout(); m = dress(s)
    if hasattr(mod, "extras"): mod.extras(s, m)
    model = f"models/env/site_{key}.glb"
    parts = m.write(GAME / "assets" / model); path = s.write([model])
    print(f"{key}: {len(s.all())} solids, {m.triangles()} triangles ({m.triangles(True)} near only) in {parts} parts, {(GAME / 'assets' / model).stat().st_size / 1e6:.1f} MB, {time.time() - t:.1f} s -> {path.name}")
    return s, m


if __name__ == "__main__":
    for k in sys.argv[1:]: build(k)

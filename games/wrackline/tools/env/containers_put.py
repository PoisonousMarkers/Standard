"""Writes the containers of the layouts into the sites' files and leaves everything else in them as it is:
python containers_put.py [site ...]. For when only `loot` has changed; build.py writes the same lines along with the rest. (SciPy for the flats)"""
import importlib, json, re, sys
from pathlib import Path
sys.path.insert(0, str(Path(__file__).resolve().parent))
from place import GAME, rows
from containers_check import SITES

for key in sys.argv[1:] or SITES:
    f = GAME / f"assets/sites/{key}.json"; t = f.read_text(); s = importlib.import_module(key.replace("-", "_")).layout()
    new, n = re.subn(r'^  "loot": \[\n.*?\n  \]', lambda _: rows("loot", s.data([])["loot"]), t, flags=re.S | re.M); assert n == 1, key
    f.write_text(new); print(key, len(s.loots), "changed" if new != t else "as it was")
